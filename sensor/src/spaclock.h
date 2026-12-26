// Spa clock and filter cycles, set through the ML700 menus.
//
// What the bus showed on this spa (GL8000 + ML700, journal of 2026-12-02):
//  - the status frames carry no clock (bytes ffff): the spa time is only seen by pressing Time, when the display
//    shows HHMM (menu 00);
//  - Time, Mode/Prog: menu 47 = time setting, hours blinking; Mode/Prog: minutes blinking;
//  - then menu 48 = filter 1 start, 49 = filter 1 end, 4a = filter 2 start, 4b = filter 2 end, each hours then
//    minutes; one more Mode/Prog after the last field saves and goes back to the normal display.
//  While a field is edited the display alternates the full value (e.g. "2300") and the value with the field
//  blanked ("  00"). sensor.cpp keeps the last full value (faFull) and its time.
//
// Every setting is closed-loop: one Warm or Cool press, read the value on the display, again until it matches.
// Before each Warm / Cool the menu byte must be the expected one (47, 48, 49, 4a or 4b): a Warm/Cool on the
// normal display would change the set temperature, a Cool in the mode menu (4c) the heating mode.
// If anything is unexpected the sequence stops without pressing anything more (the menu closes by itself).

#define CK_SETTLE_MS 600UL          // after an accepted key, wait for the display to follow
#define CK_FULL_WAIT_MS 3500UL      // wait this long for a full value on the display after a key
#define CK_KEY_TIMEOUT_MS 15000UL   // a key that never leaves the queue
#define CK_AUTO_EVERY_MS 10000UL
#define CK_AUTO_MAX_PER_DAY 3
#define CK_AUTO_BACKOFF_MS (2UL * 3600UL * 1000UL)
#define CK_FR_MAX 20                // read-out steps kept
#define CK_MAX_PRESS_H 30
#define CK_MAX_PRESS_M 70

enum CkJob { CJ_NONE = 0, CJ_SYNC = 1, CJ_FREAD = 2, CJ_FWRITE = 3 };

struct CkStepRec {
  char key;        // 'T' Time, 'M' Mode/Prog
  String menu;
  String disp;
  String hex;
};

struct {
  uint8_t job = CJ_NONE;
  uint8_t step = 0;
  bool waitKey = false;
  bool needFull = false;         // the next step needs a full value on the display, newer than the key
  char keyName = ' ';
  uint32_t ackBefore = 0;
  unsigned long t = 0;           // when the key was queued
  unsigned long settleAt = 0;    // when the wait after the key started
  unsigned long extraWait = 0;   // additional wait before the next step
  const char* who = "";
  uint8_t attempt = 0;           // clock: 0 = leave with Time, 1 = leave with Mode/Prog through the filter fields
  uint8_t modes = 0;             // Mode/Prog presses in the current pass
  uint8_t presses = 0;           // Warm/Cool presses on the current field
  int lastVal = -1;              // value seen before the last Warm/Cool (to detect a field that does not move)
  uint8_t stuck = 0;
  uint8_t fi = 0;                // filter write: field 0..7 (48 h, 48 m, 49 h, 49 m, 4a h, 4a m, 4b h, 4b m)
  int tv[8];                     // filter write: targets
  bool verify = false;           // the running read-out checks a write
} ck;

bool clockAuto = true;           // keep the spa clock right by itself (summer / winter time)
bool clockOk = false;            // one setting already succeeded: the key sequence works on this spa
String ckLast = "";
uint32_t ckLastAt = 0;
bool ckLastOk = false;
unsigned long ckAutoAt = 0;
unsigned long ckBackoffSince = 0;
bool ckBackoff = false;
int ckAutoDay = -1;
uint8_t ckAutoCount = 0;
bool ckBootCheckDone = false;
int ckDoneDay = -1;              // day of the last automatic check by key presses


CkStepRec ckFr[CK_FR_MAX];
uint8_t ckFrN = 0;
uint32_t ckFrAt = 0;
bool ckFrDone = false;

String ckDispText() {
  return faDispText();
}

// the display shows the water temperature (or "----"): the panel is in its normal state
bool ckStatusDisp() {
  return faStatusDisp();
}

