// Home Assistant (5.3.0) : découverte MQTT et commandes par le MQTT du socle.
//
// 61 entités (liste validée le 18/12, blower ajouté le 23/12, carte et consommation le 25/12) : thermostat (consigne et mode Standard / Économie / Veille), accessoires,
// « Prêt pour… », « J'ai fini », veille hors-gel, filtration, mesures et diagnostic. Identifiants spa_<objet>.
// Home Assistant demande un résultat ; le module fait les appuis sur les touches et vérifie sur l'afficheur, comme
// pour la page. Le décodage des trames et la mise à l'heure restent dans le module.
//
// Sujets : jacuzzi/etat (états, retenu, envoyé dès qu'il change, au plus toutes les 2 s, et chaque minute),
// jacuzzi/diag (module, chaque minute), jacuzzi/<objet>/set (commandes), jacuzzi/cmd (JSON pour les scripts :
// {"cmd":"bath","start":<epoch>,"at":<epoch>,"goal":38,"back":<epoch>}, start facultatif).
// 5.8.0, pour la carte de Home Assistant (ha/carte.js), retenus et lisibles module déconnecté : jacuzzi/carte (ce que
// montre l'Accueil), jacuzzi/reglages (noms, éléments affichés, météo), jacuzzi/alerte (dernière erreur du journal).
// Les callbacks MQTT du socle sont appelés dans la boucle (bus libre) : les commandes partent directement.

struct HaEnt {
  const char* comp;   // composant Home Assistant
  const char* obj;    // objet (spa_<obj>), clé dans l'état, sujet de commande <obj>/set
  const char* name;
  uint8_t f;          // HA_S : état dans jacuzzi/etat, HA_D : dans jacuzzi/diag, HA_C : commande
  const char* extra;  // champs de configuration en plus
};
#define HA_S 1
#define HA_D 2
#define HA_C 4
#define HA_HM_PATTERN ",\"pattern\":\"^(([01][0-9]|2[0-3]):[0-5][0-9])?$\",\"min\":0,\"max\":5"
#define HA_DIAG ",\"ent_cat\":\"diagnostic\""
#define HA_ONOFF ",\"pl_on\":\"ON\",\"pl_off\":\"OFF\""

static const char* const HA_JOURS[] = {"Aujourd'hui", "Demain", "Dans 2 jours", "Dans 3 jours", "Dans 4 jours", "Dans 5 jours", "Dans 6 jours"};
static const char* const HA_RETOURS[] = {"3 h", "6 h", "12 h", "24 h", "48 h"};
static const uint8_t HA_RETOURS_H[] = {3, 6, 12, 24, 48};

