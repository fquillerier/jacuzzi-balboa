// Bath planned with "Prêt pour…" (4.0.2). Kept in the module, so every phone sees it and can cancel it.
//   start: Standard, then the chosen set point (each step checked on the spa display, veille.h sequencer)
//   back : set point of the frost-protection sleep (vSleepT, the lowest), then Sleep
// Cancel before the start only removes it; after the start it puts the spa back to Sleep at once.
// It does not depend on the weekly schedule ("Semaine type").

#define BATH_RETRY_MS 5000UL
#define BATH_GIVE_UP_S 1800UL   // a start or an end that cannot run for 30 min is dropped (logged)

// struct Bath, bath and bathOn are declared in sensor.cpp (the live status reads them)
unsigned long bathTickAt = 0;
unsigned long bathRecalcAt = 0;
uint32_t bathStartFor(uint32_t at, float goal);

void bathSave() {
  if (!bathOn) { prefs.putString("bath", ""); return; }
  prefs.putString("bath", String(bath.start) + "," + String(bath.at) + "," + String(bath.back) + "," +
                              String(bath.goal, 1) + "," + String(bath.phase));
}

void bathLoad() {
  String s = prefs.getString("bath", "");
  unsigned long a = 0, b = 0, c = 0;
  float g = 0;
  int p = 0;
  bathOn = s.length() && sscanf(s.c_str(), "%lu,%lu,%lu,%f,%d", &a, &b, &c, &g, &p) == 5 && a < b && b < c;
  if (bathOn) bath = {(uint32_t)a, (uint32_t)b, (uint32_t)c, g, (uint8_t)p};
}

void bathClear(const String& why) {
  if (bathOn) logAdd('S', "Bain programmé : " + why);
  bathOn = false;
  bathSave();
}

// one sequence of the set-point rule; false while the module is busy (retried)
bool bathRun(bool start) {
  if (!panelDetected || otaTask || kbProc || seqProc || !sendBuffer.isEmpty() || faMenu == MENU_STANDBY) return false;
  if (start) {
    VStep st[2] = {{2, 0, MODE_IDX_STD, false}, {1, bath.goal, 0, false}};
    vStart("Bain programmé : mise en route", st, 2);
  } else {
    VStep st[2] = {{2, 0, MODE_IDX_SLP, false}, {1, vSleepT, 0, false}};
    vStart("Bain programmé : remise en veille", st, 2);
  }
  return true;
}

void bathTick() {
  if (!bathOn || millis() - bathTickAt < BATH_RETRY_MS) return;
  bathTickAt = millis();
  uint32_t now = nowEpoch();
  if (!now) return;
  if (now >= bath.back) {
    if (bath.phase == 0) { bathClear("heure de fin passée sans mise en route (module éteint ?)"); return; }
    if (bathRun(false)) bathClear("terminé, remise en veille");
    else if (now - bath.back > BATH_GIVE_UP_S) { logAdd('E', "Bain programmé : remise en veille impossible (module occupé)"); bathClear("abandonné"); }
    return;
  }
  // 5.5.4 : avant la mise en route, l'heure est recalculée toutes les 15 min avec la température du moment (l'eau
  // refroidit parfois plus vite que prévu) ; elle ne peut qu'avancer, jamais reculer.
  if (bath.phase == 0 && now < bath.start && millis() - bathRecalcAt >= 15UL * 60 * 1000) {
    bathRecalcAt = millis();
    uint32_t s = bathStartFor(bath.at, bath.goal);
    if (s + 600 <= bath.start) {
      bath.start = s;
      bathSave();
      char b[80];
      time_t t = s;
      struct tm lt;
      localtime_r(&t, &lt);
      snprintf(b, sizeof(b), "Bain programmé : mise en route avancée à %02d:%02d (eau à %.1f °C)", lt.tm_hour, lt.tm_min,
               tubTempLast);
      logAdd('S', b);
    }
  }
  if (bath.phase == 0 && now >= bath.start) {
    if (bathRun(true)) { bath.phase = 1; bathSave(); }
    else if (now - bath.start > BATH_GIVE_UP_S) { logAdd('E', "Bain programmé : mise en route impossible (module occupé)"); bath.phase = 1; bathSave(); }
  }
}

