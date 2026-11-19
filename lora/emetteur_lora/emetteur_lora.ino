// Station météo LoRa (émetteur) - XIAO ESP32-C6 + module LoRa SX1262
// Même programme que station_meteo/, mais les mesures partent par radio LoRa
// au lieu du Wi-Fi/MQTT. Le récepteur (recepteur_lora/) les republie sur MQTT.
//
// Programmation par étapes (machine à états) :
//   1. SETUP        : initialisation des capteurs et du module LoRa
//   2. ACQUISITION  : lecture de toutes les mesures
//   3. ENVOI        : émission d'un paquet LoRa
//   (ATTENTE        : pause jusqu'au cycle suivant, toutes les 30 s)
// On ne passe à l'étape suivante que lorsque TOUTES les tâches de l'étape
// en cours sont terminées. Une tâche qui échoue est relancée.
//
// Bibliothèques (gestionnaire de bibliothèques) :
//   - Adafruit BME280 Library
//   - Adafruit VEML7700 Library
//   - RadioLib (Jan Gromes)

#include <Wire.h>
#include <SPI.h>
#include <RadioLib.h>
#include <Adafruit_BME280.h>
#include <Adafruit_VEML7700.h>
#include "types.h"
#include "paquet_lora.h"

// ------------------------------------------------------------------
// Configuration
// ------------------------------------------------------------------
const unsigned long PERIODE_CYCLE_MS   = 30000;  // une mesure toutes les 30 s
const unsigned long DELAI_REESSAI_MS   = 500;    // pause entre deux essais d'une tâche
const unsigned long DUREE_MAX_ETAPE_MS = 60000;  // au-delà, on redémarre la carte

// ------------------------------------------------------------------
// Brochage
// ------------------------------------------------------------------
#define PIN_SDA        D4    // GPIO 22
#define PIN_SCL        D5    // GPIO 23
#define PIN_VENT       D1    // GPIO 1  - anémomètre (ILS)
#define PIN_GIROUETTE  A0    // GPIO 0  - girouette (A1 = D1, déjà pris par l'anémomètre)
#define PIN_PLUIE      D6    // GPIO 16 - pluviomètre (ILS)

// Module LoRa SX1262 sur le bus SPI (D8 = SCK, D9 = MISO, D10 = MOSI).
// Il ne reste que D2, D3 et D7 de libres : RESET n'est pas câblé
// (le module redémarre avec la carte). A ADAPTER selon ton module.
#define PIN_LORA_NSS   D3    // GPIO 21 - sélection du module (CS)
#define PIN_LORA_DIO1  D2    // GPIO 2  - interruption "émission terminée"
#define PIN_LORA_BUSY  D7    // GPIO 17 - module occupé
#define PIN_LORA_RESET RADIOLIB_NC

// ------------------------------------------------------------------
// Constantes des capteurs (doc HD0202)
// ------------------------------------------------------------------
const float KMH_PAR_HZ       = 2.4;      // 1 impulsion/s = 2,4 km/h
const float MM_PAR_BASCULE   = 0.2794;   // pluie par basculement de l'auget
const unsigned long ANTIREBOND_VENT_US  = 5000;     // 5 ms
const unsigned long ANTIREBOND_PLUIE_US = 100000;   // 100 ms

// Etalonnage du VEML7700 par rapport au luxmètre Voltcraft MS-1300 :
//   lux_reels = ETALON_LUX_A * lux_capteur + ETALON_LUX_B
// Valeurs tirées d'une mesure (luxmètre 436 lx / capteur 669 lx, éclairage de salle).
const float ETALON_LUX_A = 0.652;
const float ETALON_LUX_B = 0.0;

// Valeurs ADC de la girouette (pont diviseur avec 10 kOhm vers la masse),
// dans l'ordre 0°, 22,5°, 45°... A remplacer par des valeurs mesurées si possible.
const int GIROUETTE_ADC[16] = {
  952, 2471, 2250, 3760, 3723, 3831, 3357, 3589,
  2946, 3116, 1575, 1698, 315, 786, 547, 1285
};
const char* GIROUETTE_NOM[16] = {
  "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
  "S", "SSO", "SO", "OSO", "O", "ONO", "NO", "NNO"
};