static const HaEnt HA_ENTS[] = {
    // 1. Réglage du spa (le thermostat est à part, voir haDecouverte)
    {"button", "inverser", "Inverser l'affichage", HA_C, ",\"ic\":\"mdi:screen-rotation\""},
    // 2. Accessoires
    {"select", "pompe1", "Pompe 1", HA_S | HA_C, ",\"options\":[\"Arrêt\",\"Marche\"],\"ic\":\"mdi:pump\""},
    {"switch", "pompe2", "Pompe 2", HA_S | HA_C, ",\"ic\":\"mdi:pump\""},
    {"switch", "pompe3", "Pompe 3", HA_S | HA_C, ",\"ic\":\"mdi:pump\""},
    {"switch", "blower", "Blower", HA_S | HA_C, ",\"ic\":\"mdi:chart-bubble\""},
    {"light", "eclairage", "Éclairage", HA_S | HA_C, ""},
    {"button", "actualiser", "Actualiser la température", HA_C, ",\"ic\":\"mdi:thermometer-water\",\"ent_cat\":\"diagnostic\""},
    {"button", "couleur", "Changer de couleur", HA_C, ",\"ic\":\"mdi:palette\""},
    // 3. Préparation
    {"select", "bain_jour", "Jour du bain", HA_S | HA_C,
     ",\"options\":[\"Aujourd'hui\",\"Demain\",\"Dans 2 jours\",\"Dans 3 jours\",\"Dans 4 jours\",\"Dans 5 jours\",\"Dans 6 jours\"],\"ic\":\"mdi:calendar\""},
    {"text", "bain_heure", "Heure du bain", HA_S | HA_C, HA_HM_PATTERN ",\"ic\":\"mdi:clock-outline\""},
    {"number", "bain_temp", "Température du bain", HA_S | HA_C,
     ",\"min\":26,\"max\":40,\"step\":0.5,\"unit_of_meas\":\"°C\",\"mode\":\"box\",\"ic\":\"mdi:thermometer-water\""},
    {"select", "bain_retour", "Remise en veille après", HA_S | HA_C,
     ",\"options\":[\"3 h\",\"6 h\",\"12 h\",\"24 h\",\"48 h\"],\"ic\":\"mdi:timer-sand\""},
    {"button", "bain_programmer", "Programmer le bain", HA_C, ",\"ic\":\"mdi:calendar-check\""},
    {"button", "bain_annuler", "Annuler le bain", HA_C, ",\"ic\":\"mdi:calendar-remove\""},
    // la carte programme le bain en un message (même JSON que jacuzzi/cmd) : mqtt.publish est réservé aux administrateurs
    {"text", "bain_carte", "Bain programmé par la carte", HA_C, ",\"ent_cat\":\"config\",\"ic\":\"mdi:view-dashboard-edit\""},
    {"sensor", "bain", "Bain programmé", HA_S, ",\"ic\":\"mdi:hot-tub\""},
    {"sensor", "bain_depart", "Mise en route", HA_S, ",\"dev_cla\":\"timestamp\""},
    {"sensor", "bain_pret", "Bain prêt à", HA_S, ",\"dev_cla\":\"timestamp\""},
    {"sensor", "bain_fin", "Remise en veille", HA_S, ",\"dev_cla\":\"timestamp\""},
    // 4. Arrêt
    {"button", "fini", "J'ai fini", HA_C, ",\"ic\":\"mdi:weather-night\""},
    {"binary_sensor", "fini_en_cours", "Mise en veille en cours", HA_S, HA_ONOFF ",\"dev_cla\":\"running\""},
    // 5. Veille hors-gel
    {"switch", "veille", "Veille hors-gel", HA_S | HA_C, ",\"ic\":\"mdi:snowflake-thermometer\""},
    {"number", "veille_consigne", "Consigne en veille", HA_S | HA_C,
     ",\"min\":26,\"max\":40,\"step\":0.5,\"unit_of_meas\":\"°C\",\"mode\":\"box\""},
    {"number", "reveil_consigne", "Consigne au réveil", HA_S | HA_C,
     ",\"min\":26,\"max\":40,\"step\":0.5,\"unit_of_meas\":\"°C\",\"mode\":\"box\""},
    {"switch", "veille_clavier", "Suivre le clavier du spa", HA_S | HA_C, ",\"ic\":\"mdi:gesture-tap\""},
    // 6. Filtration
    {"text", "f1_debut", "Filtration 1 début", HA_S | HA_C, HA_HM_PATTERN ",\"ic\":\"mdi:clock-start\""},
    {"text", "f1_fin", "Filtration 1 fin", HA_S | HA_C, HA_HM_PATTERN ",\"ic\":\"mdi:clock-end\""},
    {"text", "f2_debut", "Filtration 2 début", HA_S | HA_C, HA_HM_PATTERN ",\"ic\":\"mdi:clock-start\""},
    {"text", "f2_fin", "Filtration 2 fin", HA_S | HA_C, HA_HM_PATTERN ",\"ic\":\"mdi:clock-end\""},
    {"button", "filtration_appliquer", "Appliquer les horaires de filtration", HA_C, ",\"ic\":\"mdi:content-save\""},
    {"button", "filtration_relire", "Relire les horaires de filtration", HA_C, ",\"ic\":\"mdi:refresh\""},
    {"binary_sensor", "filtration", "Filtration en cours", HA_S, HA_ONOFF ",\"dev_cla\":\"running\""},
    {"binary_sensor", "ozone", "Ozonateur", HA_S, HA_ONOFF ",\"dev_cla\":\"running\""},
    {"sensor", "filtration_jour", "Filtration par jour", HA_S, ",\"unit_of_meas\":\"min\",\"dev_cla\":\"duration\""},
    // 7. Mesures et état
    {"sensor", "temperature", "Température de l'eau", HA_S,
     ",\"unit_of_meas\":\"°C\",\"dev_cla\":\"temperature\",\"stat_cla\":\"measurement\""},
    {"sensor", "consigne", "Consigne", HA_S, ",\"unit_of_meas\":\"°C\",\"dev_cla\":\"temperature\",\"stat_cla\":\"measurement\""},
    {"binary_sensor", "temp_affichee", "Température affichée", HA_S, HA_ONOFF},
    {"sensor", "derniere_mesure", "Dernière mesure", HA_S, ",\"dev_cla\":\"timestamp\""},
    {"binary_sensor", "chauffe", "Chauffe", HA_S, HA_ONOFF ",\"dev_cla\":\"heat\""},
    {"sensor", "chauffe_restante", "Temps de chauffe restant", HA_S, ",\"unit_of_meas\":\"min\",\"dev_cla\":\"duration\""},
    {"sensor", "puissance", "Puissance estimée", HA_S, ",\"unit_of_meas\":\"kW\",\"dev_cla\":\"power\",\"stat_cla\":\"measurement\""},
    {"sensor", "energie", "Énergie estimée", HA_S, ",\"unit_of_meas\":\"kWh\",\"dev_cla\":\"energy\",\"stat_cla\":\"total_increasing\""},
    {"sensor", "chauffe_cumul", "Temps de chauffe", HA_S, ",\"unit_of_meas\":\"h\",\"dev_cla\":\"duration\",\"stat_cla\":\"total_increasing\""},
    {"sensor", "vitesse_chauffe", "Vitesse de chauffe", HA_S, ",\"unit_of_meas\":\"°C/h\",\"ic\":\"mdi:thermometer-chevron-up\""},
    {"sensor", "vitesse_refroid", "Vitesse de refroidissement", HA_S, ",\"unit_of_meas\":\"°C/h\",\"ic\":\"mdi:thermometer-chevron-down\""},
    {"sensor", "etat", "État", HA_S, ",\"ic\":\"mdi:information-outline\""},
    {"sensor", "message", "Message du spa", HA_S, ",\"ic\":\"mdi:message-alert-outline\""},
    {"binary_sensor", "probleme", "Problème", HA_S, HA_ONOFF ",\"dev_cla\":\"problem\""},
    // 8. Diagnostic
    {"binary_sensor", "commande_en_cours", "Commande en cours", HA_S, HA_ONOFF ",\"dev_cla\":\"running\"" HA_DIAG},
    {"sensor", "derniere_commande", "Dernière commande", HA_S, HA_DIAG},
    {"binary_sensor", "signal_spa", "Signal du spa", HA_S, HA_ONOFF ",\"dev_cla\":\"connectivity\"" HA_DIAG},
    {"sensor", "horloge_ecart", "Horloge du spa", HA_S, ",\"unit_of_meas\":\"min\",\"ic\":\"mdi:clock-alert-outline\"" HA_DIAG},
    {"sensor", "wifi", "Signal Wi-Fi", HA_D, ",\"unit_of_meas\":\"dBm\",\"dev_cla\":\"signal_strength\",\"stat_cla\":\"measurement\"" HA_DIAG},
    {"sensor", "memoire", "Mémoire libre", HA_D, ",\"unit_of_meas\":\"kB\",\"stat_cla\":\"measurement\",\"ic\":\"mdi:memory\"" HA_DIAG},
    {"sensor", "demarrage", "En marche depuis", HA_D, ",\"dev_cla\":\"timestamp\"" HA_DIAG},
    {"sensor", "raison", "Dernier redémarrage", HA_D, HA_DIAG},
    {"button", "redemarrer", "Redémarrer", HA_C, ",\"dev_cla\":\"restart\"" HA_DIAG},
};
static const size_t HA_N = sizeof(HA_ENTS) / sizeof(HA_ENTS[0]);   // + thermostat, firmware, carte, réglages et alerte = 62

