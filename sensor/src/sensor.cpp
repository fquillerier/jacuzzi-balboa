// Spa Balboa GL/EL controller on an ESP32: reads the RS485 bus as an extra topside panel, sends button presses,
// serves the web page (port 80, WebSocket 81) and, optionally, Home Assistant over MQTT.
//
// Tasks:
//  - Arduino loop (core 1): the bus (time-critical), the web page, the schedules. Owns all the spa state.
//  - rxFlush (core 1, top priority): clears the RX buffer at each falling edge of the panel-select signal.
//  - MQTTUpdate (core 1, only when MQTT is set): the only task that touches the MQTT / Home Assistant objects.
//    It reads a snapshot of the state (haSnap) and passes Home Assistant commands to the loop (haCmdQ).
//  - otaOnline (core 0, only during an online update).

#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiAP.h>
#include <esp_task_wdt.h>
#include <nvs.h>
#include <esp_system.h>
#include <driver/uart.h>
#include <freertos/queue.h>
#include <ArduinoHA.h>
#include <WebSocketsServer.h>
#include <WiFiUdp.h>
#include <WebOTA.h>
#include <WiFiManager.h>  // https://github.com/tzapu/WiFiManager
#include <Preferences.h>

#include "glframe.h"

// ************************************************************************************************
// Start of config
// ************************************************************************************************

#define WDT_TIMEOUT 30

// Generic ESP32 DevKit boards don't define the on-board LED; it is GPIO2 on most of them
#ifndef LED_BUILTIN
#define LED_BUILTIN 2
#endif

#define FW_VERSION "4.2.0"

// Name of the setup hotspot shown on the phone on first start (or when the saved WiFi is not reachable)
#define SETUP_AP_NAME "Jacuzzi-Setup"
// Seconds the setup hotspot stays up before the ESP restarts and tries the saved WiFi again
#define SETUP_PORTAL_TIMEOUT 300
// mDNS name: the page is reachable at http://jacuzzi.local
#define MDNS_NAME "jacuzzi"
// Name given to the box (DHCP), shown in its list of connected devices: letters, digits and hyphens only
#define NET_NAME "Jacuzzi-Spa-Balboa"

// MQTT / Home Assistant is optional. Leave the broker empty in the setup page to disable it.
Preferences prefs;
char mqttHost[64] = "";
char mqttPort[6] = "1883";
char mqttUser[33] = "";
char mqttPass[65] = "";
bool mqttEnabled = false;

byte mac[] = {0x00, 0x10, 0xFA, 0x6E, 0x38, 0x4A};  // Leave this value, unless you own multiple hot tubs

// Perform measurements or read nameplate values on your tub to define the power [kW]
// for each device in order to calculate tub power usage
const float POWER_HEATER = 2.8;
const float POWER_PUMP1_LOW = 0.31;
const float POWER_PUMP1_HIGH = 1.3;
const float POWER_PUMP2_LOW = 0.3;
const float POWER_PUMP2_HIGH = 0.6;

// Tweak for your tub - would be nice to auto-learn in the future to allow for outside temp etc
const int MINUTES_PER_DEGC = 45;

#define DELAY_TIME_DEFAULT 20
int delayTime = DELAY_TIME_DEFAULT;

#define tub Serial2
#define tubUART UART_NUM_2
#define RX_PIN 19
#define TX_PIN 23
#define RTS_PIN_DEF 22    // RS485 direction control, only for a MAX485 board (unused with an auto-direction module)
#define PIN_5_PIN_DEF 18  // "pin 5" (netmindz numbering) = panel select = Molex circuit 2 of the panel connector

// Uncomment if you have dual-speed pump
// #define PUMP1_DUAL_SPEED
// #define PUMP2_DUAL_SPEED
// #define AUX_DUAL_SPEED

// #define USE_FAHRENHEIT

// ************************************************************************************************
// End of config
// ************************************************************************************************

#include "constants.h"

#include "mqttclient.h"

// MQTT connection: plain (port 1883, local broker) or encrypted with TLS (port 8883,
// online broker such as HiveMQ Cloud). The choice is made at start-up from the port.
WiFiClient mqttPlain;
WiFiClientSecure mqttTls;
SwitchClient mqttNet;
bool mqttTlsOn = false;

HADevice device(mac, sizeof(mac));
HAMqtt mqtt(mqttNet, device, 32);
// 4.1.0: everything the page shows is published, so a Home Assistant dashboard can replace it.
// Object ids "spa_…" give stable entity ids (sensor.spa_temperature…) for the spa card (ha-test spa-carte).
HASensorNumber temp("temp", HANumber::PrecisionP1);                  // water temperature (last reading)
HASensorNumber targetTemp("targetTemp", HANumber::PrecisionP1);      // set point
HASensorNumber timeToTemp("timeToTemp");
HASensorNumber tubpower("tubpower", HANumber::PrecisionP1);
HASensor currentState("status", HASensor::JsonAttributesFeature);    // state in French, attributes: code, menu
HASensor haDisplay("display");                                       // last non-temperature text (error codes)
HASensor haLastRead("lastRead");                                     // timestamp of the last water reading
HASensor haBath("bath", HASensor::JsonAttributesFeature);            // planned bath + rates + command topic
HASensor haFilt("filtCycles", HASensor::JsonAttributesFeature);      // filter cycles and spa clock
HASensor haModule("module", HASensor::JsonAttributesFeature);        // firmware, network, memory, update
HABinarySensor heater("heater");
HABinarySensor haFiltOn("filtration");
HABinarySensor haO3("ozone");
HABinarySensor haTempRead("tempRead");                               // the spa shows the water temperature now
HABinarySensor haBusy("busy");                                       // keys or a sequence still running
HASelect tubMode("mode");
HASelect pump1("pump1");
HASelect pump2("pump2");
HASelect aux("aux");
HASwitch light("light");
HANumber haSleepT("sleepT", HANumber::PrecisionP1);                  // frost-protection set point (vSleepT)
HAButton btnFinish("finish");
HAButton btnFlip("flip");
HAButton btnBathCancel("bathCancel");

// Not really HVAC device, but only way to get controls to set
HAHVAC hvac("temp", HAHVAC::TargetTemperatureFeature);

#define MAX_SRV_CLIENTS 2
WiFiServer server(23);
WiFiClient serverClients[MAX_SRV_CLIENTS];

WebSocketsServer webSocket = WebSocketsServer(81);
WebServer webserver(80);

int pump1State = 0;
int pump2State = 0;
boolean heaterState = false;
uint8_t heaterVal = 0;  // byte 7 high nibble: 0 off, 1 heating, 2 checking the water temperature (pump runs, heater off)
boolean lightState = false;
float tubpowerCalc = 0;
double tubTemp = -1;
// Last non-temperature text shown on the panel display (error codes like OHH, dr, SnA)
String panelMsg = "";
unsigned long panelMsgSeen = 0;
double tubTargetTemp = -1;
String state = "unknown";
bool commandPending;

GlCmdQueue<30> sendBuffer;  // button frames waiting for our turn on the bus
unsigned long msgStartTime;
unsigned long timeSinceMsgStart;
int cmdTimeUs = 0;           // timeSinceMsgStart of the last accepted command (Home Assistant "Command Time")

uint32_t lastUptime = 0;
String timeString = "";
boolean panelDetected = false;
const unsigned long readBytesTimeout = 2500;  // Timeout in microseconds (2.5 ms)

// ---- command queue safety and watchdogs ----
// A command the controller never acknowledges used to be resent forever, and while the queue was not
// empty the page was not served at all, so the module looked frozen. Now:
#define CMD_TIMEOUT_MS 10000UL        // drop the queue if the first command gets no answer in 10 s
#define WEB_SLICE_MS 1000UL           // serve the page at least once a second, even while sending
#define WEB_WATCHDOG_MS 60000UL       // restart if the page was not served for 60 s
#define WIFI_WATCHDOG_MS 300000UL     // restart if WiFi stays down for 5 minutes
#define SINGLE_CMD_QUEUE_MAX 5        // page buttons are refused while this many commands wait
#define WS_STATUS_MS 250UL            // the WebSocket status is rebuilt (and sent if it changed) at most this often
unsigned long headSince = 0;          // when the current first command started waiting
uint16_t headTries = 0;               // how many times it was sent
unsigned long lastWebServe = 0;
volatile uint32_t pin5Edges = 0;      // panel-select pulses, counted by the interrupt
TaskHandle_t rxFlushTask = NULL;      // woken by the pin 5 interrupt, clears the RX buffer
uint32_t pin5Rate = 0;                // pulses per second, measured every 5 s
bool sniffOn = false;                 // log button codes sent by the physical panel
bool logFrames = false;               // log the spa status frames (R lines); off by default since 4.0.1
String bootReason = "";
uint32_t bootCount = 0;
// Current mode (0 Standard, 1 Economy, 2 Sleep, -1 not known yet). Kept here because the Home Assistant
// select only remembers its state while MQTT is connected, so without MQTT the mode was always -1.
int modeIdx = -1;
int pump1Lvl = 0;                     // 0 off, 1 low, 2 high, as reported by the controller
int pump2Lvl = 0;
uint32_t badStartBytes = 0;           // serial noise counters, summarised in the log once a minute
uint32_t readTimeouts = 0;
// Last FA status frame, for the procedures that walk through the panel menus (spaclock.h)
uint8_t faBuf[GL_FA_LEN] = {0};       // the whole frame
uint8_t faMenu = 0xFF;                // byte 9: MENU_IDLE, MENU_MODE, MENU_SET_TEMP, MENU_STANDBY… (0xFF: none seen yet)
int spaHour = -1;                     // spa clock from bytes 14-15 (-1: not set / not seen yet)
int spaMin = -1;
unsigned long faAt = 0;               // millis() of the last FA frame
uint32_t cmdAckCount = 0;             // commands acknowledged by the controller since boot
bool kbProc = false;                  // a key sequence (clock setting, filter read-out) is running
bool seqProc = false;                 // a mode + set-point sequence is running (veille.h)
struct Bath {                        // bath planned with "Prêt pour…" (bath.h)
  uint32_t start, at, back;
  float goal;
  uint8_t phase;                     // 0 planned, 1 started
};
Bath bath = {0, 0, 0, 0, 0};
bool bathOn = false;
extern float vSleepT;                // veille.h
bool spaFilt = false;                // filter cycle running: bit 3 of the mode nibble (byte 8), e.g. 0xC = Sleep + filter
bool spaO3 = false;                  // ozonator on (O3 on the display): byte 12, bit 1 (bit 0 = mode menu open); ends with the filter cycle (03/12/2026)
char faFull[5] = "";                  // last display showing 4 digits (clock or filter value, e.g. "2300")
unsigned long faFullAt = 0;
char fvals[5][5] = {"", "", "", "", ""};  // last full value seen in menus 47 (clock), 48, 49, 4a, 4b (filter cycles)
uint32_t fvalsAt = 0;
double tubTempLast = -1;              // last water temperature read, kept when the spa stops showing it
uint32_t tubTempAt = 0;               // ... and when (epoch; from the log file after a restart)
bool peekWanted = false;              // one Warm press wanted to read the set point (page opened, start-up)
unsigned long peekAt = 0;
int ckSpaMin = -1;                    // spa clock read on its display (minutes of the day, spaclock.h) ...
uint32_t ckSpaAt = 0;                 // ... and when (epoch)
int ckSpaDiff = 9999;                 // spa minus real time at that moment, in minutes
uint8_t pump3Lvl = 0;                 // byte 6 high nibble: bits 0-1 pump 3, bits 2-3 blower (seen 2026-12-02)
uint8_t blowerLvl = 0;

