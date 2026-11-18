// Configuration du dashboard - à adapter à ton broker
// Le navigateur ne peut pas parler MQTT "brut" (port 1883) : il passe par
// MQTT sur WebSocket. Il faut donc activer un listener WebSocket sur le broker
// (voir README.md), par exemple sur le port 9001.
window.CONFIG = {
  // Broker public de test (pas d'identifiant). wss:// (chiffré) marche partout,
  // y compris quand la page est servie en https
  url: "wss://test.mosquitto.org:8081",
  utilisateur: "",
  motDePasse: "",
  // Préfixe "jaouen-test" pour ne pas recevoir les messages des autres utilisateurs du broker
  topicMesures: "jaouen-test/meteo/mesures",
  topicEtat: "jaouen-test/meteo/etat",
  dureeHistoriqueH: 24,            // historique gardé dans le navigateur (heures)
  periodeAttendueS: 30             // période d'envoi de la station
};