// Champs de Home Assistant gardés par le module (heure du bain, horaires de filtration à écrire)
uint8_t haJour = 0, haRetour = 4;
String haHeure = "", haF[4];
bool haFEdit = false;                 // horaires modifiés depuis Home Assistant, pas encore appliqués
float haBainT = 0;
String haLast = "", haCode = "";     // dernière commande : résultat affiché, et réponse brute pour la carte
uint32_t haReponses = 0;
bool haAcceptee = false;
bool haRelire = false, haPresse = false;
size_t haEtape = 0;                   // découverte par étapes (la file MQTT du socle garde 64 messages)
unsigned long haEtatMs = 0, haDiagMs = 0;
String haEtatPrec = "", haCartePrec = "", haReglagesPrec = "";
// « Dernière alerte », « Firmware » et « Mode production », communs à tous les modules. « Message inconnu » : une trame du
// bus non décodée, fréquente et sans conséquence.
socle::HaModule haModule("spa_", false, [](const char* texte) { return strncmp(texte, "Message inconnu", 15) == 0; });
float haKwh = 0, haChauffeH = 0;      // depuis le démarrage ; Home Assistant fait le total (total_increasing)
uint8_t haVise[FD_N];                 // marche ou arrêt demandés : 0 rien, 1 arrêt, 2 marche
uint8_t haEssais[FD_N];
unsigned long haViseMs = 0, haToucheMs = 0;   // dernière demande, dernier appui

double haTemp = -1;                   // température envoyée : relue toutes les 30 min, assez pour l'historique
uint32_t haTempT = 0;                 // ... et heure de cette lecture
unsigned long haTempMs = 0;
bool haTempVite = false;              // tableau de bord affiché : relue sans attendre

static std::string haQ(const String& s) { return std::string("\"") + jsonEscape(s).c_str() + "\""; }
static String haNum(double v, int d = 1) { return String(v, d); }
static const char* haOn(bool b) { return b ? "\"ON\"" : "\"OFF\""; }

// Dernière commande, dans Home Assistant et au journal.
void haIssue(const String& texte) {
  haLast = texte;
  haPresse = true;
  logAdd('W', "Home Assistant : " + texte);
}

// Réponse à une commande. `accepte` : ce qui est obtenu, ou seulement demandé quand le spa doit encore le confirmer.
// `ecrire` faux : une autre ligne du journal le dit déjà, ou dira le résultat lu sur le spa. Un refus est toujours écrit.
void haResultat(const String& quoi, const String& r, const String& accepte, bool ecrire = true) {
  bool ok = r.length() == 0 || r == "ok" || r == "no change" || r == "started" || r == "cancelled" || r == "sleep";
  haReponses++;
  haAcceptee = ok;
  haCode = r;
  if (!ok) {
    haIssue(quoi + " : refusé (" + r + ")");
  } else if (ecrire) {
    haIssue(accepte);
  } else {
    haLast = accepte;
    haPresse = true;
  }
}

void haDecouverte(size_t etape) {
  socle::Mqtt& m = socle::mqtt();
  const char* nom = socle::noyau().identite().nom;
  std::string appareil = m.jsonAppareil("Spa Balboa GL (ESP32)"), dev = ",\"dev\":" + appareil + "}";
  std::string dispo = ",\"avty_t\":\"" + m.sujetDisponibilite() + "\"";
  std::string etat = m.sujet("etat"), diag = m.sujet("diag");
  // default_entity_id (Home Assistant 2025.10 et après) : remplace object_id, retiré depuis
  auto debut = [&](const char* comp, const char* obj, const char* name) {
    return std::string("{\"name\":") + haQ(name) + ",\"uniq_id\":\"" + nom + "_spa_" + obj +
           "\",\"default_entity_id\":\"" + comp + ".spa_" + obj + "\"" + dispo;
  };
  if (etape == 0) {   // thermostat : la seule entité qui règle le mode du spa
    m.decouverte("climate", "spa_spa",
                 debut("climate", "spa", "Spa") + ",\"modes\":[\"heat\"],\"mode_stat_t\":\"" + etat +
                     "\",\"mode_stat_tpl\":\"heat\",\"mode_cmd_t\":\"" + m.sujet("spa/mode/set") +
                     "\",\"preset_modes\":[\"Standard\",\"Économie\",\"Veille\"],\"pr_mode_stat_t\":\"" + etat +
                     "\",\"pr_mode_val_tpl\":\"{{ value_json.preset }}\",\"pr_mode_cmd_t\":\"" + m.sujet("spa/preset/set") +
                     "\",\"temp_stat_t\":\"" + etat + "\",\"temp_stat_tpl\":\"{{ value_json.consigne }}\",\"temp_cmd_t\":\"" +
                     m.sujet("spa/consigne/set") + "\",\"curr_temp_t\":\"" + etat +
                     "\",\"curr_temp_tpl\":\"{{ value_json.temperature }}\",\"act_t\":\"" + etat +
                     "\",\"act_tpl\":\"{{ value_json.action }}\",\"min_temp\":26,\"max_temp\":40,\"temp_step\":0.5,"
                     "\"precision\":0.5,\"temp_unit\":\"C\",\"ic\":\"mdi:hot-tub\"" + dev);
    // Sans sujet de disponibilité : la carte garde les dernières valeurs quand le module est déconnecté.
    dispo = "";
    static const struct { const char *obj, *name, *cle, *icone; } LISIBLES[] = {
        {"carte", "Carte", "etat", "mdi:view-dashboard"},
        {"reglages", "Réglages de la carte", "version", "mdi:cog"},
    };
    for (const auto& e : LISIBLES) {
      std::string t = m.sujet(e.obj);
      m.decouverte("sensor", std::string("spa_") + e.obj,
                   debut("sensor", e.obj, e.name) + ",\"stat_t\":\"" + t + "\",\"val_tpl\":\"{{ value_json." + e.cle +
                       " }}\",\"json_attr_t\":\"" + t + "\",\"ic\":\"" + e.icone + "\"" HA_DIAG + dev);
    }
    return;
  }
  if (etape == 1) {
    haModule.decouverte(appareil);
    return;
  }
  for (size_t i = (etape - 2) * 4; i < HA_N && i < (etape - 1) * 4; i++) {
    const HaEnt& e = HA_ENTS[i];
    std::string c = debut(e.comp, e.obj, e.name);
    if (e.f & (HA_S | HA_D)) {
      bool lumiere = strcmp(e.comp, "light") == 0;
      c += ",\"stat_t\":\"" + ((e.f & HA_D) ? diag : etat) + "\",\"" + (lumiere ? "stat_val_tpl" : "val_tpl") +
           "\":\"{{ value_json." + e.obj + " }}\"";
      if (strcmp(e.obj, "bain") == 0 || strcmp(e.obj, "message") == 0)
        c += ",\"json_attr_t\":\"" + etat + "\",\"json_attr_tpl\":\"{{ value_json." + e.obj + "_attr | tojson }}\"";
    }
    if (e.f & HA_C) c += ",\"cmd_t\":\"" + m.sujet((std::string(e.obj) + "/set").c_str()) + "\"";
    m.decouverte(e.comp, std::string("spa_") + e.obj, c + e.extra + dev);
  }
}