// Raw bus fields published to Home Assistant (hex text, only rebuilt when the bytes change)
char haRaw[28] = "";                  // FA bytes 8 (low nibble) to 21
char haRaw2[25] = "";                 // FA bytes 2-13 of a non-status display
char haRaw3[11] = "";                 // echoed button code (FA bytes 17-21)
char haFb[19] = "";                   // last FB frame in our slot

bool setTargetTemperature(float temperatureFloat);
void setModeIdx(int m);
void setOption(int currentIndex, int targetIndex, int options, const String& command);
String cmdName(const String& hex);
bool queueKey(const String& hex);
String headHex();
void dropHead();
int queueClear();
void restartWith(const String& why);
void attachPanelInterrupt();
int timeToTempMin();
String faHexStr(int from, int to);
String faDispText();
bool faStatusDisp();
void logAdd(char type, const String& msg);

#include "telnet.h"
#include "weblog.h"
// 4.2.0: two firmwares from the same code. LIGHT_UI (env esp32dev-light) serves the backup page (network, MQTT,
// update, journal, read-only state) instead of the full app: the spa is then used from Home Assistant.
#ifdef LIGHT_UI
#include "webui_light.h"
#define FW_VARIANT "light"
#else
#include "webui.h"
#define FW_VARIANT "full"
#endif
extern bool finPend, finSeq;          // finish.h
#include "webstatus.h"
#include "ota_online.h"
#include "spy.h"
#include "keys.h"
#include "veille.h"
#include "wifiscan.h"
#include "histfile.h"
#include "modesched.h"
#include "bath.h"
#include "finish.h"
#include "spaclock.h"
#include "netcheck.h"

void handleMessage(size_t len, const uint8_t* buf);
void handleApiInit();
void notePanelMsg(const char* clean);
void sendCommand();
void sniffRead();
void notePanelButton(const uint8_t* p, const char* where);

void clearRXbuffer(void) {
    uart_flush(tubUART);
}

// Triggered when pin5 falling - ie our panel is selected
// clears serial receive buffer
// Kept tiny on purpose: it used to call uart_flush() here, which takes a lock and must not run inside an
// interrupt; the interrupt watchdog then restarted the ESP32 every few seconds. Clearing it later in loop()
// (v1.5.1) was too late: part of our message was already thrown away. Now the interrupt wakes a
// top-priority task on the same core, which clears the buffer within microseconds, outside the interrupt.
void rxFlushLoop(void* arg) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        clearRXbuffer();
    }
}

void IRAM_ATTR panelSelected() {
    msgStartTime = micros();
    pin5Edges++;
    BaseType_t woken = pdFALSE;
    if (rxFlushTask) vTaskNotifyGiveFromISR(rxFlushTask, &woken);
    if (woken) portYIELD_FROM_ISR();
}

/**
 * @brief enable interrupt for pin5 falling level change so we can clear the rx buffer
 *  every time our panel is selected
 */
void attachPanelInterrupt() {
    attachInterrupt(digitalPinToInterrupt(PIN_5_PIN_DEF), panelSelected, FALLING);
}

// ---- helpers for the debug log, command queue and watchdogs ----

void setModeIdx(int m) {
    modeIdx = m;
}

String cmdName(const String& hex) {
    String h = hex;
    h.toLowerCase();
    if (h == COMMAND_UP) return "Consigne +";
    if (h == COMMAND_DOWN) return "Consigne -";
    if (h == COMMAND_TIME) return "Heure";
    if (h == COMMAND_CHANGE_MODE) return "Mode";
    if (h == COMMAND_AUX) return "Blower";
    if (h == COMMAND_JET1) return "Pompe 1";
    if (h == COMMAND_JET2) return "Pompe 2";
    if (COMMAND_JET3.length() && h == COMMAND_JET3) return "Pompe 3";
    if (h == COMMAND_EMPTY) return "Vide";
    if (h == COMMAND_LIGHT) return "Éclairage";
    if (h == COMMAND_INVERT) return "Inverser l'affichage";
    return "code inconnu";
}

// Queue one button press. The code is checked here (18 hex characters, "fb06…"): a bad code can no longer
// reach the bus or overflow the 9-byte send buffer.
bool queueKey(const String& hex) {
    uint8_t f[GL_FB_LEN];
    if (!glParseKey(hex.c_str(), f)) {
        logAdd('E', "Code de touche invalide, ignoré : '" + hex.substring(0, 40) + "'");
        return false;
    }
    if (!sendBuffer.enqueue(f)) {
        logAdd('E', "File de commandes pleine, " + cmdName(hex) + " ignorée");
        return false;
    }
    return true;
}

// Hex text of the first queued command ("" if none)
String headHex() {
    const uint8_t* f = sendBuffer.head();
    if (!f) return "";
    char h[GL_FB_LEN * 2 + 1];
    glHex(f, 0, GL_FB_LEN, h);
    return String(h);
}

// Remove the first queued command (sent and accepted, or given up)
void dropHead() {
    sendBuffer.dequeue();
    commandPending = false;
    headSince = 0;
    headTries = 0;
}

int queueClear() {
    int n = sendBuffer.itemCount();
    sendBuffer.clear();
    commandPending = false;
    headSince = 0;
    headTries = 0;
    return n;
}

void hist24Save();
void hfFlush();
void restartWith(const String& why) {
    hist24Save();   // keep the 24 h curve
    hfFlush();      // and the temperature log file
    prefs.putString("rstWhy", why);
    logAdd('S', "Redémarrage : " + why);
    logSaveFlash();
    delay(300);
    ESP.restart();
}

String resetReasonText(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_POWERON: return "mise sous tension";
        case ESP_RST_EXT: return "reset externe";
        case ESP_RST_SW: return "redémarrage logiciel";
        case ESP_RST_PANIC: return "erreur programme (crash)";
        case ESP_RST_INT_WDT: return "watchdog (interruptions bloquées)";
        case ESP_RST_TASK_WDT: return "watchdog (programme bloqué)";
        case ESP_RST_WDT: return "watchdog";
        case ESP_RST_DEEPSLEEP: return "réveil de veille";
        case ESP_RST_BROWNOUT: return "tension trop faible";
        default: return "inconnu";
    }
}

// Minutes left to reach the set point while heating (0 otherwise)
int timeToTempMin() {
    if (heaterState && tubTargetTemp > 0 && tubTemp > 0 && tubTemp < tubTargetTemp) {
        return (int)((tubTargetTemp - tubTemp) * MINUTES_PER_DEGC);
    }
    return 0;
}

// Hex text of bytes [from, to) of the last FA frame
String faHexStr(int from, int to) {
    char h[GL_FA_LEN * 2 + 1];
    glHex(faBuf, from, to, h);
    return String(h);
}

// Printable display text of the last FA frame
String faDispText() {
    GlStatus s;
    if (!glDecodeFA(faBuf, GL_FA_LEN, s)) return "";
    char c[5];
    glCleanDisp(s.disp, c);
    return String(c);
}

// The display shows the water temperature (or "----"): the panel is in its normal state
bool faStatusDisp() {
    for (int i = 2; i < 6; i++) {
        if (faBuf[i] == 0) return false;
    }
    char c = (char)faBuf[5];
    return c == 'C' || c == 'F' || c == '-';
}

// Button frames look like fb 06 aa bb cc 00 XX ~XX crc. XX = 0 is "no button".
String snLast = "";
unsigned long snLastMs = 0;
uint32_t snSeq = 0;           // one more for each new button press seen (key learning on the web page)
String snWhere = "";
unsigned long snAt = 0;
void notePanelButton(const uint8_t* p, const char* where) {
    if (!glIsButtonFrame(p, GL_FB_LEN)) return;
    char hx[GL_FB_LEN * 2 + 1];
    glHex(p, 0, GL_FB_LEN, hx);
    String h(hx);
    // a held button repeats the same frame many times; log it once
    if (h == snLast && millis() - snLastMs < 1500) {
        snLastMs = millis();
        return;
    }
    snLast = h;
    snLastMs = millis();
    snSeq++;
    snWhere = where;
    snAt = millis();
    logAdd('P', "Clavier du spa : " + cmdName(h) + " " + h + " (" + where + ")");
}

// GET /api/learn -> last button pressed on the spa's own panel (needs the capture on: /api/log/sniff?on=1)
void handleApiLearn() {
    webserver.send(200, "application/json",
                   "{\"sniff\":" + String(sniffOn ? 1 : 0) + ",\"seq\":" + String(snSeq) + ",\"code\":\"" + snLast +
                       "\",\"where\":\"" + snWhere + "\",\"age\":" + String(snSeq ? millis() - snAt : 0) +
                       ",\"panel\":" + String(panelDetected ? 1 : 0) + "}");
}

