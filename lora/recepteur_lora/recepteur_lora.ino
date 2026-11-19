// Récepteur LoRa -> MQTT - XIAO ESP32-C6 + module LoRa SX1262
// Reçoit les paquets de la station (emetteur_lora/) et les republie sur le
// broker MQTT, dans le même JSON et sur le même topic que station_meteo/ :
// le dashboard fonctionne sans modification.
//
// Programmation par étapes (machine à états) :
//   1. SETUP      : initialisation du module LoRa, du Wi-Fi et du broker MQTT
//   2. RECEPTION  : attente d'un paquet valide de la station
//   3. ENVOI      : publication des mesures sur le broker MQTT
// On ne passe à l'étape suivante que lorsque TOUTES les tâches de l'étape
// en cours sont terminées. Une tâche qui échoue est relancée.
//
// Bibliothèques (gestionnaire de bibliothèques) :
//   - RadioLib (Jan Gromes)
//   - PubSubClient (Nick O'Leary)

#include <SPI.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <RadioLib.h>
#include "types.h"
#include "paquet_lora.h"

// ------------------------------------------------------------------
// Configuration
// ------------------------------------------------------------------
const char* WIFI_SSID        = "VOTRE_SSID";
const char* WIFI_MDP         = "VOTRE_MOT_DE_PASSE_WIFI";

const char* MQTT_SERVEUR     = "test.mosquitto.org";
const int   MQTT_PORT        = 1883;
const char* MQTT_UTILISATEUR = "";               // "" si pas d'identifiant
const char* MQTT_MDP         = "";
const char* MQTT_ID_CLIENT   = "jaouen-recepteur-lora-xiao";  // doit être unique sur le broker
const char* TOPIC_MESURES    = "jaouen-test/meteo/mesures";
const char* TOPIC_ETAT       = "jaouen-test/meteo/etat";

const unsigned long DELAI_REESSAI_MS   = 500;
const unsigned long DUREE_MAX_ETAPE_MS = 60000;   // SETUP / ENVOI bloqués : redémarrage
// La station émet toutes les 30 s : sans paquet pendant 2 minutes, on le signale.
const unsigned long SILENCE_MAX_MS     = 120000;

const float MM_PAR_BASCULE = 0.2794;   // doit correspondre à l'émetteur

const char* GIROUETTE_NOM[16] = {
  "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
  "S", "SSO", "SO", "OSO", "O", "ONO", "NO", "NNO"
};

// ------------------------------------------------------------------
// Brochage du module LoRa (même câblage que l'émetteur, A ADAPTER)
// SPI : D8 = SCK, D9 = MISO, D10 = MOSI
// ------------------------------------------------------------------
#define PIN_LORA_NSS   D3
#define PIN_LORA_DIO1  D2
#define PIN_LORA_BUSY  D7
#define PIN_LORA_RESET RADIOLIB_NC

// ------------------------------------------------------------------
// Objets globaux
// ------------------------------------------------------------------
SX1262       radio = new Module(PIN_LORA_NSS, PIN_LORA_DIO1, PIN_LORA_RESET, PIN_LORA_BUSY);
WiFiClient   clientWifi;
PubSubClient mqtt(clientWifi);

PaquetLora paquet;
float      rssi = 0;     // puissance reçue (dBm)
float      snr  = 0;     // rapport signal/bruit (dB)
int        paquetsPerdus = 0;
long       dernierNumero = -1;
unsigned long dernierPaquetMs = 0;
bool       silenceSignale = false;

// L'interruption DIO1 prévient qu'un paquet est arrivé
volatile bool paquetRecu = false;
void IRAM_ATTR interruptionLora() { paquetRecu = true; }

// ------------------------------------------------------------------
// Gestion des étapes et des tâches (identique à la station)
// ------------------------------------------------------------------
Etape etape = ETAPE_SETUP;
unsigned long debutEtapeMs = 0;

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
    case ETAPE_SETUP:     Serial.println("=== Etape 1 : SETUP ==="); break;
    case ETAPE_RECEPTION: Serial.println("=== Etape 2 : RECEPTION (attente d'un paquet) ==="); break;
    case ETAPE_ENVOI:     Serial.println("=== Etape 3 : ENVOI MQTT ==="); break;
  }
}

