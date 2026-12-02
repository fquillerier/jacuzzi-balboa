// Wi-Fi survey and network change from the web page.
//
//  GET  /api/wifi                 current connection (SSID, signal, access point, channel) + last scan + last change
//  POST /api/wifi/scan            starts an asynchronous scan (the connection stays up; a few seconds)
//  POST /api/wifi/connect?ssid=&pass=   joins another network; if it fails within 25 s, goes back to the previous one
//  POST /api/wifi/strongest       reconnects to the strongest access point of the current network (repeaters, mesh)
//
// At boot the ESP32 is set to scan every channel and pick the access point with the best signal when several
// share the same name (by default it takes the first one it hears).

#define WS_MAX 30
#define WS_CONNECT_MS 25000UL

struct WsNet {
  String ssid;
  String bssid;
  int8_t rssi;
  uint8_t ch;
  bool open;
};
WsNet wsNets[WS_MAX];
uint8_t wsCount = 0;
bool wsScanning = false;
uint32_t wsScanAt = 0;          // epoch of the last finished scan

// network change
uint8_t wsJob = 0;              // 0 none, 1 waiting to start, 2 connecting to the new one, 3 back to the old one
unsigned long wsJobAt = 0;
String wsNewSsid, wsNewPass, wsOldSsid, wsOldPass;
String wsLast = "";
bool wsLastOk = true;
uint32_t wsLastAt = 0;

void wifiPrefsForStrongest() {
#ifdef ESP32
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
#endif
}

String wsQuality(int rssi) {
  if (rssi >= -60) return "excellent";
  if (rssi >= -67) return "bon";
  if (rssi >= -75) return "moyen";
  if (rssi >= -82) return "faible";
  return "très faible";
}

void wsEnd(bool ok, const String& msg) {
  wsJob = 0;
  wsLast = msg;
  wsLastOk = ok;
  wsLastAt = nowEpoch();
  logAdd(ok ? 'S' : 'E', msg);
}

void wifiTick() {
  // asynchronous scan
  if (wsScanning) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    wsScanning = false;
    wsCount = 0;
    if (n > 0) {
      for (int i = 0; i < n && wsCount < WS_MAX; i++) {
        WsNet& w = wsNets[wsCount++];
        w.ssid = WiFi.SSID(i);
        w.bssid = WiFi.BSSIDstr(i);
        w.rssi = WiFi.RSSI(i);
        w.ch = WiFi.channel(i);
#ifdef ESP32
        w.open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
#else
        w.open = WiFi.encryptionType(i) == ENC_TYPE_NONE;
#endif
      }
    }
    WiFi.scanDelete();
    wsScanAt = nowEpoch();
    logAdd('S', "Scan Wi-Fi : " + String(wsCount) + " points d'accès vus");
  }

  // network change
  unsigned long now = millis();
  if (wsJob == 1 && now - wsJobAt > 800) {          // let the HTTP answer leave first
    logAdd('W', "Changement de réseau Wi-Fi : « " + wsNewSsid + " »");
    WiFi.disconnect(false);
    delay(100);
    if (wsNewPass.length()) WiFi.begin(wsNewSsid.c_str(), wsNewPass.c_str());
    else WiFi.begin(wsNewSsid.c_str());
    wsJob = 2;
    wsJobAt = now;
  } else if (wsJob == 2) {
    if (WiFi.status() == WL_CONNECTED) {
      wsEnd(true, "Connecté à « " + WiFi.SSID() + " », signal " + String(WiFi.RSSI()) + " dBm (" + wsQuality(WiFi.RSSI()) +
                      "), IP " + WiFi.localIP().toString());
    } else if (now - wsJobAt > WS_CONNECT_MS) {
      logAdd('E', "Échec de connexion à « " + wsNewSsid + " » : retour à « " + wsOldSsid + " »");
      WiFi.disconnect(false);
      delay(100);
      WiFi.begin(wsOldSsid.c_str(), wsOldPass.c_str());
      wsJob = 3;
      wsJobAt = now;
    }
  } else if (wsJob == 3) {
    if (WiFi.status() == WL_CONNECTED) {
      wsEnd(false, "Connexion à « " + wsNewSsid + " » impossible (mot de passe ou signal ?) : retour à « " + WiFi.SSID() + " »");
    } else if (now - wsJobAt > WS_CONNECT_MS) {
      wsEnd(false, "Connexion à « " + wsNewSsid + " » impossible, et retour à « " + wsOldSsid +
                       " » non encore établi : le module redémarrera seul (point d'accès Jacuzzi-Setup si besoin)");
    }
  }
}

// GET /api/wifi
void handleApiWifiGet() {
  bool con = WiFi.status() == WL_CONNECTED;
  String j = "{\"ssid\":\"" + jsonEscape(con ? WiFi.SSID() : String("")) + "\",\"rssi\":" + String(con ? WiFi.RSSI() : 0) +
             ",\"bssid\":\"" + (con ? WiFi.BSSIDstr() : String("")) + "\",\"ch\":" + String(con ? WiFi.channel() : 0) +
             ",\"ip\":\"" + WiFi.localIP().toString() + "\",\"scanning\":" + String(wsScanning ? 1 : 0) +
             ",\"scanAt\":" + String(wsScanAt) + ",\"job\":" + String(wsJob) + ",\"last\":\"" + jsonEscape(wsLast) +
             "\",\"lastOk\":" + String(wsLastOk ? 1 : 0) + ",\"lastAt\":" + String(wsLastAt) + ",\"nets\":[";
  for (int i = 0; i < wsCount; i++) {
    if (i) j += ',';
    j += "{\"ssid\":\"" + jsonEscape(wsNets[i].ssid) + "\",\"bssid\":\"" + wsNets[i].bssid + "\",\"rssi\":" +
         String(wsNets[i].rssi) + ",\"ch\":" + String(wsNets[i].ch) + ",\"open\":" + String(wsNets[i].open ? 1 : 0) + "}";
  }
  j += "]}";
  webserver.send(200, "application/json", j);
}

// POST /api/wifi/scan
void handleApiWifiScan() {
  if (wsScanning || wsJob) {
    sendApiResult(false, "busy");
    return;
  }
  WiFi.scanNetworks(true, true);   // asynchronous, hidden networks included
  wsScanning = true;
  sendApiResult(true, "started");
}

// POST /api/wifi/connect?ssid=&pass=
void handleApiWifiConnect() {
  String ssid = webserver.arg("ssid");
  if (ssid.length() == 0 || ssid.length() > 32 || webserver.arg("pass").length() > 63) {
    sendApiResult(false, "bad ssid");
    return;
  }
  if (wsJob || wsScanning || otaTask) {
    sendApiResult(false, "busy");
    return;
  }
  wsOldSsid = WiFi.SSID();
  wsOldPass = WiFi.psk();
  wsNewSsid = ssid;
  wsNewPass = webserver.arg("pass");
  wsJob = 1;
  wsJobAt = millis();
  sendApiResult(true, "started");
}

// POST /api/wifi/strongest - same network, best access point (when several share the name)
void handleApiWifiStrongest() {
  if (wsJob || wsScanning || otaTask || WiFi.status() != WL_CONNECTED) {
    sendApiResult(false, "busy");
    return;
  }
  wsOldSsid = WiFi.SSID();
  wsOldPass = WiFi.psk();
  wsNewSsid = wsOldSsid;
  wsNewPass = wsOldPass;
  wsJob = 1;
  wsJobAt = millis();
  sendApiResult(true, "started");
}
