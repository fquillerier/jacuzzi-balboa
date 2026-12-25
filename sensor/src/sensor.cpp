// Spa Balboa GL/EL controller on an ESP32: reads the RS485 bus as an extra topside panel, sends button presses,
// serves the web page (port 80, WebSocket 81).
//
// 5.0.0 : sur le socle commun (fquillerier/esp32-socle) : Wi-Fi, page, journal, mise à jour, surveillance, MQTT.
// Le décodage du bus, les commandes, le bain, « J'ai fini », la veille, l'horloge et la filtration restent ici.
//
// Tasks:
//  - Arduino loop (core 1): the bus (time-critical), then, only when the bus is free, the socle (web page,
//    network, update, surveillance) and the WebSocket. Owns all the spa state.
//  - rxFlush (core 1, top priority): clears the RX buffer at each falling edge of the panel-select signal.
//  - socle tasks (core 0): MQTT, update download, background work.

#include <Socle.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <esp_task_wdt.h>
#include <nvs.h>
#include <esp_system.h>
#include <driver/uart.h>
#include <freertos/queue.h>
#include <WebSocketsServer.h>
#include <Preferences.h>

// Les gestionnaires de la page écrivent sur le serveur web du socle.
#define webserver (*socle::web().serveur())

#include "glframe.h"

// ************************************************************************************************
// Start of config
// ************************************************************************************************

#define WDT_TIMEOUT 30

// Generic ESP32 DevKit boards don't define the on-board LED; it is GPIO2 on most of them
#ifndef LED_BUILTIN
#define LED_BUILTIN 2
#endif

#define FW_VERSION "5.8.0"

// Name of the setup hotspot shown on the phone on first start (or when the saved WiFi is not reachable)
#define SETUP_AP_NAME "Jacuzzi-Setup"
// Réglages du spa (espace « jacuzzi » de la mémoire des réglages, inchangé depuis la 4.x)
Preferences prefs;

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

// 5.6.10 : un téléphone parti sans fermer la page (hors du Wi-Fi, écran verrouillé) ne lit plus. broadcastTXT() attendait
// 10 s à chaque envoi, tant que le réseau n'abandonnait pas la connexion (9 min le 23/12) : bus non lu, commandes perdues.
// Ici, un appareil dont le tampon est plein est sauté, sans attendre, et déconnecté au bout de 5 s.
void logAdd(char type, const String& msg);
class ServeurEtat : public WebSocketsServer {
  public:
    explicit ServeurEtat(uint16_t port) : WebSocketsServer(port) {}
    // Rend false si un appareil a été sauté : l'état lui sera représenté au tour suivant.
    bool diffuser(const char* d, size_t n) {
        bool tous = true;
        for (uint8_t i = 0; i < WEBSOCKETS_SERVER_CLIENT_MAX; i++) {
            WSclient_t* c = &_clients[i];
            if (!clientIsConnected(c) || c->status != WSC_CONNECTED) {
                pleinDepuis_[i] = 0;
                continue;
            }
            // Prêt à écrire : lwIP garantit alors plus de 2,8 Ko libres, l'état (1,1 Ko au plus) part d'un coup.
            int fd = c->tcp->fd();
            fd_set pret;
            FD_ZERO(&pret);
            if (fd >= 0) FD_SET(fd, &pret);
            struct timeval zero = {0, 0};
            if (fd >= 0 && select(fd + 1, nullptr, &pret, nullptr, &zero) > 0) {
                pleinDepuis_[i] = 0;
                sendTXT(i, d, n);
                continue;
            }
            tous = false;
            if (!pleinDepuis_[i]) {
                pleinDepuis_[i] = millis() | 1;
            } else if (millis() - pleinDepuis_[i] > 5000) {
                pleinDepuis_[i] = 0;
                logAdd('S', "Page déconnectée : " + c->tcp->remoteIP().toString() + " ne lit plus l'état du spa");
                clientDisconnect(c);  // sans message de fermeture : il attendrait lui aussi 10 s
            }
        }
        return tous;
    }

