// Couleur de l'éclairage LED : le spa passe à l'effet suivant à chaque allumage (13 effets, puis on recommence).
// Le bus ne dit que « allumé / éteint » : on compte donc les allumages pour savoir où on en est. Un allumage au
// clavier est compté aussi. Si le compte se décale (coupure de courant…), la page permet de dire quel effet est
// affiché ; le compte repart de là.
#pragma once

// Pompes : depuis quand elles tournent, pour afficher le temps restant avant l'arrêt automatique du spa.
void pumpSeen(int i, int from, int to) {
  if (from == to) return;
  if (to > 0 && from == 0) pumpOnMs[i] = millis() | 1;
  if (i == 0 && to == 2 && from == 1) pumpOnMs[i] = millis() | 1;  // passage en vitesse 2 : le compte repart
  if (to == 0) pumpOnMs[i] = 0;
}

// 5.6.8 : journal de la filtration, des pompes et du blower. Ce qui change dans la même trame tient sur une ligne.
static String evDuree(unsigned long ms) {
  unsigned long s = ms / 1000;
  if (s < 60) return String(s) + " s";
  if (s < 3600) return String(s / 60) + " min " + String(s % 60) + " s";
  return String(s / 3600) + " h " + String(s / 60 % 60) + " min";
}

// cycles : octet 12 de la trame, bit 1 = filtration F1, bit 2 = F2 (relevé du 22/12/2026, cycles qui se chevauchent).
// À appeler seulement hors des menus.
void journalEquip(const uint8_t niv[4], uint8_t cycles, bool chauffe) {
  static const char* const NOMS[4] = {"Pompe 1", "Pompe 2", "Pompe 3", "Blower"};
  static bool premier = true;
  static uint8_t vu[4], cyc;             // niveau noté au journal (0 arrêté)
  static unsigned long debut[4], cycDebut[2];  // 0 : déjà en marche au démarrage du module, durée inconnue
  static bool p1Auto = false;            // pompe 1 en petite vitesse pour la filtration ou la chauffe : pas notée
  static unsigned long p1Depuis = 0;     // petite vitesse sans raison connue : attendre 10 s (la chauffe la suit)
  unsigned long now = millis() | 1;

  uint8_t n[4] = {niv[0], niv[1], niv[2], niv[3]};
  if (n[0] != 1) {
    p1Auto = false;
    p1Depuis = 0;
  } else {
    if (vu[0] != 1 && ((cycles & 6) || chauffe)) p1Auto = true;  // déjà notée (mise en marche au clavier) : on la suit jusqu'à l'arrêt
    if (!p1Depuis) p1Depuis = now;
    if (p1Auto || (!vu[0] && now - p1Depuis < 10000)) n[0] = 0;
  }
  if (premier) {
    premier = false;
    memcpy(vu, n, 4);
    cyc = cycles;
    return;
  }

  for (int i = 0; i < 2; i++) {
    uint8_t bit = 2 << i;
    if (!((cycles ^ cyc) & bit)) continue;
    String l = "Filtration F" + String(i + 1);
    if (cycles & bit) {
      cycDebut[i] = now;
      l += " : début";
    } else {
      l += cycDebut[i] ? " : fin après " + evDuree(now - cycDebut[i]) : String(" : fin");
    }
    logAdd('S', l);
  }
  cyc = cycles;

  String marche, arret, duree;
  for (int i = 0; i < 4; i++) {
    if (n[i] == vu[i]) continue;
    if (n[i]) {
      if (marche.length()) marche += ", ";
      marche += NOMS[i];
      if (i == 0) marche += n[0] == 1 ? " (vitesse 1)" : " (vitesse 2)";
      debut[i] = i == 0 && n[0] == 1 ? p1Depuis : now;
    } else {
      String d = debut[i] ? " (" + evDuree(now - debut[i]) + ")" : String("");
      if (arret.length()) arret += d == duree ? String(", ") : duree + ", ";  // même durée : écrite une fois, à la fin
      arret += NOMS[i];
      duree = d;
      debut[i] = 0;
    }
    vu[i] = n[i];
  }
  if (arret.length()) logAdd('S', "Arrêt : " + arret + duree);
  if (marche.length()) logAdd('S', "Marche : " + marche);
}

#define LC_N 13
#define LC_PAUSE_MS 1500  // entre deux appuis sur Light, le temps que le spa suive

int lcIdx = 0;               // effet affiché au prochain état allumé (ou en cours si allumé)
int lcPresses = 0;           // appuis sur Light encore à faire
unsigned long lcLastMs = 0;  // dernier appui envoyé
bool lcPrevOn = false;
bool lcLoaded = false;

void lcSave() { prefs.putUChar("lcidx", (uint8_t)lcIdx); }

// Appelé à chaque état lu sur le bus : un passage éteint -> allumé fait avancer l'effet.
void lcSeen(bool on) {
  if (!lcLoaded) {
    lcIdx = prefs.getUChar("lcidx", 0) % LC_N;
    lcPrevOn = on;
    lcLoaded = true;
    return;
  }
  if (on && !lcPrevOn) {
    lcIdx = (lcIdx + 1) % LC_N;
    lcSave();
  }
  lcPrevOn = on;
}

// Nombre d'appuis sur Light pour afficher l'effet t. lcIdx est le dernier effet affiché : allumé, éteindre puis
// rallumer avance d'un effet ; éteint, le premier allumage montre déjà l'effet suivant.
int lcPressesTo(int t) {
  int steps = ((t - lcIdx) % LC_N + LC_N) % LC_N;
  if (lightState) return steps * 2;
  if (steps == 0) steps = LC_N;
  return 1 + (steps - 1) * 2;
}

void lcTick() {
  if (lcPresses <= 0) return;
  if (!sendBuffer.isEmpty() || kbProc || seqProc || !panelDetected) return;
  if (millis() - lcLastMs < LC_PAUSE_MS) return;
  if (queueKey(COMMAND_LIGHT)) {
    lcPresses--;
    lcLastMs = millis();
  }
}

// Passe à l'effet t (-1 : le suivant). "" si les appuis partent, sinon la raison.
String lcDemander(int t, const char* who) {
  if (lcPresses > 0) return "busy";
  String why = cmdGuard();
  if (why.length()) return why;
  if (t < -1 || t >= LC_N) return "index";
  int n = t < 0 ? (lightState ? 2 : 1) : lcPressesTo(t);  // suivante : éteindre puis rallumer
  if (n == 0) return "no change";
  lcPresses = n;
  lcLastMs = millis() - LC_PAUSE_MS;
  logAdd('W', String(who) + " : Éclairage, changement de couleur");
  return "";
}

// /api/couleur?a=next | go&i=N | set&i=N
void handleApiCouleur() {
  String a = webserver.arg("a");
  int i = webserver.arg("i").toInt();
  if (a == "set") {
    if (i < 0 || i >= LC_N) return sendApiResult(false, "index");
    lcIdx = i;
    lcPrevOn = lightState;
    lcSave();
    logAdd('W', "Page : Éclairage, effet actuel indiqué n°" + String(i + 1));
    return sendApiResult(true, "");
  }
  if (a != "next" && i < 0) return sendApiResult(false, "index");
  String why = lcDemander(a == "next" ? -1 : i, "Page");
  sendApiResult(!why.length() || why == "no change", why);
}
