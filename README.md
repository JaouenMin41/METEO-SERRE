# Station météo – Serre (ESP32-C6 XIAO)

Projet scolaire : station météo sur Seeed Studio XIAO ESP32-C6 qui mesure
toutes les 30 s et publie ses mesures sur un broker MQTT auto-hébergé,
avec un dashboard web pour les afficher.

## Contenu

| Dossier | Rôle |
|---|---|
| `station_meteo/` | Sketch Arduino de la station. Machine à états bloquante dans `loop()` : **SETUP → ACQUISITION → ENVOI MQTT** (on ne passe à l'étape suivante que quand toutes les tâches de l'étape sont faites). |
| `dashboard/` | Dashboard web statique (HTML/JS) qui se connecte au broker en MQTT sur WebSocket. Voir `dashboard/README.md`. |
| `analyse/` | Analyse des sketchs de test et choix d'intégration. |
| `lora/` | Étape suivante : envoi des mesures par radio LoRa vers un récepteur qui les republie sur MQTT. Voir `lora/README.md`. |

## Topics MQTT

- `station/meteo/mesures` : mesures en JSON
- `station/meteo/etat` : `en ligne` / `hors ligne` (message retenu, dernière volonté)

## Configuration

Les identifiants de ce dépôt sont des **valeurs factices**. Avant de téléverser :

- `station_meteo/station_meteo.ino` : `WIFI_SSID`, `WIFI_MDP`, `MQTT_SERVEUR`, `MQTT_UTILISATEUR`, `MQTT_MDP`
- `dashboard/config.js` : `url`, `utilisateur`, `motDePasse`

Ne committe pas tes vrais mots de passe.