static const char* haEtatFr() {
  if (state == "Standard") return "Standard";
  if (state == "Economy") return "Économie";
  if (state == "Sleep") return "Veille";
  if (state == "Std in Eco") return "Standard temporaire";
  if (state == "Standby" || state == "Standby?") return "Arrêt temporaire";
  if (state.startsWith("Panel select")) return "Signal du spa absent";
  if (state == "unknown") return "Inconnu";
  return state.c_str();
}

static int haMinutes(const char* hhmm) {   // "HHMM" -> minutes, -1 inconnu
  if (strlen(hhmm) != 4) return -1;
  return (hhmm[0] - '0') * 600 + (hhmm[1] - '0') * 60 + (hhmm[2] - '0') * 10 + (hhmm[3] - '0');
}

// Température de l'eau : toutes les 30 min, sur demande de la carte affichée, et tout de suite quand le spa commence ou
// cesse de l'afficher.
static void haLireTemp() {
  if (!haTempVite && (tubTemp > 0) == (haTemp > 0) && millis() - haTempMs < 1800000UL) return;
  haTempVite = false;
  haTemp = tubTemp;
  haTempT = tubTempAt;
  haTempMs = millis();
}

String haEtat() {
  uint32_t now = nowEpoch();
  bool affichee = haTemp > 0;
  int mode = modeIdx;
  static const char* const PRESETS[] = {"Standard", "Économie", "Veille"};
  if (!haFEdit)
    for (int i = 0; i < 4; i++) haF[i] = ckFv(i + 1);
  int fj = 0;
  for (int c = 0; c < 2; c++) {
    int a = haMinutes(fvals[1 + 2 * c]), b = haMinutes(fvals[2 + 2 * c]);
    if (a >= 0 && b >= 0 && a != b) fj += ((b - a) % 1440 + 1440) % 1440;
  }
  const char* bainEtat = !bathOn ? "Aucun" : bath.phase == 0 ? "Prévu" : now < bath.at ? "En chauffe" : now < bath.back ? "Prêt" : "Remise en veille";
  bool msg = panelMsgSeen && millis() - panelMsgSeen < 60000UL && panelMsg.length();
  int ttt = timeToTempMin();
  String j = "{\"temperature\":" + (affichee ? haNum(haTemp) : String("null")) +
             ",\"consigne\":" + (tubTargetTemp > 0 ? haNum(tubTargetTemp) : String("null")) +
             ",\"preset\":\"" + (mode >= 0 && mode <= 2 ? PRESETS[mode] : "none") + "\",\"action\":\"" +
             (heaterVal == 1 ? "heating" : "idle") + "\",\"pompe1\":\"" + (pump1State > 0 ? "Marche" : "Arrêt") +
             "\",\"pompe2\":" + haOn(pump2State > 0) + ",\"pompe3\":" + haOn(pump3Lvl > 0) + ",\"blower\":" + haOn(blowerLvl > 0) +
             ",\"eclairage\":" + haOn(lightState) + ",\"bain_jour\":\"" +
             HA_JOURS[haJour] + "\",\"bain_heure\":" + haQ(haHeure).c_str() +
             ",\"bain_temp\":" + haNum(haBainT > 0 ? haBainT : (bathOn ? bath.goal : 38.0)) + ",\"bain_retour\":\"" +
             HA_RETOURS[haRetour] + "\",\"bain\":\"" + bainEtat + "\",\"bain_attr\":{\"objectif\":" +
             (bathOn ? haNum(bath.goal) : String("null")) + "},\"bain_depart\":" + socle::jsonDate(bathOn ? bath.start : 0).c_str() +
             ",\"bain_pret\":" + socle::jsonDate(bathOn ? bath.at : 0).c_str() + ",\"bain_fin\":" + socle::jsonDate(bathOn ? bath.back : 0).c_str() +
             ",\"fini_en_cours\":" + haOn(finPend || finSeq) + ",\"veille\":" + haOn(vOn) +
             ",\"veille_consigne\":" + haNum(vSleepT) + ",\"reveil_consigne\":" + haNum(vWakeT) +
             ",\"veille_clavier\":" + haOn(vFollow) + ",\"f1_debut\":" + haQ(haF[0]).c_str() +
             ",\"f1_fin\":" + haQ(haF[1]).c_str() + ",\"f2_debut\":" + haQ(haF[2]).c_str() + ",\"f2_fin\":" +
             haQ(haF[3]).c_str() + ",\"filtration\":" + haOn(spaFilt) + ",\"ozone\":" + haOn(spaO3) +
             ",\"filtration_jour\":" + (fj ? String(fj) : String("null")) + ",\"temp_affichee\":" + haOn(affichee) +
             ",\"derniere_mesure\":" + socle::jsonDate(affichee ? haTempT : tubTempAt).c_str() + ",\"chauffe\":" + haOn(heaterVal == 1) +
             ",\"chauffe_restante\":" + (ttt >= 0 ? String(ttt) : String("null")) + ",\"puissance\":" + haNum(tubpowerCalc, 2) +
             ",\"energie\":" + haNum(floorf(haKwh * 10) / 10) + ",\"chauffe_cumul\":" + haNum(floorf(haChauffeH * 20) / 20, 2) +
             ",\"vitesse_chauffe\":" + (rateHeat > 0 ? haNum(rateHeat, 2) : String("null")) +
             ",\"vitesse_refroid\":" + (rateCool > 0 ? haNum(rateCool, 2) : String("null")) + ",\"etat\":" +
             haQ(haEtatFr()).c_str() + ",\"message\":" + haQ(msg ? panelMsg : String("")).c_str() +
             ",\"message_attr\":{},\"probleme\":" + haOn(msg) +
             ",\"commande_en_cours\":" + haOn(kbProc || seqProc || !sendBuffer.isEmpty()) +
             ",\"derniere_commande\":" + haQ(haLast).c_str() + ",\"signal_spa\":" + haOn(panelDetected) +
             ",\"horloge_ecart\":" + (ckSpaDiff == 9999 ? String("null") : String(ckSpaDiff)) + "}";
  return j;
}

