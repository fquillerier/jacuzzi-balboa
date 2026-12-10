// Temperature log: a circular file of fixed size in the flash file system (LittleFS on the "spiffs" partition).
//
// One record every 1 to 30 minutes (set from the page): time, water temperature, heating, mode, set point.
// 4096 records of 8 bytes (32 KB): 68 h at 1 min, 14 days at 5 min, 85 days at 30 min. When the file is
// full, the newest record replaces the oldest one. Each record carries its own time, so changing the
// interval keeps the older records.
//
// Flash wear: records wait in memory and are written by groups, every 30 min and before a planned restart
// (update, restart button): about 48 small writes a day. A power cut loses at most the last 30 minutes.
#include <LittleFS.h>

#define HF_PATH "/hist.bin"
#define HF_MAGIC 0x31545348UL   // "HST1"
#define HF_CAP 4096
#define HF_HDR 16
#define HF_FLUSH_S 1800UL
#define HF_PEND_MAX 64

struct HfRec {
  uint32_t t;    // epoch
  int16_t c;     // water temperature x10 (INT16_MIN: unknown)
  uint8_t f;     // bit 0 heating, bits 1-2 mode + 1 (0 unknown)
  uint8_t sp;    // set point x2 (0: unknown)
};

bool hfOk = false;
uint16_t hfHead = 0, hfCount = 0;
HfRec hfPend[HF_PEND_MAX];
uint8_t hfPendN = 0;
uint32_t hfLastSlot = 0, hfLastFlush = 0, hfFrom = 0;
uint8_t hfIv = 5;   // minutes between records
void hfRates();
float rateHeat = 0, rateCool = 0;     // °C/h, see hfRates
uint8_t rateHeatN = 0, rateCoolN = 0;
unsigned long ratesAt = 0;

bool hfWriteHdr(File& f) {
  uint8_t h[HF_HDR] = {0};
  uint32_t m = HF_MAGIC;
  uint16_t cap = HF_CAP;
  memcpy(h, &m, 4);
  memcpy(h + 4, &cap, 2);
  memcpy(h + 6, &hfHead, 2);
  memcpy(h + 8, &hfCount, 2);
  f.seek(0);
  return f.write(h, HF_HDR) == HF_HDR;
}

bool hfCreate() {
  File f = LittleFS.open(HF_PATH, "w");
  if (!f) return false;
  hfHead = hfCount = 0;
  hfWriteHdr(f);
  uint8_t z[256] = {0};
  for (size_t done = 0; done < (size_t)HF_CAP * sizeof(HfRec); done += sizeof(z)) f.write(z, sizeof(z));
  f.close();
  return true;
}

// time of the oldest record (for the page)
void hfReadFrom() {
  hfFrom = 0;
  if (!hfCount) return;
  File f = LittleFS.open(HF_PATH, "r");
  if (!f) return;
  uint16_t i = (hfHead + HF_CAP - hfCount) % HF_CAP;
  HfRec r;
  f.seek(HF_HDR + (size_t)i * sizeof(HfRec));
  if (f.read((uint8_t*)&r, sizeof(r)) == sizeof(r)) hfFrom = r.t;
  f.close();
}