bool ckIdle() {
  return panelDetected && !seqProc && sendBuffer.isEmpty() && faMenu == MENU_IDLE && ckStatusDisp() && millis() - faAt < 2000;
}

int ckFullH() { return faFull[0] ? (faFull[0] - '0') * 10 + (faFull[1] - '0') : -1; }
int ckFullM() { return faFull[0] ? (faFull[2] - '0') * 10 + (faFull[3] - '0') : -1; }

String ckHM(int h, int m) {
  char b[6];
  snprintf(b, sizeof(b), "%02d:%02d", h, m);
  return String(b);
}

void clockSave() {
  prefs.putBool("clkauto", clockAuto);
  prefs.putBool("clkok", clockOk);
}

void clockLoad() {
  clockAuto = prefs.getBool("clkauto", true);
  clockOk = prefs.getBool("clkok", false);
  // filter cycles of the last read-out, "HHMM,HHMM,HHMM,HHMM", until the read-out after start-up
  String f = prefs.getString("fvals", "");
  if (f.length() == 19) {
    for (int i = 0; i < 4; i++) {
      memcpy(fvals[i + 1], f.c_str() + i * 5, 4);
      fvals[i + 1][4] = 0;
    }
    fvalsAt = prefs.getUInt("fvalsAt", 0);
  }
}


// local time from the Internet clock; false if not known
bool ckLocal(uint32_t epoch, struct tm& lt) {
  if (!epoch) return false;
  time_t t = epoch;
  localtime_r(&t, &lt);
  return true;
}

int ckWrapDiff(int d) {
  d %= 1440;
  if (d > 720) d -= 1440;
  if (d < -720) d += 1440;
  return d;
}

// spa clock seen on the display (after Time): remember it, with its offset from the real time
void ckNoteSpaTime() {
  int h = ckFullH(), m = ckFullM();
  if (h < 0 || h > 23 || m < 0 || m > 59) return;
  ckSpaMin = h * 60 + m;
  ckSpaAt = nowEpoch();
  struct tm lt;
  if (ckLocal(ckSpaAt, lt)) ckSpaDiff = ckWrapDiff(ckSpaMin - (lt.tm_hour * 60 + lt.tm_min));
}

// spa clock minus real time, in minutes; from the status frames when they carry the clock, else from the last
// reading on the display; 9999 if unknown
int ckDiff() {
  struct tm lt;
  if (!ckLocal(nowEpoch(), lt)) return 9999;
  if (spaHour >= 0) return ckWrapDiff((spaHour * 60 + spaMin) - (lt.tm_hour * 60 + lt.tm_min));
  return ckSpaDiff;
}

// shortest number of presses from cur to tgt on a dial of 'mod' values (negative = Cool)
int ckDist(int cur, int tgt, int mod) {
  int d = ((tgt - cur) % mod + mod) % mod;
  if (d > mod / 2) d -= mod;
  return d;
}

void ckEnd(bool ok, const String& msg) {
  ck.job = CJ_NONE;
  ck.waitKey = false;
  ck.needFull = false;
  kbProc = false;
  ckLast = msg;
  ckLastAt = nowEpoch();
  ckLastOk = ok;
  if (ok) {
    logSuite(msg);
  } else {
    haSuite = false;
    logAdd('E', msg);
  }
}

void ckPress(const String& code, char name, bool needFull) {
  ck.ackBefore = cmdAckCount;
  ck.waitKey = true;
  ck.needFull = needFull;
  ck.keyName = name;
  ck.t = millis();
  ck.extraWait = 0;
  queueKey(code);
}

const char* ckKeyFr(char k) {
  switch (k) {
    case 'T': return "Heure";
    case 'M': return "Mode / Prog";
    case '+': return "Chaud";
    case '-': return "Froid";
    default: return "?";
  }
}

String ckWhy() {
  return "menu=" + faHexStr(9, 10) + ", affichage='" + ckDispText() + "'";
}

bool ckKeysOk(bool withWarmCool) {
  if (COMMAND_TIME.length() == 0 || COMMAND_CHANGE_MODE.length() == 0) return false;
  return !withWarmCool || (COMMAND_UP.length() && COMMAND_DOWN.length());
}