// While another panel has its turn on the bus, scan the bytes for its button frames
uint8_t snBuf[GL_FB_LEN];
uint8_t snLen = 0;
void sniffRead() {
    int guard = 64;
    while (tub.available() > 0 && guard-- > 0) {
        uint8_t b = tub.read();
        if (snLen == 0) {
            if (b == 0xFB) snBuf[snLen++] = b;
            continue;
        }
        snBuf[snLen++] = b;
        if (snLen == 2 && b != 0x06) {
            snLen = (b == 0xFB) ? 1 : 0;
            continue;
        }
        if (snLen == GL_FB_LEN) {
            snLen = 0;
            notePanelButton(snBuf, "bus");
        }
    }
}

// 4.0.15: one line per hour in the journal, so that after a freeze we know until when the module was
// alive and in what state (memory, Wi-Fi, settings memory)
String nvsUsage(bool* low) {
    nvs_stats_t st;
    if (nvs_get_stats(NULL, &st) != ESP_OK) { if (low) *low = false; return "?"; }
    if (low) *low = st.free_entries < 130;   // about one page: a large setting may no longer fit
    return String(st.used_entries) + "/" + String(st.total_entries);
}
void heartbeatTick(bool now = false) {
    static unsigned long last = 0;
    if (!now && (last ? millis() - last < 3600000UL : millis() < 60000UL)) return;   // 1 min after start, then hourly
    last = millis() ? millis() : 1;
    bool low = false;
    String nv = nvsUsage(&low);
    logAdd(low ? 'E' : 'S', "En marche depuis " + String(millis() / 3600000UL) + " h · mémoire libre " + String(ESP.getFreeHeap() / 1024) +
                 " Ko (min " + String(ESP.getMinFreeHeap() / 1024) + ", bloc " + String(ESP.getMaxAllocHeap() / 1024) + ") · Wi-Fi " +
                 (WiFi.status() == WL_CONNECTED ? String(WiFi.RSSI()) + " dBm" : String("déconnecté")) + " · pages ouvertes " + String(webSocket.connectedClients()) + " · réglages " + nv +
                 (low ? " : mémoire des réglages presque pleine" : ""));
}

void watchdogTick() {
    unsigned long now = millis();

    // A command that never gets accepted: drop the whole queue (the rest depends on it, e.g. temperature steps)
    if (!sendBuffer.isEmpty()) {
        if (headSince == 0) {
            headSince = now;
        } else if (now - headSince > CMD_TIMEOUT_MS) {
            String h = headHex();
            String why = headTries == 0 ? " (notre tour n'est pas venu, vérifiez le signal de sélection, circuit 2)" : " (le spa n'a pas répondu)";
            int n = queueClear();
            logAdd('E', "Pas de réponse à " + cmdName(h) + " " + h + " après " + String(headTries) + " envois" + why +
                            ", file vidée (" + String(n) + ")");
        }
    }

    // Page not served for a long time: restart
    if (now - lastWebServe > WEB_WATCHDOG_MS) {
        restartWith("watchdog : la page ne répond plus depuis 60 s");
    }

    static unsigned long lastSlow = 0;
    if (now - lastSlow < 1000) return;
    lastSlow = now;

    // WiFi down for 5 minutes: restart (the ESP32 also retries on its own meanwhile)
    static unsigned long wifiLostAt = 0;
    if (WiFi.status() != WL_CONNECTED) {
        if (wifiLostAt == 0) {
            wifiLostAt = now ? now : 1;
            logAdd('E', "Wi-Fi déconnecté");
        } else if (now - wifiLostAt > WIFI_WATCHDOG_MS) {
            restartWith("watchdog : Wi-Fi perdu depuis 5 minutes");
        }
    } else if (wifiLostAt) {
        logAdd('S', "Wi-Fi reconnecté après " + String((now - wifiLostAt) / 1000) + " s");
        wifiLostAt = 0;
    }

    // Pin 5 pulses, checked every 5 s
    static unsigned long p5Check = 0;
    static bool p5Lost = false;
    if (now - p5Check >= 5000) {
        p5Check = now;
        uint32_t e = pin5Edges;
        pin5Edges = 0;
        uint32_t rate = e / 5;
        static unsigned long rateLogAt = 0;
        bool big = pin5Rate == 0 ? rate > 0 : (rate > pin5Rate * 3 / 2 || rate < pin5Rate * 2 / 3);
        if (rate > 0 && (rateLogAt == 0 || (big && now - rateLogAt > 60000))) {
            rateLogAt = now;
            logAdd(rate > 20000 ? 'E' : 'S', "Sélection (circuit 2) : " + String(rate) + " impulsions/s" + (rate > 20000 ? " (trop, signal parasité ?)" : ""));
        }
        pin5Rate = rate;
        // 4.0.18: no pulse for 5 s means the signal is stuck. Stuck low, the loop took every byte on the bus for
        // ours, could send over the controller and never served the page (restart after 60 s with a misleading
        // reason). The panel counts as not detected again until the signal is seen high (loop()), and the
        // waiting commands are dropped.
        if (e == 0 && panelDetected && !p5Lost) {
            p5Lost = true;
            panelDetected = false;
            int n = queueClear();
            String msg = "Sélection (circuit 2) : signal absent, commandes suspendues";
            if (n) msg += ", file vidée (" + String(n) + ")";
            logAdd('E', msg);
        } else if (e > 0 && p5Lost) {
            p5Lost = false;
            logAdd('S', "Sélection (circuit 2) : signal revenu");
        }
    }

    // Memory, every 6 hours (and 10 minutes after boot): shows a slow leak or fragmentation over days
    static unsigned long memAt = 0;
    if ((memAt == 0 && now > 600000UL) || (memAt && now - memAt >= 6UL * 3600UL * 1000UL)) {
        memAt = now;
        logAdd('S', "Mémoire libre " + String(ESP.getFreeHeap() / 1024) + " Ko, minimum depuis le démarrage " +
                        String(ESP.getMinFreeHeap() / 1024) + " Ko, plus grand bloc " + String(ESP.getMaxAllocHeap() / 1024) + " Ko");
    }

    // Serial noise summary, once a minute
    static unsigned long noiseCheck = 0;
    if (now - noiseCheck >= 60000) {
        noiseCheck = now;
        if (badStartBytes || readTimeouts) {
            logAdd('E', "RS485 dernière minute : " + String(badStartBytes) + " octets inconnus, " + String(readTimeouts) +
                            " messages incomplets");
            badStartBytes = 0;
            readTimeouts = 0;
        }
    }
}

void sendCommand(const String& command, int count) {
    for (int i = 0; i < count; i++) {
        if (!queueKey(command)) break;
    }
}

void setOption(int currentIndex, int targetIndex, int options, const String& command) {
    if (targetIndex > currentIndex) {
        sendCommand(command, (targetIndex - currentIndex));
    } else if (currentIndex != targetIndex) {
        int presses = (options - currentIndex) + targetIndex;
        sendCommand(command, presses);
    }
}

// Returns false when the current target is not known yet. In that case one "up" press is queued:
// it only opens the set-temperature menu on the controller, which then reports the current target.
bool setTargetTemperature(float temperatureFloat) {
    if (tubTargetTemp < 0) {
        queueKey(COMMAND_UP);  // Enter set temp mode - won't change, but should allow us to capture the set target value
        return false;
    }

    int target = lround(temperatureFloat * 2);  // 0.5 inc so double
    int current = lround(tubTargetTemp * 2);
    queueKey(COMMAND_UP);  // Enter set temp mode

    if (target > current) {
        sendCommand(COMMAND_UP, target - current);
    } else if (current > target) {
        sendCommand(COMMAND_DOWN, current - target);
    }

    // Don't report the new target back here - better to show what the control unit reports
    // than to assume our commands worked
    return true;
}

// ---------------------------------------------------------------------------
// Home Assistant (MQTT)
//
// The MQTT library is not thread-safe and runs in its own task (a TLS connection can block for seconds,
// which the bus loop cannot afford). So the MQTT task is the only one that touches the Home Assistant
// objects:
//  - state: the loop copies what HA shows into haSnap (under a spinlock, no allocation), the MQTT task
//    publishes it (the library only sends what changed);
//  - commands: the HA callbacks run in the MQTT task and only post a HaCmd; the loop runs it with the same
//    checks as the web page (busy key sequence, Standby, queue full, panel not detected…).
// ---------------------------------------------------------------------------

struct HaSnap {
    float temp;
    float target;
    float power;
    float sleepT;
    int ttt;
    int8_t pump1, pump2, mode;
    bool heater, light, filt, o3, tempRead, busy;
    // text sensors and attributes, built by the loop once a second (haTexts)
    char state[40];
    char stateAttr[64];
    char display[24];
    char lastRead[28];
    char bath[16];
    char bathAttr[420];
    char filt2[40];
    char filtAttr[220];
    char module[16];
    char moduleAttr[300];
    char result[40];
    char resultAttr[200];
};
HaSnap haSnap;
portMUX_TYPE haMux = portMUX_INITIALIZER_UNLOCKED;
char haCmdTopic[48] = "";      // aha/<device id>/spa_cmd (JSON commands from the spa card)

enum HaCmdKind : uint8_t { HA_LIGHT, HA_PUMP1, HA_PUMP2, HA_AUX, HA_MODE, HA_TARGET, HA_SLEEPT, HA_FINISH, HA_FLIP,
                           HA_BATH_CANCEL, HA_BATH, HA_OTA };
struct HaCmd {
    HaCmdKind kind;
    int8_t idx;     // option / mode / switch state
    int8_t cur;     // current option, for the aux select (its state is not read from the bus)
    float val;      // temperature
    uint32_t a, b, c;   // bath: start, ready, back (epochs; 0 = computed by the module)
};
QueueHandle_t haCmdQ = NULL;
// update request from the card (url, sha, version, force): too big for the queue, kept here until the loop reads it
char haOtaUrl[160] = "", haOtaSha[65] = "", haOtaVer[16] = "";
bool haOtaForce = false;

void haPost(HaCmdKind k, int8_t idx = 0, int8_t cur = 0, float val = 0, uint32_t a = 0, uint32_t b = 0, uint32_t c = 0) {
    HaCmd m = {k, idx, cur, val, a, b, c};
    if (haCmdQ) xQueueSend(haCmdQ, &m, 0);
}