// Heure de démarrage du module, fixée une fois (recalculée, elle bougerait d'une seconde d'un envoi à l'autre)
static uint32_t haDemarre() {
  static uint32_t d = 0;
  uint32_t t = nowEpoch(), up = socle::noyau().secondesDepuisDemarrage();
  if (!d && t > up) d = t - up;
  return d;
}

// Ce que montre l'Accueil, avec les mêmes noms que l'état de la page (statusJson). Rien n'y change tout seul avec le
// temps : la marche des pompes part en heure de début, pour ne pas ajouter une ligne par minute dans Home Assistant.
String haCarte() {
  static uint32_t depuis[2] = {0, 0};
  static unsigned long vu[2] = {0, 0};
  for (int i = 0; i < 2; i++)
    if (vu[i] != pumpOnMs[i]) {
      vu[i] = pumpOnMs[i];
      uint32_t t = nowEpoch();
      depuis[i] = vu[i] && t ? t - (millis() - vu[i]) / 1000 : 0;
    }
  bool msg = panelMsgSeen && millis() - panelMsgSeen < 60000UL;
  char b[1200];
  JsonBuf j(b, sizeof(b));
  j.raw("{");
  j.str("etat", haEtatFr());
  j.key("app");
  j.raw("{");
  j.key("temp"); j.fmt("\"%.1f\"", haTemp);
  if (haTemp <= 0 && tubTempLast > 0) {
    j.key("tempLast"); j.fmt("%.1f", tubTempLast);
    j.num("tempAt", (long)tubTempAt);
  }
  j.key("target"); j.fmt("\"%.1f\"", tubTargetTemp);
  j.boolean("heater", heaterState);
  j.num("heat", heaterVal);
  j.boolean("light", lightState);
  j.num("lcb", lcPresses);
  j.num("p1l", pump1Lvl);
  j.num("p2l", pump2Lvl);
  j.num("p1d", (long)depuis[0]);   // en marche depuis (epoch, 0 : arrêtée ou inconnu)
  j.num("p2d", (long)depuis[1]);
  j.num("p3", pump3Lvl);
  j.num("bl", blowerLvl);
  j.key("mode"); j.fmt("\"%d\"", modeIdx);
  j.str("state", state.c_str());
  j.num("timeToTemp", timeToTempMin());
  j.boolean("panel", panelDetected);
  j.str("msg", msg ? panelMsg.c_str() : "");
  j.boolean("filt", spaFilt);
  j.boolean("o3", spaO3);
  j.num("bS", bathOn ? (long)bath.start : 0);
  j.num("bA", bathOn ? (long)bath.at : 0);
  j.num("bB", bathOn ? (long)bath.back : 0);
  j.num("bG", bathOn ? lround(bath.goal * 10) : 0);
  j.num("bP", bathOn ? bath.phase : 0);
  j.num("vST", lround(vSleepT * 10));
  j.boolean("fin", finPend || finSeq);
  j.key("spaD");                   // écart de l'horloge du spa, en minutes
  if (ckSpaDiff == 9999) j.raw("null"); else j.fmt("%d", ckSpaDiff);
  j.num("cn", (long)haReponses);   // réponse à la dernière commande : la carte attend que le compte change
  j.boolean("cv", haAcceptee);
  j.str("cr", haCode.c_str());
  j.str("fv", (String(fvals[1]) + "," + fvals[2] + "," + fvals[3] + "," + fvals[4]).c_str());
  j.key("ck");                     // horloge et filtration : comme GET /api/clock
  j.raw("{");
  j.str("job", ckJobNom());
  j.num("auto", clockAuto ? 1 : 0);
  j.num("ok", clockOk ? 1 : 0);
  j.num("spaM", ckSpaMin);
  j.num("spaAt", (long)ckSpaAt);
  j.str("last", ckLast.c_str());
  j.num("lastAt", (long)ckLastAt);
  j.num("lastOk", ckLastOk ? 1 : 0);
  j.num("fvAt", (long)fvalsAt);
  j.raw("}}}");
  return String(b);
}

// Réglages de la page dont la carte a besoin : ils changent rarement.
String haReglages() {
  String cfg = prefs.getString("uiCfg", "");
  if (!cfg.length() || cfg.length() > 1400) cfg = "{}";   // un message MQTT est limité à 2 Ko
  return String("{\"version\":\"" FW_VERSION "\",\"reglages\":{\"titre\":") + haQ(socle::titre()).c_str() + ",\"aux\":" +
         (COMMAND_AUX.length() ? "true" : "false") + ",\"jet3\":" + (COMMAND_JET3.length() ? "true" : "false") + ",\"meteo\":" + socle::meteo().jsonEtat().c_str() + ",\"cfg\":" + cfg + "}}";
}

// Pompes, blower, éclairage (5.8.0). Chaque touche inverse l'état : un appui ne part que si l'état lu sur le bus n'est
// pas celui demandé, puis l'état est relu avant tout autre appui. Deux demandes rapprochées ne s'annulent donc plus, et
// une pompe à deux vitesses s'arrête sans rester en grande vitesse.
static bool haAtteint(uint8_t d, uint8_t vise) {
  if (vise == 1) return !finRunning(d);
  return d == FD_P1 ? pump1Lvl >= 2 : finRunning(d);   // petite vitesse : la filtration du spa, pas une demande
}

