// 5.0.0 : ce que le spa faisait lui-même pour la mise à jour, branché sur le socle.
// La page garde son adresse (/api/ota) ; le travail est fait par le socle.

void sendApiResult(bool ok, const String& msg);  // webstatus.h

// POST /api/ota?ver=[&force=1] : installée par le socle, après un redémarrage en mode installation (le spa n'y démarre pas).
void handleApiOta() {
  std::string r = socle::maj().installer(webserver.arg("ver"), webserver.arg("force") == "1", "page");
  if (r.empty()) sendApiResult(true, "started");
  else sendApiResult(false, String(r.c_str()));
}