// ------------------------------------------------------------------
// Objets globaux
// ------------------------------------------------------------------
Adafruit_BME280   bme;
Adafruit_VEML7700 capteurLumiere;
SX1262            radio = new Module(PIN_LORA_NSS, PIN_LORA_DIO1,
                                     PIN_LORA_RESET, PIN_LORA_BUSY);
uint16_t          numeroPaquet = 0;

// Mesures du cycle en cours
struct Mesures {
  float temperature;
  float humidite;
  float pression;
  float luminosite;
  float ventKmh;
  int   ventDirection;    // index 0..15 dans GIROUETTE_NOM
  float pluieMm;          // pluie tombée depuis la mesure précédente
  float pluieTotaleMm;    // pluie tombée depuis le démarrage
  unsigned long pluieBascules;       // pour le paquet LoRa
  unsigned long pluieTotaleBascules;
};
Mesures mesures;

// ------------------------------------------------------------------
// Compteurs du vent et de la pluie (interruptions)
// Ils comptent en permanence, quelle que soit l'étape en cours.
// ------------------------------------------------------------------
volatile unsigned long impulsionsVent = 0;
volatile unsigned long derniereImpulsionVentUs = 0;
volatile unsigned long basculesPluie = 0;
volatile unsigned long derniereBasculePluieUs = 0;

unsigned long debutReleveVentMs = 0;
unsigned long basculesPluieTotal = 0;

void IRAM_ATTR interruptionVent() {
  unsigned long maintenant = micros();
  if (maintenant - derniereImpulsionVentUs > ANTIREBOND_VENT_US) {
    impulsionsVent++;
    derniereImpulsionVentUs = maintenant;
  }
}

void IRAM_ATTR interruptionPluie() {
  unsigned long maintenant = micros();
  if (maintenant - derniereBasculePluieUs > ANTIREBOND_PLUIE_US) {
    basculesPluie++;
    derniereBasculePluieUs = maintenant;
  }
}

// ------------------------------------------------------------------
// Gestion des étapes et des tâches
// ------------------------------------------------------------------
// Les types Etape et Tache sont définis dans types.h
Etape etape = ETAPE_SETUP;

unsigned long debutEtapeMs = 0;
unsigned long debutCycleMs = 0;

// Lance chaque tâche pas encore terminée. Renvoie true quand toutes le sont.
bool executerTaches(Tache taches[], int nbTaches) {
  bool toutesTerminees = true;
  for (int i = 0; i < nbTaches; i++) {
    if (taches[i].terminee) continue;
    if (taches[i].executer()) {
      taches[i].terminee = true;
      Serial.print("  [OK]     ");
    } else {
      toutesTerminees = false;
      Serial.print("  [ECHEC]  ");
    }
    Serial.println(taches[i].nom);
  }
  return toutesTerminees;
}

void reinitialiserTaches(Tache taches[], int nbTaches) {
  for (int i = 0; i < nbTaches; i++) taches[i].terminee = false;
}

void changerEtape(Etape nouvelle) {
  etape = nouvelle;
  debutEtapeMs = millis();
  switch (etape) {
    case ETAPE_SETUP:       Serial.println("=== Etape 1 : SETUP ==="); break;
    case ETAPE_ACQUISITION: Serial.println("=== Etape 2 : ACQUISITION ==="); break;
    case ETAPE_ENVOI:       Serial.println("=== Etape 3 : ENVOI ==="); break;
    case ETAPE_ATTENTE:     Serial.println("=== Attente du prochain cycle ==="); break;
  }
}

// ------------------------------------------------------------------
// Tâches de l'étape 1 : SETUP
// ------------------------------------------------------------------
bool tacheInitI2C() {
  return Wire.begin(PIN_SDA, PIN_SCL);
}

bool tacheInitBME280() {
  return bme.begin(0x76, &Wire) || bme.begin(0x77, &Wire);
}

bool tacheInitLuminosite() {
  return capteurLumiere.begin(&Wire);
}

bool tacheInitGirouette() {
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  return true;
}

bool tacheInitCompteurs() {
  pinMode(PIN_VENT, INPUT_PULLUP);
  pinMode(PIN_PLUIE, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_VENT), interruptionVent, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_PLUIE), interruptionPluie, FALLING);
  debutReleveVentMs = millis();
  return true;
}

