// Temperature log: since 5.1.0 the common history of the socle (socle::Historique, file /historique.bin),
// the only history of the module: the 24 h and 7-day curves are computed from it (the two NVS copies are gone).
//
// One record every 1 to 30 minutes (set from the page): time, water temperature, heating, mode, set point.
// 4096 records of 8 bytes (32 KB): 68 h at 1 min, 14 days at 5 min, 85 days at 30 min. When the file is
// full, the newest record replaces the oldest one. The socle writes the waiting records every 30 min and
// before a planned restart, and keeps them waiting (64 at most) when the flash refuses a write.
//
// First start in 5.1.0: the records of the former file (/hist.bin, 4.x) are copied, then it is removed.
#include <LittleFS.h>
#include <Socle.h>

#define HF_PATH "/historique.bin"
#define HF_OLD_PATH "/hist.bin"
#define HF_OLD_MAGIC 0x31545348UL   // "HST1"
#define HF_CAP 4096
#define HF_VERSION 1

struct HfRec {
  uint32_t t;    // epoch
  int16_t c;     // water temperature x10 (INT16_MIN: unknown)
  uint8_t f;     // bit 0 heating, bits 1-2 mode + 1 (0 unknown)
  uint8_t sp;    // set point x2 (0: unknown)
};

socle::Historique hfHist;
socle::StockageFichier hfStock(HF_PATH);
bool hfOk = false;
uint32_t hfLastSlot = 0;
uint8_t hfIv = 5;   // minutes between records
void hfRates();
float rateHeat = 0, rateCool = 0;     // °C/h, see hfRates
unsigned long ratesAt = 0;

// 5.9.0 : ce que « Prêt pour… » tire de l'historique (vitesses et dernière température), gardé à part : en mode
// production, le module n'enregistre plus d'historique (Home Assistant le fait), et le calcul continue avec ceci.
struct HfMemo {
  float heat, cool;
  uint32_t tempAt;
  float temp;
};
void hfMemo() {
  HfMemo m = {rateHeat, rateCool, tubTempAt, (float)tubTempLast}, avant = {};
  prefs.getBytes("memoT", &avant, sizeof(avant));
  if (memcmp(&m, &avant, sizeof(m)) != 0) prefs.putBytes("memoT", &m, sizeof(m));
}
void hfMemoLire() {
  HfMemo m;
  if (prefs.getBytes("memoT", &m, sizeof(m)) != sizeof(m)) return;
  rateHeat = m.heat;
  rateCool = m.cool;
  tubTempAt = m.tempAt;
  tubTempLast = m.temp;
}

// Records oldest first, from 'since' (records waiting in memory included)
template <typename F>
void hfForEach(uint32_t since, F fn) {
  if (!hfOk) return;
  hfHist.parcourir(since, [&](const uint8_t* p) {
    HfRec r;
    memcpy(&r, p, sizeof(r));
    fn(r);
  });
}

// time of the oldest record (for the page)
uint32_t hfFrom() {
  uint32_t from = 0;
  hfForEach(0, [&](const HfRec& r) { if (!from) from = r.t; });
  return from;
}

