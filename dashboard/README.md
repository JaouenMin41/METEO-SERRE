# Dashboard de la station météo

Site statique (HTML + JavaScript, aucun serveur à installer) qui se connecte
au broker MQTT et affiche en direct les mesures de la station.

- `index.html` : la page
- `style.css` : la mise en forme (thème clair/sombre automatique)
- `app.js` : connexion MQTT, affichage, graphiques
- `config.js` : **le seul fichier à modifier** (adresse du broker, identifiants)
- `lib/` : mqtt.js 5.3.5 et Chart.js 4.4.1, en local (aucun service externe)
- `nginx-station-meteo.conf` : configuration pour l'héberger sur ton serveur

## Ce que le dashboard affiche

- Les dernières valeurs : température, humidité, pression, luminosité,
  vent (vitesse + boussole), pluie des 30 dernières secondes et cumul.
- L'état de la station, lu sur `station/meteo/etat` : « en ligne » publié par
  la carte à la connexion, « hors ligne » publié automatiquement par le broker
  (message de dernière volonté) si la carte disparaît.
- L'état de la connexion du navigateur au broker.
- L'heure de la dernière mesure, en rouge si plus rien n'arrive depuis 90 s.
- Des courbes des dernières 24 h. L'historique est gardé dans le navigateur
  (localStorage) : il se remplit tant que la page est ouverte.

## Tester sans la station

Ouvre `index.html?demo` (ou double-clique `index.html` puis ajoute `?demo` à
l'adresse) : des mesures simulées arrivent toutes les 3 s.

## 1. Activer le WebSocket sur le broker (Mosquitto)

Un navigateur ne sait pas ouvrir une connexion MQTT classique (port 1883).
Il passe par **MQTT sur WebSocket**. Avec Mosquitto, ajoute dans
`mosquitto.conf` (souvent `/etc/mosquitto/conf.d/websocket.conf`) :

```
# MQTT classique pour l'ESP32
listener 1883
# MQTT sur WebSocket pour le dashboard
listener 9001
protocol websockets

allow_anonymous false
password_file /etc/mosquitto/passwd
```

Puis crée un utilisateur pour le dashboard et redémarre le broker :

```
sudo mosquitto_passwd /etc/mosquitto/passwd dashboard
sudo systemctl restart mosquitto
```

Avec `per_listener_settings false` (valeur par défaut), le fichier de mots de
passe s'applique aux deux listeners. Pense à ouvrir le port 9001 dans le
pare-feu si le dashboard est sur un autre ordinateur.

## 2. Configurer le dashboard

Dans `config.js`, mets l'adresse du broker et l'utilisateur créé :

```js
url: "ws://192.168.1.10:9001",
utilisateur: "dashboard",
motDePasse: "...",
```

Attention : le mot de passe est lisible par toute personne qui ouvre la page.
Donne à l'utilisateur `dashboard` un droit en lecture seule si possible
(fichier `acl_file` de Mosquitto : `user dashboard` puis `topic read station/meteo/#`).

## 3. Ouvrir le dashboard

- Le plus simple : double-cliquer `index.html`.
- Ou le servir sur le réseau : `python3 -m http.server 8080` dans ce dossier,
  puis ouvrir `http://IP_DE_L_ORDINATEUR:8080`.

Si la page est servie en **https**, le navigateur exige `wss://` (WebSocket
sécurisé, avec certificat sur le broker).

Les bibliothèques sont dans `lib/` : la page fonctionne sans accès à Internet.

## 4. Héberger le dashboard sur ton serveur (nginx)

nginx sert les fichiers du site et relaie aussi le WebSocket MQTT sur
l'adresse `/mqtt`. Tout passe par le port 80 : le port 9001 de Mosquitto
n'a pas besoin d'être ouvert sur le réseau.

1. Installer nginx et copier le site :
   ```
   sudo apt install nginx
   sudo mkdir -p /var/www/station-meteo
   sudo cp -r index.html style.css app.js config.js lib /var/www/station-meteo/
   ```
   (depuis ton Mac : `scp -r dashboard utilisateur@serveur:~/` puis la copie ci-dessus)
2. Dans Mosquitto, n'écouter le WebSocket qu'en local :
   ```
   listener 9001 127.0.0.1
   protocol websockets
   ```
3. Activer le site :
   ```
   sudo cp nginx-station-meteo.conf /etc/nginx/sites-available/station-meteo
   sudo ln -s /etc/nginx/sites-available/station-meteo /etc/nginx/sites-enabled/
   sudo rm /etc/nginx/sites-enabled/default
   sudo nginx -t && sudo systemctl reload nginx
   sudo systemctl restart mosquitto
   ```
4. Dans `/var/www/station-meteo/config.js` :
   `url: "ws://IP_DU_SERVEUR/mqtt"`
5. Ouvrir `http://IP_DU_SERVEUR` dans un navigateur.

Pour du https (accès depuis l'extérieur), ajouter un certificat
(`sudo apt install certbot python3-certbot-nginx` puis `sudo certbot --nginx`,
il faut un nom de domaine) et passer l'URL en `wss://domaine/mqtt`.

## Option : historique côté serveur

L'historique actuel n'existe que dans le navigateur qui a la page ouverte.
Pour garder toutes les mesures même page fermée, il faut un programme qui
écoute le broker en permanence et les enregistre, par exemple :

- Node-RED (écoute MQTT, écrit en base, a aussi son propre dashboard) ;
- Telegraf + InfluxDB + Grafana (solution « pro », plus lourde) ;
- un petit script Python (paho-mqtt) qui écrit dans un fichier CSV ou SQLite.