// One closed-loop step on a field: returns 1 when the value is reached, 0 when a key was pressed,
// -1 on error (ckEnd already called)
int ckAdjust(uint8_t menu, bool minutes, int tgt, const String& what) {
  if (faMenu != menu) {
    ckEnd(false, what + " arrêté : menu inattendu (" + ckWhy() + ", attendu " + String(menu, HEX) + ")");
    return -1;
  }
  int cur = minutes ? ckFullM() : ckFullH();
  if (cur < 0) {
    ckEnd(false, what + " arrêté : valeur illisible (" + ckWhy() + ")");
    return -1;
  }
  if (cur == tgt) {
    ck.presses = 0;
    ck.stuck = 0;
    ck.lastVal = -1;
    return 1;
  }
  if (ck.lastVal == cur) {
    if (++ck.stuck >= 2) {
      ckEnd(false, what + " arrêté : la valeur ne change pas (" + String(cur) + ", cible " + String(tgt) + ")");
      return -1;
    }
  } else {
    ck.stuck = 0;
  }
  if (++ck.presses > (minutes ? CK_MAX_PRESS_M : CK_MAX_PRESS_H)) {
    ckEnd(false, what + " arrêté : cible " + String(tgt) + " non atteinte (valeur " + String(cur) +
                     (minutes ? ", les minutes vont peut-être par pas de 5)" : ")"));
    return -1;
  }
  ck.lastVal = cur;
  int d = ckDist(cur, tgt, minutes ? 60 : 24);
  if (d > 0) ckPress(COMMAND_UP, '+', true);
  else ckPress(COMMAND_DOWN, '-', true);
  return 0;
}

// ---- clock setting ----

bool ckStartSync(const char* who, String& why) {
  if (!ckKeysOk(true)) { why = "nokey"; return false; }
  if (!panelDetected) { why = "nopanel"; return false; }
  if (!nowEpoch()) { why = "notime"; return false; }
  if (!ckIdle()) { why = "busy"; return false; }
  ck.who = who;
  ck.job = CJ_SYNC;
  ck.presses = 0;
  ck.stuck = 0;
  ck.lastVal = -1;
  kbProc = true;
  logAdd('S', String("Horloge du spa (") + who + ") : lecture par la touche Heure" +
                  (ck.attempt ? ", sortie par Mode / Prog" : ""));
  ck.step = 2;
  ckPress(COMMAND_TIME, 'T', true);
  return true;
}

// target time for the setting: a few seconds ahead, the setting takes a while
void ckTarget(int ahead, int& h, int& m) {
  struct tm lt;
  ckLocal(nowEpoch() + ahead, lt);
  h = lt.tm_hour;
  m = lt.tm_min;
}