bool tacheInitLora() {
  int etat = radio.begin(LORA_FREQUENCE_MHZ, LORA_BANDE_KHZ, LORA_SF, LORA_CR,
                         LORA_SYNC_WORD, LORA_PUISSANCE_DBM, LORA_PREAMBULE);
  if (etat != RADIOLIB_ERR_NONE) {
    Serial.print("  code d'erreur RadioLib : ");
    Serial.println(etat);
    return false;
  }
  return true;
}

Tache tachesSetup[] = {
  { "Initialisation du bus I2C",       tacheInitI2C,        false },
  { "Initialisation du BME280",        tacheInitBME280,     false },
  { "Initialisation du VEML7700",      tacheInitLuminosite, false },
  { "Initialisation de la girouette",  tacheInitGirouette,  false },
  { "Initialisation vent et pluie",    tacheInitCompteurs,  false },
  { "Initialisation du module LoRa",   tacheInitLora,       false },
};
const int NB_TACHES_SETUP = sizeof(tachesSetup) / sizeof(tachesSetup[0]);

// ------------------------------------------------------------------
// Tâches de l'étape 2 : ACQUISITION
// ------------------------------------------------------------------
bool tacheLireBME280() {
  float t = bme.readTemperature();
  float h = bme.readHumidity();
  float p = bme.readPressure() / 100.0F;
  if (isnan(t) || isnan(h) || isnan(p)) return false;
  mesures.temperature = t;
  mesures.humidite = h;
  mesures.pression = p;
  return true;
}

bool tacheLireLuminosite() {
  float lux = capteurLumiere.readLux(VEML_LUX_AUTO);   // gain automatique (plein soleil)
  if (isnan(lux) || lux < 0) return false;
  mesures.luminosite = ETALON_LUX_A * lux + ETALON_LUX_B;
  if (mesures.luminosite < 0) mesures.luminosite = 0;
  return true;
}

bool tacheLireGirouette() {
  // Moyenne de 32 lectures pour limiter le bruit de l'ADC
  long somme = 0;
  for (int i = 0; i < 32; i++) {
    somme += analogRead(PIN_GIROUETTE);
    delay(2);
  }
  int brut = somme / 32;

  int plusProche = 0;
  int plusPetitEcart = abs(brut - GIROUETTE_ADC[0]);
  for (int i = 1; i < 16; i++) {
    int ecart = abs(brut - GIROUETTE_ADC[i]);
    if (ecart < plusPetitEcart) {
      plusPetitEcart = ecart;
      plusProche = i;
    }
  }
  mesures.ventDirection = plusProche;
  return true;
}

bool tacheLireVent() {
  // Vitesse moyenne depuis le relevé précédent (environ 30 s)
  noInterrupts();
  unsigned long impulsions = impulsionsVent;
  impulsionsVent = 0;
  interrupts();

  unsigned long maintenant = millis();
  float duree_s = (maintenant - debutReleveVentMs) / 1000.0;
  debutReleveVentMs = maintenant;
  if (duree_s <= 0) return false;

  mesures.ventKmh = (impulsions / duree_s) * KMH_PAR_HZ;
  return true;
}

bool tacheLirePluie() {
  noInterrupts();
  unsigned long bascules = basculesPluie;
  basculesPluie = 0;
  interrupts();

  basculesPluieTotal += bascules;
  mesures.pluieBascules = bascules;
  mesures.pluieTotaleBascules = basculesPluieTotal;
  mesures.pluieMm = bascules * MM_PAR_BASCULE;
  mesures.pluieTotaleMm = basculesPluieTotal * MM_PAR_BASCULE;
  return true;
}

Tache tachesAcquisition[] = {
  { "Lecture BME280 (T, H, P)",  tacheLireBME280,     false },
  { "Lecture luminosite",        tacheLireLuminosite, false },
  { "Lecture direction du vent", tacheLireGirouette,  false },
  { "Lecture vitesse du vent",   tacheLireVent,       false },
  { "Lecture pluie",             tacheLirePluie,      false },
};
const int NB_TACHES_ACQUISITION = sizeof(tachesAcquisition) / sizeof(tachesAcquisition[0]);