void hfBegin() {
  hfIv = constrain(prefs.getUChar("hiv", 5), 1, 30);
  if (!LittleFS.begin(true, "/littlefs", 4, "spiffs")) {
    logAdd('E', "Fichier des températures : mémoire flash indisponible");
    return;
  }
  File f = LittleFS.open(HF_PATH, "r");
  bool good = false;
  if (f && f.size() == HF_HDR + (size_t)HF_CAP * sizeof(HfRec)) {
    uint8_t h[HF_HDR];
    if (f.read(h, HF_HDR) == HF_HDR) {
      uint32_t m;
      uint16_t cap;
      memcpy(&m, h, 4);
      memcpy(&cap, h + 4, 2);
      memcpy(&hfHead, h + 6, 2);
      memcpy(&hfCount, h + 8, 2);
      good = m == HF_MAGIC && cap == HF_CAP && hfHead < HF_CAP && hfCount <= HF_CAP;
    }
  }
  if (f) f.close();
  if (!good) good = hfCreate();
  hfOk = good;
  hfReadFrom();
  if (hfOk && hfCount) {   // last temperature recorded: shown (dated) until the spa shows it again
    File f2 = LittleFS.open(HF_PATH, "r");
    HfRec r;
    if (f2) {
      f2.seek(HF_HDR + (size_t)((hfHead + HF_CAP - 1) % HF_CAP) * sizeof(HfRec));
      if (f2.read((uint8_t*)&r, sizeof(r)) == sizeof(r) && r.c != INT16_MIN && r.t > tubTempAt) {
        tubTempLast = r.c / 10.0;
        tubTempAt = r.t;
      }
      f2.close();
    }
  }
  if (hfOk) logAdd('S', "Fichier des températures : " + String(hfCount) + " relevés, un toutes les " + String(hfIv) + " min");
}

// Last temperature known before the restart, from the newest of the three stores (24 h curve, 7-day curve,
// log file): shown dated by the page until the spa shows the temperature again (e.g. "----" in Sleep).
void tempSeedFromHistory() {
  if (histCount && histLastEpoch) {            // 24 h curve, one point every 5 min, newest first
    for (uint16_t back = 0; back < histCount; back++) {
      uint16_t k = (histHead + HIST_N - 1 - back) % HIST_N;
      if (histTemp[k] == HIST_GAP) continue;
      uint32_t at = histLastEpoch - back * (HIST_INTERVAL_MS / 1000);
      if (at > tubTempAt) { tubTempLast = histTemp[k] / 10.0; tubTempAt = at; }
      break;
    }
  }
  if (h7Slot) {                                // 7-day curve, one point per half hour
    for (int i = H7_N - 1; i >= 0; i--) {
      if (h7Temp[i] == INT16_MIN) continue;
      uint32_t at = (h7Slot - (H7_N - 1 - i)) * H7_SLOT_S + H7_SLOT_S - 60;
      if (at > tubTempAt) { tubTempLast = h7Temp[i] / 10.0; tubTempAt = at; }
      break;
    }
  }
  if (tubTempLast > 0) {
    char b[8];
    snprintf(b, sizeof(b), "%.1f", tubTempLast);
    logAdd('S', String("Dernière température connue : ") + b + " °C (affichée jusqu'à la prochaine mesure du spa)");
  }
}

void hfFlush() {
  if (!hfOk || !hfPendN) return;
  File f = LittleFS.open(HF_PATH, "r+");
  if (!f) return;
  for (uint8_t i = 0; i < hfPendN; i++) {
    f.seek(HF_HDR + (size_t)hfHead * sizeof(HfRec));
    f.write((const uint8_t*)&hfPend[i], sizeof(HfRec));
    hfHead = (hfHead + 1) % HF_CAP;
    if (hfCount < HF_CAP) hfCount++;
  }
  hfWriteHdr(f);
  f.close();
  hfPendN = 0;
  hfLastFlush = nowEpoch();
  hfReadFrom();
}

void hfTick() {
  if (!hfOk) return;
  if (!ratesAt ? millis() > 90000UL : millis() - ratesAt > 1800000UL) hfRates();   // 1.5 min after start, then every 30 min
  uint32_t now = nowEpoch();
  if (!now || tubTemp <= 0) return;
  uint32_t slot = now / (hfIv * 60UL);
  if (slot != hfLastSlot) {
    hfLastSlot = slot;
    if (hfPendN >= HF_PEND_MAX) hfFlush();
    HfRec& r = hfPend[hfPendN++];
    r.t = now;
    r.c = (int16_t)lround(tubTemp * 10);
    r.f = (heaterVal == 1 ? 1 : 0) | (uint8_t)(((modeIdx + 1) & 3) << 1);
    r.sp = tubTargetTemp > 0 ? (uint8_t)lround(tubTargetTemp * 2) : 0;
    if (!hfLastFlush) hfLastFlush = now;
  }
  if (hfPendN && (now - hfLastFlush >= HF_FLUSH_S || hfPendN >= 30)) hfFlush();
}

