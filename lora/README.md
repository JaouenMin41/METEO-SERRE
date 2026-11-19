# Étape LoRa : transmission des mesures par radio

Objectif : la station n'a plus besoin du Wi-Fi. Elle envoie ses mesures par
radio LoRa (868 MHz) à un **récepteur** placé à portée du Wi-Fi, qui les
republie sur le broker MQTT. Le dashboard ne change pas.

```
[Station + capteurs]  --LoRa 868 MHz-->  [Récepteur]  --Wi-Fi/MQTT-->  broker  -->  dashboard
   emetteur_lora/                        recepteur_lora/
```

## Contenu

| Dossier | Carte | Machine à états |
|---|---|---|
| `emetteur_lora/` | XIAO ESP32-C6 de la station + module SX1262 | **SETUP → ACQUISITION → ENVOI LoRa**, toutes les 30 s |
| `recepteur_lora/` | 2e XIAO ESP32-C6 + module SX1262 | **SETUP → RECEPTION → ENVOI MQTT** |

Les deux dossiers contiennent un `paquet_lora.h` **qui doit rester identique**
(format du paquet et réglages radio). L'IDE Arduino n'inclut que les fichiers
du dossier du sketch, d'où la copie.

`emetteur_lora.ino` est une copie de `station_meteo/station_meteo.ino` : seules
les parties Wi-Fi/MQTT ont été remplacées par le module LoRa. Les capteurs,
l'étalonnage et la girouette sont inchangés.

## Hypothèses à confirmer

Ce point de départ suppose :

- **Module SX1262** (Wio-SX1262, Ebyte E22, breakout Waveshare...). Pour un
  SX1276/RFM95, remplacer `SX1262` par `SX1276` (le câblage change : DIO0 au
  lieu de BUSY).
- **LoRa "brut" point à point**, pas LoRaWAN / The Things Network.
- Bande **EU868** : 868,1 MHz, SF9, 125 kHz, 14 dBm.

## Câblage (émetteur et récepteur)

| Module SX1262 | XIAO ESP32-C6 |
|---|---|
| SCK | D8 (GPIO 19) |
| MISO | D9 (GPIO 20) |
| MOSI | D10 (GPIO 18) |
| NSS / CS | D3 (GPIO 21) |
| DIO1 | D2 (GPIO 2) |
| BUSY | D7 (GPIO 17) |
| RESET | non câblé (pas assez de broches libres sur la station) |
| VCC / GND | 3V3 / GND |

Sur la station, D0 (girouette), D1 (anémomètre), D4/D5 (I2C) et D6 (pluie)
sont déjà pris : il ne reste que D2, D3, D7 et le bus SPI.

**Ne jamais alimenter le module sans son antenne branchée.**

## Paquet radio

Les mesures sont envoyées en binaire (22 octets, voir `paquet_lora.h`) plutôt
qu'en JSON (~200 octets) : temps d'émission d'environ 250 ms en SF9, soit
moins de 1 % du temps sur 30 s, ce qui respecte la limite de temps de parole
de 1 % de la bande 868 MHz.

Le récepteur republie le même JSON que `station_meteo/` sur
`jaouen-test/meteo/mesures`, avec en plus :

- `lora_numero` : numéro du paquet
- `lora_rssi` : puissance reçue (dBm), utile pour tester la portée
- `lora_snr` : rapport signal/bruit (dB)
- `lora_perdus` : paquets perdus depuis le démarrage du récepteur

Si aucun paquet n'arrive pendant 2 minutes, le récepteur publie
`station silencieuse` sur `jaouen-test/meteo/etat`.

## Bibliothèques

- RadioLib (Jan Gromes) : émetteur et récepteur
- Adafruit BME280, Adafruit VEML7700 : émetteur
- PubSubClient : récepteur

## Configuration

Dans `recepteur_lora.ino` : `WIFI_SSID`, `WIFI_MDP` (valeurs factices dans le
dépôt, ne pas committer les vrais).

## État

Code non testé sur le matériel : à valider une fois les modules LoRa
disponibles (brochage et type de module en premier).
