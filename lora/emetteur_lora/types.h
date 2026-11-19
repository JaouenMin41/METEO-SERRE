// Types de la machine à états.
// Ils sont dans un fichier séparé parce que l'IDE Arduino ajoute automatiquement
// les prototypes des fonctions en haut du .ino, avant les définitions de types :
// sans ce fichier, "Tache" et "Etape" seraient inconnus au moment des prototypes.

#pragma once

enum Etape { ETAPE_SETUP, ETAPE_ACQUISITION, ETAPE_ENVOI, ETAPE_ATTENTE };

struct Tache {
  const char* nom;
  bool (*executer)();   // renvoie true quand la tâche a réussi
  bool terminee;
};