// 4.x file: 16-byte header (magic, capacity, head, count), then the records. 5.3.1: copied in one pass into a new
// file in the socle format (20-byte header "HST2", then the records oldest first), with one file open each side.
// 5.1.0 to 5.3.0 added them one by one through the history: one file write per record, 10 to 20 minutes at the
// first start, page unreachable meanwhile.
bool hfImportOld() {
  File f = LittleFS.open(HF_OLD_PATH, "r");
  if (!f) return false;
  uint8_t h[16];
  uint32_t m = 0;
  uint16_t cap = 0, head = 0, n = 0;
  if (f.read(h, 16) == 16) {
    memcpy(&m, h, 4);
    memcpy(&cap, h + 4, 2);
    memcpy(&head, h + 6, 2);
    memcpy(&n, h + 8, 2);
  }
  bool good = m == HF_OLD_MAGIC && cap && head < cap && n <= cap && f.size() == 16 + (size_t)cap * sizeof(HfRec);
  uint32_t copied = 0;
  if (good) {
    if (n > HF_CAP) n = HF_CAP;
    File o = LittleFS.open(HF_PATH, "w");
    if (!o) { f.close(); return false; }
    struct { uint32_t magie; uint16_t version, taille; uint32_t capacite, tete, nombre; } e = {0x32545348UL, HF_VERSION, (uint16_t)sizeof(HfRec), HF_CAP, (uint32_t)n % HF_CAP, n};
    o.write((const uint8_t*)&e, sizeof(e));
    static HfRec buf[64];
    uint16_t pos = (head + cap - n) % cap, left = n;
    while (left) {
      uint16_t run = min<uint16_t>(min<uint16_t>(left, 64), cap - pos);
      f.seek(16 + (size_t)pos * sizeof(HfRec));
      if (f.read((uint8_t*)buf, run * sizeof(HfRec)) != run * sizeof(HfRec)) break;
      o.write((const uint8_t*)buf, run * sizeof(HfRec));
      copied += run;
      left -= run;
      pos = (pos + run) % cap;
      yield();
    }
    memset(buf, 0, sizeof(buf));   // the rest of the file, at its final size
    for (uint32_t r = n; r < HF_CAP; r += 64) o.write((const uint8_t*)buf, min<uint32_t>(64, HF_CAP - r) * sizeof(HfRec));
    o.close();
  }
  f.close();
  LittleFS.remove(HF_OLD_PATH);
  if (good) logAdd('S', "Historique 4.x repris : " + String(copied) + " relevés");
  return good;
}

void hfBegin() {
  hfMemoLire();
  hfIv = constrain(prefs.getUChar("hiv", 5), 1, 30);
  if (socle::noyau().production()) return;   // les relevés déjà en flash restent, pour le retour au mode complet
  // the 4.x file is converted before the history opens the new one (LittleFS mounted here for it)
  if (LittleFS.begin(true) && LittleFS.exists(HF_OLD_PATH)) hfImportOld();
  hfOk = socle::historiqueFlash(hfHist, hfStock, sizeof(HfRec), HF_CAP, HF_VERSION);
  if (!hfOk) return;
  {   // the 24 h and 7-day copies kept in the NVS by 4.x and 5.0.0
    Preferences p;
    if (p.begin("hist7", false)) { p.clear(); p.end(); }
    if (p.begin("hist24", false)) { p.clear(); p.end(); }
  }
  // last temperature recorded: shown (dated) until the spa shows it again (e.g. "----" in Sleep)
  HfRec last = {0, INT16_MIN, 0, 0};
  unsigned n = 0;
  hfForEach(0, [&](const HfRec& r) { n++; if (r.c != INT16_MIN) last = r; });
  if (last.t > tubTempAt) {
    tubTempLast = last.c / 10.0;
    tubTempAt = last.t;
  }
  if (tubTempAt) {
    char b[8];
    snprintf(b, sizeof(b), "%.1f", tubTempLast);
    logAdd('S', String("Dernière température connue : ") + b + " °C (affichée jusqu'à la prochaine mesure du spa)");
  }
  // 5.5.3 : même ligne de démarrage que les radiateurs (nombre de relevés en flash)
  logAdd('S', "Historique : " + String(n) + " relevés en flash, un toutes les " + String(hfIv) + " min");
}

HfRec hfReleve(uint32_t now) {
  HfRec r;
  r.t = now;
  r.c = (int16_t)lround(tubTemp * 10);
  r.f = (heaterVal == 1 ? 1 : 0) | (uint8_t)(((modeIdx + 1) & 3) << 1);
  r.sp = tubTargetTemp > 0 ? (uint8_t)lround(tubTargetTemp * 2) : 0;
  return r;
}

void hfFlush() {
  if (hfOk) hfHist.ecrire();
}

void hfTickProduction();

void hfTick() {
  if (socle::noyau().production()) { hfTickProduction(); return; }
  if (!hfOk) return;
  if (!ratesAt ? millis() > 90000UL : millis() - ratesAt > 1800000UL) hfRates();   // 1.5 min after start, then every 30 min
  uint32_t now = nowEpoch();
  if (!now || tubTemp <= 0) return;
  uint32_t slot = now / (hfIv * 60UL);
  if (slot == hfLastSlot) return;
  hfLastSlot = slot;
  HfRec r = hfReleve(now);
  hfHist.ajouter(&r);
}