// ------------------------------------------------------------------
// Tâches de l'étape 1 : SETUP
// ------------------------------------------------------------------
bool tacheInitLora() {
  int etat = radio.begin(LORA_FREQUENCE_MHZ, LORA_BANDE_KHZ, LORA_SF, LORA_CR,
                         LORA_SYNC_WORD, LORA_PUISSANCE_DBM, LORA_PREAMBULE);
  if (etat != RADIOLIB_ERR_NONE) {
    Serial.print("  code d'erreur RadioLib : ");
    Serial.println(etat);
    return false;
  }
  radio.setPacketReceivedAction(interruptionLora);
  return true;
}

bool tacheConnexionWifi() {
  if (WiFi.status() == WL_CONNECTED) return true;
  if (WiFi.getMode() != WIFI_STA) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_MDP);
  }
  unsigned long debut = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - debut < 10000) {
    delay(200);
  }
  return WiFi.status() == WL_CONNECTED;
}

bool tacheConnexionMqtt() {
  if (mqtt.connected()) return true;
  const char* utilisateur = strlen(MQTT_UTILISATEUR) > 0 ? MQTT_UTILISATEUR : NULL;
  const char* mdp         = strlen(MQTT_UTILISATEUR) > 0 ? MQTT_MDP : NULL;
  bool ok = mqtt.connect(MQTT_ID_CLIENT, utilisateur, mdp,
                         TOPIC_ETAT, 1, true, "hors ligne");
  if (ok) mqtt.publish(TOPIC_ETAT, "en ligne", true);
  return ok;
}

Tache tachesSetup[] = {
  { "Initialisation du module LoRa", tacheInitLora,      false },
  { "Connexion au Wi-Fi",            tacheConnexionWifi, false },
  { "Connexion au broker MQTT",      tacheConnexionMqtt, false },
};
const int NB_TACHES_SETUP = sizeof(tachesSetup) / sizeof(tachesSetup[0]);

// ------------------------------------------------------------------
// Tâches de l'étape 2 : RECEPTION
// ------------------------------------------------------------------
bool tacheEcouter() {
  // Met le module en écoute (une seule fois par cycle)
  paquetRecu = false;
  return radio.startReceive() == RADIOLIB_ERR_NONE;
}

bool tacheRecevoirPaquet() {
  if (!paquetRecu) return false;      // rien reçu : on réessaie au prochain tour
  paquetRecu = false;

  size_t taille = radio.getPacketLength();
  int etat = radio.readData((uint8_t*) &paquet, sizeof(paquet));
  if (etat != RADIOLIB_ERR_NONE || taille != sizeof(paquet)
      || paquet.idStation != LORA_ID_STATION || paquet.version != LORA_VERSION) {
    Serial.println("  paquet ignore (erreur CRC ou autre emetteur)");
    radio.startReceive();
    return false;
  }

  rssi = radio.getRSSI();
  snr  = radio.getSNR();
  if (dernierNumero >= 0 && paquet.numero != 0) {   // numero 0 = station redemarree
    uint16_t attendu = (uint16_t)(dernierNumero + 1);
    paquetsPerdus += (uint16_t)(paquet.numero - attendu);
  }
  dernierNumero   = paquet.numero;
  dernierPaquetMs = millis();
  silenceSignale  = false;
  Serial.printf("  paquet n°%u recu (RSSI %.0f dBm, SNR %.1f dB)\n", paquet.numero, rssi, snr);
  return true;
}

Tache tachesReception[] = {
  { "Mise en ecoute LoRa",  tacheEcouter,        false },
  { "Reception du paquet",  tacheRecevoirPaquet, false },
};
const int NB_TACHES_RECEPTION = sizeof(tachesReception) / sizeof(tachesReception[0]);