  private:
    unsigned long pleinDepuis_[WEBSOCKETS_SERVER_CLIENT_MAX] = {};
};
ServeurEtat webSocket(81);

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
#define TEST_TIMEOUT_MS 1500UL        // a key tried from Dépannage: given up sooner, alone, so the next ones can go
#define WEB_SLICE_MS 1000UL           // serve the page at least once a second, even while sending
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
uint32_t badFrames = 0;               // status frames refused: wrong check byte
// Last FA status frame, for the procedures that walk through the panel menus (spaclock.h)
uint8_t faBuf[GL_FA_LEN] = {0};       // the whole frame
uint8_t faMenu = 0xFF;                // byte 9: MENU_IDLE, MENU_MODE, MENU_SET_TEMP, MENU_STANDBY… (0xFF: none seen yet)
int spaHour = -1;                     // spa clock from bytes 14-15 (-1: not set / not seen yet)
int spaMin = -1;
unsigned long faAt = 0;               // millis() of the last FA frame
uint32_t cmdAckCount = 0;             // commands acknowledged by the controller since boot
// Keys tried from Dépannage: number of the last one queued, of the last one finished, and the last results (several
// can finish between two statuses): the echo ("0d"), "-" no answer, "!" lost (selection signal), "x" cancelled.
#define TEST_KEEP 6
uint32_t testSeq = 0;
uint32_t testDone = 0;
char testRes[TEST_KEEP][3] = {""};   // result of test n: [n % TEST_KEEP]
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
bool spaFilt = false;                // filter cycle running: byte 12, bit 1 = F1, bit 2 = F2 (bit 0 = mode menu open)
bool spaO3 = false;                  // ozonator on (O3 on the keypad): bit 3 of the mode nibble (byte 8). Off while pump 1 runs at high speed (23/12/2026)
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
bool queueKey(const String& hex, bool test = false);
extern int lcIdx;
void pumpSeen(int i, int from, int to);
void journalEquip(const uint8_t niv[4], uint8_t cycles, bool chauffe);  // couleur.h
unsigned long pumpOnMs[2] = {0, 0};  // depuis quand la pompe tourne (0 = arrêtée)
extern int lcPresses;
String headHex();
void dropHead(const char* res);
int queueClear();
void restartWith(const String& why);
void attachPanelInterrupt();
int timeToTempMin();
String faHexStr(int from, int to);
String faDispText();
bool faStatusDisp();
void logAdd(char type, const String& msg);

#include "weblog.h"
#include "socle_spa.h"
#include "webui.h"
extern bool finPend, finSeq;          // finish.h
#include "webstatus.h"
#include "spy.h"
#include "keys.h"
#include "veille.h"
#include "histfile.h"
#include "labels.h"
#include "bath.h"
#include "finish.h"
#include "spaclock.h"
#include "couleur.h"
#include "spa_ha.h"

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
    if (h == COMMAND_UP) return "Chaud";
    if (h == COMMAND_DOWN) return "Froid";
    if (h == COMMAND_TIME) return "Heure";
    if (h == COMMAND_CHANGE_MODE) return "Mode / Prog";
    if (h == COMMAND_AUX) return "Blower";
    if (h == COMMAND_JET1) return "Pompe 1";
    if (h == COMMAND_JET2) return "Pompe 2";
    if (COMMAND_JET3.length() && h == COMMAND_JET3) return "Pompe 3";
    if (h == COMMAND_EMPTY) return "Vide";
    if (h == COMMAND_LIGHT) return "Éclairage";
    if (h == COMMAND_INVERT) return "Inverser l'écran";
    return "code inconnu";
}