// Curve of 'n' points of 'slotS' seconds computed from the history (GET /api/history and /api/history7):
// mean temperature (x10, INT16_MIN: none) and share of the records with the heater on (%). With records
// further apart than a point, the last value is carried over, so the curve has no false gaps.
struct HfCurve {
  int16_t* t;
  uint8_t* h;
  uint16_t n;
  uint32_t end;   // start time of the newest point
};
bool hfCurve(HfCurve& cv, uint32_t slotS, uint32_t endT) {
  uint16_t n = cv.n;
  int32_t* sum = (int32_t*)calloc(n, sizeof(int32_t));
  uint16_t* cnt = (uint16_t*)calloc(n, sizeof(uint16_t));
  uint16_t* all = (uint16_t*)calloc(n, sizeof(uint16_t));
  uint16_t* heat = (uint16_t*)calloc(n, sizeof(uint16_t));
  if (!sum || !cnt || !all || !heat) { free(sum); free(cnt); free(all); free(heat); return false; }
  cv.end = endT / slotS * slotS;
  uint32_t first = cv.end - (uint32_t)(n - 1) * slotS;
  hfForEach(first, [&](const HfRec& r) {
    if (r.t < first || r.t >= cv.end + slotS) return;
    uint16_t k = (r.t - first) / slotS;
    all[k]++;
    if (r.f & 1) heat[k]++;
    if (r.c != INT16_MIN) { sum[k] += r.c; cnt[k]++; }
  });
  uint16_t carry = hfIv * 60UL > slotS ? (hfIv * 60UL + slotS - 1) / slotS - 1 : 0, left = 0;
  for (uint16_t k = 0; k < n; k++) {
    if (cnt[k]) {
      cv.t[k] = (int16_t)(sum[k] / cnt[k]);
      cv.h[k] = (uint8_t)(100U * heat[k] / all[k]);
      left = carry;
    } else if (left && k) {
      cv.t[k] = cv.t[k - 1];
      cv.h[k] = cv.h[k - 1];
      left--;
    } else {
      cv.t[k] = INT16_MIN;
      cv.h[k] = 0;
    }
  }
  free(sum); free(cnt); free(all); free(heat);
  return true;
}

// 4.1.0: heating and cooling rates (°C/h) from the last 7 days of the file, the same rule as the page had:
// heating = runs with the heater on of at least 40 min that gain more than 0.2 °C; cooling = runs without
// heating of at least 2 h. Used to plan a bath from Home Assistant and shown to it. 0 = not measured yet.

struct HfRun {
  bool want;
  uint32_t minS;
  bool open = false;
  HfRec a, last;
  double sumD = 0, sumH = 0;
  uint8_t n = 0;
  void close() {
    if (open && last.t - a.t >= minS) {
      double d = want ? (last.c - a.c) / 10.0 : (a.c - last.c) / 10.0;
      if ((want && d > 0.2) || (!want && d >= 0)) { sumD += d; sumH += (last.t - a.t) / 3600.0; n++; }
    }
    open = false;
  }
  void add(const HfRec& r, uint32_t gap) {
    bool match = (r.f & 1) == (want ? 1 : 0);
    if (match && open && r.t - last.t < gap) { last = r; return; }
    close();
    if (match) { open = true; a = last = r; }
  }
};

void hfRates() {
  ratesAt = millis();
  uint32_t now = nowEpoch();
  if (!hfOk || !now) return;
  uint32_t since = now > 168UL * 3600 ? now - 168UL * 3600 : 0, gap = max<uint32_t>(hfIv * 60UL * 3, 1800);
  HfRun h, c;
  h.want = true; h.minS = 2400;
  c.want = false; c.minS = 7200;
  auto feed = [&](const HfRec& r) {
    if (r.t < since || r.t > now + 60 || r.c == INT16_MIN) return;
    h.add(r, gap);
    c.add(r, gap);
  };
  hfForEach(since, feed);
  h.close();
  c.close();
  if (h.sumH > 0) rateHeat = h.sumD / h.sumH;   // sinon la dernière vitesse connue
  if (c.sumH > 0) rateCool = c.sumD / c.sumH;
}