void ckStepSync() {
  switch (ck.step) {
    case 1: {  // retry: start again from the normal display
      String why;
      if (!ckStartSync(ck.who, why)) ckEnd(false, "Horloge du spa : nouvel essai impossible (" + why + ")");
      return;
    }
    case 2: {  // after Time: the display shows the spa clock
      int h = ckFullH(), m = ckFullM();
      struct tm lt;
      if (h < 0 || h > 23 || m < 0 || m > 59 || !ckLocal(nowEpoch(), lt)) {
        ckEnd(false, "Horloge du spa : heure illisible après la touche Heure (" + ckWhy() + ")");
        return;
      }
      ckSpaMin = h * 60 + m;
      ckSpaAt = nowEpoch();
      ckSpaDiff = ckWrapDiff(ckSpaMin - (lt.tm_hour * 60 + lt.tm_min));
      if (abs(ckSpaDiff) <= 1) {
        ckEnd(true, "Horloge du spa à l'heure (" + ckHM(h, m) + ")");
        return;
      }
      logAdd('S', "Horloge du spa : " + ckHM(h, m) + ", écart " + String(ckSpaDiff) + " min : réglage");
      ck.step = 3;
      ckPress(COMMAND_CHANGE_MODE, 'M', true);
      return;
    }
    case 3: {  // menu 47, hours
      int th, tm_;
      ckTarget(20, th, tm_);
      int r = ckAdjust(0x47, false, th, "Réglage des heures");
      if (r == 1) {
        ck.step = 4;
        ckPress(COMMAND_CHANGE_MODE, 'M', true);
      }
      return;
    }
    case 4: {  // menu 47, minutes
      int th, tm_;
      ckTarget(3, th, tm_);
      int r = ckAdjust(0x47, true, tm_, "Réglage des minutes");
      if (r != 1) return;
      ck.modes = 0;
      if (ck.attempt == 0) {
        ck.step = 5;
        ckPress(COMMAND_TIME, 'T', false);       // ML700 guide: Time saves and leaves
      } else {
        ck.step = 6;
        ckPress(COMMAND_CHANGE_MODE, 'M', false);  // as the read-out: through the filter fields, unchanged
        ck.modes = 1;
      }
      return;
    }
    case 5:
      ck.step = 7;
      ck.settleAt = millis();
      ck.extraWait = 3000;
      return;
    case 6:
      if (faMenu == MENU_IDLE && ckStatusDisp()) {
        ck.step = 7;
        ck.settleAt = millis();
        ck.extraWait = 2000;
        return;
      }
      if (ck.modes >= 12) {
        ckEnd(false, "Horloge du spa : le menu ne s'est pas refermé (" + ckWhy() + ")");
        return;
      }
      ck.modes++;
      ckPress(COMMAND_CHANGE_MODE, 'M', false);
      return;
    case 7:    // check: Time again
      if (!(faMenu == MENU_IDLE && ckStatusDisp())) {
        ck.settleAt = millis();
        ck.extraWait = 2000;
        if (++ck.modes > 20) ckEnd(false, "Horloge du spa : le menu reste ouvert (" + ckWhy() + ")");
        return;
      }
      ck.step = 8;
      ckPress(COMMAND_TIME, 'T', true);
      return;
    case 8: {
      int h = ckFullH(), m = ckFullM();
      struct tm lt;
      ckLocal(nowEpoch(), lt);
      if (h >= 0) {
        ckSpaMin = h * 60 + m;
        ckSpaAt = nowEpoch();
        ckSpaDiff = ckWrapDiff(ckSpaMin - (lt.tm_hour * 60 + lt.tm_min));
      }
      if (h >= 0 && abs(ckSpaDiff) <= 1) {
        bool first = !clockOk;
        clockOk = true;
        ck.attempt = 0;
        clockSave();
        ckEnd(true, "Spa mis à l'heure : " + ckHM(h, m) + (first ? " (première mise à l'heure réussie : réglage automatique possible)" : ""));
        return;
      }
      if (ck.attempt == 0) {
        ck.attempt = 1;
        logAdd('E', "Horloge du spa encore à " + (h >= 0 ? ckHM(h, m) : String("?")) + " : nouvel essai, sortie par Mode / Prog");
        ck.step = 1;
        ck.settleAt = millis();
        ck.extraWait = 5000;
        return;
      }
      ck.attempt = 0;
      ckEnd(false, "Horloge du spa : " + (h >= 0 ? ckHM(h, m) : String("?")) + " après deux essais, réglage non pris en compte");
      return;
    }
  }
}

// ---- filter cycles: read-out (Time, then Mode/Prog only: nothing is changed) ----

void ckRecord(char key) {
  if (ckFrN >= CK_FR_MAX) return;
  CkStepRec& r = ckFr[ckFrN++];
  r.key = key;
  r.menu = faHexStr(9, 10);
  r.disp = ckDispText();
  r.hex = faHexStr(0, GL_FA_LEN);
  logAdd('S', "Relevé filtration " + String(ckFrN) + " après " + ckKeyFr(key) + " : menu=" + r.menu + ", affichage='" +
                  r.disp + "' | " + faHexStr(2, GL_FA_LEN));
}

bool ckStartFilterRead(String& why) {
  if (!ckKeysOk(false)) { why = "nokey"; return false; }
  if (!panelDetected) { why = "nopanel"; return false; }
  if (!ckIdle()) { why = "busy"; return false; }
  ckFrN = 0;
  ckFrDone = false;
  ckFrAt = nowEpoch();
  for (int i = 0; i < 5; i++) fvals[i][0] = 0;
  ck.modes = 0;
  ck.job = CJ_FREAD;
  kbProc = true;
  logAdd('S', "Relevé des cycles de filtration (Heure puis Mode / Prog, aucune valeur modifiée)");
  ck.step = 1;
  ckPress(COMMAND_TIME, 'T', false);
  return true;
}