// ------------------------------------------------------------------
// Tâches de l'étape 3 : ENVOI MQTT
// ------------------------------------------------------------------
bool tachePublierMesures() {
  char message[400];
  snprintf(message, sizeof(message),
    "{\"temperature\":%.1f,\"humidite\":%.1f,\"pression\":%.1f,"
    "\"luminosite\":%.1f,\"vent_kmh\":%.1f,\"vent_direction\":\"%s\","
    "\"vent_degres\":%.1f,\"pluie_mm\":%.2f,\"pluie_totale_mm\":%.2f,"
    "\"lora_numero\":%u,\"lora_rssi\":%.0f,\"lora_snr\":%.1f,\"lora_perdus\":%d}",
    paquet.temperature / 10.0, paquet.humidite / 10.0, paquet.pression / 10.0,
    (float) paquet.luminosite, paquet.ventKmh / 10.0,
    GIROUETTE_NOM[paquet.ventDirection % 16], (paquet.ventDirection % 16) * 22.5,
    paquet.pluieBascules * MM_PAR_BASCULE, paquet.pluieTotaleBascules * MM_PAR_BASCULE,
    paquet.numero, rssi, snr, paquetsPerdus);

  Serial.print("  ");
  Serial.println(message);
  return mqtt.publish(TOPIC_MESURES, message);
}

Tache tachesEnvoi[] = {
  { "Verification du Wi-Fi",   tacheConnexionWifi,  false },
  { "Verification du broker",  tacheConnexionMqtt,  false },
  { "Publication des mesures", tachePublierMesures, false },
};
const int NB_TACHES_ENVOI = sizeof(tachesEnvoi) / sizeof(tachesEnvoi[0]);

// ------------------------------------------------------------------
// Programme principal
// ------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println();
  Serial.println("Recepteur LoRa -> MQTT - demarrage");

  mqtt.setServer(MQTT_SERVEUR, MQTT_PORT);
  mqtt.setBufferSize(512);

  changerEtape(ETAPE_SETUP);
}

void loop() {
  mqtt.loop();   // maintient la connexion MQTT active

  bool etapeTerminee = false;

  switch (etape) {
    case ETAPE_SETUP:
      etapeTerminee = executerTaches(tachesSetup, NB_TACHES_SETUP);
      if (etapeTerminee) {
        dernierPaquetMs = millis();
        reinitialiserTaches(tachesReception, NB_TACHES_RECEPTION);
        changerEtape(ETAPE_RECEPTION);
      }
      break;

    case ETAPE_RECEPTION:
      // Ici on attend la station : rester longtemps dans cette étape est normal,
      // on n'affiche donc pas les échecs et on ne redémarre pas la carte.
      if (!tachesReception[0].terminee) tachesReception[0].terminee = tacheEcouter();
      if (tachesReception[0].terminee && tacheRecevoirPaquet()) {
        tachesReception[1].terminee = true;
        reinitialiserTaches(tachesEnvoi, NB_TACHES_ENVOI);
        changerEtape(ETAPE_ENVOI);
      } else if (!silenceSignale && millis() - dernierPaquetMs > SILENCE_MAX_MS) {
        Serial.println("  Aucun paquet depuis 2 min : station eteinte ou hors de portee ?");
        if (mqtt.connected()) mqtt.publish(TOPIC_ETAT, "station silencieuse", true);
        silenceSignale = true;
      }
      delay(10);
      return;

    case ETAPE_ENVOI:
      etapeTerminee = executerTaches(tachesEnvoi, NB_TACHES_ENVOI);
      if (etapeTerminee) {
        mqtt.publish(TOPIC_ETAT, "en ligne", true);
        reinitialiserTaches(tachesReception, NB_TACHES_RECEPTION);
        changerEtape(ETAPE_RECEPTION);
      }
      break;
  }

  if (!etapeTerminee) {
    if (millis() - debutEtapeMs > DUREE_MAX_ETAPE_MS) {
      Serial.println("Etape bloquee depuis trop longtemps : redemarrage");
      delay(100);
      ESP.restart();
    }
    delay(DELAI_REESSAI_MS);
  }
}