// Read the records oldest first, by blocks of 64 (512 bytes), without one seek per record
template <typename F>
void hfForEach(File& f, F fn) {
  static HfRec buf[64];
  uint16_t start = (hfHead + HF_CAP - hfCount) % HF_CAP;
  uint16_t left = hfCount, pos = start;
  while (left) {
    uint16_t run = min<uint16_t>(min<uint16_t>(left, 64), HF_CAP - pos);
    f.seek(HF_HDR + (size_t)pos * sizeof(HfRec));
    if (f.read((uint8_t*)buf, run * sizeof(HfRec)) != run * sizeof(HfRec)) return;
    for (uint16_t i = 0; i < run; i++) fn(buf[i]);
    left -= run;
    pos = (pos + run) % HF_CAP;
    yield();
  }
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
  File f = LittleFS.open(HF_PATH, "r");
  if (f) { hfForEach(f, feed); f.close(); }
  for (uint8_t i = 0; i < hfPendN; i++) feed(hfPend[i]);
  h.close();
  c.close();
  rateHeat = h.sumH > 0 ? h.sumD / h.sumH : 0;
  rateCool = c.sumH > 0 ? c.sumD / c.sumH : 0;
  rateHeatN = h.n;
  rateCoolN = c.n;
}

// GET /api/hist?h=48&max=600 -> records of the last h hours, at most max points (averaged by groups)
// {"iv":5,"cap":4096,"n":..,"from":..,"now":..,"fv":"..","diff":..,"t0":..,"p":[[dt,temp,heat,mode,sp],...]}
void handleApiHist() {
  uint32_t now = nowEpoch();
  uint32_t hours = constrain(webserver.arg("h").toInt(), 1, 24 * 90);
  int maxp = constrain(webserver.hasArg("max") ? webserver.arg("max").toInt() : 600, 50, 1500);
  uint32_t since = now > hours * 3600 ? now - hours * 3600 : 0;
  // count the records in range (file + records waiting in memory)
  File f = hfOk ? LittleFS.open(HF_PATH, "r") : File();
  uint32_t n = 0;
  uint32_t t0 = 0;
  if (f) hfForEach(f, [&](const HfRec& r) { if (r.t >= since && r.t <= now + 60) { if (!n) t0 = r.t; n++; } });
  for (uint8_t i = 0; i < hfPendN; i++) if (hfPend[i].t >= since) { if (!n) t0 = hfPend[i].t; n++; }
  uint32_t step = (n + maxp - 1) / maxp;
  if (step < 1) step = 1;

  webserver.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webserver.send(200, "application/json", "{\"iv\":" + String(hfIv) + ",\"cap\":" + String(HF_CAP) + ",\"n\":" +
                                               String(hfCount + hfPendN) + ",\"from\":" + String(hfFrom) + ",\"ok\":" +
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
    if (b.length() > 1000) { webserver.sendContent(b); b = ""; }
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
  if (f) {
    hfForEach(f, [&](const HfRec& r) { if (r.t >= since && r.t <= now + 60) add(r); });
    f.close();
  }
  for (uint8_t i = 0; i < hfPendN; i++) if (hfPend[i].t >= since) add(hfPend[i]);
  emit();
  b += "]}";
  webserver.sendContent(b);
  webserver.sendContent("");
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
      hfPendN = 0;
      hfCreate();
      hfFrom = 0;
      logAdd('W', "Fichier des températures effacé depuis la page");
    }
    sendApiResult(true, "ok");
    return;
  }
  webserver.send(200, "application/json", "{\"iv\":" + String(hfIv) + ",\"cap\":" + String(HF_CAP) + ",\"n\":" +
                                               String(hfCount + hfPendN) + ",\"from\":" + String(hfFrom) + ",\"ok\":" +
                                               String(hfOk ? 1 : 0) + ",\"kb\":" + String((HF_HDR + HF_CAP * 8) / 1024) + "}");
}