// Équipement tel que le spa le montre : « Pompe 1 allumée », « Éclairage éteint ».
static String haEquipement(uint8_t d) {
  if (d == FD_P1 && pump1Lvl == 1) return String(FIN_NAME[d]) + " en petite vitesse";
  return String(FIN_NAME[d]) + (finRunning(d) ? " allumé" : " éteint") + (d <= FD_P3 ? "e" : "");
}

String haDemander(uint8_t d, bool marche) {
  String r = finPend ? String("busy") : cmdGuard();
  if (r.length()) return r;
  if (d == FD_LIGHT && lcPresses > 0) return "busy";
  if (!finKey(d).length()) return "no code";
  haVise[d] = marche ? 2 : 1;
  haEssais[d] = 0;
  haViseMs = millis();
  return "";
}

void haViseTick() {
  if (!sendBuffer.isEmpty() || (haToucheMs && millis() - haToucheMs < FIN_SETTLE_MS)) return;
  for (uint8_t d = 0; d < FD_N; d++) {
    if (!haVise[d]) continue;
    bool marche = haVise[d] == 2;
    // En marche : un seul appui (la pompe 1 peut passer par la petite vitesse). À l'arrêt : jusqu'à lire l'arrêt.
    if (haAtteint(d, haVise[d])) {
      haVise[d] = 0;
      haIssue(haEquipement(d));
      continue;
    }
    if (marche && haEssais[d]) {
      if (millis() - haToucheMs < 2 * FIN_SETTLE_MS) continue;   // le spa peut répondre un peu plus tard
      haVise[d] = 0;
      haIssue(String(FIN_NAME[d]) + " : marche demandée, état lu : " + haEquipement(d));
      continue;
    }
    if (finPend || seqProc || kbProc || !panelDetected) {
      if (finPend || millis() - haViseMs > FIN_GIVEUP_MS) {   // « J'ai fini » arrête déjà tout
        haVise[d] = 0;
        haIssue(String(FIN_NAME[d]) + " : demande abandonnée, spa occupé");
      }
      continue;
    }
    if (haEssais[d]++ >= FIN_TRIES) {
      haVise[d] = 0;
      logAdd('E', String("Home Assistant : ") + FIN_NAME[d] + " toujours en marche après " + String(FIN_TRIES) + " appuis");
      continue;
    }
    if (!queueKey(finKey(d))) {
      haVise[d] = 0;
      haIssue(String(FIN_NAME[d]) + " : demande abandonnée, trop de commandes en attente");
      continue;
    }
    haToucheMs = millis() | 1;
    return;
  }
}

// Consigne, et mode réglé sans la règle de la veille : une seule suite d'appuis, relue ici quand elle est finie. Les
// autres suites (veille.h, spaclock.h) vérifient et écrivent elles-mêmes leur résultat.
float haConsigneVisee = 0;            // 0 : rien à vérifier
int haModeVise = -1;                  // -1 : rien à vérifier
unsigned long haAppuisMs = 0;         // dernier moment où des appuis étaient encore à envoyer

void haVerifierTick() {
  if (haConsigneVisee <= 0 && haModeVise < 0) return;
  if (!sendBuffer.isEmpty() || seqProc || kbProc) { haAppuisMs = millis(); return; }
  unsigned long calme = millis() - haAppuisMs;
  if (haConsigneVisee > 0 && calme >= V_SETTLE_MS) {
    bool ok = fabs(tubTargetTemp - haConsigneVisee) < 0.25;
    haIssue("consigne " + String(haConsigneVisee, 1) + " °C " +
            (ok ? String("(vérifié)") : "demandée, consigne lue : " + String(tubTargetTemp, 1) + " °C"));
    haConsigneVisee = 0;
  }
  if (haModeVise >= 0 && calme >= V_SETTLE_MS && (faMenu == MENU_IDLE || calme >= V_MODE_WAIT_MS)) {
    bool ok = modeIdx == haModeVise;
    haIssue(String("mode ") + V_MODE[haModeVise] +
            (ok ? String(" (vérifié)") : String(" demandé, mode lu : ") + (modeIdx >= 0 && modeIdx <= 2 ? V_MODE[modeIdx] : "inconnu")));
    haModeVise = -1;
  }
}

void haCmdJson(const std::string& msg);

static void haAnnulerBain() {
  String r = bathCancel("Home Assistant");
  if (r == "sleep") haSuite = true;
  haResultat("annuler le bain", r, r == "sleep" ? "bain annulé, remise en veille demandée" : "bain annulé");
}

// Suite d'appuis lancée ou refusée ; son résultat est écrit à la fin par spaclock.h.
static void haSuiteLancee(const String& quoi, bool ok, const String& why) {
  if (ok) haSuite = true;
  haResultat(quoi, ok ? String("started") : why, quoi + " : en cours", false);
}

