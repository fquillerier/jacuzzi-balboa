// Debug log, shown on the web page under "Journal (dépannage)".
// Line types:
//   R = received from the tub controller (display / status changes)
//   T = command sent by us (and its result)
//   P = button code seen from the physical panel
//   W = action requested from the web page
//   S = system (boot, WiFi, pin 5, watchdog)
//   E = error
//   M = note typed by the user in the log page
//
// Surviving restarts:
//  - The whole log lives in RAM that is not cleared on restart (__NOINIT_ATTR), so after a watchdog
//    restart, a crash, an update or a restart from the page, the lines from before are still there.
//  - That RAM is lost when the power is cut, so the newest lines (up to LOG_FLASH_BYTES) are also copied
//    to flash: every 10 minutes when something changed, at most every 5 minutes after an error, and
//    right before a planned restart. After a power cut the log starts from that copy.
// Each line keeps the restart number and, once the clock is known (internet time), the date and time.

#include <time.h>
#include <LittleFS.h>
#include <nvs.h>
#include <sys/time.h>

#define LOG_N 200
#define LOG_LEN 120
#define LOG_MAGIC 0x4A4C4F47UL
#define LOG_FLASH_BYTES 3900  // NVS strings are limited to 4000 bytes
#define LOG_FLASH_EVERY_MS 600000UL
#define LOG_FLASH_ERR_MS 300000UL
#define TZ_PARIS "CET-1CEST,M3.5.0,M10.5.0/3"  // France: CET/CEST with the EU summer time rules
#define CLOCK_VALID 1700000000UL  // any epoch before this means "clock not set yet"

struct LogLine {
  uint32_t seq;
  uint32_t ms;     // millis() in its own boot
  uint32_t epoch;  // unix time, 0 if the clock was not known yet
  uint16_t boot;   // restart number the line belongs to
  char type;
  char text[LOG_LEN];
};

__NOINIT_ATTR LogLine logBuf[LOG_N];
__NOINIT_ATTR uint32_t logSeq;    // sequence number of the newest line (0 = empty)
__NOINIT_ATTR uint32_t logMagic;  // LOG_MAGIC when the RAM above holds a valid log

uint16_t logBoot = 0;
uint32_t logFlashSeq = 0;         // newest line already copied to flash
unsigned long logFlashAt = 0;
bool logFlashUrgent = false;
bool clockFixed = false;

uint32_t nowEpoch() {
  time_t t = time(nullptr);
  return (uint32_t)t >= CLOCK_VALID ? (uint32_t)t : 0;
}

void logStore(char type, const char* text, uint32_t epoch, uint16_t boot, uint32_t ms) {
  logSeq++;
  LogLine& l = logBuf[logSeq % LOG_N];
  l.seq = logSeq;
  l.ms = ms;
  l.epoch = epoch;
  l.boot = boot;
  l.type = type;
  strlcpy(l.text, text, LOG_LEN);
}

// The online update task (core 0) also writes to the log: the ring buffer is protected by a spinlock,
// and only the main loop task writes to the telnet clients.
portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;
TaskHandle_t logLoopTask = NULL;

void logAdd(char type, const String& msg) {
  uint32_t ep = nowEpoch();
  portENTER_CRITICAL(&logMux);
  logStore(type, msg.c_str(), ep, logBoot, millis());
  portEXIT_CRITICAL(&logMux);
  if (type == 'E') logFlashUrgent = true;
  Serial.printf("[%c] %s\n", type, msg.c_str());
  if (xTaskGetCurrentTaskHandle() == logLoopTask && WiFi.status() == WL_CONNECTED) telnetSend(String(type) + " " + msg);
}

void logClear() {
  for (int i = 0; i < LOG_N; i++) logBuf[i].seq = 0;
}

