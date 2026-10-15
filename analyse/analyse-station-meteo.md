# Analyse de la station météo (XIAO ESP32-C6)

Fichiers lus : `anemometre.ino`, `BME280.ino`, `Sen208.ino`, `Dir Vent.ino`, `Pluie.ino`, `diagnostic_i2c.ino`, `HD0202_all.pdf`.
Le schéma KiCad cité dans les commentaires n'est pas dans le dossier, donc le câblage réel (alimentation, résistances) n'a pas pu être vérifié.

## Brochage actuel

| Capteur | Broche XIAO | GPIO | Remarque |
|---|---|---|---|
| BME280 (I2C, 0x76) | D4 / D5 | 22 / 23 | OK, bus I2C par défaut du XIAO |
| VEML7700 / SEN0228 (I2C, 0x10) | D4 / D5 | 22 / 23 | OK, pas de conflit d'adresse avec le BME280 |
| Anémomètre (ILS) | D1 | 1 | |
| Girouette (analogique) | **A1** | **1** | **Même broche que l'anémomètre** |
| Pluviomètre (ILS) | D6 | 16 | Broche TX de l'UART0 |

## Ce qui est solide

- **Bus I2C** : BME280 (0x76/0x77) et VEML7700 (0x10) partagent D4/D5 sans conflit d'adresse. Il suffira d'un seul `Wire.begin(D4, D5)` dans le programme final.
- **Anémomètre** : la meilleure base du projet. Comptage par interruption, anti-rebond de 5 ms, lecture protégée par `noInterrupts()`, calcul sur la durée réelle. Le coefficient 2,4 km/h par Hz correspond à la doc HD0202.
- **Table de la girouette** : j'ai recalculé les 16 valeurs ADC à partir des résistances de la doc, avec la girouette côté 3,3 V et une résistance de 10 kΩ vers la masse. Elles tombent exactement juste, dans l'ordre 0°, 22,5°, 45°…
- **Sketch de diagnostic I2C** : très utile pour le débogage (état des lignes au repos, scan inversé, scan lent).

## Problèmes à corriger

1. **Conflit de broche girouette / anémomètre (bloquant).** Sur le XIAO ESP32-C6, A1 et D1 sont la même broche (GPIO1). Il faut déplacer la girouette sur **A0 (D0, GPIO0)** ou **A2 (D2, GPIO2)** : ce sont les deux autres entrées analogiques disponibles. Vérifie aussi ce point dans le schéma KiCad.

2. **Pluviomètre : chaque basculement est compté deux fois.** Le code ajoute 0,173 mm à chaque *changement d'état*, donc à la fermeture puis à l'ouverture de l'ILS. Le cumul de pluie est doublé.

3. **Pluviomètre : des basculements peuvent être ratés.** La broche n'est lue qu'une fois par seconde, alors que la fermeture de l'ILS ne dure que quelques millisecondes. La solution est de reprendre la même méthode que l'anémomètre : interruption sur front descendant, `INPUT_PULLUP` et anti-rebond d'environ 100 ms.

4. **Pluviomètre : la valeur par basculement ne correspond pas à la doc.** Le code utilise 0,173 mm. La doc donne 0,2794 mm (texte anglais) ou 0,3 mm (texte chinois). Si 0,173 vient d'un étalonnage, garde-le et note d'où il vient. Sinon, prends 0,2794.

5. **Pluviomètre : entrée flottante.** Avec `pinMode(..., INPUT)` sans résistance de rappel, la broche flotte quand l'ILS est ouvert, ce qui crée de fausses impulsions. Il faut une pull-up, interne ou de 10 kΩ externe. La doc propose aussi une résistance avec un condensateur.

6. **Pluviomètre sur D6 = TX de l'UART0.** Au démarrage, la ROM de l'ESP32-C6 envoie des messages sur cette broche. Ça marche si l'ILS passe par une résistance, mais une broche libre comme D3 (GPIO21) ou D7 serait plus propre. Le pluviomètre est aussi le seul sketch en 9600 bauds au lieu de 115200, ce qui est à harmoniser.

