// Web page, JSON status and HTTP API.
// The page itself lives in webui.h. Live updates go over the WebSocket on port 81;
// the page falls back to polling /api/status if the WebSocket is not available.

String jsonEscape(const String& s) {
  String out;
  out.reserve(s.length() + 4);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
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

extern char otaState[96];
extern uint8_t spyMode;
extern volatile int otaPct;
extern TaskHandle_t otaTask;
bool keyValid(const String& h);  // keys.h

#include <stdarg.h>

// Small JSON writer into a fixed buffer: no String, no heap allocation.
struct JsonBuf {
  char* p;
  size_t cap;
  size_t n = 0;
  JsonBuf(char* buf, size_t size) : p(buf), cap(size) { p[0] = 0; }
  void raw(const char* s) {
    while (*s && n + 1 < cap) p[n++] = *s++;
    p[n] = 0;
  }
  void fmt(const char* f, ...) {
    if (n + 1 >= cap) return;
    va_list a;
    va_start(a, f);
    int k = vsnprintf(p + n, cap - n, f, a);
    va_end(a);
    if (k > 0) n = (n + k < cap) ? n + k : cap - 1;
  }
  void key(const char* k) {   // ,"k":
    if (n && p[n - 1] != '{') raw(",");
    raw("\"");
    raw(k);
    raw("\":");
  }
  void str(const char* k, const char* v) {   // escaped string value
    key(k);
    raw("\"");
    for (; *v && n + 3 < cap; v++) {
      char c = *v;
      if (c == '"' || c == '\\') {
        p[n++] = '\\';
        p[n++] = c;
      } else {
        p[n++] = (uint8_t)c < 0x20 ? ' ' : c;
      }
    }
    p[n] = 0;
    raw("\"");
  }
  void num(const char* k, long v) { key(k); fmt("%ld", v); }
  void boolean(const char* k, bool v) { key(k); raw(v ? "true" : "false"); }
};

// Live status, sent over the WebSocket when it changes (and by /api/status). Only what changes while the
// module runs: the fixed information (version, network, restarts) is in /api/info.
#define STATUS_JSON_MAX 1100
size_t statusJson(char* out, size_t cap) {
  JsonBuf j(out, cap);
  j.raw("{\"type\":\"status\",\"data\":{");
  j.key("temp"); j.fmt("\"%.1f\"", tubTemp);
  if (tubTemp <= 0 && tubTempLast > 0) {   // not shown by the spa now: the last value read, and when
    j.key("tempLast"); j.fmt("%.1f", tubTempLast);
    j.num("tempAt", (long)tubTempAt);
  }
  j.num("ack", cmdAckCount);             // commands accepted, and the last echo (key tests)
  j.str("echo", haRaw3);
  j.key("target"); j.fmt("\"%.1f\"", tubTargetTemp);
  j.boolean("heater", heaterState);
  j.num("heat", heaterVal);
  j.boolean("standby", faMenu == MENU_STANDBY);
  j.boolean("light", lightState);
  j.num("pump1", pump1State);
  j.num("pump2", pump2State);
  j.num("p1l", pump1Lvl);
  j.num("p2l", pump2Lvl);
  j.num("p3", pump3Lvl);
  j.num("bl", blowerLvl);
  j.key("mode"); j.fmt("\"%d\"", modeIdx);
  j.str("state", state.c_str());
  j.str("time", timeString.c_str());
  j.num("spaM", ckSpaMin);        // spa clock read on its display (minutes of the day, -1 unknown)
  j.num("spaAt", (long)ckSpaAt);  // when it was read (epoch)
  j.num("spaD", ckSpaDiff == 9999 ? 0 : ckSpaDiff);
  j.num("timeToTemp", timeToTempMin());
  j.num("queue", sendBuffer.itemCount());
  j.boolean("panel", panelDetected);
  j.boolean("mqttOk", mqttEnabled && mqtt.isConnected());
  j.num("uptime", lastUptime);
  j.str("msg", panelMsg.c_str());
  // true while the display text was seen in the last 60 s (Balboa alternates error codes with the temperature)
  j.boolean("msgActive", panelMsgSeen && millis() - panelMsgSeen < 60000UL);
  j.num("p5", pin5Rate);
  j.str("ota", otaState);
  j.num("otaPct", otaPct);
  j.boolean("sniff", sniffOn);
  j.boolean("lfr", logFrames);
  j.boolean("filt", spaFilt);
  j.boolean("o3", spaO3);
  j.num("bS", bathOn ? (long)bath.start : 0);   // bath planned with "Prêt pour…" (bath.h)
  j.num("bA", bathOn ? (long)bath.at : 0);
  j.num("bB", bathOn ? (long)bath.back : 0);
  j.num("bG", bathOn ? lround(bath.goal * 10) : 0);
  j.num("bP", bathOn ? bath.phase : 0);
  j.num("vST", lround(vSleepT * 10));
  j.num("spy", spyMode);
  j.boolean("jet3", COMMAND_JET3.length() > 0);
  j.raw("}}");
  return j.n;
}

// Fixed information: read by the page once, and again after a reconnection (the module may have restarted)
String infoJson() {
  char b[400];
  JsonBuf j(b, sizeof(b));
  j.raw("{");
  j.str("fw", FW_VERSION);
  j.str("ip", WiFi.localIP().toString().c_str());
  j.str("mac", WiFi.macAddress().c_str());
  j.str("host", NET_NAME);
  j.str("boot", bootReason.c_str());
  j.num("boots", bootCount);
  j.boolean("mqtt", mqttEnabled);
  j.boolean("mqttTls", mqttTlsOn);
  j.raw("}");
  return String(b);
}

// GET /api/info
void handleApiInfo() {
  webserver.send(200, "application/json", infoJson());
}

// The page is stored gzip-compressed (about 3 times smaller, so about 3 times less time with the loop blocked
// while it is sent). The phone keeps it and only asks whether it changed (ETag): 304, nothing to send.
void handleRoot() {
  webserver.sendHeader("Cache-Control", "no-cache");
  webserver.sendHeader("ETag", INDEX_ETAG);
  if (webserver.header("If-None-Match") == INDEX_ETAG) {
    webserver.send(304);
    return;
  }
  webserver.sendHeader("Content-Encoding", "gzip");
  webserver.send_P(200, "text/html", (PGM_P)INDEX_HTML_GZ, sizeof(INDEX_HTML_GZ));
}

// The original minimal status page from the upstream project, kept for debugging
void handleRawStatus() {
 webserver.send(200, "text/html", "<html><head><title>Spa Status</title></head><body><script>var wsurl = 'ws://' + window.location.hostname + ':81'; var socket = new WebSocket(wsurl); socket.onmessage = function (event) { console.log(event.data);  var msg = JSON.parse(event.data); document.getElementById('mode').innerHTML = msg.data.mode; document.getElementById('state').innerHTML = msg.data.state; document.getElementById('temp').innerHTML = msg.data.temp; document.getElementById('heater').innerHTML = msg.data.heater; document.getElementById('date').innerHTML = new Date(); }</script>Mode:&nbsp;<span id=\"mode\">"+String(modeIdx)+"</span><br/>State:&nbsp;<span id=\"state\">"+state+"</span><br/>Temp:&nbsp;<span id=\"temp\">" + String(tubTemp,1) + "</span>C<br/>Heating:&nbsp;<span id=\"heater\">"+(heaterState ? "true" : "false")+"</span><br/>Last Update:&nbsp;<span id=\"date\"></span></body></html>");
}

// Raw command passthrough (hex string in the request body) - for debugging only
void handleSend() {

    if (webserver.hasArg("plain")== false){ //Check if body received
          webserver.send(400, "text/plain", "Body not received");
          return;
    }

    String message = webserver.arg("plain");
    message.trim();
    message.toLowerCase();
    if (!keyValid(message)) {   // 18 hex characters "fb06…": anything else used to overflow the 9-byte send buffer
      webserver.send(400, "text/plain", "Code invalide (18 caractères hexadécimaux fb06…)");
      return;
    }
    logAdd('W', "Page /send : " + message);
    if (!queueKey(message)) {
      webserver.send(503, "text/plain", "File de commandes pleine");
      return;
    }
    webserver.send(200, "text/plain", message);
}

void sendApiResult(bool ok, const String& msg) {
  if (!ok && msg == "nopanel") logAdd('W', "Commande refusée : signal de sélection non détecté");
  String j = "{\"ok\": " + String(ok ? "true" : "false") + ", \"msg\": \"" + jsonEscape(msg) + "\"}";
  webserver.send(ok ? 200 : 400, "application/json", j);
}

// Why a single key press can't be queued now ("" = it can). Same rule for the page and Home Assistant.
String cmdGuard() {
  if (kbProc || seqProc || otaTask) return "busy";   // a key sequence or an update is running
  if (!panelDetected) return "nopanel";
  if (sendBuffer.itemCount() >= SINGLE_CMD_QUEUE_MAX) return "busy";
  return "";
}

// GET /api/mem -> memory, to follow it over several days: free now, lowest since boot, largest block.
// Not in the status: these numbers change all the time and would make the status be resent continuously.
void handleApiMem() {
  webserver.send(200, "application/json", "{\"heap\": " + String(ESP.getFreeHeap()) + ", \"heapMin\": " +
                 String(ESP.getMinFreeHeap()) + ", \"heapBlock\": " + String(ESP.getMaxAllocHeap()) + "}");
}

// /api/status
void handleApiStatus() {
  char b[STATUS_JSON_MAX];
  size_t n = statusJson(b, sizeof(b));
  webserver.send(200, "application/json", b);
  (void)n;
}

// /api/cmd?a=up|down|light|jet1|jet2|jet3|aux|mode|time
// Each action is one simulated button press on the topside panel.
void handleApiCmd() {
  String a = webserver.arg("a");
  String why = cmdGuard();
  if (why.length()) {
    if (why == "busy" && sendBuffer.itemCount() >= SINGLE_CMD_QUEUE_MAX)
      logAdd('W', "Page : " + a + " refusé, la file contient " + String(sendBuffer.itemCount()) + " commandes");
    sendApiResult(false, why);
    return;
  }
  const String* code = nullptr;
  if (a == "up") code = &COMMAND_UP;
  else if (a == "down") code = &COMMAND_DOWN;
  else if (a == "light") code = &COMMAND_LIGHT;
  else if (a == "jet1") code = &COMMAND_JET1;
  else if (a == "jet2") code = &COMMAND_JET2;
  else if (a == "jet3") code = &COMMAND_JET3;
  else if (a == "aux") code = &COMMAND_AUX;
  else if (a == "mode") code = &COMMAND_CHANGE_MODE;
  else if (a == "time") code = &COMMAND_TIME;
  else if (a == "invert") code = &COMMAND_INVERT;
  if (!code) {
    sendApiResult(false, "unknown action");
    return;
  }
  if (code->length() == 0) {
    sendApiResult(false, "no code");
    return;
  }
  logAdd('W', "Page : bouton " + a);
  if (!queueKey(*code)) {
    sendApiResult(false, "busy");
    return;
  }
  sendApiResult(true, a);
}

// Change the set point (page and Home Assistant): "ok" or why it could not be done
String requestTarget(float t, const char* who) {
  if (faMenu == MENU_STANDBY) return "standby";       // the first key would only leave the Standby
  if (kbProc || seqProc || otaTask) return "busy";    // a key sequence is running (clock, filter read-out, sleep set-point)
  if (!panelDetected) return "nopanel";
  t = round(t * 2) / 2.0;
  if (t < 26 || t > 40) return "out of range";
  logAdd('W', String(who) + " : consigne " + String(t, 1) + " (actuelle " + String(tubTargetTemp, 1) + ")");
  return setTargetTemperature(t) ? "ok" : "target unknown";
}

// /api/target?t=37.5   (0.5 degree steps, 26-40 C)
void handleApiTarget() {
  if (!webserver.hasArg("t")) {
    sendApiResult(false, "missing t");
    return;
  }
  float t = round(webserver.arg("t").toFloat() * 2) / 2.0;
  String r = requestTarget(t, "Page");
  if (r == "ok") {
    sendApiResult(true, "target " + String(t, 1));
  } else {
    sendApiResult(false, r);
  }
}

String requestModeV(int m, const char* who);  // veille.h: same, plus the sleep set-point rule

// Switch the heating mode by simulating Mode → Cool × n → Mode.
// Returns "ok", "no change" or why it could not be done (used by the page and the scheduler).
String requestMode(int m, const char* who) {
  if (!panelDetected) return "nopanel";
  if (m < 0 || m > 2) return "bad mode";
  if (otaTask || kbProc) return "busy";
  if (faMenu == MENU_STANDBY) return "standby";   // the first key would only leave the Standby
  int currentIndex = modeIdx;
  if (currentIndex < 0) return "mode unknown";
  if (currentIndex == m) return "no change";
  if (!sendBuffer.isEmpty()) return "busy";   // wait for the previous commands to finish
  logAdd('W', String(who) + " : mode " + String(currentIndex) + " -> " + String(m));
  queueKey(COMMAND_CHANGE_MODE);
  setOption(currentIndex, m, 3, COMMAND_DOWN);
  queueKey(COMMAND_CHANGE_MODE);
  return "ok";
}

// /api/mode?m=0|1|2   (Standard / Economy / Sleep)
void handleApiMode() {
  if (!webserver.hasArg("m")) {
    sendApiResult(false, "bad mode");
    return;
  }
  int m = webserver.arg("m").toInt();
  String r = requestModeV(m, "Page");
  if (r == "ok") {
    sendApiResult(true, "mode " + String(m));
  } else if (r == "no change") {
    sendApiResult(true, r);
  } else {
    sendApiResult(false, r);
  }
}

// POST /api/wifireset - forget the saved WiFi and restart into the setup hotspot
void handleApiWifiReset() {
  sendApiResult(true, "restarting");
  delay(500);
  WiFiManager wm;
  wm.resetSettings();
  restartWith("changement de réseau Wi-Fi depuis la page");
}

// POST /api/restart
void handleApiRestart() {
  sendApiResult(true, "restarting");
  delay(500);
  restartWith("redémarrage depuis la page");
}

// POST /api/queue/clear - drop every command still waiting
void handleApiQueueClear() {
  int n = queueClear();
  logAdd('W', "Page : file vidée (" + String(n) + " commandes)");
  sendApiResult(true, String(n));
}

// POST /api/log/clear
void handleApiLogClear() {
  logClear();
  logAdd('W', "Journal vidé");
  sendApiResult(true, "cleared");
}

// POST /api/log/note  (form field t) - a note typed by the user, e.g. "appui sur Jets 3 au clavier"
void handleApiLogNote() {
  String t = webserver.arg("t");
  t.trim();
  if (t.length() == 0) {
    sendApiResult(false, "empty");
    return;
  }
  logAdd('M', t.substring(0, 100));
  sendApiResult(true, "ok");
}

// POST /api/log/sniff?on=1|0 - log button codes from the physical panel
void handleApiSniff() {
  sniffOn = webserver.arg("on") == "1";
  logAdd('S', sniffOn ? "Capture des touches du clavier : activée" : "Capture des touches du clavier : arrêtée");
  sendApiResult(true, sniffOn ? "on" : "off");
}

// POST /api/log/frames?on=1 - also log the spa status frames (R lines); kept across restarts
void handleApiLogFrames() {
  logFrames = webserver.arg("on") == "1";
  prefs.putBool("logfr", logFrames);
  logAdd('S', logFrames ? "Trames du spa dans le journal : activées" : "Trames du spa dans le journal : arrêtées");
  sendApiResult(true, logFrames ? "on" : "off");
}

// POST /api/sendhex?h=fb0603450e0006f9xx - send one raw 9-byte button frame (testing codes seen from the panel)
void handleApiSendHex() {
  String h = webserver.arg("h");
  h.trim();
  h.toLowerCase();
  bool ok = h.length() == 18 && h.startsWith("fb06");
  for (size_t i = 0; ok && i < h.length(); i++) ok = isxdigit((unsigned char)h[i]);
  if (!ok) {
    sendApiResult(false, "bad code");
    return;
  }
  String why = cmdGuard();
  if (why.length()) {
    sendApiResult(false, why);
    return;
  }
  logAdd('W', "Page : test du code " + h);
  sendApiResult(queueKey(h), h);
}

// ---------------------------------------------------------------------------
// Page settings shared by every phone: header title, function names, which
// functions are shown. Stored on the ESP32 (NVS) so all phones see the same page.
// The cfg blob is JSON written by the page; the firmware only stores it.
// ---------------------------------------------------------------------------
#define UI_TITLE_MAX_BYTES 120
#define UI_CFG_MAX_BYTES 1500

String uiTitle() {
  String t = prefs.getString("uiTitle", "");
  return t.length() > 0 ? t : String("Spa");
}

String configJson() {
  String cfg = prefs.getString("uiCfg", "");
  return "{\"title\": \"" + jsonEscape(uiTitle()) + "\", \"cfg\": \"" + jsonEscape(cfg) + "\"}";
}

// GET /api/config
void handleApiConfigGet() {
  webserver.send(200, "application/json", configJson());
}

// POST /api/config  (form fields: title, cfg)
void handleApiConfigPost() {
  String title = webserver.arg("title");
  title.trim();
  String cfg = webserver.arg("cfg");
  if (title.length() == 0 || title.length() > UI_TITLE_MAX_BYTES) {
    sendApiResult(false, "bad title");
    return;
  }
  if (cfg.length() > UI_CFG_MAX_BYTES || (cfg.length() > 0 && cfg[0] != '{')) {
    sendApiResult(false, "bad cfg");
    return;
  }
  prefs.putString("uiTitle", title);
  prefs.putString("uiCfg", cfg);
  sendApiResult(true, "saved");
}

// GET /api/mqtt -> broker settings (the password itself is never sent back)
void handleApiMqttGet() {
  String j = "{\"host\": \"" + jsonEscape(String(mqttHost)) + "\", \"port\": \"" + jsonEscape(String(mqttPort)) +
             "\", \"user\": \"" + jsonEscape(String(mqttUser)) + "\", \"passSet\": " + String(strlen(mqttPass) > 0 ? "true" : "false") + "}";
  webserver.send(200, "application/json", j);
}

// POST /api/mqtt  (form fields: host, port, user, pass, keep=1 to keep the saved password)
// Saves the settings and restarts the module. Empty host = MQTT off.
void handleApiMqttPost() {
  String host = webserver.arg("host"); host.trim();
  String port = webserver.arg("port"); port.trim();
  String user = webserver.arg("user"); user.trim();
  String pass = webserver.arg("pass");
  bool keep = webserver.arg("keep") == "1";
  long p = port.length() ? port.toInt() : 1883;
  if (host.length() >= sizeof(mqttHost) || user.length() >= sizeof(mqttUser) || pass.length() >= sizeof(mqttPass)) {
    sendApiResult(false, "trop long"); return;
  }
  if (host.indexOf(' ') >= 0 || host.indexOf("://") >= 0) { sendApiResult(false, "serveur : nom seul, sans http:// ni espace"); return; }
  if (p < 1 || p > 65535) { sendApiResult(false, "port invalide"); return; }
  prefs.putString("mqttHost", host);
  prefs.putString("mqttPort", String(p));
  prefs.putString("mqttUser", user);
  if (!keep) prefs.putString("mqttPass", pass);
  sendApiResult(true, "saved");
  delay(500);
  restartWith(host.length() ? "réglages MQTT modifiés depuis la page" : "MQTT désactivé depuis la page");
}

// ---------------------------------------------------------------------------
// Home-screen icon: web app manifest (uses the custom title) and PNG icons
// ---------------------------------------------------------------------------
void handleManifest() {
  String t = jsonEscape(uiTitle());
  String j = "{\"name\": \"" + t + "\", \"short_name\": \"" + t + "\", \"start_url\": \"/\", \"scope\": \"/\", "
             "\"display\": \"standalone\", \"background_color\": \"#f4f6f5\", \"theme_color\": \"#0f6b5f\", "
             "\"icons\": [{\"src\": \"/icon-192.png\", \"sizes\": \"192x192\", \"type\": \"image/png\"}, "
             "{\"src\": \"/icon-512.png\", \"sizes\": \"512x512\", \"type\": \"image/png\"}]}";
  webserver.send(200, "application/manifest+json", j);
}

void sendIcon(const uint8_t* data, size_t len) {
  webserver.sendHeader("Cache-Control", "max-age=604800");
  webserver.send_P(200, "image/png", (PGM_P)data, len);
}
void handleIcon180() { sendIcon(ICON_180_PNG, sizeof(ICON_180_PNG)); }
void handleIcon192() { sendIcon(ICON_192_PNG, sizeof(ICON_192_PNG)); }
void handleIcon512() { sendIcon(ICON_512_PNG, sizeof(ICON_512_PNG)); }

// ---------------------------------------------------------------------------
// 7-day history: one point per half hour (mean of the 5-minute samples, share of time spent heating),
// aligned on the Internet clock and saved in flash at each point (48 writes of 1 KB a day: the NVS spreads
// them over its pages, far below the wear limit), so it survives a restart.
// ---------------------------------------------------------------------------
String histExtra();
#define H7_N 336
#define H7_SLOT_S 1800UL

int16_t h7Temp[H7_N];        // degrees C x10, HIST_GAP when no reading
uint8_t h7Heat[H7_N];        // % of the half hour spent heating
uint32_t h7Slot = 0;         // slot number (epoch / 1800) of the newest point, 0 = none
uint32_t h7CurSlot = 0;      // slot being accumulated
int32_t h7Sum = 0;
uint16_t h7Cnt = 0, h7HeatCnt = 0, h7All = 0;

void hist7Save() {
  Preferences p;
  if (!p.begin("hist7", false)) return;
  p.putBytes("t", h7Temp, sizeof(h7Temp));
  p.putBytes("h", h7Heat, sizeof(h7Heat));
  p.putUInt("slot", h7Slot);
  p.end();
}

void hist7Load() {
  for (int i = 0; i < H7_N; i++) { h7Temp[i] = INT16_MIN; h7Heat[i] = 0; }
  Preferences p;
  if (!p.begin("hist7", true)) return;
  if (p.getBytesLength("t") == sizeof(h7Temp) && p.getBytesLength("h") == sizeof(h7Heat)) {
    p.getBytes("t", h7Temp, sizeof(h7Temp));
    p.getBytes("h", h7Heat, sizeof(h7Heat));
    h7Slot = p.getUInt("slot", 0);
  }
  p.end();
}

// close the half hour being accumulated: store it at its place, with gaps for the half hours without data
void hist7Close() {
  if (!h7CurSlot || !h7All) return;
  int16_t t = h7Cnt ? (int16_t)(h7Sum / (int32_t)h7Cnt) : INT16_MIN;
  uint8_t h = (uint8_t)(100U * h7HeatCnt / h7All);
  if (h7Slot && h7CurSlot > h7Slot) {
    uint32_t gap = h7CurSlot - h7Slot;
    if (gap > H7_N) gap = H7_N;
    for (uint32_t g = 1; g < gap; g++) {   // shift in empty points
      memmove(h7Temp, h7Temp + 1, sizeof(int16_t) * (H7_N - 1));
      memmove(h7Heat, h7Heat + 1, H7_N - 1);
      h7Temp[H7_N - 1] = INT16_MIN;
      h7Heat[H7_N - 1] = 0;
    }
  } else if (h7Slot && h7CurSlot <= h7Slot) {
    return;   // clock went back: ignore
  }
  memmove(h7Temp, h7Temp + 1, sizeof(int16_t) * (H7_N - 1));
  memmove(h7Heat, h7Heat + 1, H7_N - 1);
  h7Temp[H7_N - 1] = t;
  h7Heat[H7_N - 1] = h;
  h7Slot = h7CurSlot;
  hist7Save();
}

void hist7Add(double temp, bool heating) {
  uint32_t now = nowEpoch();
  if (!now) return;   // needs the Internet time
  uint32_t slot = now / H7_SLOT_S;
  if (slot != h7CurSlot) {
    hist7Close();
    h7CurSlot = slot;
    h7Sum = 0;
    h7Cnt = h7HeatCnt = h7All = 0;
  }
  h7All++;
  if (heating) h7HeatCnt++;
  if (temp > 0) {
    h7Sum += (int32_t)lround(temp * 10);
    h7Cnt++;
  }
}

// ---------------------------------------------------------------------------
// Water temperature history: one sample every 5 minutes, last 24 hours, in RAM
// (lost on restart - writing it to flash every 5 minutes would wear the flash).
// ---------------------------------------------------------------------------
#define HIST_N 288
#define HIST_INTERVAL_MS 300000UL
#define HIST_GAP INT16_MIN

int16_t histTemp[HIST_N];   // degrees C x10, HIST_GAP when no reading
uint8_t histHeat[HIST_N];   // 1 when the heater was on
uint16_t histCount = 0;
uint16_t histHead = 0;      // next slot to write
unsigned long histLast = 0;
uint32_t histLastEpoch = 0;    // Internet time of the newest sample (0: unknown)
bool histPending = false;      // history reloaded from flash: fill the time spent off before adding samples

// The 24 h history is also kept in flash: saved every half hour and before a planned restart (update,
// restart button), reloaded at start-up. The time spent off becomes a gap in the curve.
void hist24Save() {
  if (!histCount || !histLastEpoch) return;
  Preferences p;
  if (!p.begin("hist24", false)) return;
  p.putBytes("t", histTemp, sizeof(histTemp));
  p.putBytes("h", histHeat, sizeof(histHeat));
  p.putUShort("n", histCount);
  p.putUShort("hd", histHead);
  p.putUInt("at", histLastEpoch);
  p.end();
}

void hist24Load() {
  Preferences p;
  if (!p.begin("hist24", true)) return;
  if (p.getBytesLength("t") == sizeof(histTemp) && p.getBytesLength("h") == sizeof(histHeat)) {
    p.getBytes("t", histTemp, sizeof(histTemp));
    p.getBytes("h", histHeat, sizeof(histHeat));
    histCount = min<uint16_t>(p.getUShort("n", 0), HIST_N);
    histHead = p.getUShort("hd", 0) % HIST_N;
    histLastEpoch = p.getUInt("at", 0);
    histPending = histCount && histLastEpoch;
    if (!histPending) histCount = 0;
  }
  p.end();
}

void histPush(int16_t t, uint8_t h) {
  histTemp[histHead] = t;
  histHeat[histHead] = h;
  histHead = (histHead + 1) % HIST_N;
  if (histCount < HIST_N) histCount++;
}

void historyTick() {
  unsigned long now = millis();
  if (histPending) {
    uint32_t e = nowEpoch();
    if (!e || tubTemp <= 0) return;   // wait for the Internet time and a first reading
    histPending = false;
    if (e < histLastEpoch || e - histLastEpoch >= HIST_N * (HIST_INTERVAL_MS / 1000)) {
      histCount = 0;                   // too old (or clock gone back): start again
    } else {
      uint32_t gaps = (e - histLastEpoch) / (HIST_INTERVAL_MS / 1000);
      for (uint32_t g = 1; g < gaps; g++) histPush(HIST_GAP, 0);
    }
  } else if (histCount == 0) {
    if (tubTemp <= 0) return;  // start with the first real reading
  } else if (now - histLast < HIST_INTERVAL_MS) {
    return;
  }
  histLast = now;
  histLastEpoch = nowEpoch();
  histPush(tubTemp > 0 ? (int16_t)lround(tubTemp * 10) : HIST_GAP, heaterState ? 1 : 0);
  hist7Add(tubTemp, heaterVal == 1);
  static uint32_t savedSlot = 0;
  if (histLastEpoch && histLastEpoch / 1800 != savedSlot) {   // every half hour
    savedSlot = histLastEpoch / 1800;
    hist24Save();
  }
}

// GET /api/history -> {"interval": 300, "age": <s since newest>, "t": [oldest..newest], "h": "0101.."}
void handleApiHistory() {
  String t;
  String h;
  t.reserve(histCount * 5 + 8);
  h.reserve(histCount + 2);
  uint16_t start = (histHead + HIST_N - histCount) % HIST_N;
  for (uint16_t i = 0; i < histCount; i++) {
    uint16_t k = (start + i) % HIST_N;
    if (i) t += ',';
    if (histTemp[k] == HIST_GAP) {
      t += "null";
    } else {
      t += String(histTemp[k] / 10.0, 1);
    }
    h += histHeat[k] ? '1' : '0';
  }
  unsigned long age = histCount ? (millis() - histLast) / 1000 : 0;
  if (histCount && histLastEpoch && nowEpoch() >= histLastEpoch) age = nowEpoch() - histLastEpoch;
  String j = "{\"interval\": " + String(HIST_INTERVAL_MS / 1000) + ", \"age\": " + String(age) +
             ", \"t\": [" + t + "], \"h\": \"" + h + "\"" + histExtra() + "}";
  webserver.send(200, "application/json", j);
}

// filtration cycles read on the spa, and spa clock offset, to draw them on the chart
String histExtra() {
  String f = String(fvals[1]) + "," + fvals[2] + "," + fvals[3] + "," + fvals[4];
  return ", \"now\": " + String(nowEpoch()) + ", \"fv\": \"" + f + "\", \"diff\": " + String(ckSpaDiff == 9999 ? 0 : ckSpaDiff);
}

// GET /api/history7 -> {"interval": 1800, "end": <epoch of the newest point>, "t": [...], "h": [% heating...]}
void handleApiHistory7() {
  webserver.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webserver.send(200, "application/json", "{\"interval\": 1800, \"end\": " + String(h7Slot * H7_SLOT_S) + histExtra() + ", \"t\": [");
  String b;
  b.reserve(1200);
  int first = 0;
  while (first < H7_N && h7Temp[first] == INT16_MIN) first++;
  for (int i = first; i < H7_N; i++) {
    if (i > first) b += ',';
    if (h7Temp[i] == INT16_MIN) b += "null";
    else b += String(h7Temp[i] / 10.0, 1);
    if (b.length() > 1000) { webserver.sendContent(b); b = ""; }
  }
  b += "], \"h\": [";
  for (int i = first; i < H7_N; i++) {
    if (i > first) b += ',';
    b += String(h7Heat[i]);
    if (b.length() > 1000) { webserver.sendContent(b); b = ""; }
  }
  b += "]}";
  webserver.sendContent(b);
  webserver.sendContent("");
}

void webSocketEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length) {

  switch (type) {
    case WStype_DISCONNECTED:
      Serial.printf("[%u] Disconnected!\n", num);
      break;
    case WStype_CONNECTED:
      {
        IPAddress ip = webSocket.remoteIP(num);
        Serial.printf("[%u] Connected from %d.%d.%d.%d url: %s\n", num, ip[0], ip[1], ip[2], ip[3], payload);

        // send the current status to the new client
        char b[STATUS_JSON_MAX];
        size_t n = statusJson(b, sizeof(b));
        webSocket.sendTXT(num, b, n);
      }
      break;
    case WStype_TEXT:
    case WStype_BIN:
    case WStype_ERROR:
    case WStype_FRAGMENT_TEXT_START:
    case WStype_FRAGMENT_BIN_START:
    case WStype_FRAGMENT:
    case WStype_FRAGMENT_FIN:
      break;
  }

}
