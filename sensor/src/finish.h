// "J'ai fini" (4.0.13): stop what the bather left running, cancel the planned bath, then Sleep at the
// frost-protection set point (vSleepT), the same end as a planned bath.
//   POST /api/finish  -> {"ok":true,"stop":"Pompe 1, Éclairage","bath":1}
//   status "fin": 1 while the keys or the Sleep sequence are running
// Pump 1 at low speed while the spa filters or heats is the spa's own circulation: it is left alone.

bool finPend = false;          // devices being stopped, Sleep sequence not started yet
bool finSeq = false;           // our Sleep sequence is running
unsigned long finAt = 0;
unsigned long finKeyAt = 0;    // last key sent to stop a device
const unsigned long FIN_SETTLE_MS = 2500;   // let the spa report the new level after the last key
const unsigned long FIN_GIVEUP_MS = 60000;  // up to 3 presses per device, about 3 s each
const uint8_t FIN_TRIES = 3;                // presses per device: enough for any off / speed 1 / speed 2 cycle

// 4.0.18: the devices are stopped in a closed loop, one press at a time, reading the level back after each
// press (like the sleep set-point sequence). Up to 4.0.17 the number of presses was computed from the level:
// a running pump reports level 2 on the bus, which with single-speed settings gave 0 presses, so pump 1 at
// speed 2, pump 2 and the blower were reported as stopped but kept running.
enum FinDev : uint8_t { FD_P1, FD_P2, FD_P3, FD_AUX, FD_LIGHT, FD_N };
const char* const FIN_NAME[FD_N] = {"Pompe 1", "Pompe 2", "Pompe 3", "Blower", "Éclairage"};
uint8_t finTries[FD_N];

// does this device still need stopping? (pump 1 at low speed while the spa filters or heats is its own circulation)
bool finRunning(uint8_t d) {
  switch (d) {
    case FD_P1: return pump1Lvl > 0 && !(pump1Lvl == 1 && (spaFilt || heaterState));
    case FD_P2: return pump2Lvl > 0;
    case FD_P3: return pump3Lvl > 0 && COMMAND_JET3.length();
    case FD_AUX: return blowerLvl > 0 && COMMAND_AUX.length();
    case FD_LIGHT: return lightState;
  }
  return false;
}

const String& finKey(uint8_t d) {
  switch (d) {
    case FD_P1: return COMMAND_JET1;
    case FD_P2: return COMMAND_JET2;
    case FD_P3: return COMMAND_JET3;
    case FD_AUX: return COMMAND_AUX;
    default: return COMMAND_LIGHT;
  }
}

// what "J'ai fini" stops now: names, comma separated
String finWhat() {
  String w;
  for (uint8_t d = 0; d < FD_N; d++) {
    if (!finRunning(d)) continue;
    if (w.length()) w += ", ";
    w += FIN_NAME[d];
  }
  return w;
}

// one press for the first device still running; false when nothing is left to stop
bool finStopStep() {
  for (uint8_t d = 0; d < FD_N; d++) {
    if (!finRunning(d)) continue;
    if (finTries[d] >= FIN_TRIES) {
      if (finTries[d] == FIN_TRIES) {   // said once
        finTries[d]++;
        logAdd('E', String("J'ai fini : ") + FIN_NAME[d] + " toujours en marche après " + String(FIN_TRIES) + " appuis");
      }
      continue;
    }
    finTries[d]++;
    queueKey(finKey(d));
    finKeyAt = millis();
    return true;
  }
  return false;
}

// "" when started (stop: what is stopped, hadBath: a planned bath was cancelled), else the reason (page and HA)
String finishStart(const char* who, String& stop, bool& hadBath) {
  String why;
  if (!panelDetected) why = "nopanel";
  else if (otaTask || kbProc || seqProc || finPend) why = "busy";
  else if (faMenu == MENU_STANDBY) why = "standby";
  else if (modeIdx < 0) why = "mode unknown";
  else if (!sendBuffer.isEmpty()) why = "busy";
  if (why.length()) {
    logAdd('W', String(who) + " : J'ai fini refusé (" + why + ")");
    return why;
  }
  hadBath = bathOn;
  if (bathOn) bathClear("annulé (J'ai fini)");
  stop = finWhat();
  logAdd('W', String(who) + " : J'ai fini" + (stop.length() ? " · arrêt " + stop : String("")) + " · mise en veille");
  memset(finTries, 0, sizeof(finTries));
  finPend = true;
  finAt = millis();
  finKeyAt = 0;
  return "";
}

void handleApiFinish() {
  String stop;
  bool hadBath = false;
  String why = finishStart("Page", stop, hadBath);
  if (why.length()) { sendApiResult(false, why); return; }
  webserver.send(200, "application/json", "{\"ok\":true,\"stop\":\"" + stop + "\",\"bath\":" + String(hadBath ? 1 : 0) + "}");
}

void finishTick() {
  if (finSeq && !seqProc) finSeq = false;
  if (!finPend) return;
  if (millis() - finAt > FIN_GIVEUP_MS) {
    finPend = false;
    logAdd('E', "J'ai fini : mise en veille abandonnée (spa occupé)");
    return;
  }
  if (!sendBuffer.isEmpty() || (finKeyAt && millis() - finKeyAt < FIN_SETTLE_MS)) return;
  if (otaTask || kbProc || seqProc || faMenu == MENU_STANDBY) return;
  if (finStopStep()) return;   // a key was sent: read the levels again after FIN_SETTLE_MS
  finPend = false;
  bool modeOk = modeIdx == MODE_IDX_SLP;
  bool tOk = vTargetKnown() && fabs(tubTargetTemp - vSleepT) <= 0.2;
  if (modeOk && tOk) {
    logAdd('S', "J'ai fini : le spa était déjà en Veille à " + String(vSleepT, 1) + " °C");
    return;
  }
  if (modeOk) {   // already asleep: the current set point is not a bath one, vWakeT is kept
    VStep st[1] = {{1, vSleepT, 0, false}};
    vStart("J'ai fini", st, 1);
  } else {
    VStep st[2] = {{2, 0, MODE_IDX_SLP, false}, {1, vSleepT, 0, true}};
    vStart("J'ai fini", st, 2);
  }
  finSeq = true;
}
