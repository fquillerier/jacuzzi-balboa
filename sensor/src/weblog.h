// Journal de dépannage : celui du socle depuis la 5.0.0 (120 lignes, gardé après un redémarrage, copié en flash).
// Types de ligne du spa : R trame reçue, T envoyée, P clavier du spa, W depuis la page, S système, E erreur, M note.
// GET /api/log garde le format que lit la page :
//  {"now": <ms>, "epoch": <unix or 0>, "boot": <n>, "seq": <newest>, "lines": [[seq, ms, epoch, boot, "T", "text"], ...]}

#define CLOCK_VALID 1700000000UL  // any epoch before this means "clock not set yet"

uint32_t nowEpoch() { return socle::noyau().epoch(); }

void logAdd(char type, const String& msg) { socle::noyau().journal(type, "%s", msg.c_str()); }

// Fin réussie d'une suite d'appuis. Demandée par Home Assistant (haSuite), elle est écrite aussi en mode production, qui
// ne garde que les lignes E et W.
bool haSuite = false;
void logSuite(const String& msg) {
  logAdd(haSuite ? 'W' : 'S', msg);
  haSuite = false;
}

// « 27/12 18:30 », pour le journal
String logDate(uint32_t epoch) {
  struct tm lt;
  if (!socle::noyau().heureLocale(epoch, lt)) return "?";
  char b[32];
  strftime(b, sizeof(b), "%d/%m %H:%M", &lt);
  return String(b);
}

void handleApiLog() {
  uint32_t since = webserver.hasArg("since") ? strtoul(webserver.arg("since").c_str(), NULL, 10) : 0;
  socle::Noyau& n = socle::noyau();
  uint32_t last = n.journalBrut().dernier();
  if (since > last) since = 0;
  uint32_t first = last > socle::JOURNAL_LIGNES ? last - socle::JOURNAL_LIGNES + 1 : 1;
  if (since + 1 > first) first = since + 1;
  socle::web().fluxJson([&](socle::Web::Flux& j) {
    j.f("{\"now\": %lu, \"epoch\": %lu, \"boot\": %u, \"seq\": %lu, \"lines\": [", (unsigned long)millis(),
        (unsigned long)nowEpoch(), (unsigned)n.numeroDemarrage(), (unsigned long)last);
    bool comma = false;
    for (uint32_t s = first; s <= last && s > 0; s++) {
      socle::LigneJournal l;
      n.verrouJournal(true);
      const socle::LigneJournal* p = n.journalBrut().ligne(s);
      bool ok = p != nullptr;
      if (ok) l = *p;
      n.verrouJournal(false);
      if (!ok) continue;
      l.texte[socle::JOURNAL_LONGUEUR - 1] = 0;
      j.f("%s[%lu,%lu,%lu,%u,\"%c\",", comma ? "," : "", (unsigned long)l.seq, (unsigned long)l.ms,
          (unsigned long)l.epoch, (unsigned)l.demarrage, l.type ? l.type : '?');
      j += socle::jsonTexte(l.texte);
      j += ']';
      comma = true;
    }
    j += "]}";
  });
}

// POST /api/time?t=<unix> - the page sends the phone's clock when the module has no internet time
void handleApiTime() {
  uint32_t t = strtoul(webserver.arg("t").c_str(), NULL, 10);
  if (nowEpoch() == 0 && t >= CLOCK_VALID) {
    struct timeval tv = {(time_t)t, 0};
    settimeofday(&tv, nullptr);
    logAdd('S', "Heure réglée depuis le téléphone");
  }
  webserver.send(200, "application/json", "{\"ok\": true}");
}