// Flash copy (4.0.15): the whole ring, lines "epoch|boot|ms|type|text\n", oldest first, in a LittleFS file.
// Up to 4.0.14 it went to the settings memory (NVS, key "logbak", 3.9 KB). That memory is small (20 KB) and a
// 3.9 KB string must fit in one free page: once the other settings had grown, the write failed without a
// word, and the journal kept showing the copy from 28.11 after every power cut.
#define LOG_FILE "/journal.txt"
#define LOG_FILE_TMP "/journal.tmp"
bool logFsOk = false;
bool logSaveFailed = false;

bool logFsBegin() {
  if (!logFsOk) logFsOk = LittleFS.begin(true, "/littlefs", 4, "spiffs");
  return logFsOk;
}

void logSaveFlash() {
  if (logSeq == logFlashSeq) return;
  logFlashAt = millis();
  logFlashUrgent = false;
  bool ok = false;
  if (logFsBegin()) {
    File f = LittleFS.open(LOG_FILE_TMP, "w");
    if (f) {
      ok = true;
      uint32_t first = logSeq > LOG_N ? logSeq - LOG_N + 1 : 1;
      char head[48];
      for (uint32_t s = first; s <= logSeq && ok; s++) {
        LogLine& l = logBuf[s % LOG_N];
        if (l.seq != s) continue;
        int n = snprintf(head, sizeof(head), "%lu|%u|%lu|%c|", (unsigned long)l.epoch, (unsigned)l.boot, (unsigned long)l.ms, l.type);
        ok = f.write((const uint8_t*)head, n) == (size_t)n;
        size_t tl = strlen(l.text);
        if (ok) ok = f.write((const uint8_t*)l.text, tl) == tl && f.write('\n') == 1;
      }
      f.close();
      if (ok) {
        LittleFS.remove(LOG_FILE);
        ok = LittleFS.rename(LOG_FILE_TMP, LOG_FILE);
      }
    }
  }
  if (ok) {
    logFlashSeq = logSeq;
    if (logSaveFailed) { logSaveFailed = false; logAdd('S', "Journal : copie en mémoire flash rétablie"); }
  } else if (!logSaveFailed) {
    logSaveFailed = true;   // said once, not every 10 minutes
    logAdd('E', "Journal : copie en mémoire flash impossible");
  }
}

void logLoadLine(const String& line) {
  int a = line.indexOf('|'), b = line.indexOf('|', a + 1), c = line.indexOf('|', b + 1), d = line.indexOf('|', c + 1);
  if (a < 0 || b < 0 || c < 0 || d < 0 || d != c + 2) return;
  logStore(line[c + 1], line.substring(d + 1).c_str(), strtoul(line.substring(0, a).c_str(), NULL, 10),
           (uint16_t)line.substring(a + 1, b).toInt(), strtoul(line.substring(b + 1, c).c_str(), NULL, 10));
}

void logLoadFlash() {
  if (logFsBegin() && LittleFS.exists(LOG_FILE)) {
    File f = LittleFS.open(LOG_FILE, "r");
    while (f && f.available()) {
      String line = f.readStringUntil('\n');
      logLoadLine(line);
    }
    if (f) f.close();
  } else {
    // first start after the update: take the old copy from the settings memory once
    String in = prefs.getString("logbak", "");
    int pos = 0;
    while (pos < (int)in.length()) {
      int nl = in.indexOf('\n', pos);
      if (nl < 0) break;
      logLoadLine(in.substring(pos, nl));
      pos = nl + 1;
    }
  }
  if (prefs.isKey("logbak")) prefs.remove("logbak");   // frees about 4 KB of settings memory
}

// Called once at boot, before the first logAdd()
void logBegin(uint16_t boot, bool powerLoss) {
  logBoot = boot;
  logLoopTask = xTaskGetCurrentTaskHandle();
  bool ramOk = !powerLoss && logMagic == LOG_MAGIC && logSeq < 100000000UL;
  if (ramOk) {
    for (int i = 0; i < LOG_N; i++) logBuf[i].text[LOG_LEN - 1] = 0;  // never trust an unterminated string
  } else {
    logSeq = 0;
    logClear();
    logMagic = LOG_MAGIC;
    logLoadFlash();
  }
  logFlashSeq = logSeq;
  logFlashAt = millis();
}

