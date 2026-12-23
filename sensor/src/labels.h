// Libellés des touches donnés depuis la page (Dépannage), par identifiant de clavier : la même touche peut agir
// autrement avec un autre identifiant (0A : pompe 3 avec le ML700, blower avec le ML400).
// Fichier texte, une ligne par libellé : « 64d4060a<tabulation>Pompe 3 ». Rien n'est gardé en mémoire vive : le
// fichier est lu et écrit d'un bloc, à la demande.
#include <string>

#define LB_PATH "/libelles.txt"
#define LB_TMP "/libelles.tmp"
#define LB_MAX 200           // libellés
#define LB_BYTES 64          // octets par libellé (16 caractères sur la page)
#define LB_FILE_MAX (LB_MAX * (LB_BYTES + 10))
#define LB_KEEP 20000UL      // mémoire laissée libre pendant la lecture du fichier

// Whole file in one read. False if it cannot be read (memory, flash); a missing file is an empty list.
bool lbRead(std::string& s) {
  s.clear();
  if (!hfOk) return false;   // file system not available
  if (!LittleFS.exists(LB_PATH)) return true;
  File f = LittleFS.open(LB_PATH, "r");
  if (!f) return false;
  size_t n = f.size();
  if (n > LB_FILE_MAX || ESP.getMaxAllocHeap() < n + LB_BYTES + LB_KEEP) {
    f.close();
    return false;
  }
  s.reserve(n + LB_BYTES + 10);
  s.resize(n);
  bool ok = n == 0 || f.read((uint8_t*)&s[0], n) == n;
  f.close();
  return ok;
}

// Written beside, then renamed: a power cut keeps the previous list.
bool lbWrite(const std::string& s) {
  File f = LittleFS.open(LB_TMP, "w");
  if (!f) return false;
  bool ok = s.empty() || f.write((const uint8_t*)s.data(), s.size()) == s.size();
  f.close();
  return ok && LittleFS.rename(LB_TMP, LB_PATH);
}

// GET /api/labels -> the file, as text
void handleApiLabelsGet() {
  std::string s;
  if (!lbRead(s)) {
    webserver.send(503, "text/plain", "");
    return;
  }
  webserver.send(200, "text/plain; charset=utf-8", s.c_str());
}

// POST /api/labels?id=64d406&k=0a  (form field t; empty = back to the original name; id=all = every key)
void handleApiLabelsPost() {
  if (webserver.arg("id") == "all") {   // every key back to its original name
    if (!hfOk || (LittleFS.exists(LB_PATH) && !LittleFS.remove(LB_PATH))) sendApiResult(false, "storage");
    else sendApiResult(true, "ok");
    return;
  }
  uint8_t id[3], k;
  if (!glHexBytes(webserver.arg("id").c_str(), id, 3) || !glHexBytes(webserver.arg("k").c_str(), &k, 1)) {
    sendApiResult(false, "bad key");
    return;
  }
  String t = webserver.arg("t");
  t.trim();
  if (t.length() > LB_BYTES) {
    sendApiResult(false, "too long");
    return;
  }
  for (size_t i = 0; i < t.length(); i++) {
    if ((uint8_t)t[i] < 0x20) {
      sendApiResult(false, "bad label");
      return;
    }
  }
  std::string s;
  if (!lbRead(s)) {
    sendApiResult(false, "storage");
    return;
  }
  char key[10];
  snprintf(key, sizeof(key), "%02x%02x%02x%02x\t", id[0], id[1], id[2], k);
  int n = glLabelSet(s, key, t.c_str(), LB_MAX);
  if (n < 0) sendApiResult(false, "full");
  else if (n == 0) sendApiResult(true, "same");
  else if (lbWrite(s)) sendApiResult(true, "ok");
  else sendApiResult(false, "storage");
}