// ------------------------------------------------------------------
// Tâches de l'étape 3 : ENVOI
// ------------------------------------------------------------------
PaquetLora paquet;

bool tachePreparerPaquet() {
  paquet.idStation     = LORA_ID_STATION;
  paquet.version       = LORA_VERSION;
  paquet.numero        = numeroPaquet;
  paquet.temperature   = (int16_t) lroundf(mesures.temperature * 10);
  paquet.humidite      = (uint16_t) lroundf(mesures.humidite * 10);
  paquet.pression      = (uint16_t) lroundf(mesures.pression * 10);
  paquet.luminosite    = (uint32_t) lroundf(mesures.luminosite);
  paquet.ventKmh       = (uint16_t) lroundf(mesures.ventKmh * 10);
  paquet.ventDirection = mesures.ventDirection;
  paquet.pluieBascules = mesures.pluieBascules > 255 ? 255 : mesures.pluieBascules;
  paquet.pluieTotaleBascules = mesures.pluieTotaleBascules;

  Serial.printf("  paquet n°%u : %.1f °C, %.1f %%, %.1f hPa, %.0f lx, %.1f km/h %s, %.2f mm\n",
                numeroPaquet, mesures.temperature, mesures.humidite, mesures.pression,
                mesures.luminosite, mesures.ventKmh,
                GIROUETTE_NOM[mesures.ventDirection], mesures.pluieMm);
  return true;
}

bool tacheEmettrePaquet() {
  // transmit() attend la fin de l'émission (environ 250 ms en SF9)
  int etat = radio.transmit((uint8_t*) &paquet, sizeof(paquet));
  if (etat != RADIOLIB_ERR_NONE) {
    Serial.print("  code d'erreur RadioLib : ");
    Serial.println(etat);
    return false;
  }
  numeroPaquet++;
  return true;
}

Tache tachesEnvoi[] = {
  { "Preparation du paquet",  tachePreparerPaquet, false },
  { "Emission LoRa",          tacheEmettrePaquet,  false },
};
const int NB_TACHES_ENVOI = sizeof(tachesEnvoi) / sizeof(tachesEnvoi[0]);

// ------------------------------------------------------------------
// Programme principal
// ------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println();
  Serial.println("Station meteo LoRa - demarrage");

  changerEtape(ETAPE_SETUP);
}

void loop() {
  bool etapeTerminee = false;

  switch (etape) {
    case ETAPE_SETUP:
      etapeTerminee = executerTaches(tachesSetup, NB_TACHES_SETUP);
      if (etapeTerminee) {
        debutCycleMs = millis();
        reinitialiserTaches(tachesAcquisition, NB_TACHES_ACQUISITION);
        changerEtape(ETAPE_ACQUISITION);
      }
      break;

    case ETAPE_ACQUISITION:
      etapeTerminee = executerTaches(tachesAcquisition, NB_TACHES_ACQUISITION);
      if (etapeTerminee) {
        reinitialiserTaches(tachesEnvoi, NB_TACHES_ENVOI);
        changerEtape(ETAPE_ENVOI);
      }
      break;

    case ETAPE_ENVOI:
      etapeTerminee = executerTaches(tachesEnvoi, NB_TACHES_ENVOI);
      if (etapeTerminee) changerEtape(ETAPE_ATTENTE);
      break;

    case ETAPE_ATTENTE:
      if (millis() - debutCycleMs >= PERIODE_CYCLE_MS) {
        debutCycleMs += PERIODE_CYCLE_MS;
        // Si un cycle a pris du retard, on repart de maintenant
        if (millis() - debutCycleMs >= PERIODE_CYCLE_MS) debutCycleMs = millis();
        reinitialiserTaches(tachesAcquisition, NB_TACHES_ACQUISITION);
        changerEtape(ETAPE_ACQUISITION);
      }
      return;   // pas de délai de réessai pendant l'attente
  }

  if (!etapeTerminee) {
    // Une étape bloquée trop longtemps (capteur débranché, module LoRa absent...)
    // provoque un redémarrage complet de la carte.
    if (millis() - debutEtapeMs > DUREE_MAX_ETAPE_MS) {
      Serial.println("Etape bloquee depuis trop longtemps : redemarrage");
      delay(100);
      ESP.restart();
    }
    delay(DELAI_REESSAI_MS);
  }
}