// Mode production : un relevé toutes les 5 min, gardé seulement le temps d'une montée ou d'une descente. Chaque période
// mesurée corrige la vitesse d'un quart, pour suivre la saison sans qu'une seule mesure ne la fausse.
void hfTickProduction() {
  static HfRun h, c;
  static unsigned long memoAt = 0;
  uint32_t now = nowEpoch();
  if (!now || tubTemp <= 0 || now / 300 == hfLastSlot) return;
  hfLastSlot = now / 300;
  h.want = true; h.minS = 2400;
  c.want = false; c.minS = 7200;
  HfRec r = hfReleve(now);
  h.add(r, 1800);
  c.add(r, 1800);
  auto corriger = [](HfRun& run, float& vitesse) {
    if (!run.n) return false;
    float v = run.sumD / run.sumH;
    vitesse = vitesse > 0 ? vitesse + (v - vitesse) / 4 : v;
    run.sumD = run.sumH = run.n = 0;
    return true;
  };
  bool change = corriger(h, rateHeat);
  change |= corriger(c, rateCool);
  if (change || !memoAt || millis() - memoAt > 1800000UL) {
    memoAt = millis();
    hfMemo();
  }
}

// GET /api/hist?h=48&max=600 -> records of the last h hours, at most max points (averaged by groups)
// {"iv":5,"cap":4096,"n":..,"from":..,"now":..,"fv":"..","diff":..,"t0":..,"p":[[dt,temp,heat,mode,sp],...]}
void handleApiHist() {
  uint32_t now = nowEpoch();
  uint32_t hours = constrain(webserver.arg("h").toInt(), 1, 24 * 90);
  int maxp = constrain(webserver.hasArg("max") ? webserver.arg("max").toInt() : 600, 50, 1500);
  uint32_t since = now > hours * 3600 ? now - hours * 3600 : 0;
  // count the records in range (file + records waiting in memory)
  uint32_t n = 0;
  uint32_t t0 = 0, from = 0;
  hfForEach(0, [&](const HfRec& r) {
    if (!from) from = r.t;
    if (r.t >= since && r.t <= now + 60) { if (!n) t0 = r.t; n++; }
  });
  uint32_t step = (n + maxp - 1) / maxp;
  if (step < 1) step = 1;

  webserver.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webserver.send(200, "application/json", "{\"iv\":" + String(hfIv) + ",\"cap\":" + String(HF_CAP) + ",\"n\":" +
                                               String(hfOk ? hfHist.nombre() : 0) + ",\"from\":" + String(from) + ",\"ok\":" +
                                               String(hfOk ? 1 : 0) + histExtra() + ",\"t0\":" + String(t0) + ",\"p\":[");
  String b;
  b.reserve(1100);
  bool first = true;
  // group of 'step' records: mean time and temperature, heating if any, last mode and set point
  uint32_t gN = 0, gTsum = 0, gCnt = 0;
  int32_t gC = 0;
  uint8_t gHeat = 0, gMode = 0, gSp = 0;
  auto emit = [&]() {
    if (!gN) return;
    if (!first) b += ',';
    first = false;
    b += '[' + String(gTsum / gN) + ',' + (gCnt ? String(gC / (int32_t)gCnt / 10.0, 1) : String("null")) + ',' +
         String(gHeat) + ',' + String(gMode) + ',' + String(gSp / 2.0, 1) + ']';
    gN = gTsum = gCnt = 0;
    gC = 0;
    gHeat = 0;
    if (b.length() > 1000) { socle::web().morceau(b); b = ""; }
  };
  auto add = [&](const HfRec& x) {
    gTsum += x.t - t0;
    gN++;
    if (x.c != INT16_MIN) { gC += x.c; gCnt++; }
    if (x.f & 1) gHeat = 1;
    gMode = (x.f >> 1) & 3;
    gSp = x.sp;
    if (gN >= step) emit();
  };
  hfForEach(since, [&](const HfRec& r) { if (r.t <= now + 60) add(r); });
  emit();
  b += "]}";
  socle::web().morceau(b);
  socle::web().morceau("");
}