// HA callbacks (MQTT task)
void onSwitchStateChanged(bool st, HASwitch* sender) { haPost(HA_LIGHT, st ? 1 : 0); }
void onPumpSwitchStateChanged(int8_t index, HASelect* sender) {
    if (sender == &pump2) haPost(HA_PUMP2, index);
    else if (sender == &aux) haPost(HA_AUX, index, sender->getCurrentState());
    else haPost(HA_PUMP1, index);
}
void onModeSwitchStateChanged(int8_t index, HASelect* sender) { haPost(HA_MODE, index); }
void onButtonPress(HAButton* sender) {
    if (sender == &btnFinish) haPost(HA_FINISH);
    else if (sender == &btnFlip) haPost(HA_FLIP);
    else if (sender == &btnBathCancel) haPost(HA_BATH_CANCEL);
}
void onTargetTemperatureCommand(HANumeric temperature, HAHVAC* sender) { haPost(HA_TARGET, 0, 0, temperature.toFloat()); }
void onSleepTCommand(HANumeric number, HANumber* sender) { if (number.isSet()) haPost(HA_SLEEPT, 0, 0, number.toFloat()); }

// tiny readers for the flat JSON of the spa card: {"cmd":"bath","at":1765000000,"goal":38}
String haJsonStr(const String& j, const char* key) {
    int k = j.indexOf(String("\"") + key + "\"");
    if (k < 0) return "";
    int c = j.indexOf(':', k);
    int q = c < 0 ? -1 : j.indexOf('"', c);
    if (q < 0) return "";
    int e = j.indexOf('"', q + 1);
    return e < 0 ? "" : j.substring(q + 1, e);
}
double haJsonNum(const String& j, const char* key) {
    int k = j.indexOf(String("\"") + key + "\"");
    if (k < 0) return 0;
    int c = j.indexOf(':', k);
    return c < 0 ? 0 : atof(j.c_str() + c + 1);
}
void onMqttMessage(const char* topic, const uint8_t* payload, uint16_t length) {
    if (!haCmdTopic[0] || strcmp(topic, haCmdTopic) != 0 || length > 600) return;
    String j;
    j.reserve(length);
    for (uint16_t i = 0; i < length; i++) j += (char)payload[i];
    String cmd = haJsonStr(j, "cmd");
    if (cmd == "bath") haPost(HA_BATH, 0, 0, haJsonNum(j, "goal"), (uint32_t)haJsonNum(j, "start"), (uint32_t)haJsonNum(j, "at"), (uint32_t)haJsonNum(j, "back"));
    else if (cmd == "bath_cancel") haPost(HA_BATH_CANCEL);
    else if (cmd == "finish") haPost(HA_FINISH);
    else if (cmd == "flip") haPost(HA_FLIP);
    else if (cmd == "ota") {
        portENTER_CRITICAL(&haMux);
        strlcpy(haOtaUrl, haJsonStr(j, "url").c_str(), sizeof(haOtaUrl));
        strlcpy(haOtaSha, haJsonStr(j, "sha").c_str(), sizeof(haOtaSha));
        strlcpy(haOtaVer, haJsonStr(j, "ver").c_str(), sizeof(haOtaVer));
        haOtaForce = haJsonNum(j, "force") != 0;
        portEXIT_CRITICAL(&haMux);
        haPost(HA_OTA);
    }
}
void onMqttConnected() { if (haCmdTopic[0]) mqtt.subscribe(haCmdTopic); }

// result of the last command, shown to the card (sensor.spa_derniere_commande)
String haResCmd, haResMsg, haResExtra;
bool haResOk = false;
uint32_t haResAt = 0;
void haResult(const char* cmd, const String& why, const String& extra = "") {
    haResCmd = cmd;
    haResOk = why.length() == 0;
    haResMsg = haResOk ? "ok" : why;
    haResExtra = extra;
    haResAt = nowEpoch();
}

// Run the Home Assistant commands (loop task)
void haCmdTick() {
    if (!haCmdQ) return;
    HaCmd c;
    while (xQueueReceive(haCmdQ, &c, 0) == pdTRUE) {
        String r = "";
        String what;
        switch (c.kind) {
            case HA_MODE:
                what = "mode " + String(c.idx);
                r = requestModeV(c.idx, "Home Assistant");
                if (r == "ok" || r == "no change") r = "";
                haResult("mode", r);
                break;
            case HA_TARGET:
                what = "consigne " + String(c.val, 1);
                r = requestTarget(c.val, "Home Assistant");
                if (r == "ok") r = "";
                haResult("target", r);
                break;
            case HA_SLEEPT: {
                float st = round(c.val * 2) / 2.0;
                what = "consigne hors-gel " + String(st, 1);
                if (st < 26 || st > 40) r = "out of range";
                else { vSleepT = st; veilleSave(); }
                haResult("sleep_t", r);
                break;
            }
            case HA_FINISH: {
                String stop;
                bool hadBath = false;
                r = finishStart("Home Assistant", stop, hadBath);
                haResult("finish", r, stop);
                continue;   // finishStart wrote the journal
            }
            case HA_BATH:
                r = bathPlan(c.a, c.b, c.c, c.val, "Home Assistant");
                haResult("bath", r);
                if (r.length()) logAdd('W', "Home Assistant : bain refusé (" + r + ")");
                continue;
            case HA_BATH_CANCEL:
                haResult("bath_cancel", "", bathCancel("Home Assistant"));
                continue;
            case HA_OTA: {
                String url, sha, ver;
                bool force;
                portENTER_CRITICAL(&haMux);
                url = haOtaUrl; sha = haOtaSha; ver = haOtaVer; force = haOtaForce;
                portEXIT_CRITICAL(&haMux);
                r = otaStart(url, sha, ver, force, "Home Assistant");
                haResult("ota", r, ver);
                if (r.length()) logAdd('W', "Home Assistant : mise à jour refusée (" + r + ")");
                continue;
            }
            default: {
                r = cmdGuard();
                if (r.length()) {
                    what = "commande";
                    break;
                }
                if (c.kind == HA_LIGHT) {
                    what = "éclairage";
                    if ((c.idx != 0) != lightState) queueKey(COMMAND_LIGHT);
                } else if (c.kind == HA_PUMP1) {
                    what = "pompe 1";
                    setOption(pump1State, c.idx, PUMP1_STATE_HIGH + 1, COMMAND_JET1);
                } else if (c.kind == HA_PUMP2) {
                    what = "pompe 2";
                    setOption(pump2State, c.idx, PUMP2_STATE_HIGH + 1, COMMAND_JET2);
                } else if (c.kind == HA_AUX) {
                    what = "blower";
                    setOption(c.cur < 0 ? 0 : c.cur, c.idx, AUX_STATE_HIGH + 1, COMMAND_AUX);
                } else if (c.kind == HA_FLIP) {
                    what = "inverser l'affichage";
                    if (COMMAND_INVERT.length() == 0) r = "no code";
                    else if (!queueKey(COMMAND_INVERT)) r = "busy";
                }
            }
        }
        if (c.kind == HA_LIGHT || c.kind == HA_PUMP1 || c.kind == HA_PUMP2 || c.kind == HA_AUX) haResult("key", r, what);
        else if (c.kind == HA_FLIP) haResult("flip", r);
        if (r.length()) logAdd('W', "Home Assistant : " + what + " refusé (" + r + ")");
        else logAdd('W', "Home Assistant : " + what);
    }
}

// "2026-12-11T09:30:00+00:00" (UTC), "" for 0
void haIso(uint32_t t, char* out, size_t n) {
    out[0] = 0;
    if (!t) return;
    time_t tt = t;
    struct tm g;
    gmtime_r(&tt, &g);
    strftime(out, n, "%Y-%m-%dT%H:%M:%S+00:00", &g);
}

const char* haStateFr(const String& st) {
    static const char* const K[][2] = {{"Standard", "Standard"}, {"Economy", "Économie"}, {"Sleep", "Veille"},
        {"Circulation", "Circulation"}, {"Circulation in sleep", "Circulation (veille)"}, {"Cleaning", "Nettoyage"},
        {"Std in Eco", "Standard temporaire"}, {"Set Mode", "Changement de mode"}, {"Set Temperature", "Réglage de la consigne"},
        {"Temp Up", "Consigne +"}, {"Temp Down", "Consigne −"}, {"Standby", "Arrêt temporaire (Standby)"},
        {"Standby?", "Arrêt temporaire"}, {"unknown", "Inconnu"}, {"Panel select (pin5) not detected", "Sélection non détectée"}};
    for (auto& k : K) if (st == k[0]) return k[1];
    return st.c_str();
}

