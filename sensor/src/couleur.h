// Couleur de l'éclairage LED : le spa passe à l'effet suivant à chaque allumage (13 effets, puis on recommence).
// Le bus ne dit que « allumé / éteint » : on compte donc les allumages pour savoir où on en est. Un allumage au
// clavier est compté aussi. Si le compte se décale (coupure de courant…), la page permet de dire quel effet est
// affiché ; le compte repart de là.
#pragma once

// Pompes : depuis quand elles tournent, pour afficher le temps restant avant l'arrêt automatique du spa, et la
// durée réelle notée au journal à l'arrêt (vitesse 1 de la pompe 1 pendant la filtration exclue).
void pumpSeen(int i, int from, int to) {
  if (from == to) return;
  if (to > 0 && from == 0) pumpOnMs[i] = millis() | 1;
  if (i == 0 && to == 2 && from == 1) pumpOnMs[i] = millis() | 1;  // passage en vitesse 2 : le compte repart
  if (to == 0 && pumpOnMs[i]) {
    unsigned long s = (millis() - pumpOnMs[i]) / 1000;
    pumpOnMs[i] = 0;
    if (s >= 60 && !(i == 0 && from == 1 && spaFilt))
      logAdd('S', "Pompe " + String(i + 1) + " arrêtée après " + String(s / 60) + " min " + String(s % 60) + " s");
  }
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
  if (!sendBuffer.isEmpty() || kbProc || seqProc || otaTask || !panelDetected) return;
  if (millis() - lcLastMs < LC_PAUSE_MS) return;
  if (queueKey(COMMAND_LIGHT)) {
    lcPresses--;
    lcLastMs = millis();
  }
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
    logAdd('W', "Page : éclairage, effet actuel indiqué n°" + String(i + 1));
    return sendApiResult(true, "");
  }
  if (lcPresses > 0) return sendApiResult(false, "busy");
  String why = cmdGuard();
  if (why.length()) return sendApiResult(false, why);
  int t = a == "next" ? (lcIdx + 1) % LC_N : i;
  if (t < 0 || t >= LC_N) return sendApiResult(false, "index");
  int n = a == "next" ? (lightState ? 2 : 1) : lcPressesTo(t);  // suivante : éteindre puis rallumer
  if (n == 0) return sendApiResult(true, "no change");
  lcPresses = n;
  lcLastMs = millis() - LC_PAUSE_MS;
  logAdd('W', "Page : éclairage, changement de couleur");
  sendApiResult(true, "");
}