String ckFv(int i) {   // "HH:MM" from fvals[i] ("HHMM"), or ""
  if (strlen(fvals[i]) != 4) return "";
  char b[6] = {fvals[i][0], fvals[i][1], ':', fvals[i][2], fvals[i][3], 0};
  return String(b);
}

void ckReadDone(const String& how) {
  ckFrDone = true;
  bool all = true;
  for (int i = 1; i <= 4; i++) all = all && strlen(fvals[i]) == 4;
  if (all) {   // kept for the chart and the page after a restart
    char b[20];
    snprintf(b, sizeof(b), "%s,%s,%s,%s", fvals[1], fvals[2], fvals[3], fvals[4]);
    prefs.putString("fvals", b);
    prefs.putUInt("fvalsAt", fvalsAt);
  }
  String got = "F1 " + ckFv(1) + "–" + ckFv(2) + ", F2 " + ckFv(3) + "–" + ckFv(4);
  if (ck.verify) {
    ck.verify = false;
    bool ok = true;
    for (int i = 0; i < 4; i++) {
      char b[5];
      snprintf(b, sizeof(b), "%02d%02d", ck.tv[2 * i], ck.tv[2 * i + 1]);
      if (strcmp(fvals[i + 1], b) != 0) ok = false;
    }
    ckEnd(ok, ok ? "Cycles de filtration réglés et vérifiés : " + got : "Cycles de filtration : relecture différente de la demande (" + got + ")");
    return;
  }
  ckEnd(true, "Relevé des cycles de filtration : " + got + " (" + how + ")");
}

void ckStepFilterRead() {
  switch (ck.step) {
    case 1:          // after Time: the display shows the spa clock
      ckRecord('T');
      ckNoteSpaTime();
      ck.step = 2;
      ck.modes = 1;
      ckPress(COMMAND_CHANGE_MODE, 'M', false);
      return;
    case 2:          // after each Mode/Prog
      if (!ck.needFull && (long)(faFullAt - ck.settleAt) < 0 && faMenu != MENU_IDLE) {
        ck.needFull = true;            // let a full value show before recording this field
        return;
      }
      ckRecord('M');
      if (faMenu == MENU_MODE) {
        ckFrDone = true;
        ckEnd(false, "Relevé arrêté : le menu des modes s'est ouvert au lieu de l'heure (il se referme seul, sans changement)");
        return;
      }
      if (ck.modes >= 3 && faMenu == MENU_IDLE && ckStatusDisp()) {
        ckReadDone(String(ck.modes) + " appuis sur Mode/Prog");
        return;
      }
      if (ck.modes >= 14 || ckFrN >= CK_FR_MAX - 1) {
        ck.step = 3;
        ckPress(COMMAND_TIME, 'T', false);  // leave (values unchanged)
        return;
      }
      ck.modes++;
      ckPress(COMMAND_CHANGE_MODE, 'M', false);
      return;
    case 3:
      ckRecord('T');
      ckReadDone("sortie par la touche Heure");
      return;
  }
}

// ---- filter cycles: setting ----

const uint8_t CK_FMENU[4] = {0x48, 0x49, 0x4a, 0x4b};
const char* CK_FNAME[4] = {"début F1", "fin F1", "début F2", "fin F2"};

bool ckStartFilterWrite(const int* tv, String& why) {
  if (!ckKeysOk(true)) { why = "nokey"; return false; }
  if (!panelDetected) { why = "nopanel"; return false; }
  if (!ckIdle()) { why = "busy"; return false; }
  for (int i = 0; i < 8; i++) ck.tv[i] = tv[i];
  ck.job = CJ_FWRITE;
  ck.fi = 0;
  ck.modes = 0;
  ck.presses = 0;
  ck.stuck = 0;
  ck.lastVal = -1;
  kbProc = true;
  logAdd('W', "Réglage de la filtration : F1 " + ckHM(tv[0], tv[1]) + "–" + ckHM(tv[2], tv[3]) + ", F2 " +
                  ckHM(tv[4], tv[5]) + "–" + ckHM(tv[6], tv[7]));
  ck.step = 1;
  ckPress(COMMAND_TIME, 'T', false);
  return true;
}

