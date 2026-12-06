// 4.0.16: "Wi-Fi connected but the module no longer answers".
// On 06.12 the page stopped answering while the program kept running and the Wi-Fi looked connected:
// none of the watchdogs fired (the page watchdog only checks that the loop still calls the web server).
// Every 15 minutes (4.0.17, was every minute), two checks that look at the network itself:
//  - a free network socket (inside the module, nothing sent): if none can be opened, nothing can connect;
//  - one ping to the gateway given by the network, armed only once it has answered at least once.
// Two failures in a row (about 30 min): restart, with the reason in the journal (kept across the restart).
#include "ping/ping_sock.h"
#include "lwip/sockets.h"

const unsigned long NC_EVERY_MS = 900000UL;   // 15 min
const uint8_t NC_RESTART_AFTER = 2;           // failed checks in a row

volatile int ncReplies = 0;
volatile bool ncDone = true;
bool ncArmed = false;          // the box has answered a ping at least once
uint8_t ncFails = 0;
uint8_t ncSockFails = 0;
esp_ping_handle_t ncPing = NULL;

static void ncOnSuccess(esp_ping_handle_t h, void* a) { ncReplies++; }
static void ncOnEnd(esp_ping_handle_t h, void* a) { ncDone = true; }

bool ncSocketFree() {
  int fd = lwip_socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return false;
  lwip_close(fd);
  return true;
}

void ncStartPing() {
  IPAddress gw = WiFi.gatewayIP();
  if (gw == IPAddress(0, 0, 0, 0)) return;
  if (ncPing) { esp_ping_delete_session(ncPing); ncPing = NULL; }
  esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
  IP_ADDR4(&cfg.target_addr, gw[0], gw[1], gw[2], gw[3]);
  cfg.count = 1;
  cfg.timeout_ms = 2000;
  cfg.task_stack_size = 3072;
  esp_ping_callbacks_t cbs = {};
  cbs.on_ping_success = ncOnSuccess;
  cbs.on_ping_end = ncOnEnd;
  ncReplies = 0;
  ncDone = false;
  if (esp_ping_new_session(&cfg, &cbs, &ncPing) != ESP_OK) { ncPing = NULL; ncDone = true; return; }
  esp_ping_start(ncPing);
}

void netCheckTick() {
  static unsigned long last = 0;
  static bool first = true;   // first check 1 min after start, to see at once that the box answers
  static bool waiting = false;
  if (WiFi.status() != WL_CONNECTED) { waiting = false; ncFails = 0; return; }   // the Wi-Fi watchdog handles that

  // result of the ping started last time
  if (waiting && ncDone) {
    waiting = false;
    if (ncReplies > 0) {
      if (!ncArmed) logAdd('S', "Contrôle réseau : la box " + WiFi.gatewayIP().toString() + " répond");
      else if (ncFails) logAdd('S', "Contrôle réseau : la box répond de nouveau");
      ncArmed = true;
      ncFails = 0;
    } else if (ncArmed) {
      ncFails++;
      logAdd('E', "Contrôle réseau : la box ne répond pas (" + String(ncFails) + "/" + String(NC_RESTART_AFTER) + ") · Wi-Fi " +
                      String(WiFi.RSSI()) + " dBm");
      if (ncFails >= NC_RESTART_AFTER) restartWith("watchdog : réseau injoignable depuis environ 30 min (Wi-Fi " + String(WiFi.RSSI()) + " dBm)");
    }
  }

  if (first ? millis() < 60000UL : millis() - last < NC_EVERY_MS) return;
  first = false;
  last = millis();

  if (!ncSocketFree()) {
    ncSockFails++;
    logAdd('E', "Contrôle réseau : plus aucune connexion réseau disponible (" + String(ncSockFails) + ") · pages ouvertes " +
                    String(webSocket.connectedClients()));
    if (ncSockFails >= 2) restartWith("watchdog : plus de connexion réseau disponible");
  } else {
    ncSockFails = 0;
  }

  if (ncDone) {
    ncStartPing();
    waiting = !ncDone;
  }
}
