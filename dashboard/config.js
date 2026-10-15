// Configuration du dashboard - à adapter à ton broker
// Le navigateur ne peut pas parler MQTT "brut" (port 1883) : il passe par
// MQTT sur WebSocket. Il faut donc activer un listener WebSocket sur le broker
// (voir README.md), par exemple sur le port 9001.
window.CONFIG = {
  url: "ws://IP_DU_BROKER:9001",   // ws://IP_DU_BROKER:PORT_WEBSOCKET (wss:// si TLS)
  utilisateur: "dashboard",        // "" si pas d'identifiant
  motDePasse: "VOTRE_MOT_DE_PASSE_MQTT",
  topicMesures: "station/meteo/mesures",
  topicEtat: "station/meteo/etat",
  dureeHistoriqueH: 24,            // historique gardé dans le navigateur (heures)
  periodeAttendueS: 30             // période d'envoi de la station
};