// Commandes reçues (dans la boucle)
void haCommande(const std::string& obj, const std::string& v) {
  String o = obj.c_str(), s = v.c_str();
  if (o == "spa/consigne") {
    float t = round(s.toFloat() * 2) / 2.0;
    String r = requestTarget(t, "Home Assistant");
    if (r == "ok") { haConsigneVisee = t; haAppuisMs = millis(); }
    haResultat("consigne " + String(t, 1) + " °C", r, "consigne " + String(t, 1) + " °C demandée", false);
    return;
  }
  if (o == "spa/preset") {
    int m = s == "Standard" ? 0 : s == "Économie" ? 1 : s == "Veille" ? 2 : -1;
    String r = m < 0 ? String("bad mode") : requestModeV(m, "Home Assistant");
    haModeVise = -1;
    if (r == "ok" && seqProc) { haSuite = true; haConsigneVisee = 0; }   // vérifié et écrit par veille.h
    else if (r == "ok") { haModeVise = m; haAppuisMs = millis(); }
    haResultat("mode " + s, r, "mode " + s + (r == "ok" ? " demandé" : " déjà réglé"), r != "ok");
    return;
  }
  if (o == "spa/mode") return;   // un seul mode (chauffe)
  if (o == "inverser") {
    String r = cmdGuard();
    if (!r.length()) r = COMMAND_INVERT.length() == 0 ? String("no code") : queueKey(COMMAND_INVERT) ? String("") : String("busy");
    haResultat("inverser l'affichage", r, "inversion de l'affichage demandée");
    return;
  }
  static const struct { const char* obj; uint8_t d; } EQUIP[] = {
      {"pompe1", FD_P1}, {"pompe2", FD_P2}, {"pompe3", FD_P3}, {"blower", FD_AUX}, {"eclairage", FD_LIGHT}};
  for (const auto& e : EQUIP)
    if (o == e.obj) {
      bool marche = s == "ON" || s == "Marche";
      String quoi = String(FIN_NAME[e.d]) + (marche ? " : marche" : " : arrêt");
      haResultat(quoi, haDemander(e.d, marche), quoi + (marche ? " demandée" : " demandé"), false);
      return;
    }
  // une demande à l'ouverture de la carte puis toutes les 5 min : au plus une toutes les 30 s, rien au journal
  if (o == "actualiser") { haTempVite = millis() - haTempMs >= 30000UL; return; }
  if (o == "couleur") { haResultat("changer de couleur", lcDemander(-1, "Home Assistant"), "changement de couleur demandé", false); return; }
  if (o == "bain_jour") { for (uint8_t i = 0; i < 7; i++) if (s == HA_JOURS[i]) haJour = i; haPresse = true; return; }
  if (o == "bain_retour") { for (uint8_t i = 0; i < 5; i++) if (s == HA_RETOURS[i]) haRetour = i; haPresse = true; return; }
  if (o == "bain_heure") { haHeure = s; haPresse = true; return; }
  if (o == "bain_temp") { haBainT = round(s.toFloat() * 2) / 2.0; haPresse = true; return; }
  if (o == "bain_programmer") {
    int h, mi;
    uint32_t now = nowEpoch();
    struct tm lt;
    if (!ckParseHM(haHeure.length() == 5 ? haHeure.substring(0, 4) + "0" : String(""), h, mi) || !now || !ckLocal(now, lt)) {
      haResultat("bain", !now ? "time unknown" : "heure du bain invalide (HH:MM)", "");
      return;
    }
    h = haHeure.substring(0, 2).toInt();
    mi = haHeure.substring(3, 5).toInt();
    // minuit local du jour choisi, puis l'heure du bain (le changement d'heure est absorbé par mktime)
    lt.tm_mday += haJour;
    lt.tm_hour = h;
    lt.tm_min = mi;
    lt.tm_sec = 0;
    lt.tm_isdst = -1;
    uint32_t at = (uint32_t)mktime(&lt);
    float g = haBainT > 0 ? haBainT : 38.0;
    haResultat("bain", bathPlan(0, at, at + HA_RETOURS_H[haRetour] * 3600UL, g, "Home Assistant"), "bain programmé", false);
    return;
  }
  if (o == "bain_carte") { haCmdJson(v); return; }
  if (o == "bain_annuler") { haAnnulerBain(); return; }
  if (o == "fini") {
    String stop;
    bool hadBath = false;
    String r = finishStart("Home Assistant", stop, hadBath);
    if (!r.length()) haSuite = true;
    haResultat("J'ai fini", r, "J'ai fini : mise en veille en cours", false);
    return;
  }
  if (o == "veille" || o == "veille_clavier" || o == "veille_consigne" || o == "reveil_consigne") {
    String fait;
    if (o == "veille") {
      vOn = s == "ON";
      fait = String("veille hors-gel ") + (vOn ? "activée" : "désactivée");
    } else if (o == "veille_clavier") {
      vFollow = s == "ON";
      fait = String("suivi du clavier du spa ") + (vFollow ? "activé" : "désactivé");
    } else {
      float t = round(s.toFloat() * 2) / 2.0;
      String quoi = o == "veille_consigne" ? "consigne en veille" : "consigne au réveil";
      if (t < 26 || t > 40) { haResultat(quoi, "out of range", ""); return; }
      if (o == "veille_consigne") vSleepT = t; else vWakeT = t;
      fait = quoi + " réglée à " + String(t, 1) + " °C";
    }
    veilleSave();
    haResultat("", "", fait);
    return;
  }
  for (int i = 0; i < 4; i++) {
    static const char* const F[] = {"f1_debut", "f1_fin", "f2_debut", "f2_fin"};
    if (o == F[i]) { haF[i] = s; haFEdit = true; haPresse = true; return; }
  }
  if (o == "filtration_appliquer") {
    int tv[8];
    for (int i = 0; i < 4; i++)
      if (!ckParseHM(haF[i], tv[2 * i], tv[2 * i + 1])) { haResultat("filtration", "horaire invalide (HH:MM, minutes par 5)", ""); return; }
    String why;
    bool ok = ckStartFilterWrite(tv, why);
    if (ok) haFEdit = false;
    haSuiteLancee("réglage de la filtration", ok, why);
    return;
  }
  if (o == "filtration_relire") {
    String why;
    ck.verify = false;
    bool ok = ckStartFilterRead(why);
    if (ok) haFEdit = false;
    haSuiteLancee("lecture de la filtration", ok, why);
    return;
  }
  if (o == "redemarrer") { socle::noyau().redemarrer("Home Assistant"); return; }
}

// JSON pour les scripts et la carte : {"cmd":"bath","at":..,"goal":38,"back":..}, {"cmd":"bath_cancel"},
// {"cmd":"clock_sync"}, {"cmd":"clock_auto","on":1} ou {"cmd":"conso","kw":3,"prix":0.2,"pmin":20}
static uint32_t haJsonNum(const String& j, const char* k) {
  int p = j.indexOf(String("\"") + k + "\"");
  if (p < 0) return 0;
  p = j.indexOf(':', p);
  return p < 0 ? 0 : (uint32_t)strtoul(j.c_str() + p + 1, nullptr, 10);
}
static float haJsonReel(const String& j, const char* k) {
  int p = j.indexOf(String("\"") + k + "\"");
  if (p >= 0) p = j.indexOf(':', p);
  return p < 0 ? -1 : j.substring(p + 1).toFloat();
}