// Text sensors and attributes: rebuilt once a second (loop task)
void haTexts(HaSnap& s) {
    uint32_t now = nowEpoch();
    char t1[28], t2[28], t3[28];
    strlcpy(s.state, haStateFr(state), sizeof(s.state));
    snprintf(s.stateAttr, sizeof(s.stateAttr), "{\"code\":\"%s\",\"standby\":%s}", jsonEscape(state).c_str(),
             faMenu == MENU_STANDBY ? "true" : "false");
    strlcpy(s.display, panelMsg.length() ? panelMsg.c_str() : "-", sizeof(s.display));
    haIso(tubTempAt, s.lastRead, sizeof(s.lastRead));
    // planned bath
    String topic = haCmdTopic;
    if (!bathOn) strlcpy(s.bath, "aucun", sizeof(s.bath));
    else if (bath.phase == 0) strlcpy(s.bath, "prévu", sizeof(s.bath));
    else if (now < bath.at) strlcpy(s.bath, "en chauffe", sizeof(s.bath));
    else strlcpy(s.bath, "prêt", sizeof(s.bath));
    haIso(bathOn ? bath.start : 0, t1, sizeof(t1));
    haIso(bathOn ? bath.at : 0, t2, sizeof(t2));
    haIso(bathOn ? bath.back : 0, t3, sizeof(t3));
    snprintf(s.bathAttr, sizeof(s.bathAttr),
             "{\"start\":\"%s\",\"ready\":\"%s\",\"back\":\"%s\",\"start_ts\":%lu,\"ready_ts\":%lu,\"back_ts\":%lu,\"goal\":%.1f,"
             "\"heat_rate\":%.2f,\"cool_rate\":%.2f,\"heat_runs\":%u,\"cool_runs\":%u,\"last_temp\":%.1f,\"sleep_t\":%.1f,\"cmd_topic\":\"%s\"}",
             t1, t2, t3, (unsigned long)(bathOn ? bath.start : 0), (unsigned long)(bathOn ? bath.at : 0),
             (unsigned long)(bathOn ? bath.back : 0), bathOn ? bath.goal : 0.0, rateHeat, rateCool, rateHeatN, rateCoolN,
             tubTempLast > 0 ? tubTempLast : 0.0, vSleepT, topic.c_str());
    // filter cycles and spa clock
    if (ckFv(1).length()) snprintf(s.filt2, sizeof(s.filt2), "%s–%s · %s–%s", ckFv(1).c_str(), ckFv(2).c_str(), ckFv(3).c_str(), ckFv(4).c_str());
    else strlcpy(s.filt2, "inconnus", sizeof(s.filt2));
    haIso(fvalsAt, t1, sizeof(t1));
    haIso(ckSpaAt, t2, sizeof(t2));
    char clk[8] = "";
    if (ckSpaMin >= 0) snprintf(clk, sizeof(clk), "%02d:%02d", ckSpaMin / 60, ckSpaMin % 60);
    snprintf(s.filtAttr, sizeof(s.filtAttr),
             "{\"f1_start\":\"%s\",\"f1_end\":\"%s\",\"f2_start\":\"%s\",\"f2_end\":\"%s\",\"read_at\":\"%s\",\"spa_clock\":\"%s\","
             "\"spa_clock_at\":\"%s\",\"spa_clock_diff\":%d}",
             ckFv(1).c_str(), ckFv(2).c_str(), ckFv(3).c_str(), ckFv(4).c_str(), t1, clk, t2, ckSpaDiff == 9999 ? 0 : ckSpaDiff);
    // module
    strlcpy(s.module, FW_VERSION, sizeof(s.module));
    snprintf(s.moduleAttr, sizeof(s.moduleAttr),
             "{\"variant\":\"" FW_VARIANT "\",\"ip\":\"%s\",\"rssi\":%d,\"uptime_h\":%.1f,\"heap_kb\":%u,\"heap_min_kb\":%u,\"boots\":%lu,"
             "\"boot_reason\":\"%s\",\"panel\":%s,\"pulses\":%lu,\"ota\":\"%s\",\"ota_pct\":%d}",
             WiFi.localIP().toString().c_str(), (int)WiFi.RSSI(), millis() / 3600000.0, (unsigned)(ESP.getFreeHeap() / 1024),
             (unsigned)(ESP.getMinFreeHeap() / 1024), (unsigned long)bootCount, jsonEscape(bootReason).c_str(),
             panelDetected ? "true" : "false", (unsigned long)pin5Rate, jsonEscape(otaState).c_str(), (int)otaPct);
    // last command
    if (haResCmd.length()) {
        snprintf(s.result, sizeof(s.result), "%s : %s", haResCmd.c_str(), haResMsg.c_str());
        haIso(haResAt, t1, sizeof(t1));
        snprintf(s.resultAttr, sizeof(s.resultAttr), "{\"cmd\":\"%s\",\"ok\":%s,\"msg\":\"%s\",\"detail\":\"%s\",\"at\":\"%s\"}",
                 haResCmd.c_str(), haResOk ? "true" : "false", jsonEscape(haResMsg).c_str(), jsonEscape(haResExtra).c_str(), t1);
    } else {
        strlcpy(s.result, "-", sizeof(s.result));
        strlcpy(s.resultAttr, "{}", sizeof(s.resultAttr));
    }
}

// Copy what Home Assistant shows (loop task)
void haSnapshot() {
    static unsigned long at = 0, textsAt = 0;
    static HaSnap s;   // keeps the texts between two rebuilds
    if (!mqttEnabled || millis() - at < 200) return;
    at = millis();
    s.temp = tubTemp;
    s.target = tubTargetTemp;
    s.power = tubpowerCalc;
    s.sleepT = vSleepT;
    s.ttt = timeToTempMin();
    s.pump1 = pump1State;
    s.pump2 = pump2State;
    s.mode = modeIdx;
    s.heater = heaterState;
    s.light = lightState;
    s.filt = spaFilt;
    s.o3 = spaO3;
    s.tempRead = tubTemp > 0;
    s.busy = !sendBuffer.isEmpty() || seqProc || kbProc || finPend || finSeq;
    if (millis() - textsAt >= 1000) {
        textsAt = millis();
        haTexts(s);
    }
    portENTER_CRITICAL(&haMux);
    haSnap = s;
    portEXIT_CRITICAL(&haMux);
}

// Text sensors and attributes: the library sends them every time, so only send what changed (and retry until sent)
void haText(HASensor& sensor, char* last, size_t lastSize, const char* value) {
    if (!value[0] || strcmp(last, value) == 0) return;
    if (sensor.setValue(value)) strlcpy(last, value, lastSize);
}
void haAttr(HASensor& sensor, char* last, size_t lastSize, const char* value) {
    if (!value[0] || strcmp(last, value) == 0) return;
    if (sensor.setJsonAttributes(value)) strlcpy(last, value, lastSize);
}

// Publish the snapshot (MQTT task)
HASensor haResultS("lastCommand", HASensor::JsonAttributesFeature);
void haSync() {
    static HaSnap s;
    portENTER_CRITICAL(&haMux);
    s = haSnap;
    portEXIT_CRITICAL(&haMux);
    static HaSnap l;   // what was sent (texts)
    static bool first = true;
    if (first) { memset(&l, 0, sizeof(l)); first = false; }
    if (!mqtt.isConnected()) {
        memset(&l, 0, sizeof(l));   // after a reconnection, send the text sensors again
        return;
    }
    if (s.temp > 0) {
        temp.setValue(s.temp);
        hvac.setCurrentTemperature(s.temp);
    }
    if (s.target > 0) {
        targetTemp.setValue(s.target);
        if (!s.busy) hvac.setTargetTemperature(s.target);  // not while we are changing it
    }
    timeToTemp.setValue((float)s.ttt);
    tubpower.setValue(s.power);
    haSleepT.setState(s.sleepT);
    pump1.setState(s.pump1);
    pump2.setState(s.pump2);
    heater.setState(s.heater);
    haFiltOn.setState(s.filt);
    haO3.setState(s.o3);
    haTempRead.setState(s.tempRead);
    haBusy.setState(s.busy);
    light.setState(s.light);
    if (s.mode >= 0) tubMode.setState(s.mode);
    hvac.setMode(s.heater ? HAHVAC::HeatMode : (s.mode == MODE_IDX_STD ? HAHVAC::AutoMode : HAHVAC::OffMode));
    haAttr(currentState, l.stateAttr, sizeof(l.stateAttr), s.stateAttr);
    haText(currentState, l.state, sizeof(l.state), s.state);
    haText(haDisplay, l.display, sizeof(l.display), s.display);
    haText(haLastRead, l.lastRead, sizeof(l.lastRead), s.lastRead);
    haAttr(haBath, l.bathAttr, sizeof(l.bathAttr), s.bathAttr);
    haText(haBath, l.bath, sizeof(l.bath), s.bath);
    haAttr(haFilt, l.filtAttr, sizeof(l.filtAttr), s.filtAttr);
    haText(haFilt, l.filt2, sizeof(l.filt2), s.filt2);
    haAttr(haModule, l.moduleAttr, sizeof(l.moduleAttr), s.moduleAttr);
    haText(haModule, l.module, sizeof(l.module), s.module);
    haAttr(haResultS, l.resultAttr, sizeof(l.resultAttr), s.resultAttr);
    haText(haResultS, l.result, sizeof(l.result), s.result);
}

void MQTTUpdate(void* pvParameters) {
    for (;;) {
        mqtt.loop();
        haSync();
        delay(100);
    }
}