void ckStepFilterWrite() {
  switch (ck.step) {
    case 1:   // Time accepted -> Mode/Prog: clock hours
      ck.step = 2;
      ckPress(COMMAND_CHANGE_MODE, 'M', false);
      return;
    case 2:   // clock hours (unchanged) -> clock minutes
      if (faMenu != 0x47) {
        ckEnd(false, "Réglage de la filtration arrêté : le réglage de l'heure ne s'est pas ouvert (" + ckWhy() + ")");
        return;
      }
      ck.step = 3;
      ckPress(COMMAND_CHANGE_MODE, 'M', false);
      return;
    case 3:   // clock minutes (unchanged) -> filter 1 start hours
      ck.step = 4;
      ckPress(COMMAND_CHANGE_MODE, 'M', true);
      return;
    case 4: {
      int f = ck.fi / 2;
      bool minutes = ck.fi % 2;
      int r = ckAdjust(CK_FMENU[f], minutes, ck.tv[ck.fi], String("Réglage ") + CK_FNAME[f]);
      if (r != 1) return;
      ck.fi++;
      if (ck.fi >= 8) {
        ck.step = 5;
        ckPress(COMMAND_CHANGE_MODE, 'M', false);   // after the last field: saves and leaves
      } else {
        ckPress(COMMAND_CHANGE_MODE, 'M', true);
      }
      return;
    }
    case 5:
      if (!(faMenu == MENU_IDLE && ckStatusDisp())) {
        if (++ck.modes > 6) {
          ckEnd(false, "Réglage de la filtration : le menu ne s'est pas refermé (" + ckWhy() + ")");
          return;
        }
        ck.settleAt = millis();
        ck.extraWait = 1500;
        return;
      }
      ck.step = 6;
      ck.settleAt = millis();
      ck.extraWait = 3000;
      return;
    case 6: {  // check by a read-out
      ck.job = CJ_NONE;
      kbProc = false;
      String why;
      ck.verify = true;
      if (!ckStartFilterRead(why)) {
        ck.verify = false;
        ckEnd(false, "Cycles de filtration envoyés, relecture impossible (" + why + ") : vérifiez au clavier");
      }
      return;
    }
  }
}

// ---- loop ----

bool ckSafeForAuto() {
  return !(pump2Lvl > 0 || pump1Lvl == 2 || lightState) && ckIdle();
}

bool ckBootReadDone = false;

// Set point unknown (after a restart, or the spa never opened its menu): one Warm press only opens the
// set-temperature menu, which shows the set point without changing it (a second press would change it).
// So: never while anything else is queued or running, only on the idle display, at most once a minute.
void targetPeekTick() {
  if (tubTargetTemp >= 0) { peekWanted = false; return; }
  if (!peekWanted && !(ckBootReadDone && millis() > 180000UL && !peekAt)) return;
  if (ck.job != CJ_NONE || peekAt && millis() - peekAt < 60000UL) return;
  if (!ckIdle() || COMMAND_UP.length() == 0) return;
  peekAt = millis();
  peekWanted = false;
  logAdd('W', "Consigne inconnue : un appui sur Chaud pour l'afficher (sans la modifier)");
  queueKey(COMMAND_UP);
}

// After start-up: read the spa clock and the filter cycles (Time, then Mode/Prog only: nothing is changed),
// once the bus has been seen idle for a while; up to 5 tries, 2 min apart, until one reading ends well.
uint8_t ckBootReadTries = 0;
unsigned long ckBootReadAt = 0;

bool ckBootRead() {
  if (ckBootReadDone) return false;
  if ((ckFrDone && ckLastOk) || ckBootReadTries >= 5) {
    ckBootReadDone = true;
    return false;
  }
  if (millis() < 90000UL || millis() - ckBootReadAt < 120000UL) return false;
  if (!ckSafeForAuto()) return false;
  ckBootReadAt = millis();
  ckBootReadTries++;
  String why;
  ck.verify = false;
  if (ckStartFilterRead(why)) {
    logAdd('S', "Démarrage : relevé de l'heure du spa et des cycles de filtration");
    return true;
  }
  return false;
}

