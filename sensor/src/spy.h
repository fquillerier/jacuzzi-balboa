// Bus spy ("espion"): records the raw frames seen on the RS485 bus.
//
//  mode 1 "simple"  : a frame is recorded only when it differs from the previous frame of the same kind
//                    (state frames of the other panels: compared copy by copy, see spyPos)
//  mode 2 "avancé"  : every frame is recorded
//
// The frames go into a small ring buffer in RAM (allocated only while the spy is on, never written to flash).
// When it is full the oldest frames are overwritten. The web page polls /api/spy, keeps the whole history
// on the phone and saves it to a file: the ESP32 itself only holds the last few seconds / minutes.
//
// Our own slot (pin 5 low) is recorded from handleMessage(). The other panels' slots are read here,
// split into frames by their first byte (FA = 23 bytes, AE = 16, FB = 9).

void notePanelButton(const uint8_t* p, const char* where);  // defined in sensor.cpp

#define SPY_FRAME_MAX 23
#define SPY_CAP 300           // frames kept in the module: about 5 s in advanced mode (60 frames/s); the page polls every 0.7 s
#define SPY_SIG_N 16          // how many "kinds" of frame the simple mode remembers

struct SpyFrame {
  uint32_t seq;
  uint32_t ms;
  uint8_t flags;              // bit0: 1 = our slot (pin 5 low), 0 = another panel's slot
  uint8_t len;
  uint8_t d[SPY_FRAME_MAX];
};

uint8_t spyMode = 0;          // 0 off, 1 simple, 2 advanced
SpyFrame* spyBuf = nullptr;
uint16_t spyCap = 0;
uint32_t spySeq = 0;          // seq of the next frame to record (= total recorded since start)
uint32_t spySeen = 0;         // frames seen (recorded or not)
uint32_t spySeenLastSec = 0;
uint16_t spyRate = 0;         // frames seen per second
unsigned long spyRateAt = 0;
unsigned long spyStartMs = 0;

// last frame of each kind, for the simple mode
struct SpySig {
  uint8_t used;
  uint8_t ours;               // 1 = our slot, 0 = another panel's, 2..4 = state frame of another panel, by copy (spyPos + 1)
  uint8_t len;
  uint8_t d[SPY_FRAME_MAX];
};
SpySig spySigs[SPY_SIG_N];
uint8_t spySigNext = 0;

// framer for the other panels' slots
uint8_t spyRx[SPY_FRAME_MAX];
uint8_t spyRxLen = 0;
uint8_t spyRxWant = 0;
uint32_t spyEdgesSeen = 0;

// The board sends its state (FA) once per panel port in each round, and the copies can differ for good: with pumps 2
// and 3 running, one copy has byte 11 = 04 and the others 00 (22/12/2026). Compared with each other, they would fill
// the buffer in simple mode, so each copy is compared with the same copy of the previous round.
uint8_t spyPos = 0;           // state frames read since our last turn (1..3)
uint8_t spyLastFa[SPY_FRAME_MAX];
unsigned long spyLastFaAt = 0;

uint8_t spyFrameLen(uint8_t first) { return glFrameLen(first); }

// how many leading bytes identify the "kind" of a frame (simple mode compares frames of the same kind)
uint8_t spyKindLen(const uint8_t* d, uint8_t len) {
  if (d[0] == 0xAE) return len >= 3 ? 3 : len;   // ae 0d 01 / 02 / 03 are different messages
  if (d[0] == 0xFB) return len >= 5 ? 5 : len;   // fb 06 + panel address
  return len >= 2 ? 2 : len;                     // fa 14
}