void setupHomeAssistant() {
    device.setName("Spa");
    device.setSoftwareVersion(FW_VERSION);
    device.setManufacturer("Balboa");
    device.setModel("GL8000 · ML700");
    device.enableExtendedUniqueIds();    // unique ids "<module id>_<entity>": the spa card finds its entities by them
    device.enableSharedAvailability();   // entities "unavailable" in HA when the module is off
    device.enableLastWill();

    temp.setObjectId("spa_temperature");
    temp.setName("Température de l'eau");
    temp.setDeviceClass("temperature");
    temp.setStateClass("measurement");    // long-term statistics in HA
    targetTemp.setObjectId("spa_consigne");
    targetTemp.setName("Consigne");
    targetTemp.setDeviceClass("temperature");
    targetTemp.setStateClass("measurement");
#ifndef USE_FAHRENHEIT
    temp.setUnitOfMeasurement("°C");
    targetTemp.setUnitOfMeasurement("°C");
#else
    temp.setUnitOfMeasurement("°F");
    targetTemp.setUnitOfMeasurement("°F");
#endif
    timeToTemp.setObjectId("spa_temps_de_chauffe");
    timeToTemp.setName("Temps de chauffe restant");
    timeToTemp.setUnitOfMeasurement("min");
    timeToTemp.setDeviceClass("duration");
    timeToTemp.setIcon("mdi:clock");
    tubpower.setObjectId("spa_puissance");
    tubpower.setName("Puissance estimée");
    tubpower.setUnitOfMeasurement("kW");
    tubpower.setDeviceClass("power");
    tubpower.setStateClass("measurement");

    currentState.setObjectId("spa_etat");
    currentState.setName("État");
    currentState.setIcon("mdi:hot-tub");
    haDisplay.setObjectId("spa_affichage");
    haDisplay.setName("Message du spa");
    haDisplay.setIcon("mdi:message-alert-outline");
    haLastRead.setObjectId("spa_derniere_mesure");
    haLastRead.setName("Dernière mesure");
    haLastRead.setDeviceClass("timestamp");
    haBath.setObjectId("spa_bain");
    haBath.setName("Bain programmé");
    haBath.setIcon("mdi:calendar-clock");
    haFilt.setObjectId("spa_cycles_filtration");
    haFilt.setName("Cycles de filtration");
    haFilt.setIcon("mdi:filter-outline");
    haModule.setObjectId("spa_module");
    haModule.setName("Module");
    haModule.setIcon("mdi:chip");
    haResultS.setObjectId("spa_derniere_commande");
    haResultS.setName("Dernière commande");
    haResultS.setIcon("mdi:console");

    heater.setObjectId("spa_chauffe");
    heater.setName("Chauffe");
    heater.setDeviceClass("heat");
    haFiltOn.setObjectId("spa_filtration");
    haFiltOn.setName("Filtration");
    haFiltOn.setDeviceClass("running");
    haO3.setObjectId("spa_ozone");
    haO3.setName("Ozonateur");
    haO3.setDeviceClass("running");
    haTempRead.setObjectId("spa_temperature_lue");
    haTempRead.setName("Température affichée");
    haTempRead.setIcon("mdi:thermometer-check");
    haBusy.setObjectId("spa_commande_en_cours");
    haBusy.setName("Commande en cours");
    haBusy.setIcon("mdi:timer-sand");

    tubMode.setObjectId("spa_mode");
    tubMode.setName("Mode");
    tubMode.setOptions("Standard;Économie;Veille");
    tubMode.setIcon("mdi:tune-variant");
    tubMode.onCommand(onModeSwitchStateChanged);
    pump1.setObjectId("spa_pompe_1");
    pump1.setName("Pompe 1");
#ifdef PUMP1_DUAL_SPEED
    pump1.setOptions("Arrêt;Petite vitesse;Grande vitesse");
#else
    pump1.setOptions("Arrêt;Marche");
#endif
    pump1.setIcon("mdi:chart-bubble");
    pump1.onCommand(onPumpSwitchStateChanged);
    pump2.setObjectId("spa_pompe_2");
    pump2.setName("Pompe 2");
#ifdef PUMP2_DUAL_SPEED
    pump2.setOptions("Arrêt;Petite vitesse;Grande vitesse");
#else
    pump2.setOptions("Arrêt;Marche");
#endif
    pump2.setIcon("mdi:chart-bubble");
    pump2.onCommand(onPumpSwitchStateChanged);
    aux.setObjectId("spa_blower");
    aux.setName("Blower");
#ifdef AUX_DUAL_SPEED
    aux.setOptions("Arrêt;Petite vitesse;Grande vitesse");
#else
    aux.setOptions("Arrêt;Marche");
#endif
    aux.setIcon("mdi:weather-windy");
    aux.onCommand(onPumpSwitchStateChanged);
    light.setObjectId("spa_eclairage");
    light.setName("Éclairage");
    light.setIcon("mdi:lightbulb");
    light.onCommand(onSwitchStateChanged);

    haSleepT.setObjectId("spa_consigne_hors_gel");
    haSleepT.setName("Consigne hors-gel (veille)");
    haSleepT.setUnitOfMeasurement("°C");
    haSleepT.setMin(26);
    haSleepT.setMax(40);
    haSleepT.setStep(0.5);
    haSleepT.setMode(HANumber::ModeBox);
    haSleepT.setIcon("mdi:snowflake-thermometer");
    haSleepT.onCommand(onSleepTCommand);

    btnFinish.setObjectId("spa_j_ai_fini");
    btnFinish.setName("J'ai fini");
    btnFinish.setIcon("mdi:weather-night");
    btnFlip.setObjectId("spa_inverser_affichage");
    btnFlip.setName("Inverser l'affichage du spa");
    btnFlip.setIcon("mdi:swap-vertical");
    btnBathCancel.setObjectId("spa_annuler_bain");
    btnBathCancel.setName("Annuler le bain");
    btnBathCancel.setIcon("mdi:calendar-remove");
    btnFinish.onCommand(onButtonPress);
    btnFlip.onCommand(onButtonPress);
    btnBathCancel.onCommand(onButtonPress);

    hvac.setObjectId("spa_thermostat");
    hvac.onTargetTemperatureCommand(onTargetTemperatureCommand);
    hvac.setModes(HAHVAC::AutoMode);
    hvac.setMode(HAHVAC::AutoMode, true);
    hvac.setName("Spa");
    hvac.setMinTemp(26);
    hvac.setMaxTemp(40);
    hvac.setTempStep(0.5);

    snprintf(haCmdTopic, sizeof(haCmdTopic), "aha/%s/spa_cmd", device.getUniqueId());
    mqtt.onMessage(onMqttMessage);
    mqtt.onConnected(onMqttConnected);

    uint16_t port = atoi(mqttPort);
    if (port == 0) port = 1883;
    mqttTlsOn = (port == MQTT_TLS_PORT);
    if (mqttTlsOn) {
        // Encrypted link, server certificate not checked (same as the online update)
        mqttTls.setInsecure();
        mqttTls.setHandshakeTimeout(15);
        mqttNet.use(&mqttTls);
    } else {
        mqttNet.use(&mqttPlain);
    }
    Serial.printf("MQTT enabled, broker %s:%u%s\n", mqttHost, port, mqttTlsOn ? " (TLS)" : "");
    logAdd('S', String("MQTT : serveur ") + mqttHost + ":" + String(port) + (mqttTlsOn ? " (connexion chiffrée)" : ""));
    if (strlen(mqttUser) > 0) {
        mqtt.begin(mqttHost, port, mqttUser, mqttPass);
    } else {
        mqtt.begin(mqttHost, port);
    }
    haCmdQ = xQueueCreate(16, sizeof(HaCmd));
    memset(&haSnap, 0, sizeof(haSnap));
    haSnap.temp = -1;
    haSnap.target = -1;
    haSnap.mode = -1;
    // TLS handshake needs a bigger stack
    xTaskCreatePinnedToCore(MQTTUpdate, "MQTTUpdate", mqttTlsOn ? 16384 : 10000, NULL, 1, NULL, 1);
}

void setup() {
    Serial.begin(115200);
    delay(1000);

    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, HIGH);

    // Load optional MQTT settings saved by the setup page
    prefs.begin("jacuzzi", false);

    // Restart bookkeeping: count restarts and remember why the last one happened
    bootCount = prefs.getUInt("boots", 0) + 1;
    prefs.putUInt("boots", bootCount);
    String why = prefs.getString("rstWhy", "");
    if (why.length() > 0) prefs.remove("rstWhy");
    esp_reset_reason_t rr = esp_reset_reason();
    bootReason = (rr == ESP_RST_SW && why.length() > 0) ? why : resetReasonText(rr);
    logBegin(bootCount, rr == ESP_RST_POWERON || rr == ESP_RST_BROWNOUT);
    keysLoad();   // button codes changed from the page
    schedLoad();  // heating mode schedule
    bathLoad();   // bath planned with "Prêt pour…"
    logFrames = prefs.getBool("logfr", false);
    clockLoad();  // spa clock setting
    hist7Load();  // 7-day temperature history
    hist24Load(); // 24 h temperature history
    hfBegin();    // temperature log file (circular)
    tempSeedFromHistory();
    veilleLoad(); // set-point rule for the sleep mode
    logAdd('S', "Démarrage n°" + String(bootCount) + ", cause : " + bootReason + ", firmware " FW_VERSION);
    prefs.getString("mqttHost", "").toCharArray(mqttHost, sizeof(mqttHost));
    prefs.getString("mqttPort", "1883").toCharArray(mqttPort, sizeof(mqttPort));
    prefs.getString("mqttUser", "").toCharArray(mqttUser, sizeof(mqttUser));
    prefs.getString("mqttPass", "").toCharArray(mqttPass, sizeof(mqttPass));

    // WiFi: connect to the saved network, or open the "Jacuzzi-Setup" hotspot so the
    // network can be chosen from a phone. No passwords in the source code.
    WiFi.setHostname(NET_NAME);   // must come before WiFi.mode() to be sent to the box
    WiFi.mode(WIFI_STA);
    wifiPrefsForStrongest();   // several access points with the same name: take the strongest
    WiFiManager wm;
    wm.setHostname(NET_NAME);
    WiFiManagerParameter pMqttHost("mqtt_host", "Serveur MQTT (facultatif, vide = désactivé)", mqttHost, sizeof(mqttHost) - 1);
    WiFiManagerParameter pMqttPort("mqtt_port", "Port MQTT", mqttPort, sizeof(mqttPort) - 1);
    WiFiManagerParameter pMqttUser("mqtt_user", "Utilisateur MQTT", mqttUser, sizeof(mqttUser) - 1);
    WiFiManagerParameter pMqttPass("mqtt_pass", "Mot de passe MQTT", mqttPass, sizeof(mqttPass) - 1);
    wm.addParameter(&pMqttHost);
    wm.addParameter(&pMqttPort);
    wm.addParameter(&pMqttUser);
    wm.addParameter(&pMqttPass);
    bool saveParams = false;
    wm.setSaveParamsCallback([&saveParams]() { saveParams = true; });
    wm.setSaveConfigCallback([&saveParams]() { saveParams = true; });
    wm.setConfigPortalTimeout(SETUP_PORTAL_TIMEOUT);
    wm.setTitle("Spa");

    Serial.println("Connecting to WiFi (setup hotspot opens if needed)");
    if (!wm.autoConnect(SETUP_AP_NAME)) {
        Serial.print("\n\nWifi failed, reboot\n");
        delay(1000);
        ESP.restart();
    }

    if (saveParams) {
        prefs.putString("mqttHost", pMqttHost.getValue());
        prefs.putString("mqttPort", pMqttPort.getValue());
        prefs.putString("mqttUser", pMqttUser.getValue());
        prefs.putString("mqttPass", pMqttPass.getValue());
        strlcpy(mqttHost, pMqttHost.getValue(), sizeof(mqttHost));
        strlcpy(mqttPort, pMqttPort.getValue(), sizeof(mqttPort));
        strlcpy(mqttUser, pMqttUser.getValue(), sizeof(mqttUser));
        strlcpy(mqttPass, pMqttPass.getValue(), sizeof(mqttPass));
    }
    mqttEnabled = strlen(mqttHost) > 0;

    logAdd('S', "Wi-Fi connecté, IP " + WiFi.localIP().toString() + ", nom réseau " NET_NAME ", MAC " + WiFi.macAddress());
    clockBegin();

    if (MDNS.begin(MDNS_NAME)) {
        MDNS.addService("http", "tcp", 80);
    }

    pinMode(RTS_PIN_DEF, OUTPUT);
    digitalWrite(RTS_PIN_DEF, LOW);
    pinMode(PIN_5_PIN_DEF, INPUT);
    tub.begin(9600, SERIAL_8N1, RX_PIN, TX_PIN);
    while (tub.available() > 0) {  // workaround for a hang during Serial2.begin -
                                   // https://github.com/espressif/arduino-esp32/issues/5443
        tub.read();
    }
    tub.updateBaudRate(115200);

    xTaskCreatePinnedToCore(rxFlushLoop, "rxFlush", 2048, NULL, configMAX_PRIORITIES - 1, &rxFlushTask,
                            xPortGetCoreID());
    attachPanelInterrupt();

    webota
        .onStart([]() {
            logAdd('S', "Mise à jour du firmware commencée");
            detachInterrupt(digitalPinToInterrupt(PIN_5_PIN_DEF));
        })
        .onEnd([]() {
            prefs.putString("rstWhy", "update firmware");
            logAdd('S', "Mise à jour du firmware terminée, redémarrage");
            logSaveFlash();
            attachPanelInterrupt();
        })
        .onError([](ota_error_t error) {
            Serial.printf("OTA error %u\n", error);
            attachPanelInterrupt();
        });

    webota.init(8080, "/update");

    // start telnet server
    server.begin();
    server.setNoDelay(true);

    // start web
    const char* collect[] = {"If-None-Match"};
    webserver.collectHeaders(collect, 1);
    webserver.on("/", handleRoot);
    webserver.on("/send", handleSend);
    webserver.on("/api/status", handleApiStatus);
    webserver.on("/api/mem", HTTP_GET, handleApiMem);
    webserver.on("/api/info", HTTP_GET, handleApiInfo);
    webserver.on("/api/init", HTTP_GET, handleApiInit);
    webserver.on("/api/cmd", handleApiCmd);
    webserver.on("/api/target", handleApiTarget);
    webserver.on("/api/mode", handleApiMode);
    webserver.on("/api/finish", HTTP_POST, handleApiFinish);
    webserver.on("/api/wifireset", HTTP_POST, handleApiWifiReset);
    webserver.on("/api/wifi", HTTP_GET, handleApiWifiGet);
    webserver.on("/api/wifi/scan", HTTP_POST, handleApiWifiScan);
    webserver.on("/api/wifi/connect", HTTP_POST, handleApiWifiConnect);
    webserver.on("/api/wifi/strongest", HTTP_POST, handleApiWifiStrongest);
    webserver.on("/api/config", HTTP_GET, handleApiConfigGet);
    webserver.on("/api/config", HTTP_POST, handleApiConfigPost);
    webserver.on("/api/mqtt", HTTP_GET, handleApiMqttGet);
    webserver.on("/api/mqtt", HTTP_POST, handleApiMqttPost);
    webserver.on("/api/history", handleApiHistory);
    webserver.on("/api/history7", HTTP_GET, handleApiHistory7);
    webserver.on("/api/hist", HTTP_GET, handleApiHist);
    webserver.on("/api/hist/cfg", handleApiHistCfg);
    webserver.on("/api/log", handleApiLog);
    webserver.on("/api/time", HTTP_POST, handleApiTime);
    webserver.on("/api/ota", HTTP_POST, handleApiOta);
    webserver.on("/api/log/clear", HTTP_POST, handleApiLogClear);
    webserver.on("/api/log/note", HTTP_POST, handleApiLogNote);
    webserver.on("/api/log/sniff", HTTP_POST, handleApiSniff);
    webserver.on("/api/log/frames", HTTP_POST, handleApiLogFrames);
    webserver.on("/api/learn", HTTP_GET, handleApiLearn);
    webserver.on("/api/queue/clear", HTTP_POST, handleApiQueueClear);
    webserver.on("/api/restart", HTTP_POST, handleApiRestart);
    webserver.on("/api/sendhex", HTTP_POST, handleApiSendHex);
    webserver.on("/api/spy", HTTP_GET, handleApiSpy);
    webserver.on("/api/spy/mode", HTTP_POST, handleApiSpyMode);
    webserver.on("/api/spy/clear", HTTP_POST, handleApiSpyClear);
    webserver.on("/api/keys", HTTP_GET, handleApiKeysGet);
    webserver.on("/api/keys", HTTP_POST, handleApiKeysPost);
    webserver.on("/api/sched", HTTP_GET, handleApiSchedGet);
    webserver.on("/api/sched", HTTP_POST, handleApiSchedPost);
    webserver.on("/api/clock", HTTP_GET, handleApiClockGet);
    webserver.on("/api/clock", HTTP_POST, handleApiClockPost);
    webserver.on("/api/clock/sync", HTTP_POST, handleApiClockSync);
    webserver.on("/api/clock/fread", HTTP_POST, handleApiFilterRead);
    webserver.on("/api/filter/write", HTTP_POST, handleApiFilterWrite);
    webserver.on("/api/veille", HTTP_GET, handleApiVeilleGet);
    webserver.on("/api/bath", HTTP_GET, handleApiBathGet);
    webserver.on("/api/bath", HTTP_POST, handleApiBathPost);
    webserver.on("/api/bath/cancel", HTTP_POST, handleApiBathCancel);
    webserver.on("/api/veille", HTTP_POST, handleApiVeillePost);
    webserver.on("/manifest.webmanifest", handleManifest);
    webserver.on("/icon-180.png", handleIcon180);
    webserver.on("/icon-192.png", handleIcon192);
    webserver.on("/icon-512.png", handleIcon512);
    webserver.begin();
    webSocket.begin();
    webSocket.onEvent(webSocketEvent);

    if (mqttEnabled) {
        setupHomeAssistant();
    } else {
        Serial.println("MQTT disabled (no broker configured)");
    }

    esp_task_wdt_init(WDT_TIMEOUT, true);  // enable panic so ESP32 restarts
    esp_task_wdt_add(NULL);                // add current thread to WDT watch
    lastWebServe = millis();
    Serial.println("End of setup");
    digitalWrite(LED_BUILTIN, LOW);
}