// GET /api/bath
String bathJson() {
  if (!bathOn) return "{\"on\":0}";
  return "{\"on\":1,\"start\":" + String(bath.start) + ",\"at\":" + String(bath.at) + ",\"back\":" + String(bath.back) +
         ",\"goal\":" + String(bath.goal, 1) + ",\"phase\":" + String(bath.phase) + ",\"sleepT\":" + String(vSleepT, 1) + "}";
}
void handleApiBathGet() { webserver.send(200, "application/json", bathJson()); }

// Plan a bath (page and Home Assistant). start 0: computed here from the water temperature and the rates
// measured in the history file (histfile.h hfRates), same rule as the page: the water keeps cooling until
// the start, heating at the measured rate, 30 min of margin, rounded down to the quarter of an hour.
uint32_t bathStartFor(uint32_t at, float goal) {
  uint32_t now = nowEpoch();
  // 5.5.4 : sans baisse mesurée, 0,5 °C/h (avant : 0, l'eau était supposée ne pas refroidir). La dernière
  // température connue est vieillie du temps écoulé depuis sa mesure (en Veille, le spa ne l'affiche qu'en filtration).
  float heat = rateHeat > 0 ? rateHeat : 60.0 / 45.0, cool = rateCool > 0 ? rateCool : 0.5;
  double T0 = tubTempLast > 0 ? tubTempLast : goal;
  // 5.6.5 : en Veille le spa garde l'eau vers la consigne de veille - 11 °C ; sans ce plancher, un bain prévu
  // 18 jours à l'avance démarrait une semaine trop tôt. Une eau mesurée plus froide est gardée telle quelle.
  double floorT = min(T0, (double)vSleepT - 11.0);
  if (tubTempLast > 0 && tubTempAt && tubTempAt < now) T0 = max(floorT, T0 - cool * (now - tubTempAt) / 3600.0);
  double start = at;
  for (int i = 0; i < 8; i++) {
    double Ts = max(floorT, T0 - cool * max(0.0, start - (double)now) / 3600.0);
    start = at - max(0.0, goal - Ts) / heat * 3600.0 - 1800.0;
  }
  uint32_t s = start <= now ? now : ((uint32_t)start / 900) * 900;
  return s < now ? now : s;
}

// "" when planned, else the reason (time unknown, bad values)
String bathPlan(uint32_t a, uint32_t b, uint32_t c, float g, const char* who) {
  uint32_t now = nowEpoch();
  g = round(g * 2) / 2.0;
  if (!now) return "time unknown";
  if (b && !c) c = b + 48UL * 3600UL;
  if (b && !a) a = bathStartFor(b, g);
  if (!(a && a < b && b < c && b > now && c - b <= 72UL * 3600UL && g >= 26 && g <= 40)) return "bad values";
  bool was = bathOn;  // 5.4.0 : « Modifier » remplace le bain sans l'annuler (le spa garde son mode jusqu'à la mise en route)
  bath = {a < now ? now : a, b, c, g, 0};
  bathOn = true;
  bathSave();
  logAdd('W', String(who) + (was ? " : bain modifié, prêt à " : " : bain programmé, prêt à ") + String(g, 1) + " °C, mise en route " + String(bath.start) + ", fin " + String(c));
  return "";
}

// POST /api/bath?start=&at=&back=&goal=   (epochs, °C) — replaces the planned bath
void handleApiBathPost() {
  String r = bathPlan(strtoul(webserver.arg("start").c_str(), nullptr, 10), strtoul(webserver.arg("at").c_str(), nullptr, 10),
                      strtoul(webserver.arg("back").c_str(), nullptr, 10), webserver.arg("goal").toFloat(), "Page");
  sendApiResult(r.length() == 0, r.length() ? r : "ok");
}

// Cancel: before the start only removes it; after the start, back to Sleep at once. Returns none, cancelled, sleep.
String bathCancel(const char* who) {
  if (!bathOn) return "none";
  if (bath.phase == 0) { bathClear(String("annulé (") + who + ")"); return "cancelled"; }
  bath.back = nowEpoch();      // bathTick ends it (set point then Sleep) within 5 s
  bathSave();
  logAdd('W', String("Bain programmé : annulé pendant la chauffe (") + who + "), remise en veille");
  return "sleep";
}

// POST /api/bath/cancel — after the start, back to Sleep at once
void handleApiBathCancel() { sendApiResult(true, bathCancel("page")); }
