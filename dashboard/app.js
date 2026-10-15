// Dashboard de la station météo
// Se connecte au broker MQTT en WebSocket, affiche la dernière mesure,
// l'état de la station et des courbes de l'historique récent.
// Mode démo (sans broker) : ouvrir index.html?demo

const cfg = window.CONFIG;
const MODE_DEMO = new URLSearchParams(location.search).has("demo");
const CLE_STOCKAGE = MODE_DEMO ? "station-meteo-demo" : "station-meteo-historique";

// ------------------------------------------------------------------
// Historique (gardé dans le navigateur)
// ------------------------------------------------------------------
let historique = chargerHistorique();

function chargerHistorique() {
  try {
    const brut = JSON.parse(localStorage.getItem(CLE_STOCKAGE) || "[]");
    return Array.isArray(brut) ? brut : [];
  } catch (e) {
    return [];
  }
}

function sauverHistorique() {
  try { localStorage.setItem(CLE_STOCKAGE, JSON.stringify(historique)); } catch (e) {}
}

function ajouterMesure(m) {
  historique.push(m);
  const limite = Date.now() - cfg.dureeHistoriqueH * 3600 * 1000;
  historique = historique.filter(p => p.t >= limite);
  sauverHistorique();
}

// ------------------------------------------------------------------
// Graphiques
// ------------------------------------------------------------------
const styleTexte = getComputedStyle(document.documentElement);
const couleurTexte = styleTexte.getPropertyValue("--texte-2").trim();
const couleurGrille = styleTexte.getPropertyValue("--bord").trim();
const couleurAccent = styleTexte.getPropertyValue("--accent").trim();

Chart.defaults.locale = "fr-FR";

const heure = t => new Date(t).toLocaleTimeString("fr-FR", { hour: "2-digit", minute: "2-digit" });

function creerGraphe(id, champ, type = "line") {
  const graphe = new Chart(document.getElementById(id), {
    type,
    data: { datasets: [{
      data: [],
      borderColor: couleurAccent,
      backgroundColor: type === "bar" ? couleurAccent : "transparent",
      borderWidth: 2, pointRadius: 0, tension: 0.25
    }] },
    options: {
      animation: false, maintainAspectRatio: false, parsing: false,
      plugins: { legend: { display: false },
        tooltip: { callbacks: { title: items => heure(items[0].parsed.x) } } },
      interaction: { mode: "nearest", axis: "x", intersect: false },
      scales: {
        x: { type: "linear", ticks: { color: couleurTexte, maxTicksLimit: 6, callback: heure },
             grid: { color: couleurGrille } },
        y: { ticks: { color: couleurTexte }, grid: { color: couleurGrille },
             beginAtZero: type === "bar" }
      }
    }
  });
  return { graphe, champ };
}

const graphes = [
  creerGraphe("g-temperature", "temperature"),
  creerGraphe("g-humidite", "humidite"),
  creerGraphe("g-pression", "pression"),
  creerGraphe("g-vent", "vent_kmh"),
  creerGraphe("g-luminosite", "luminosite"),
  creerGraphe("g-pluie", "pluie_mm", "bar"),
];

function majGraphes() {
  for (const { graphe, champ } of graphes) {
    graphe.data.datasets[0].data = historique
      .filter(p => typeof p[champ] === "number")
      .map(p => ({ x: p.t, y: p[champ] }));
    graphe.update();
  }
  const n = historique.length;
  document.getElementById("nb-points").textContent =
    `${n} mesure${n > 1 ? "s" : ""} en mémoire (${cfg.dureeHistoriqueH} h max)`;
}

// ------------------------------------------------------------------
// Affichage des valeurs
// ------------------------------------------------------------------
function ecrire(id, valeur, decimales) {
  document.getElementById(id).textContent =
    typeof valeur === "number" ? valeur.toLocaleString("fr-FR", {
      minimumFractionDigits: decimales, maximumFractionDigits: decimales }) : "–";
}

function majTuiles(m) {
  ecrire("v-temperature", m.temperature, 1);
  ecrire("v-humidite", m.humidite, 0);
  ecrire("v-pression", m.pression, 1);
  ecrire("v-luminosite", m.luminosite, 0);
  ecrire("v-vent", m.vent_kmh, 1);
  ecrire("v-pluie", m.pluie_mm, 2);
  ecrire("v-pluie-totale", m.pluie_totale_mm, 2);
  document.getElementById("v-direction").textContent =
    m.vent_direction ? `${m.vent_direction} (${m.vent_degres}°)` : "–";
  if (typeof m.vent_degres === "number") {
    document.getElementById("fleche").style.transform = `rotate(${m.vent_degres}deg)`;
  }
}