bool spyDiffers(const uint8_t* d, uint8_t len, uint8_t ours) {
  uint8_t k = spyKindLen(d, len);
  for (int i = 0; i < SPY_SIG_N; i++) {
    SpySig& s = spySigs[i];
    if (!s.used || s.ours != ours || s.len != len || memcmp(s.d, d, k) != 0) continue;
    if (memcmp(s.d, d, len) == 0) return false;   // same as the previous frame of this kind
    memcpy(s.d, d, len);
    return true;
  }
  SpySig& s = spySigs[spySigNext];                // first frame of a new kind
  spySigNext = (spySigNext + 1) % SPY_SIG_N;
  s.used = 1;
  s.ours = ours;
  s.len = len;
  memcpy(s.d, d, len);
  return true;
}

bool spyIsNew(const uint8_t* d, uint8_t len, uint8_t ours) {
  bool copy = !ours && d[0] == 0xFA && len == SPY_FRAME_MAX;
  if (!spyDiffers(d, len, copy ? spyPos + 1 : ours)) return false;
  if (!copy) return true;
  // a change seen in all the copies is recorded once
  if (spyLastFaAt && millis() - spyLastFaAt < 200 && memcmp(spyLastFa, d, len) == 0) return false;
  memcpy(spyLastFa, d, len);
  spyLastFaAt = millis() | 1;
  return true;
}

void spyForget() {
  memset(spySigs, 0, sizeof(spySigs));
  spyLastFaAt = 0;
}

void spyTickRate() {
  unsigned long now = millis();
  if (now - spyRateAt >= 1000) {
    spyRate = (uint16_t)min<uint32_t>(spySeen - spySeenLastSec, 65535);
    spySeenLastSec = spySeen;
    spyRateAt = now;
  }
}

// Keep this cheap: it runs right in the bus loop.
void spyRecord(const uint8_t* d, uint8_t len, uint8_t ours) {
  if (!spyMode || !spyBuf || len == 0) return;
  if (len > SPY_FRAME_MAX) len = SPY_FRAME_MAX;
  spySeen++;
  spyTickRate();  // trames vues par seconde (affichées par l'Espion), recalculé une fois par seconde
  if (spyMode == 1 && !spyIsNew(d, len, ours)) return;
  SpyFrame& f = spyBuf[spySeq % spyCap];
  f.seq = spySeq++;
  f.ms = millis();
  f.flags = ours ? 1 : 0;
  f.len = len;
  memcpy(f.d, d, len);
}

// Read the bus while another panel is being served (pin 5 high). Also feeds the button capture.
void spyRead() {
  // the RX buffer is cleared at every falling edge of pin 5: a frame in progress is lost
  uint32_t e = pin5Edges;
  if (e != spyEdgesSeen) {
    spyEdgesSeen = e;
    spyRxLen = 0;
    spyPos = 0;
  }
  int guard = 64;
  while (tub.available() > 0 && guard-- > 0) {
    uint8_t b = tub.read();
    if (spyRxLen == 0) {
      spyRxWant = spyFrameLen(b);
      if (!spyRxWant) continue;                   // not a frame start: skip
    }
    spyRx[spyRxLen++] = b;
    if (spyRxLen == 2) {
      // second byte must match the frame type (fa 14 / ae 0d / fb 06), else we were out of step
      uint8_t ok2 = spyRx[0] == 0xFA ? 0x14 : (spyRx[0] == 0xAE ? 0x0D : 0x06);
      if (b != ok2) {
        spyRxWant = spyFrameLen(b);
        if (spyRxWant) {
          spyRx[0] = b;
          spyRxLen = 1;
        } else {
          spyRxLen = 0;
        }
        continue;
      }
    }
    if (spyRxLen == spyRxWant) {
      if (spyRx[0] == 0xFA && spyPos < 3) spyPos++;
      spyRecord(spyRx, spyRxLen, 0);
      if (sniffOn && spyRx[0] == 0xFB) notePanelButton(spyRx, "bus");
      spyRxLen = 0;
    }
  }
}