// GET/POST /api/hist/cfg?iv=1..30   (POST /api/hist/cfg?clear=1 empties the file)
void handleApiHistCfg() {
  if (webserver.method() == HTTP_POST) {
    if (webserver.hasArg("iv")) {
      int v = webserver.arg("iv").toInt();
      if (v < 1 || v > 30) { sendApiResult(false, "bad iv"); return; }
      hfFlush();
      hfIv = v;
      hfLastSlot = 0;
      prefs.putUChar("hiv", hfIv);
      logAdd('W', "Relevé des températures : toutes les " + String(hfIv) + " min (le fichier garde environ " +
                      String((uint32_t)HF_CAP * hfIv / 60) + " h)");
    }
    if (webserver.arg("clear") == "1" && hfOk) {
      hfStock.vider(0);   // empty file: reopened as a new history (the waiting records are dropped)
      hfOk = hfHist.ouvrir(&hfStock, sizeof(HfRec), HF_CAP, HF_VERSION);
      logAdd('W', "Fichier des températures effacé depuis la page");
    }
    sendApiResult(true, "ok");
    return;
  }
  webserver.send(200, "application/json", "{\"iv\":" + String(hfIv) + ",\"cap\":" + String(HF_CAP) + ",\"n\":" +
                                               String(hfOk ? hfHist.nombre() : 0) + ",\"from\":" + String(hfFrom()) + ",\"ok\":" +
                                               String(hfOk ? 1 : 0) + ",\"kb\":" +
                                               String(socle::Historique::tailleFichier(sizeof(HfRec), HF_CAP) / 1024) + "}");
}

// Send a curve as JSON: "t": [temperatures oldest first, null for none], then 'heat' as given by fh
template <typename FH>
void hfSendCurve(const String& head, HfCurve& cv, FH fh) {
  uint16_t first = 0;
  while (first < cv.n && cv.t[first] == INT16_MIN) first++;   // no leading gaps
  webserver.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webserver.send(200, "application/json", head + ", \"t\": [");
  String b;
  b.reserve(1200);
  for (uint16_t i = first; i < cv.n; i++) {
    if (i > first) b += ',';
    if (cv.t[i] == INT16_MIN) b += "null";
    else b += String(cv.t[i] / 10.0, 1);
    if (b.length() > 1000) { socle::web().morceau(b); b = ""; }
  }
  b += "], \"h\": ";
  fh(b, first);
  b += "}";
  socle::web().morceau(b);
  socle::web().morceau("");
}

// GET /api/history -> {"interval": 300, "age": <s since the newest point>, "t": [...], "h": "0101.."} (last 24 h)
void handleApiHistory() {
  static int16_t t[288];
  static uint8_t h[288];
  HfCurve cv = {t, h, 288, 0};
  uint32_t now = nowEpoch();
  if (!now || !hfCurve(cv, 300, now)) cv.n = 0;
  String head = "{\"interval\": 300, \"age\": " + String(cv.n ? now - cv.end : 0) + histExtra();
  hfSendCurve(head, cv, [&](String& b, uint16_t first) {
    b += '"';
    for (uint16_t i = first; i < cv.n; i++) b += h[i] ? '1' : '0';
    b += '"';
  });
}

// GET /api/history7 -> {"interval": 1800, "end": <epoch of the newest point>, "t": [...], "h": [% heating...]}
void handleApiHistory7() {
  static int16_t t[336];
  static uint8_t h[336];
  HfCurve cv = {t, h, 336, 0};
  uint32_t now = nowEpoch();
  if (!now || !hfCurve(cv, 1800, now)) cv.n = 0;
  String head = "{\"interval\": 1800, \"end\": " + String(cv.end) + histExtra();
  hfSendCurve(head, cv, [&](String& b, uint16_t first) {
    b += '[';
    for (uint16_t i = first; i < cv.n; i++) {
      if (i > first) b += ',';
      b += String(h[i]);
      if (b.length() > 1000) { socle::web().morceau(b); b = ""; }
    }
    b += ']';
  });
}