// Internet time (falls back to the phone's clock, sent by the page)
void clockBegin() {
  configTzTime(TZ_PARIS, "pool.ntp.org", "time.google.com");
}

// Give lines written before the clock was known their real time
void clockFixLines() {
  if (clockFixed) return;   // checked first: this runs at every turn of the loop
  uint32_t ep = nowEpoch();
  if (ep == 0) return;
  clockFixed = true;
  uint32_t nowMs = millis();
  for (int i = 0; i < LOG_N; i++) {
    LogLine& l = logBuf[i];
    if (l.seq && l.boot == logBoot && l.epoch == 0 && l.ms <= nowMs) l.epoch = ep - (nowMs - l.ms) / 1000;
  }
}

void logTick() {
  clockFixLines();
  unsigned long now = millis();
  if (logSeq == logFlashSeq) return;
  if (now - logFlashAt >= LOG_FLASH_EVERY_MS || (logFlashUrgent && now - logFlashAt >= LOG_FLASH_ERR_MS)) {
    logSaveFlash();
  }
}

String logEscape(const char* s) {
  String out;
  for (; *s; s++) {
    char c = *s;
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if ((uint8_t)c < 0x20) {
      out += ' ';
    } else {
      out += c;
    }
  }
  return out;
}

// GET /api/log?since=<seq>
//  -> {"now": <ms>, "epoch": <unix or 0>, "boot": <n>, "seq": <newest>, "lines": [[seq, ms, epoch, boot, "T", "text"], ...]}
// Sent in pieces of about 2 KB: the whole log (up to ~30 KB) is never put in one block of memory, which on a
// module running for weeks is the kind of allocation that fails once the memory is fragmented.
void handleApiLog() {
  uint32_t since = webserver.hasArg("since") ? strtoul(webserver.arg("since").c_str(), NULL, 10) : 0;
  uint32_t last = logSeq;
  if (since > last) since = 0;
  uint32_t first = last > LOG_N ? last - LOG_N + 1 : 1;
  if (since + 1 > first) first = since + 1;
  webserver.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webserver.send(200, "application/json",
                 "{\"now\": " + String(millis()) + ", \"epoch\": " + String(nowEpoch()) + ", \"boot\": " + String(logBoot) +
                     ", \"seq\": " + String(last) + ", \"lines\": [");
  String chunk;
  chunk.reserve(2300);
  bool comma = false;
  for (uint32_t s = first; s <= last && s > 0; s++) {
    LogLine l;
    portENTER_CRITICAL(&logMux);   // the update task may be writing a line
    l = logBuf[s % LOG_N];
    portEXIT_CRITICAL(&logMux);
    if (l.seq != s) continue;
    l.text[LOG_LEN - 1] = 0;
    if (comma) chunk += ',';
    comma = true;
    chunk += '[';
    chunk += l.seq;
    chunk += ',';
    chunk += l.ms;
    chunk += ',';
    chunk += l.epoch;
    chunk += ',';
    chunk += l.boot;
    chunk += ",\"";
    chunk += l.type;
    chunk += "\",\"";
    chunk += logEscape(l.text);
    chunk += "\"]";
    if (chunk.length() > 2000) {
      webserver.sendContent(chunk);
      chunk = "";
    }
  }
  chunk += "]}";
  webserver.sendContent(chunk);
  webserver.sendContent("");
}

// POST /api/time?t=<unix> - the page sends the phone's clock when the module has no internet time
void handleApiTime() {
  uint32_t t = strtoul(webserver.arg("t").c_str(), NULL, 10);
  if (nowEpoch() == 0 && t >= CLOCK_VALID) {
    struct timeval tv = {(time_t)t, 0};
    settimeofday(&tv, nullptr);
    setenv("TZ", TZ_PARIS, 1);
    tzset();
    logAdd('S', "Heure réglée depuis le téléphone");
  }
  webserver.send(200, "application/json", "{\"ok\": true}");
}
