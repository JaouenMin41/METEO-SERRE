// Format du paquet LoRa échangé entre l'émetteur (station) et le récepteur.
// CE FICHIER DOIT ÊTRE IDENTIQUE dans emetteur_lora/ et recepteur_lora/.
//
// On envoie des entiers plutôt que du texte JSON : le paquet fait 20 octets
// au lieu d'environ 200, donc le temps d'émission (et le temps de parole
// imposé en 433 MHz) est 10 fois plus court.

#pragma once
#include <stdint.h>

const uint8_t LORA_ID_STATION = 0x4A;   // octet d'identification ("J"), ignore les paquets étrangers
const uint8_t LORA_VERSION    = 1;      // à incrémenter si le format change

struct __attribute__((packed)) PaquetLora {
  uint8_t  idStation;       // LORA_ID_STATION
  uint8_t  version;         // LORA_VERSION
  uint16_t numero;          // compteur de paquets (détecte les pertes)
  int16_t  temperature;     // °C x 10       (ex. 215 = 21,5 °C)
  uint16_t humidite;        // % x 10
  uint16_t pression;        // hPa x 10      (ex. 10132 = 1013,2 hPa)
  uint32_t luminosite;      // lux
  uint16_t ventKmh;         // km/h x 10
  uint8_t  ventDirection;   // index 0..15 (N, NNE, NE...)
  uint8_t  pluieBascules;   // basculements d'auget depuis le paquet précédent
  uint32_t pluieTotaleBascules; // basculements depuis le démarrage
};
// sizeof(PaquetLora) = 22 octets

// Réglages radio : DOIVENT être identiques sur les deux cartes.
// Bibliothèque "LoRa" (Sandeep Mistry), comme dans le sketch de test qui marche.
const long    LORA_FREQUENCE_HZ  = 433E6;  // bande 433 MHz (433,05 - 434,79 MHz)
const long    LORA_BANDE_HZ      = 125E3;
const int     LORA_SF            = 9;      // facteur d'étalement (7 = rapide, 12 = longue portée)
const int     LORA_CR            = 7;      // codage 4/7
const int     LORA_SYNC_WORD     = 0x12;   // réseau privé, mettre la même valeur sur les 2 cartes
const int     LORA_PUISSANCE_DBM = 10;     // 10 mW = maximum autorisé en 433 MHz en Europe
