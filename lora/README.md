# Étape LoRa : transmission des mesures par radio

Objectif : la station n'a plus besoin du Wi-Fi. Elle envoie ses mesures par
radio LoRa (433 MHz) à un **récepteur** placé à portée du Wi-Fi, qui les
republie sur le broker MQTT. Le dashboard ne change pas.

```
[Station + capteurs]  --LoRa 433 MHz-->  [Récepteur]  --Wi-Fi/MQTT-->  broker  -->  dashboard
   emetteur_lora/                        recepteur_lora/
```

## Contenu

| Dossier | Carte | Machine à états |
|---|---|---|
| `emetteur_lora/` | XIAO ESP32-C6 de la station + module LoRa 433 MHz | **SETUP → ACQUISITION → ENVOI LoRa**, toutes les 30 s |
| `recepteur_lora/` | 2e XIAO ESP32-C6 + module LoRa 433 MHz | **SETUP → RECEPTION → ENVOI MQTT** |

Les deux dossiers contiennent un `paquet_lora.h` **qui doit rester identique**
(format du paquet et réglages radio). L'IDE Arduino n'inclut que les fichiers
du dossier du sketch, d'où la copie.

`emetteur_lora.ino` est une copie de `station_meteo/station_meteo.ino` : seules
les parties Wi-Fi/MQTT ont été remplacées par le module LoRa. Les capteurs,
l'étalonnage et la girouette sont inchangés.

## Radio

Bibliothèque **LoRa (Sandeep Mistry)**, comme le sketch de test
`Sender_LORA_TEST_METEO` qui fonctionne déjà. Cette bibliothèque pilote les
puces SX1276/SX1278 (broche DIO0) ; si le module était vraiment un SX1262, il
faudrait passer à RadioLib.

Réglages (identiques sur les deux cartes) : 433 MHz, SF9, 125 kHz, codage 4/7,
mot de synchro 0x12, CRC activé, 10 dBm (maximum autorisé en 433 MHz en Europe).

## Câblage (émetteur et récepteur)

Repris du sketch de test :

| Module LoRa | XIAO ESP32-C6 |
|---|---|
| SCK | D8 |
| MISO | D9 |
| MOSI | D10 |
| NSS / CS | D2 |
| RESET | D3 |
| DIO0 | D1 |
| VCC / GND | 3V3 / GND |

**Conflit sur la station :** dans `station_meteo/`, l'anémomètre est sur D1.
Comme DIO0 occupe D1, l'émetteur déplace l'anémomètre sur **D7** (seule broche
libre). A confirmer avec le schéma KiCad.

**Ne jamais alimenter le module sans son antenne branchée.**

## Paquet radio

Les mesures sont envoyées en binaire (22 octets, voir `paquet_lora.h`) plutôt
qu'en JSON (~200 octets) : temps d'émission d'environ 250 ms en SF9, soit
moins de 1 % du temps sur 30 s, ce qui respecte la limite de temps de parole
de la bande 433 MHz (10 %).

Le récepteur republie le même JSON que `station_meteo/` sur
`jaouen-test/meteo/mesures`, avec en plus :

- `lora_numero` : numéro du paquet
- `lora_rssi` : puissance reçue (dBm), utile pour tester la portée
- `lora_snr` : rapport signal/bruit (dB)
- `lora_perdus` : paquets perdus depuis le démarrage du récepteur

Si aucun paquet n'arrive pendant 2 minutes, le récepteur publie
`station silencieuse` sur `jaouen-test/meteo/etat`.

## Bibliothèques

- LoRa (Sandeep Mistry) : émetteur et récepteur
- Adafruit BME280, Adafruit VEML7700 : émetteur
- PubSubClient : récepteur

## Configuration

Dans `recepteur_lora.ino` : `WIFI_SSID`, `WIFI_MDP` (valeurs factices dans le
dépôt, ne pas committer les vrais).

## État

Code non testé sur le matériel : à valider une fois les modules LoRa
disponibles (brochage de l'anémomètre en premier).