// Queue one button press. The code is checked here (18 hex characters, "fb06…"): a bad code can no longer
// reach the bus or overflow the 9-byte send buffer.
bool queueKey(const String& hex, bool test) {
    uint8_t f[GL_FB_LEN];
    if (!glParseKey(hex.c_str(), f)) {
        logAdd('E', "Code de touche invalide, ignoré : '" + hex.substring(0, 40) + "'");
        return false;
    }
    if (!sendBuffer.enqueue(f, test)) {
        logAdd('E', "File de commandes pleine, " + cmdName(hex) + " ignorée");
        return false;
    }
    if (test) testSeq++;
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

void testEnd(const char* res) {
    testDone++;
    strlcpy(testRes[testDone % TEST_KEEP], res, sizeof(testRes[0]));
}

// Remove the first queued command (sent and accepted, or given up). res: result shown if it was a key test
void dropHead(const char* res) {
    if (sendBuffer.headIsTest()) {
        testEnd(res);
    }
    sendBuffer.dequeue();
    commandPending = false;
    headSince = 0;
    headTries = 0;
}

int queueClear() {
    int n = sendBuffer.itemCount();
    while (testDone != testSeq) testEnd("x");
    sendBuffer.clear();
    commandPending = false;
    headSince = 0;
    headTries = 0;
    return n;
}

void hfFlush();
// Redémarrage propre par le socle : l'historique est écrit d'abord (avantRedemarrage, dans setup).
void restartWith(const String& why) { socle::noyau().redemarrer(why.c_str()); }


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

void watchdogTick() {
    unsigned long now = millis();

    // A command that never gets accepted: drop the whole queue (the rest depends on it, e.g. temperature steps)
    if (!sendBuffer.isEmpty()) {
        if (headSince == 0) {
            headSince = now;
        } else if (sendBuffer.headIsTest()) {
            if (now - headSince > TEST_TIMEOUT_MS) {
                logAdd('W', "Essai sans réponse du spa : " + headHex() + " (" + String(headTries) + " envois)");
                dropHead("-");
            }
        } else if (now - headSince > CMD_TIMEOUT_MS) {
            String h = headHex();
            String why = headTries == 0 ? " (notre tour n'est pas venu, vérifiez le signal de sélection, circuit 2)" : " (le spa n'a pas répondu)";
            int n = queueClear();
            logAdd('E', "Pas de réponse à " + cmdName(h) + " " + h + " après " + String(headTries) + " envois" + why +
                            ", file vidée (" + String(n) + ")");
        }
    }

    static unsigned long lastSlow = 0;
    if (now - lastSlow < 1000) return;
    lastSlow = now;

    // (Wi-Fi perdu, page qui ne répond plus, mémoire : la surveillance du socle s'en charge depuis la 5.0.0.)

    // Pin 5 pulses, checked every 5 s
    static unsigned long p5Check = 0;
    static bool p5Lost = false;
    if (now - p5Check >= 5000) {
        p5Check = now;
        uint32_t e = pin5Edges;
        pin5Edges = 0;
        uint32_t rate = e / 5;
        static unsigned long rateLogAt = 0;
        // 5.5.7 : le rythme varie normalement (12 à 40/s selon l'activité du spa) : il n'est plus noté à chaque
        // variation, seulement une fois après le démarrage, puis s'il devient anormal (signal parasité).
        if (rate > 0 && (rateLogAt == 0 || (rate > 20000 && now - rateLogAt > 600000))) {
            rateLogAt = now;
            logAdd(rate > 20000 ? 'E' : 'S', "Sélection (circuit 2) : " + String(rate) + " impulsions/s" + (rate > 20000 ? " (trop, signal parasité ?)" : ""));
        }
        pin5Rate = rate;
        // 4.0.18: no pulse for 5 s means the signal is stuck. Stuck low, the loop took every byte on the bus for
        // ours, could send over the controller and never served the page (restart after 60 s with a misleading
        // reason). The panel counts as not detected again until the signal is seen high (loop()), and the
        // waiting commands are dropped.
        // 5.5.7 : pas pendant les 15 premières secondes (le comptage commence avec le bus : faux « absent » au démarrage)
        if (e == 0 && panelDetected && !p5Lost && now > 15000) {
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
    // 5.5.4 : plus de ligne « Mémoire libre » : le Bilan du socle (toutes les 6 h) donne déjà la mémoire.

    // Serial noise summary, once a minute
    static unsigned long noiseCheck = 0;
    if (now - noiseCheck >= 60000) {
        noiseCheck = now;
        // 5.5.4 : au démarrage, le module prend le bus en pleine trame : quelques octets sans début reconnu les 2
        // premières minutes, sans conséquence. Ensuite, quelques octets isolés (parasites) ne sont pas notés non plus :
        // seulement 50 octets inconnus ou plus en une minute, un message incomplet, ou 10 trames d'état abîmées (sur 340 environ).
        if (now < 120000UL || (badStartBytes < 50 && !readTimeouts && badFrames < 10)) {
            badStartBytes = 0;
            readTimeouts = 0;
            badFrames = 0;
        } else {
            logAdd('E', "RS485 dernière minute : " + String(badStartBytes) + " octets inconnus, " + String(readTimeouts) +
                            " messages incomplets, " + String(badFrames) + " trames abîmées ignorées");
            badStartBytes = 0;
            readTimeouts = 0;
            badFrames = 0;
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

void migration5();

// Socle commun (5.0.0) : identité, Wi-Fi, page, journal, mise à jour, surveillance, MQTT.
// 5.6.4 : la page répond seulement à http://spa.local ; « jacuzzi » reste le nom MQTT / HA.
// 5.6.7 : la mise à jour en ligne exige un fichier signé (cle_publique.h).
#include "cle_publique.h"
static const socle::Identite IDENTITE = {"jacuzzi", "Spa", FW_VERSION, "fquillerier/jacuzzi-balboa", SETUP_AP_NAME,
                                         SPA_CLE_PUBLIQUE, "spa"};

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, HIGH);
    pinMode(RTS_PIN_DEF, OUTPUT);   // jamais en émission sur le bus, même en mode installation
    digitalWrite(RTS_PIN_DEF, LOW);
    prefs.begin("jacuzzi", false);   // réglages du spa (inchangés depuis la 4.x)

    // Routes du spa, ajoutées avant le démarrage du socle (installées dès que le serveur démarre).
    // Lecture : publique ; action : protégée par le mot de passe s'il est défini.
    struct R { const char* p; HTTPMethod m; void (*f)(); bool prot; };
    static const R routes[] = {
        {"/send", HTTP_ANY, handleSend, true},
        {"/api/status", HTTP_GET, handleApiStatus, false},
        {"/api/mem", HTTP_GET, handleApiMem, false},
        {"/api/info", HTTP_GET, handleApiInfo, false},
        {"/api/init", HTTP_GET, handleApiInit, false},
        {"/api/cmd", HTTP_ANY, handleApiCmd, true},
        {"/api/target", HTTP_ANY, handleApiTarget, true},
        {"/api/mode", HTTP_ANY, handleApiMode, true},
        {"/api/couleur", HTTP_ANY, handleApiCouleur, true},
        {"/api/finish", HTTP_POST, handleApiFinish, true},
        {"/api/wifi/strongest", HTTP_POST, handleApiWifiStrongest, true},
        {"/api/config", HTTP_GET, handleApiConfigGet, false},
        {"/api/config", HTTP_POST, handleApiConfigPost, true},
        {"/api/history", HTTP_GET, handleApiHistory, false},
        {"/api/history7", HTTP_GET, handleApiHistory7, false},
        {"/api/hist", HTTP_GET, handleApiHist, false},
        {"/api/hist/cfg", HTTP_ANY, handleApiHistCfg, true},
        {"/api/log", HTTP_GET, handleApiLog, false},
        {"/api/time", HTTP_POST, handleApiTime, true},
        {"/api/ota", HTTP_POST, handleApiOta, true},
        {"/api/log/clear", HTTP_POST, handleApiLogClear, true},
        {"/api/log/note", HTTP_POST, handleApiLogNote, true},
        {"/api/log/sniff", HTTP_POST, handleApiSniff, true},
        {"/api/log/frames", HTTP_POST, handleApiLogFrames, true},
        {"/api/learn", HTTP_GET, handleApiLearn, false},
        {"/api/queue/clear", HTTP_POST, handleApiQueueClear, true},
        {"/api/restart", HTTP_POST, handleApiRestart, true},
        {"/api/sendhex", HTTP_POST, handleApiSendHex, true},
        {"/api/key/test", HTTP_POST, handleApiKeyTest, true},
        {"/api/labels", HTTP_GET, handleApiLabelsGet, false},
        {"/api/labels", HTTP_POST, handleApiLabelsPost, true},
        {"/api/spy", HTTP_GET, handleApiSpy, false},
        {"/api/spy/mode", HTTP_POST, handleApiSpyMode, true},
        {"/api/spy/clear", HTTP_POST, handleApiSpyClear, true},
        {"/api/keys", HTTP_GET, handleApiKeysGet, false},
        {"/api/keys", HTTP_POST, handleApiKeysPost, true},
        {"/api/clock", HTTP_GET, handleApiClockGet, false},
        {"/api/clock", HTTP_POST, handleApiClockPost, true},
        {"/api/clock/sync", HTTP_POST, handleApiClockSync, true},
        {"/api/clock/fread", HTTP_POST, handleApiFilterRead, true},
        {"/api/filter/write", HTTP_POST, handleApiFilterWrite, true},
        {"/api/veille", HTTP_GET, handleApiVeilleGet, false},
        {"/api/veille", HTTP_POST, handleApiVeillePost, true},
        {"/api/bath", HTTP_GET, handleApiBathGet, false},
        {"/api/bath", HTTP_POST, handleApiBathPost, true},
        {"/api/bath/cancel", HTTP_POST, handleApiBathCancel, true},
        {"/manifest.webmanifest", HTTP_GET, handleManifest, false},
        {"/icon-180.png", HTTP_GET, handleIcon180, false},
        {"/icon-192.png", HTTP_GET, handleIcon192, false},
        {"/icon-512.png", HTTP_GET, handleIcon512, false},
        // 5.5.2 : la page du socle demande /icone-180.png (et iOS /apple-touch-icon.png) : sans ces routes, le
        // socle servait sa maison générique à la place du logo du spa.
        {"/icone-180.png", HTTP_GET, handleIcon180, false},
        {"/apple-touch-icon.png", HTTP_GET, handleIcon180, false},
        {"/apple-touch-icon-precomposed.png", HTTP_GET, handleIcon180, false},
        {"/favicon.ico", HTTP_GET, handleIcon192, false},
    };
    for (const R& r : routes) socle::web().route(r.p, r.m, r.f, r.prot);

    // 5.5.0 : la sauvegarde des paramètres prend aussi les réglages du spa (programmes, codes des touches...),
    // rangés dans « jacuzzi » ; pas le bain programmé ni les états du moment.
    socle::sauvegarde().espaceApp("jacuzzi");
    for (const char* k : {"bath", "fvalsAt", "clkok", "socle5"}) socle::sauvegarde().exclure(k);
    socle::demarrer(IDENTITE, "5.0.0", INDEX_HTML_GZ, sizeof(INDEX_HTML_GZ));
    // 5.8.0 : mise à jour en cours : ni bus, ni historique, ni programmes, toute la mémoire pour elle.
    if (socle::maj().enInstallation()) return;
    haSetup();   // Home Assistant (spa_ha.h)
    bootCount = socle::noyau().numeroDemarrage();
    bootReason = socle::noyau().raisonDemarrage();
    socle::noyau().avantRedemarrage([] {
        hfFlush();      // et le fichier des relevés
    });

    keysLoad();   // button codes changed from the page
    bathLoad();   // bath planned with "Prêt pour…"
    logFrames = prefs.getBool("logfr", false);
    clockLoad();  // spa clock setting
    hfBegin();    // temperature log file (circular)
    veilleLoad(); // set-point rule for the sleep mode
    migration5();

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
    // 5.5.3 : comme la ligne « Radio CC1101 prête » des radiateurs, une ligne pour le matériel propre au spa
    logAdd('S', "Bus RS485 prêt (115200 bauds), signal de sélection sur le circuit 2 (J70)");

    webSocket.begin();
    webSocket.onEvent(webSocketEvent);

    lastWebServe = millis();
    digitalWrite(LED_BUILTIN, LOW);
}

// 5.0.0 : une seule fois après la 4.x. La Semaine type, le firmware léger et l'ancien journal disparaissent ; les
// réglages MQTT et le nom affiché passent au socle (le mot de passe MQTT aussi, il n'est jamais renvoyé).
void migration5() {
    if (prefs.getBool("socle5", false)) return;
    Preferences& s = socle::noyau().reglagesSocle();
    String hote = prefs.getString("mqttHost", "");
    if (hote.length()) {
        long port = prefs.getString("mqttPort", "1883").toInt();
        s.putBool("mq_actif", true);
        s.putString("mq_hote", hote);
        s.putUShort("mq_port", (uint16_t)port);
        s.putString("mq_util", prefs.getString("mqttUser", ""));
        s.putString("mq_mdp", prefs.getString("mqttPass", ""));
        s.putBool("mq_tls", port == 8883);
    }
    String titre = prefs.getString("uiTitle", "");
    if (titre.length()) s.putString("titre", titre);
    const char* anciennes[] = {"mqttHost", "mqttPort", "mqttUser", "mqttPass", "sched", "sched401", "logbak", "boots", "rstWhy"};
    for (const char* k : anciennes) prefs.remove(k);
    if (LittleFS.begin(true)) {
        LittleFS.remove("/journal.txt");
        LittleFS.remove("/journal.tmp");
    }
    prefs.putBool("socle5", true);
    logAdd('S', "Passage au socle commun : réglages repris, Semaine type et ancien journal retirés");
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

// 5.5.3 : comme « pilotage … » sur les radiateurs, une ligne quand le mode ou la consigne du spa change, quelle
// que soit la source (page, clavier, programme), une fois la valeur stable 10 s (pas une ligne par appui sur +).
void journalEtatTick() {
    static int lMode = -2, cMode = -2;
    static double lT = -2, cT = -2;
    static unsigned long depuis = 0;
    if (modeIdx < 0 || tubTargetTemp < 0) return;
    if (modeIdx != cMode || tubTargetTemp != cT) {
        cMode = modeIdx;
        cT = tubTargetTemp;
        depuis = millis();
        return;
    }
    if ((cMode == lMode && cT == lT) || millis() - depuis < 10000) return;
    static const char* NOMS[] = {"Standard", "Économie", "Veille"};
    char b[64];
    snprintf(b, sizeof(b), "Spa : mode %s, consigne %.1f °C", cMode >= 0 && cMode <= 2 ? NOMS[cMode] : "?", cT);
    logAdd('R', b);
    lMode = cMode;
    lT = cT;
}

void setState(const char* s) {
    if (state != s) state = s;
}

// 5.6.8 : ce qui bloque la boucle plus de 2 s est noté au journal (le bus n'est pas lu pendant ce temps).
static void noterBlocage(unsigned long& depuis, const char* quoi) {
    unsigned long d = millis() - depuis;
    if (d > 2000) logAdd('S', "Module bloqué " + String(d / 1000.0, 1) + " s pendant : " + quoi);
    depuis = millis();
}

void loop() {
    if (socle::maj().enInstallation()) {
        socle::boucle();
        return;
    }
    unsigned long t = millis();
    bool panelSelect = (GPIO.in >> PIN_5_PIN_DEF) & 0x1;  // LOW when we are meant to read data
    readSerial(panelSelect);
    noterBlocage(t, "lecture du bus");

    if (panelSelect == HIGH || !panelDetected) {  // Controller talking to other topside panels - we are in effect idle

        if (panelSelect == HIGH) {
            if (!panelDetected) logAdd('S', "Signal de sélection détecté, le spa nous donne la main pour les commandes");
            panelDetected = true;
        } else {
            setState("Panel select (pin5) not detected");
        }

        // Le socle (page, réseau, mise à jour, MQTT, surveillance) et le WebSocket ne tournent que quand le bus est
        // libre ; pendant que des commandes attendent, ils n'ont qu'un tour par seconde (comme la page avant 5.0).
        if (sendBuffer.isEmpty() || !panelDetected || (millis() - lastWebServe >= WEB_SLICE_MS)) {
            lastWebServe = millis();
            socle::boucle();
            noterBlocage(t, "page, Wi-Fi ou MQTT");
            haTick();
            noterBlocage(t, "envoi à Home Assistant");
            lcTick();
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
                        if (webSocket.diffuser(cur, n)) memcpy(sent, cur, n + 1);
                    }
                }
            }
            noterBlocage(t, "envoi de l'état à la page");
        }
    }

    if (((millis() / 1000) - lastUptime) >= 15) {
        lastUptime = millis() / 1000;
    }

    bathTick();
    finishTick();
    clockTick();
    veilleTick();
    journalEtatTick();
    hfTick();
    targetPeekTick();
    watchdogTick();
    noterBlocage(t, "programmes du spa");

    esp_task_wdt_reset();
}


// GET /api/init -> what the page needs when it opens, in one request instead of five (each request is a new
// connection, and the module serves one per turn of its loop):
// {"info":…, "config":…, "keys":…, "veille":…} (same content as /api/info, /api/config, …)
void handleApiInit() {
    if (tubTargetTemp < 0) peekWanted = true;   // the page opens without the set point: read it (Warm, once)
    webserver.setContentLength(CONTENT_LENGTH_UNKNOWN);
    webserver.send(200, "application/json", "{\"info\":" + infoJson());
    socle::web().morceau(",\"config\":" + configJson());
    socle::web().morceau(",\"keys\":" + keysJson());
    socle::web().morceau(",\"veille\":" + veilleJson() + "}");
    socle::web().morceau("");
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
    // 5.6.7 : une trame abîmée (deux trames collées, octet perdu) n'est plus prise pour un état. L'espion l'a déjà notée.
    if (b[1] == 0x14 && !glCheckOk(b, len)) {
        badFrames++;
        return;
    }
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
            // 5.5.3 : le journal ne garde que l'important ; une commande acceptée du premier coup n'y va plus (le
            // résultat est écrit par l'action qui l'a demandée, les échecs en E). Plusieurs envois : on le note.
            if (headTries > 1) logAdd('T', "Acceptée : " + cmdName(h) + " après " + String(headTries) + " envois");
            char e[3];
            glHex(s.cmd, 0, 1, e);
            dropHead(e);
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
        pumpSeen(0, pump1Lvl, s.pump1Lvl);
        pumpSeen(1, pump2Lvl, s.pump2Lvl);
        pump1Lvl = s.pump1Lvl;
        pump2Lvl = s.pump2Lvl;
        pump3Lvl = (b[6] >> 4) & 0x03;
        spaFilt = (b[12] & 0x06) != 0;
        spaO3 = (b[8] & 0x08) != 0;
        blowerLvl = (b[6] >> 6) & 0x03;
        pump1State = min<int>(pump1Lvl, PUMP1_STATE_HIGH);
        pump2State = min<int>(pump2Lvl, PUMP2_STATE_HIGH);
        heaterVal = s.heat <= 2 ? s.heat : 0;
        if (s.heat == 0) heaterState = false;
        else if (s.heat == 1 || s.heat == 2) heaterState = true;  // 2: checking the temperature, heater off (false would flicker)
        if (s.lightNib == 0) lightState = false;
        else if (s.lightNib == 3) lightState = true;
        if (s.lightNib == 0 || s.lightNib == 3) lcSeen(lightState);
        if (s.menu == MENU_IDLE) {
            const uint8_t niv[4] = {(uint8_t)pump1Lvl, (uint8_t)pump2Lvl, pump3Lvl, blowerLvl};
            journalEquip(niv, b[12] & 0x06, s.heat != 0);
        }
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
            // bit 3 = ozonator on (spaO3), which runs during the filter cycles. Seen on 02/12/2026 during a filter cycle: 6c Sleep, 69 Standard,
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

        // 5.5.3 : les trames du spa ne vont plus dans le journal (elles restent visibles dans l'Espion).
    } else {
        // the display shows text instead of the temperature (error codes, messages)
        notePanelMsg(clean);
        if (s.menu == MENU_STANDBY && state != "Standby") {  // Standby: the display shows text, not the temperature
            setState("Standby");
        }
        if (!havePrev || memcmp(prev + 2, b + 2, 12) != 0) {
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
    if (lost) {
        logAdd('E', "Signal de sélection changé pendant l'envoi, " + cmdName(hx) + " perdue");
        delayTime = DELAY_TIME_DEFAULT;
        dropHead("!");
    }
}

// Remember display text that isn't a temperature (already cleaned)
void notePanelMsg(const char* clean) {
    if (!clean[0]) return;
    if (panelMsg != clean) {
        panelMsg = clean;
    }
    panelMsgSeen = millis();
}