/*
 * waitforGLBytes checks the first byte in the serial buffer
 * since we've cleared the serial buffer when pin5 went low
 * there will only be data meant for our panel in the buffer.
 * Depending on the message type, wait for the expected number
 * of bytes to be available with a timeout of 2.5 ms
 * returns number of bytes to read
 */
int waitforGLBytes() {
    int msgLength = glFrameLen(tub.peek());
    if (msgLength == 0) {
        tub.read();
        badStartBytes++;
        return 0;
    }
    // we'll wait here for up to 2.5ms until the expected number of bytes are available
    unsigned long startTime = micros();
    while (tub.available() < msgLength) {
        if (micros() - startTime >= readBytesTimeout) {
            readTimeouts++;
            return 0;
        }
    }
    return msgLength;
}

void readSerial(bool panelSelect) {
    // is data available and we are selected
    if ((panelSelect == LOW) && (tub.available() > 0)) {
        int msgLength = waitforGLBytes();
        // only do something if we've got a message
        if (msgLength > 0) {
            uint8_t buf[GL_FA_LEN];
            tub.read(buf, msgLength);
            handleMessage(msgLength, buf);
        }
    } else if (panelSelect == HIGH) {
        if (spyMode) {
            spyRead();  // another panel's turn: record its frames (also feeds the button capture)
        } else if (sniffOn) {
            sniffRead();  // another panel's turn: look for its button codes
        }
    }
}

void setState(const char* s) {
    if (state != s) state = s;
}

void loop() {
    bool panelSelect = (GPIO.in >> PIN_5_PIN_DEF) & 0x1;  // LOW when we are meant to read data
    readSerial(panelSelect);

    if (panelSelect == HIGH || !panelDetected) {  // Controller talking to other topside panels - we are in effect idle

        if (panelSelect == HIGH) {
            if (!panelDetected) logAdd('S', "Signal de sélection détecté, le spa nous donne la main pour les commandes");
            panelDetected = true;
        } else {
            setState("Panel select (pin5) not detected");
        }

        // The manual update page (port 8080) and telnet only wait for a new connection here: checking 20 times
        // a second is plenty (each check is a call into the network stack, and the loop turns thousands of times
        // a second). An upload in progress is handled inside webota.handle() itself.
        static unsigned long lastAccept = 0;
        if (millis() - lastAccept >= 50) {
            lastAccept = millis();
            webota.handle();
            telnetLoop();
        }

        // The webserver and websocket can block for a while, so while commands wait they only get a short
        // turn once a second instead of never (never made the page unreachable when a command got stuck)
        if (sendBuffer.isEmpty() || !panelDetected || (millis() - lastWebServe >= WEB_SLICE_MS)) {
            lastWebServe = millis();
            webserver.handleClient();
            webSocket.loop();

            // The status is built a few times a second (not at every turn of the loop), in a fixed buffer,
            // and sent only when it changed
            static unsigned long lastJsonAt = 0;
            if (millis() - lastJsonAt >= WS_STATUS_MS) {
                lastJsonAt = millis();
                if (webSocket.connectedClients(false) > 0) {
                    static char cur[STATUS_JSON_MAX];
                    static char sent[STATUS_JSON_MAX] = "";
                    size_t n = statusJson(cur, sizeof(cur));
                    if (strcmp(cur, sent) != 0) {
                        webSocket.broadcastTXT(cur, n);
                        memcpy(sent, cur, n + 1);
                    }
                }
            }
        }
    }

    if (((millis() / 1000) - lastUptime) >= 15) {
        lastUptime = millis() / 1000;
    }

    haCmdTick();
    haSnapshot();
    historyTick();
#ifndef LIGHT_UI
    schedTick();   // Semaine type: not in the light firmware (an automation in Home Assistant replaces it)
#endif
    bathTick();
    finishTick();
    clockTick();
    veilleTick();
    wifiTick();
    hfTick();
    targetPeekTick();
    watchdogTick();
    heartbeatTick();
    netCheckTick();
    logTick();

    esp_task_wdt_reset();
}

// GET /api/init -> what the page needs when it opens, in one request instead of five (each request is a new
// connection, and the module serves one per turn of its loop):
// {"info":…, "config":…, "keys":…, "sched":…, "veille":…} (same content as /api/info, /api/config, …)
void handleApiInit() {
    if (tubTargetTemp < 0) peekWanted = true;   // the page opens without the set point: read it (Warm, once)
    webserver.setContentLength(CONTENT_LENGTH_UNKNOWN);
    webserver.send(200, "application/json", "{\"info\":" + infoJson());
    webserver.sendContent(",\"config\":" + configJson());
    webserver.sendContent(",\"keys\":" + keysJson());
    webserver.sendContent(",\"sched\":" + schedJson());
    webserver.sendContent(",\"veille\":" + veilleJson() + "}");
    webserver.sendContent("");
}

// ---------------------------------------------------------------------------
// Frames received in our slot
// ---------------------------------------------------------------------------

