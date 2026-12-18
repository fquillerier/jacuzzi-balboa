// 5.0.0 : ce que le spa faisait lui-même pour la mise à jour et le Wi-Fi, branché sur le socle.
// La page garde ses adresses (/api/ota, /api/wifi/strongest) ; le travail est fait par le socle.

void sendApiResult(bool ok, const String& msg);  // webstatus.h

// Une mise à jour est en cours : les séquences de touches attendent (même règle qu'avant).
#define otaTask (socle::maj().enCours())

// POST /api/ota?url=&sha=&ver=[&force=1] : installée par le socle (après un redémarrage, sur une mémoire neuve).
// L'adresse doit être celle d'une version publiée de ce dépôt.
void handleApiOta() {
  std::string r = socle::maj().installer(webserver.arg("url"), webserver.arg("sha"), webserver.arg("ver"),
                                         webserver.arg("force") == "1", "page");
  if (r.empty()) sendApiResult(true, "started");
  else sendApiResult(false, String(r.c_str()));
}

// POST /api/wifi/strongest : même réseau, borne la plus forte (le socle trie les bornes par signal à la connexion).
void handleApiWifiStrongest() {
  if (WiFi.status() != WL_CONNECTED || otaTask) {
    sendApiResult(false, "busy");
    return;
  }
  sendApiResult(true, "started");
  logAdd('W', "Page : reconnexion à la borne la plus forte");
  WiFi.reconnect();
}