7. **Étiquettes de la girouette fausses.** Les 16 valeurs suivent les 16 directions dans l'ordre, mais les noms n'en utilisent que 8, de façon irrégulière : 1 × N, puis 3 × NE, 1 × E, etc. Il faut soit 16 noms (N, NNE, NE, ENE, E, ESE, SE, SSE, S, SSO, SO, OSO, O, ONO, NO, NNO), soit l'angle (`i * 22.5`).

8. **Girouette : valeurs très proches entre l'est et l'est-sud-est.** 67,5° = 3760, 90° = 3723 et 112,5° = 3831 sont espacées de seulement 37 à 71 points. L'ADC de l'ESP32 est bruité et peu linéaire au-dessus de 3 V, ce qui risque de faire confondre ces directions. Pistes :
   - moyenner 16 à 32 lectures ;
   - remplacer la table théorique par des valeurs mesurées, en tournant la girouette à la main position par position ;
   - utiliser `analogReadMilliVolts()`, qui applique la calibration usine.

9. **VEML7700 en plein soleil.** `readLux()` sans argument garde un gain fixe et sature au-delà de quelques milliers de lux. En extérieur, il faut `readLux(VEML_LUX_AUTO)`.

10. **BME280 : vérifier que c'est bien un BME280.** Beaucoup de modules vendus comme BME280 sont des BMP280, qui ne mesurent pas l'humidité. Si `bme.begin()` échoue à 0x76 *et* à 0x77 alors que le scanner voit le module, c'est probablement un BMP280.

## Alimentation et risques électriques (à vérifier sur le schéma)

- Tous les capteurs doivent être alimentés en **3,3 V**, car les GPIO de l'ESP32-C6 ne tolèrent pas le 5 V. C'est important pour les modules I2C : alimentés en 5 V, leurs résistances de pull-up tirent SDA/SCL à 5 V. C'est aussi vrai pour la tension appliquée aux ILS et à la girouette.
- Le pont diviseur de la girouette consomme en permanence jusqu'à environ 0,3 mA. Ce n'est pas grave sur USB, mais à prévoir sur batterie.
- Les câbles RJ11 sont longs. Une pull-up externe de 10 kΩ, plus un petit condensateur (environ 10 nF) sur l'anémomètre et le pluviomètre, rend le comptage plus fiable que la pull-up interne d'environ 45 kΩ.
- Le mode `RECHERCHE_AUTO` du diagnostic fait commuter les GPIO 3 et 14, qui pilotent le commutateur d'antenne intégré du XIAO. Ce n'est pas dangereux, mais il vaut mieux les retirer de la liste.

## Ce qui manque pour l'intégration

- **Un sketch principal unique** qui regroupe tout sans `delay()` bloquant (cadencement par `millis()`). Les deux compteurs (vent et pluie) tournent en interruption, et les lectures I2C et ADC se font périodiquement, par exemple toutes les 5 à 10 s.
- **La sortie des données** : rien n'est prévu pour l'instant. Options possibles : page web locale en Wi-Fi, envoi MQTT, ou Zigbee/Thread, que le C6 sait aussi faire.
- **Le traitement météo** : vent moyen et rafale (maximum sur 3 s) sur 10 min, remise à zéro du cumul de pluie (journalière ou horaire), et décalage de la girouette selon son orientation par rapport au nord.
- **L'alimentation autonome**, si elle est prévue (batterie ou solaire). En sommeil profond, il faut un moyen de continuer à compter la pluie et le vent : réveil par GPIO ou cœur basse consommation (LP core) du C6.
- **Un abri pour le BME280** (abri à persiennes) : au soleil ou près de l'ESP32, la température mesurée est fausse de plusieurs degrés.
- **Le schéma KiCad dans le dossier**, pour vérifier le câblage réel.

## Brochage proposé

| Capteur | Broche |
|---|---|
| I2C (BME280 + VEML7700) | D4 (SDA) / D5 (SCL) |
| Anémomètre | D1 (interruption, pull-up) |
| Girouette | A0 (D0) ou A2 (D2) |
| Pluviomètre | D3 (GPIO21), en interruption avec pull-up |