// Remplace « conso » dans les réglages de la page (uiCfg), sans toucher au reste. Mêmes bornes que la page.
bool haRegleConso(const String& j) {
  float kw = haJsonReel(j, "kw"), prix = haJsonReel(j, "prix"), pmin = haJsonReel(j, "pmin");
  if (kw < 0.5 || kw > 20 || prix < 0 || prix > 2 || pmin < 1 || pmin > 240) return false;
  String cfg = prefs.getString("uiCfg", "");
  if (cfg.length() < 2) cfg = "{}";
  String conso = "\"conso\":{\"kw\":" + String(kw, 2) + ",\"prix\":" + String(prix, 4) + ",\"pmin\":" + String((int)lround(pmin)) + "}";
  int a = cfg.indexOf("\"conso\":"), b = a < 0 ? -1 : cfg.indexOf(cfg[a + 8] == '{' ? "}" : "null", a);
  if (b >= 0) cfg = cfg.substring(0, a) + conso + cfg.substring(b + (cfg[a + 8] == '{' ? 1 : 4));
  else cfg = "{" + conso + (cfg == "{}" ? "" : ",") + cfg.substring(1);
  if (cfg.length() > UI_CFG_MAX_BYTES) return false;
  prefs.putString("uiCfg", cfg);
  return true;
}

void haCmdJson(const std::string& msg) {
  String j = msg.c_str();
  if (j.indexOf("\"bath_cancel\"") >= 0) { haAnnulerBain(); return; }
  if (j.indexOf("\"bath\"") >= 0) {
    int p = j.indexOf("\"goal\"");
    float g = p < 0 ? 38.0 : j.substring(j.indexOf(':', p) + 1).toFloat();
    haResultat("bain", bathPlan(haJsonNum(j, "start"), haJsonNum(j, "at"), haJsonNum(j, "back"), g, "Home Assistant"), "bain programmé", false);
    return;
  }
  if (j.indexOf("\"clock_sync\"") >= 0) {
    String why;
    ck.attempt = 0;
    bool ok = ckStartSync("depuis Home Assistant", why);
    haSuiteLancee("mise à l'heure du spa", ok, why);
    return;
  }
  if (j.indexOf("\"clock_auto\"") >= 0) {
    bool oui = haJsonNum(j, "on") == 1;
    ckReglerAuto(oui);
    haResultat("", "", String("mise à l'heure automatique ") + (oui ? "activée" : "désactivée"), false);
    return;
  }
  if (j.indexOf("\"conso\"") >= 0) {
    haResultat("consommation", haRegleConso(j) ? "" : "out of range", "réglages de consommation enregistrés");
    haDiagMs = 0;                  // les réglages partent tout de suite
  }
}

void haSetup() {
  socle::mqtt().quandConnecte([] { haRelire = true; });
}

void haTick() {
  socle::Mqtt& m = socle::mqtt();
  unsigned long now = millis();
  static unsigned long compteMs = 0;
  float h = (now - compteMs) / 3600000.0f;
  if (now - compteMs >= 1000) {
    if (panelDetected && now - faAt < 10000) {   // rien n'est compté sur un état périmé
      haKwh += tubpowerCalc * h;
      if (heaterVal == 1) haChauffeH += h;
    }
    compteMs = now;
  }
  haViseTick();
  haVerifierTick();
  if (!m.connecte()) return;
  if (haRelire) {
    haRelire = false;
    haEtape = 0;
    haCartePrec = haReglagesPrec = "";   // l'autre serveur, ou le même redémarré, les reçoit à nouveau
    static bool abonne = false;
    if (!abonne) {
      abonne = true;
      for (size_t i = 0; i < HA_N; i++)
        if (HA_ENTS[i].f & HA_C) {
          std::string obj = HA_ENTS[i].obj;
          m.abonner(m.sujet((obj + "/set").c_str()), [obj](const std::string&, const std::string& v) { haCommande(obj, v); });
        }
      for (const char* o : {"spa/consigne", "spa/preset", "spa/mode"}) {
        std::string obj = o;
        m.abonner(m.sujet((obj + "/set").c_str()), [obj](const std::string&, const std::string& v) { haCommande(obj, v); });
      }
      m.abonner(m.sujet("cmd"), [](const std::string&, const std::string& v) { haCmdJson(v); });
      haModule.abonner();
    }
  }
  size_t etapes = 2 + (HA_N + 3) / 4;
  if (haEtape < etapes) {   // une étape (au plus 5 entités) quand la précédente est partie : rien ne s'empile en mémoire
    if (!m.fileVide()) return;
    haDecouverte(haEtape++);
    if (haEtape == etapes) haEtatMs = haDiagMs = 0, haEtatPrec = "";
    return;
  }
  // états : dès qu'ils changent (au plus toutes les 2 s, tout de suite après une commande), et chaque minute
  if (haPresse || haEtatMs == 0 || now - haEtatMs >= 2000) {
    haLireTemp();
    String e = haEtat();
    if (haPresse || e != haEtatPrec || haEtatMs == 0 || now - haEtatMs >= 60000UL) {
      m.publier(m.sujet("etat"), e.c_str(), true);
      haEtatPrec = e;
      haEtatMs = now;
      haPresse = false;
    }
  }
  static unsigned long carteMs = 0;
  if (now - carteMs >= 1000) {
    carteMs = now;
    String c = haCarte();
    if (c != haCartePrec && m.publier(m.sujet("carte"), c.c_str(), true)) haCartePrec = c;
    haModule.alertes();
  }
  if (haDiagMs == 0 || now - haDiagMs >= 60000UL) {
    haDiagMs = now;
    String g = haReglages();
    if (g != haReglagesPrec && m.publier(m.sujet("reglages"), g.c_str(), true)) haReglagesPrec = g;
    String d = "{\"wifi\":" + String(WiFi.RSSI()) + ",\"memoire\":" + String(socle::memoireLibre() / 1024) +
               ",\"demarrage\":" + socle::jsonDate(haDemarre()).c_str() + ",\"raison\":" +
               haQ(socle::noyau().raisonDemarrage()).c_str() + "}";
    m.publier(m.sujet("diag"), d.c_str(), true);
    haModule.etats("Spa");
  }
}