void logUnknown(const uint8_t* buf, size_t len) {
    static uint8_t last[GL_FA_LEN];
    static size_t lastLen = 0;
    if (len == lastLen && memcmp(buf, last, len) == 0) return;
    memcpy(last, buf, len);
    lastLen = len;
    char h[GL_FA_LEN * 2 + 1];
    glHex(buf, 0, len, h);
    logAdd('E', "Message inconnu : " + String(h));
}

void handleStatusFrame(const uint8_t* b, size_t len) {
    GlStatus s;
    if (!glDecodeFA(b, len, s)) {
        logUnknown(b, len);
        return;
    }
    static uint8_t prev[GL_FA_LEN];
    static bool havePrev = false;

    // Fields read from every FA frame, whatever the display shows (clock and filter menus included)
    faAt = millis();
    memcpy(faBuf, b, GL_FA_LEN);
    faMenu = s.menu;
    if (isdigit(b[2]) && isdigit(b[3]) && isdigit(b[4]) && isdigit(b[5])) {
        // a clock or filter value; in the menus it blinks with one field blanked ("  00", "23  ")
        memcpy(faFull, b + 2, 4);
        faFull[4] = 0;
        faFullAt = faAt;
        if (s.menu >= 0x47 && s.menu <= 0x4b) {
            memcpy(fvals[s.menu - 0x47], faFull, 5);
            fvalsAt = nowEpoch();
        }
    }
    if (s.hour >= 0) {
        spaHour = s.hour;
        spaMin = s.minute;
    } else if (s.hour == -1) {
        spaHour = -1;
        spaMin = -1;
    }

    // Acknowledgement: the controller echoes the button code. Going back to all zeros is only the release of
    // the previous press, so it does not count (counting it made the next command look accepted when it was lost).
    if (!havePrev || memcmp(prev + 17, s.cmd, 5) != 0) {
        if (commandPending && !sendBuffer.isEmpty() && !s.cmdIdle) {
            String h = headHex();
            char c[11];
            glHex(s.cmd, 0, 5, c);
            logAdd('T', "Acceptée : " + cmdName(h) + " (" + String(headTries) + " envois), réponse cmd=" + c);
            dropHead();
            cmdAckCount++;
            cmdTimeUs = (int)timeSinceMsgStart;
        }
        if (!s.cmdIdle) glHex(s.cmd, 0, 5, haRaw3);
    }

    char clean[5];
    glCleanDisp(s.disp, clean);

    if (s.isStatus) {
        // pumps, heater, light
        static const float P1[4] = {0, POWER_PUMP1_LOW, POWER_PUMP1_HIGH, POWER_PUMP1_HIGH};
        static const float P2[4] = {0, POWER_PUMP2_LOW, POWER_PUMP2_HIGH, POWER_PUMP2_HIGH};
        pump1Lvl = s.pump1Lvl;
        pump2Lvl = s.pump2Lvl;
        pump3Lvl = (b[6] >> 4) & 0x03;
        spaFilt = (b[8] & 0x08) != 0;
        spaO3 = (b[12] & 0x02) != 0;
        blowerLvl = (b[6] >> 6) & 0x03;
        pump1State = min<int>(pump1Lvl, PUMP1_STATE_HIGH);
        pump2State = min<int>(pump2Lvl, PUMP2_STATE_HIGH);
        heaterVal = s.heat <= 2 ? s.heat : 0;
        if (s.heat == 0) heaterState = false;
        else if (s.heat == 1 || s.heat == 2) heaterState = true;  // 2: checking the temperature, heater off (false would flicker)
        if (s.lightNib == 0) lightState = false;
        else if (s.lightNib == 3) lightState = true;
        tubpowerCalc = P1[pump1Lvl] + P2[pump2Lvl] + (s.heat == 1 ? POWER_HEATER : 0);  // 2: heater not powered

        // temperature, or the set point while its menu is open
        if (s.isTemp) {
            if (s.menu == MENU_SET_TEMP) {
                tubTargetTemp = s.tempC;
            } else {
                tubTemp = s.tempC;
                tubTempLast = s.tempC;
                static unsigned long tAtMs = 0;
                if (!tubTempAt || millis() - tAtMs > 30000) { tAtMs = millis(); tubTempAt = nowEpoch(); }
            }
        } else {
            notePanelMsg(clean);  // "----"
            // 4.0.11: "----" on the normal display means no current reading (Sleep or Economy outside a filter
            // cycle): the water temperature becomes unknown, the last reading stays in tubTempLast / tubTempAt.
            // Before, the last value stayed in tubTemp and was shown, recorded and sent to Home Assistant as current.
            if (s.menu == MENU_IDLE && strcmp(clean, "----") == 0) tubTemp = -1;
        }

        // mode and menu, only when they changed (bytes 8 low nibble to 21, as before)
        bool rawChanged = !havePrev || (prev[8] & 0x0F) != (b[8] & 0x0F) || memcmp(prev + 9, b + 9, 13) != 0;
        if (rawChanged) {
            haRaw[0] = "0123456789abcdef"[b[8] & 0x0F];
            glHex(b, 9, 22, haRaw + 1);

            // Mode nibble (byte 8): low 3 bits = mode (1 Standard, 2 Economy, 3 Standard for 1 h from Economy, 4 Sleep),
            // bit 3 = filter cycle running (spaFilt). Seen on 02/12/2026 during a filter cycle: 6c Sleep, 69 Standard,
            // 6a Economy, where 3.x read 9 as "Circulation" and a as "Cleaning" with no mode, so a successful change to
            // Economy was read as Standard. While the mode menu is open the nibble shows the mode being chosen: the
            // current mode (modeIdx) is then left as it is.
            bool modeMenu = s.menu == MENU_MODE;
            switch (s.modeNib & 0x07) {
                case 0x4: setState("Sleep"); if (!modeMenu) setModeIdx(MODE_IDX_SLP); break;
                case 0x1: setState("Standard"); if (!modeMenu) setModeIdx(MODE_IDX_STD); break;
                case 0x2: setState("Economy"); if (!modeMenu) setModeIdx(MODE_IDX_ECO); break;
                case 0x3: setState("Std in Eco"); if (!modeMenu) setModeIdx(MODE_IDX_STD); break;  // Standard for 1 hour only
                default: state = "Unknown " + String(s.modeNib, HEX); break;
            }
            if (s.menu == MENU_MODE) {
                setState("Set Mode");
            } else if (s.menu == MENU_SET_TEMP) {
                setState("Set Temperature");
            } else if (s.menu == MENU_STANDBY) {
                // Standby (ML700 guide p.2): Warm or Cool then Jets 2 stops every function, e.g. to change
                // the filter; any key leaves it, and the spa goes back to normal by itself after 1 hour.
                setState("Standby");
            } else if (s.menu != MENU_IDLE) {
                state = "menu " + faHexStr(9, 10);
            }

            if (s.hour >= 0) {
                char t[6];
                snprintf(t, sizeof(t), "%02d:%02d", s.hour, s.minute);
                if (timeString != t) timeString = t;
            } else if (s.hour == -1 && timeString != "--:--") {
                timeString = "--:--";
            }
        }

        // Log status changes, but not the clock ticking every minute (bytes 2-13 and 16-22)
        if (!havePrev || memcmp(prev + 2, b + 2, 12) != 0 || memcmp(prev + 16, b + 16, 7) != 0) {
            if (logFrames) logAdd('R', "'" + String(clean) + "' " + state + " | " + faHexStr(2, 23));
        }
    } else {
        // the display shows text instead of the temperature (error codes, messages)
        notePanelMsg(clean);
        if (s.menu == MENU_STANDBY && state != "Standby") {  // Standby: the display shows text, not the temperature
            setState("Standby");
        }
        if (!havePrev || memcmp(prev + 2, b + 2, 12) != 0) {
            if (logFrames) logAdd('R', "Affichage '" + String(clean) + "' | " + faHexStr(2, 23));
            glHex(b, 2, 14, haRaw2);
        }
    }

    memcpy(prev, b, GL_FA_LEN);
    havePrev = true;
}

void handleMessage(size_t len, const uint8_t* buf) {
    // our turn: send a waiting command first, everything else comes after
    if (buf[0] == 0xFA) {
        sendCommand();
    }
    spyRecord(buf, len, 1);  // after our reply, so the spy never delays it

    if (buf[0] == 0xFA) {
        handleStatusFrame(buf, len);
    } else if (buf[0] == 0xFB) {
        if (sniffOn) notePanelButton(buf, "notre créneau");
        glHex(buf, 0, GL_FB_LEN, haFb);
    } else if (!(buf[0] == 0xAE && buf[1] == 0x0D)) {
        logUnknown(buf, len);
    }
    // AE 0D frames: nothing is decoded from them yet (the spy records them)
}

unsigned long lastCmdTime = 0;
void sendCommand() {
    if (sendBuffer.isEmpty()) {
        return;
    }
    // Without the pin 5 signal we can't know when it is our turn; sending anyway talks over the controller
    if (!panelDetected) {
        return;
    }
    if ((millis() - lastCmdTime) < 400) {
        return;
    }
    lastCmdTime = millis();
    commandPending = true;
    digitalWrite(RTS_PIN_DEF, HIGH);
    digitalWrite(LED_BUILTIN, HIGH);

    timeSinceMsgStart = micros() - msgStartTime;
    delayMicroseconds(delayTime);
    const uint8_t* frame = sendBuffer.head();
    tub.write(frame, GL_FB_LEN);
    bool lost = digitalRead(PIN_5_PIN_DEF) != LOW;
    // wait for tx to finish
    tub.flush(true);
    delay(1);
    digitalWrite(RTS_PIN_DEF, LOW);
    digitalWrite(LED_BUILTIN, LOW);

    // Logging only now: it takes time (serial port, text), which must not delay our reply on the bus
    headTries++;
    char hx[GL_FB_LEN * 2 + 1];
    glHex(frame, 0, GL_FB_LEN, hx);
    if (headTries == 1) logAdd('T', "Envoi " + cmdName(hx) + " " + hx);
    if (lost) {
        logAdd('E', "Signal de sélection changé pendant l'envoi, " + cmdName(hx) + " perdue");
        delayTime = DELAY_TIME_DEFAULT;
        dropHead();
    }
}

// Remember display text that isn't a temperature (already cleaned)
void notePanelMsg(const char* clean) {
    if (!clean[0]) return;
    if (panelMsg != clean) {
        telnetSend(String("display: ") + clean);
        panelMsg = clean;
    }
    panelMsgSeen = millis();
}