void ckAutoCheck() {
  if (ckBootRead()) return;
  if (!clockAuto || !clockOk) return;
  if (millis() - ckAutoAt < CK_AUTO_EVERY_MS) return;
  ckAutoAt = millis();
  if (ckBackoff && millis() - ckBackoffSince < CK_AUTO_BACKOFF_MS) return;
  ckBackoff = false;
  struct tm lt;
  if (!ckLocal(nowEpoch(), lt)) return;
  if (lt.tm_yday != ckAutoDay) {
    ckAutoDay = lt.tm_yday;
    ckAutoCount = 0;
  }
  if (ckAutoCount >= CK_AUTO_MAX_PER_DAY) return;
  if (lt.tm_sec > 30) return;  // early in the minute, so the minute does not change during the setting
  String why;
  if (spaHour >= 0) {
    // the status frames carry the clock: act as soon as it drifts
    int d = ckDiff();
    if (d == 9999 || abs(d) < 2 || !ckSafeForAuto()) return;
    ckAutoCount++;
    logAdd('S', "Heure du spa décalée de " + String(d) + " min" + (abs(abs(d) - 60) <= 1 ? " (changement d'heure)" : "") +
                    " : mise à l'heure automatique");
  } else {
    // no clock in the frames (ML700): read it with Time a few minutes after start-up, then every night at 03:05,
    // just after the summer / winter time changes
    bool boot = !ckBootCheckDone && millis() > 5UL * 60UL * 1000UL;
    bool night = lt.tm_hour == 3 && lt.tm_min >= 5 && lt.tm_min < 30 && ckDoneDay != lt.tm_yday;
    if (!boot && !night) return;
    if (!ckSafeForAuto()) return;
    ckBootCheckDone = true;
    ckDoneDay = lt.tm_yday;
    ckAutoCount++;
  }
  ck.attempt = 0;
  if (!ckStartSync("automatique", why)) {
    ckBackoff = true;
    ckBackoffSince = millis();
  }
}

void clockTick() {
  if (ck.job == CJ_NONE) {
    ckAutoCheck();
    return;
  }
  if (ck.waitKey) {
    if (!sendBuffer.isEmpty()) {
      if (millis() - ck.t > CK_KEY_TIMEOUT_MS) {
        queueClear();
        ckEnd(false, String("Séquence au clavier arrêtée : touche ") + ckKeyFr(ck.keyName) + " sans réponse");
      }
      return;
    }
    ck.waitKey = false;
    if (cmdAckCount == ck.ackBefore) {
      ckEnd(false, String("Séquence au clavier arrêtée : touche ") + ckKeyFr(ck.keyName) + " non acceptée par le spa");
      ckBackoff = true;
      ckBackoffSince = millis();
      return;
    }
    ck.settleAt = millis();
    return;
  }
  // wait for the display to follow the key, then for a fresh frame (and a full value when needed)
  if (millis() - ck.settleAt < CK_SETTLE_MS + ck.extraWait) return;
  if ((long)(faAt - ck.settleAt) < 250) return;
  if (ck.needFull && (long)(faFullAt - ck.settleAt) < 0) {
    if (millis() - ck.settleAt > CK_FULL_WAIT_MS) {
      ckEnd(false, "Séquence au clavier arrêtée : valeur non affichée (" + ckWhy() + ")");
    }
    return;
  }
  ck.needFull = false;
  ck.extraWait = 0;
  uint8_t job = ck.job;
  if (job == CJ_SYNC) ckStepSync();
  else if (job == CJ_FREAD) ckStepFilterRead();
  else if (job == CJ_FWRITE) ckStepFilterWrite();
  if (job == CJ_SYNC && ck.job == CJ_NONE && !ckLastOk) {
    ckBackoff = true;
    ckBackoffSince = millis();
  }
}

// ---- web API ----