bool spySetMode(uint8_t m) {
  if (m > 2) return false;
  if (m == 0) {
    if (spyBuf) free(spyBuf);
    spyBuf = nullptr;
    spyCap = 0;
    spyMode = 0;
    logAdd('S', "Espion arrêté");
    return true;
  }
  if (!spyBuf) {
    // 11 KB. 90 KB must stay free: the page and Wi-Fi take up to 82 KB at times (log of 2026-12-22: 135 KB free,
    // minimum 53 KB without the spy; it went down to 11 KB with the former 54 KB buffer).
    const size_t need = SPY_CAP * sizeof(SpyFrame);
    if (socle::memoireLibre() >= need + 49000) spyBuf = (SpyFrame*)malloc(need);
    if (spyBuf) spyCap = SPY_CAP;
    if (!spyBuf) {
      logAdd('E', "Espion : pas assez de mémoire libre");
      return false;
    }
    spySeq = 0;
    spySeen = 0;
    spySeenLastSec = 0;
    spyRateAt = millis();
    spyStartMs = millis();
    spyRxLen = 0;
    spyForget();
  } else if (m == 1 && spyMode != 1) {
    spyForget();         // simple mode starts from a clean slate
  }
  spyMode = m;
  logAdd('S', String("Espion ") + (m == 1 ? "simple" : "avancé") + " activé (" + String(spyCap) + " trames en mémoire)");
  return true;
}

void spyClear() {
  if (!spyBuf) return;
  spySeq = 0;
  spySeen = 0;
  spySeenLastSec = 0;
  spyForget();
}

// POST /api/spy/mode?m=0|1|2
void handleApiSpyMode() {
  long m = webserver.arg("m").toInt();
  bool ok = spySetMode((uint8_t)m);
  sendApiResult(ok, ok ? String(spyCap) : String("no memory"));
}

// POST /api/spy/clear
void handleApiSpyClear() {
  spyClear();
  sendApiResult(true, "ok");
}

// GET /api/spy?since=<seq>&max=<n>
// -> {"mode":1,"cap":300,"seq":<next>,"first":<oldest kept>,"rate":<frames/s>,"seen":<total seen>,
//     "start":<ms when started>,"now":<ms>,"heap":<free bytes>,"frames":[[seq,ms,ours,"hex"],...]}
void handleApiSpy() {
  uint32_t first = spySeq > spyCap ? spySeq - spyCap : 0;
  uint32_t since = webserver.hasArg("since") ? (uint32_t)webserver.arg("since").toInt() : first;
  if (since < first) since = first;
  if (since > spySeq) since = spySeq;
  long mx = webserver.hasArg("max") ? webserver.arg("max").toInt() : 400;
  if (mx < 1) mx = 1;
  if (mx > 600) mx = 600;
  uint32_t end = spySeq;
  if (end - since > (uint32_t)mx) end = since + mx;

  String head = "{\"mode\":" + String(spyMode) + ",\"cap\":" + String(spyCap) + ",\"seq\":" + String(end) +
                ",\"last\":" + String(spySeq) + ",\"first\":" + String(first) + ",\"rate\":" + String(spyRate) +
                ",\"seen\":" + String(spySeen) + ",\"start\":" + String(spyStartMs) + ",\"now\":" + String(millis()) +
                ",\"heap\":" + String(socle::memoireLibre()) + ",\"frames\":[";
  webserver.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webserver.send(200, "application/json", head);

  static const char hx[] = "0123456789abcdef";
  String chunk;
  chunk.reserve(2200);
  for (uint32_t s = since; spyBuf && s < end; s++) {
    const SpyFrame& f = spyBuf[s % spyCap];
    if (s != since) chunk += ',';
    chunk += '[';
    chunk += String(f.seq);
    chunk += ',';
    chunk += String(f.ms);
    chunk += ',';
    chunk += String(f.flags & 1);
    chunk += ",\"";
    for (uint8_t i = 0; i < f.len; i++) {
      chunk += hx[f.d[i] >> 4];
      chunk += hx[f.d[i] & 0xF];
    }
    chunk += "\"]";
    if (chunk.length() > 2000) {
      socle::web().morceau(chunk);
      chunk = "";
    }
  }
  chunk += "]}";
  socle::web().morceau(chunk);
  socle::web().morceau("");
}
