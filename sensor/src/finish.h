// "J'ai fini" (4.0.13): stop what the bather left running, cancel the planned bath, then Sleep at the
// frost-protection set point (vSleepT), the same end as a planned bath.
//   POST /api/finish  -> {"ok":true,"stop":"pompe 1, lumière","bath":1}
//   status "fin": 1 while the keys or the Sleep sequence are running
// Pump 1 at low speed while the spa filters or heats is the spa's own circulation: it is left alone.

bool finPend = false;          // keys queued, Sleep sequence not started yet
bool finSeq = false;           // our Sleep sequence is running
unsigned long finAt = 0;
const unsigned long FIN_SETTLE_MS = 2500;   // let the spa report the pumps after the last key
const unsigned long FIN_GIVEUP_MS = 30000;

// what "J'ai fini" stops now (same rules as finStop): names, comma separated
String finWhat(bool doIt) {
  String w;
  auto add = [&](const char* n) {
    if (w.length()) w += ", ";
    w += n;
  };
  bool p1sys = pump1Lvl == 1 && (spaFilt || heaterState);
  if (pump1Lvl > 0 && !p1sys) {
    add("pompe 1");
    if (doIt) setOption(pump1Lvl, 0, PUMP1_STATE_HIGH + 1, COMMAND_JET1);
  }
  if (pump2Lvl > 0) {
    add("pompe 2");
    if (doIt) setOption(pump2Lvl, 0, PUMP2_STATE_HIGH + 1, COMMAND_JET2);
  }
  if (pump3Lvl > 0 && COMMAND_JET3.length()) {
    add("pompe 3");
    if (doIt) queueKey(COMMAND_JET3);
  }
  if (blowerLvl > 0 && COMMAND_AUX.length()) {
    add("blower");
    if (doIt) setOption(blowerLvl, 0, AUX_STATE_HIGH + 1, COMMAND_AUX);
  }
  if (lightState) {
    add("lumière");
    if (doIt) queueKey(COMMAND_LIGHT);
  }
  return w;
}

// "" when started (stop: what is stopped, hadBath: a planned bath was cancelled), else the reason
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
  stop = finWhat(true);
  logAdd('W', String(who) + " : J'ai fini" + (stop.length() ? " · arrêt " + stop : String("")) + " · mise en veille");
  finPend = true;
  finAt = millis();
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
  if (!sendBuffer.isEmpty() || millis() - finAt < FIN_SETTLE_MS) return;
  if (otaTask || kbProc || seqProc || faMenu == MENU_STANDBY) return;
  finPend = false;
  bool modeOk = modeIdx == MODE_IDX_SLP;
  bool tOk = vTargetKnown() && fabs(tubTargetTemp - vSleepT) <= 0.2;
  if (modeOk && tOk) {
    logAdd('S', "J'ai fini : le spa était déjà en Veille à " + String(vSleepT, 1) + " °C");
    return;
  }
  if (modeOk) {
    VStep st[1] = {{1, vSleepT, 0, true}};
    vStart("J'ai fini", st, 1);
  } else {
    VStep st[2] = {{2, 0, MODE_IDX_SLP, false}, {1, vSleepT, 0, true}};
    vStart("J'ai fini", st, 2);
  }
  finSeq = true;
}