const char* ckJobNom() {
  return ck.job == CJ_SYNC ? "sync" : ck.job == CJ_FREAD ? (ck.verify ? "fcheck" : "fread") : ck.job == CJ_FWRITE ? "fwrite" : "";
}

void ckReglerAuto(bool oui) {
  clockAuto = oui;
  clockSave();
  logAdd('W', String("Mise à l'heure automatique du spa ") + (oui ? "activée" : "désactivée"));
}

// GET /api/clock
void handleApiClockGet() {
  int d = ckDiff();
  String spa = spaHour >= 0 ? timeString : (ckSpaMin >= 0 ? ckHM(ckSpaMin / 60, ckSpaMin % 60) : String(""));
  String j = "{\"auto\":" + String(clockAuto ? 1 : 0) + ",\"ok\":" + String(clockOk ? 1 : 0) + ",\"job\":\"" + ckJobNom() +
             "\",\"now\":" + String(nowEpoch()) + ",\"spa\":\"" + jsonEscape(spa) + "\",\"spaAt\":" +
             String(spaHour >= 0 ? nowEpoch() : ckSpaAt) + ",\"live\":" + String(spaHour >= 0 ? 1 : 0) + ",\"diff\":" +
             (d == 9999 ? String("null") : String(d)) + ",\"last\":\"" + jsonEscape(ckLast) + "\",\"lastAt\":" +
             String(ckLastAt) + ",\"lastOk\":" + String(ckLastOk ? 1 : 0) + ",\"fv\":{\"at\":" + String(fvalsAt) +
             ",\"f1s\":\"" + ckFv(1) + "\",\"f1e\":\"" + ckFv(2) + "\",\"f2s\":\"" + ckFv(3) + "\",\"f2e\":\"" + ckFv(4) +
             "\"},\"fr\":{\"at\":" + String(ckFrAt) + ",\"done\":" + String(ckFrDone ? 1 : 0) + ",\"steps\":[";
  for (int i = 0; i < ckFrN; i++) {
    if (i) j += ',';
    j += "[\"" + String(ckKeyFr(ckFr[i].key)) + "\",\"" + ckFr[i].menu + "\",\"" + jsonEscape(ckFr[i].disp) + "\",\"" +
         ckFr[i].hex + "\"]";
  }
  j += "]}}";
  webserver.send(200, "application/json", j);
}

// POST /api/clock?auto=0|1
void handleApiClockPost() {
  if (webserver.hasArg("auto")) ckReglerAuto(webserver.arg("auto") == "1");
  sendApiResult(true, "ok");
}

// POST /api/clock/sync
void handleApiClockSync() {
  String why;
  ck.attempt = 0;
  bool ok = ckStartSync("depuis la page", why);
  sendApiResult(ok, ok ? String("started") : why);
}

// POST /api/clock/fread
void handleApiFilterRead() {
  String why;
  ck.verify = false;
  bool ok = ckStartFilterRead(why);
  sendApiResult(ok, ok ? String("started") : why);
}

// "HH:MM" -> hours and minutes; minutes must be a multiple of 5 (the spa steps by 5 min)
bool ckParseHM(const String& s, int& h, int& m) {
  if (s.length() != 5 || s[2] != ':') return false;
  h = s.substring(0, 2).toInt();
  m = s.substring(3, 5).toInt();
  return isdigit((unsigned char)s[0]) && isdigit((unsigned char)s[1]) && isdigit((unsigned char)s[3]) &&
         isdigit((unsigned char)s[4]) && h >= 0 && h <= 23 && m >= 0 && m <= 59 && m % 5 == 0;
}

// POST /api/filter/write?f1s=HH:MM&f1e=HH:MM&f2s=HH:MM&f2e=HH:MM
void handleApiFilterWrite() {
  const char* names[4] = {"f1s", "f1e", "f2s", "f2e"};
  int tv[8];
  for (int i = 0; i < 4; i++) {
    if (!ckParseHM(webserver.arg(names[i]), tv[2 * i], tv[2 * i + 1])) {
      sendApiResult(false, String("bad ") + names[i]);
      return;
    }
  }
  String why;
  bool ok = ckStartFilterWrite(tv, why);
  sendApiResult(ok, ok ? String("started") : why);
}