function majAge() {
  const el = document.getElementById("derniere-maj");
  const dernier = historique[historique.length - 1];
  if (!dernier) return;
  const age = Math.round((Date.now() - dernier.t) / 1000);
  const texte = age < 60 ? `il y a ${age} s` : `il y a ${Math.round(age / 60)} min`;
  el.textContent = `Dernière mesure : ${new Date(dernier.t).toLocaleTimeString("fr-FR")} (${texte})`;
  // Plus de 3 périodes sans mesure : on le signale
  el.classList.toggle("vieux", age > 3 * cfg.periodeAttendueS);
}

function pastille(id, texte, classe) {
  const el = document.getElementById(id);
  el.className = "pastille " + (classe || "");
  el.querySelector("span").textContent = texte;
}

// ------------------------------------------------------------------
// Réception d'un message
// ------------------------------------------------------------------
function recevoir(topic, texte) {
  if (topic === cfg.topicEtat) {
    const enLigne = texte.trim() === "en ligne";
    pastille("etat-station", `Station : ${texte.trim()}`, enLigne ? "ok" : "ko");
    return;
  }
  if (topic === cfg.topicMesures) {
    let m;
    try { m = JSON.parse(texte); } catch (e) {
      console.warn("Message illisible :", texte);
      return;
    }
    m.t = Date.now();
    ajouterMesure(m);
    majTuiles(m);
    majGraphes();
    majAge();
  }
}

// ------------------------------------------------------------------
// Connexion MQTT (ou simulation)
// ------------------------------------------------------------------
function connecter() {
  const client = mqtt.connect(cfg.url, {
    username: cfg.utilisateur || undefined,
    password: cfg.motDePasse || undefined,
    clientId: "dashboard-" + Math.random().toString(16).slice(2, 8),
    reconnectPeriod: 5000,
  });
  client.on("connect", () => {
    pastille("etat-broker", "Broker : connecté", "ok");
    client.subscribe([cfg.topicMesures, cfg.topicEtat]);
  });
  client.on("reconnect", () => pastille("etat-broker", "Broker : reconnexion…", ""));
  client.on("close", () => pastille("etat-broker", "Broker : déconnecté", "ko"));
  client.on("error", err => console.error("MQTT :", err.message));
  client.on("message", (topic, payload) => recevoir(topic, payload.toString()));
}

function simuler() {
  pastille("etat-broker", "Mode démo", "ok");
  recevoir(cfg.topicEtat, "en ligne");
  let total = 0;
  const generer = () => {
    const h = new Date().getHours() + new Date().getMinutes() / 60;
    const pluie = Math.random() < 0.15 ? Math.round(Math.random() * 3) * 0.2794 : 0;
    total += pluie;
    const dir = Math.floor(Math.random() * 3) + 9;
    const noms = ["N","NNE","NE","ENE","E","ESE","SE","SSE","S","SSO","SO","OSO","O","ONO","NO","NNO"];
    recevoir(cfg.topicMesures, JSON.stringify({
      temperature: +(14 + 5 * Math.sin((h - 9) / 24 * 2 * Math.PI) + Math.random() * 0.4).toFixed(1),
      humidite: +(65 + Math.random() * 6).toFixed(1),
      pression: +(1013 + Math.random() * 1.5).toFixed(1),
      luminosite: +(Math.max(0, 20000 * Math.sin((h - 7) / 12 * Math.PI)) + Math.random() * 300).toFixed(1),
      vent_kmh: +(8 + Math.random() * 10).toFixed(1),
      vent_direction: noms[dir], vent_degres: dir * 22.5,
      pluie_mm: +pluie.toFixed(2), pluie_totale_mm: +total.toFixed(2),
    }));
  };
  generer();
  setInterval(generer, 3000);   // plus rapide que la vraie station pour voir bouger
}

// ------------------------------------------------------------------
// Démarrage
// ------------------------------------------------------------------
document.getElementById("effacer").addEventListener("click", () => {
  historique = [];
  sauverHistorique();
  majGraphes();
});

if (historique.length) {
  majTuiles(historique[historique.length - 1]);
  majAge();
}
majGraphes();
setInterval(majAge, 1000);

if (MODE_DEMO) simuler(); else connecter();
