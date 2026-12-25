// Spa pour Home Assistant (module à partir de la version 5.9.0)
// Carte personnalisée (type: custom:spa-carte) : l'Accueil, l'Historique et les réglages d'usage de l'application du spa, dans un
// cadre, avec les états, les commandes et l'historique de Home Assistant. Le module est retrouvé seul.
// Fichier généré par outils/carte_ha.py du dépôt jacuzzi-balboa : ne pas le modifier ici.

const PAGE = "@PAGE@";

const JOUR = 86400;
const MODES = ["Standard", "Économie", "Veille"];
const ATTENTE_REPONSE_MS = 8000;
const RELEVE_MS = 300000;

class SpaCarte extends HTMLElement {
  setConfig() {}
  getCardSize() { return 12; }

  connectedCallback() {
    this.minuteur = setInterval(() => this.relever(), RELEVE_MS);
    this.auRetour = () => this.relever();
    document.addEventListener("visibilitychange", this.auRetour);
    if (this.affiche) this.relever();   // sinon, à la fin du chargement (pret)
    if (this.shadowRoot) return;
    this.attachShadow({mode: "open"}).innerHTML = `<style>
      :host{display:block;position:relative;height:calc(100vh - var(--header-height,56px));height:calc(100dvh - var(--header-height,56px) - env(safe-area-inset-top,0px));min-height:420px;background:#f3f5f4;color:#10201f}
      :host(.sombre){background:#0f1513;color:#e7eeec}
      iframe{display:block;width:100%;height:100%;border:0}
      iframe.cache{visibility:hidden}
      #attente{position:absolute;inset:0;box-sizing:border-box;padding:16px;max-width:480px;margin:0 auto;font:15px/1.5 system-ui,sans-serif}
      #attente[hidden]{display:none}
      #attente b{display:block;font-size:17px;margin-bottom:6px}
      #attente p{margin:0;opacity:.8}
      #attente.vide{text-align:center;padding-top:64px}
      i{display:block;border-radius:20px;background:currentColor;opacity:.08;height:120px;margin-top:12px}
      i:first-of-type{height:280px}
      .vide i{display:none}
    </style><div id="attente" role="status"><b></b><p></p><i></i><i></i><i></i></div>`;
    this.cadre = document.createElement("iframe");
    this.cadre.title = "Spa";
    this.cadre.className = "cache";
    this.cadre.carte = this;
    this.shadowRoot.append(this.cadre);
    this.afficher();
  }

  disconnectedCallback() {
    clearInterval(this.minuteur);
    document.removeEventListener("visibilitychange", this.auRetour);
  }

  // Le module n'envoie la température que toutes les 30 min : la carte la redemande tant qu'elle est à l'écran.
  relever() {
    if (!this.isConnected || !this.lien || document.hidden || this.horsDepuis() || !(this.etat().temp > 0)) return;
    const id = "button.spa_actualiser";
    if (this.lien.ids.includes(id)) this._hass.callService("button", "press", {}, {entity_id: id}).catch(e => console.error("spa-carte", e));
  }

  set hass(hass) {
    const avant = this._hass;
    this._hass = hass;
    if (!this.lien || avant.entities !== hass.entities) this.chercher();
    const change = !avant || !this.lien || avant.themes !== hass.themes || avant.config !== hass.config ||
      this.lien.vus.some(id => avant.states[id] !== hass.states[id]);
    if (change) this.afficher();
  }

  // Le capteur « Carte » du module porte dans « app » ce que montre l'Accueil ; le reste est sur le même appareil.
  chercher() {
    const {states, entities} = this._hass;
    const carte = Object.keys(states).find(id => entities[id] && states[id].attributes.app && states[id].attributes.app.vST);
    if (!carte) { this.lien = null; return; }
    const ids = Object.keys(entities).filter(id => entities[id].device_id === entities[carte].device_id);
    const reglages = ids.find(id => states[id] && states[id].attributes.reglages);
    const thermostat = ids.find(id => id.startsWith("climate."));
    const demarrage = ids.find(id => id === "sensor.spa_demarrage");
    this.lien = {ids, carte, reglages, thermostat, demarrage, vus: [carte, reglages, thermostat, demarrage].filter(Boolean)};
  }

  afficher() {
    if (!this.shadowRoot || !this._hass) return;
    this.classList.toggle("sombre", this.sombre());
    const demarre = this._hass.config && this._hass.config.state !== "RUNNING";
    const a = this.shadowRoot.getElementById("attente"), vide = !this.lien && !demarre;
    a.classList.toggle("vide", vide);
    a.querySelector("b").textContent = vide ? "Aucun module de spa trouvé" : "Chargement du spa…";
    a.querySelector("p").textContent = vide ? "Vérifiez que le module est en version 5.9.0 ou plus et connecté à Home Assistant. Le spa apparaîtra ici tout seul." : "";
    a.hidden = !!(this.lien && this.affiche);
    this.cadre.classList.toggle("cache", !a.hidden);
    if (!this.lien) return;
    // La page lit ses réglages (noms, éléments affichés) à l'ouverture : elle se rouvre s'ils changent, sauf pour la
    // consommation, qui se règle depuis la carte.
    const r = this.reglages(), reglages = JSON.stringify({...r, cfg: {...r.cfg, conso: null}});
    if (reglages !== this.ouverte) { this.ouverte = reglages; this.recharger(); return; }
    const page = this.cadre.contentWindow;
    if (page && page.actualiser) page.actualiser();
  }

  // ---------- appelé par la page (ha/adaptateur.js)
  pret() {
    if (this.affiche || !this.lien) return;
    this.affiche = true;
    this.relever();
    this.afficher();
  }

  // Bouton ⟳ de l'en-tête, ou réglages changés.
  recharger() {
    this.cadre.srcdoc = PAGE;
    if (this.affiche) this.relever();
  }

  sombre() { return !!(this._hass.themes && this._hass.themes.darkMode); }

  // Depuis quand le module est déconnecté (millisecondes), 0 s'il est connecté.
  horsDepuis() {
    const s = this.lien && this._hass.states[this.lien.thermostat];
    return s && s.state === "unavailable" ? Date.parse(s.last_changed) : 0;
  }

  attributs(id) { return (id && this._hass.states[id] && this._hass.states[id].attributes) || {}; }

  // Entité du module, d'après l'identifiant qu'il propose (climate.spa_spa, switch.spa_pompe2…).
  entite(nom) {
    if (!this.lien || !this.lien.ids.includes(nom)) throw new Error("commande renommée ou désactivée dans Home Assistant : " + nom);
    return nom;
  }

  valeur(nom) { const s = this._hass.states[nom]; return s && !isNaN(parseFloat(s.state)) ? parseFloat(s.state) : null; }

  // Même forme que l'état envoyé par le module à sa page.
  etat() {
    if (!this.lien) return {};
    const app = this.attributs(this.lien.carte).app || {};
    const minutes = debut => debut ? Math.max(0, Math.floor((Date.now() / 1000 - debut) / 60)) : -1;
    const {spaM, spaAt} = app.ck || {};
    return {...app, spaM, spaAt, p1s: minutes(app.p1d), p2s: minutes(app.p2d), msgActive: !!app.msg, jet3: !!this.reglages().jet3};
  }

  reglages() { return (this.lien && this.attributs(this.lien.reglages).reglages) || {}; }

  // Ville choisie dans le module, sinon le lieu de Home Assistant (arrondi à environ 1 km) : le spa est au même endroit.
  meteo() {
    const m = this.reglages().meteo || {}, c = this._hass.config || {};
    if (m.actif && m.lat || typeof c.latitude !== "number") return m;
    return {actif: true, ville: c.location_name || "", lat: c.latitude.toFixed(2), lon: c.longitude.toFixed(2)};
  }

  // Version et heure de démarrage (millisecondes, 0 si inconnue).
  module() {
    const s = this._hass.states[this.lien.demarrage];
    return {version: this.attributs(this.lien.reglages).version, demarre: s && Date.parse(s.state) || 0};
  }

  config() { const r = this.reglages(); return {title: r.titre || "Spa", cfg: JSON.stringify(r.cfg || {})}; }

  veille() {
    const {states} = this._hass, on = states["switch.spa_veille"], clavier = states["switch.spa_veille_clavier"];
    if (!on || !["on", "off"].includes(on.state)) return {};   // module déconnecté : la page garde ce qu'elle montrait
    return {on: on.state === "on" ? 1 : 0, st: this.valeur("number.spa_veille_consigne") || 26, wt: this.valeur("number.spa_reveil_consigne") || 34, follow: clavier && clavier.state === "on" ? 1 : 0};
  }

  // Seules les valeurs changées partent, l'interrupteur en dernier : il s'applique avec les bonnes consignes.
  async reglerVeille(q) {
    const v = this.veille(), interrupteur = (nom, marche) => ["switch", marche ? "turn_on" : "turn_off", nom];
    const envois = [
      +q.get("st") !== v.st && ["number", "set_value", "number.spa_veille_consigne", {value: +q.get("st")}],
      +q.get("wt") !== v.wt && ["number", "set_value", "number.spa_reveil_consigne", {value: +q.get("wt")}],
      +q.get("follow") !== v.follow && interrupteur("switch.spa_veille_clavier", +q.get("follow")),
      +q.get("on") !== v.on && interrupteur("switch.spa_veille", +q.get("on")),
    ].filter(Boolean);
    for (const envoi of envois) {
      const r = await this.envoyer(envoi);
      if (!r.ok) return r;
    }
    return {ok: true};
  }

  // ---------- horloge et filtration : la réponse de GET /api/clock du module
  horloge() {
    const app = this.etat(), ck = app.ck;
    if (!ck) return {};
    const hm = x => /^\d{4}$/.test(x) ? x.slice(0, 2) + ":" + x.slice(2) : "", [f1s, f1e, f2s, f2e] = (app.fv || ",,,").split(",").map(hm);
    const spa = ck.spaM < 0 ? "" : String(Math.floor(ck.spaM / 60)).padStart(2, "0") + ":" + String(ck.spaM % 60).padStart(2, "0");
    // Pendant un réglage lancé d'ici, le module n'a pas encore relu les horaires : la page montre ceux demandés.
    const demande = this.demande && ["fwrite", "fcheck"].includes(ck.job);
    return {...ck, now: Math.floor(Date.now() / 1000), spa, live: 0, diff: app.spaD, demande, fv: demande ? this.demande : {at: ck.fvAt, f1s, f1e, f2s, f2e}};
  }

  async reglerFiltration(q) {
    if (this.horsDepuis()) return {ok: false, msg: "offline"};
    for (const [k, nom] of [["f1s", "f1_debut"], ["f1e", "f1_fin"], ["f2s", "f2_debut"], ["f2e", "f2_fin"]])
      await this._hass.callService("text", "set_value", {value: q.get(k)}, {entity_id: this.entite("text.spa_" + nom)});
    this.demande = Object.fromEntries(q);
    return this.envoyer(["button", "press", "button.spa_filtration_appliquer"]);
  }

  async repondre(route, q) {
    if (route === "/api/module") return {titre: this.reglages().titre || "Spa", version: "ha", auth: false, connecte: true, production: null, meteo: this.meteo(), maj: {}, wifi: {}, mqtt: {}};
    if (route === "/api/init") return {config: this.config(), keys: {keys: [{id: "aux", code: this.reglages().aux ? "oui" : ""}]}, veille: this.veille(), info: {fw: "ha"}};
    if (route === "/api/config" && !q.has("cfg")) return this.config();
    if (route === "/api/veille" && !q.has("on")) return this.veille();
    if (route === "/api/clock" && !q.has("auto")) return this.horloge();
    if (route === "/api/status") return {data: this.etat()};
    try {
      if (route === "/api/hist") return await this.historique(+q.get("h"));
      if (route === "/api/veille") return await this.reglerVeille(q);
      if (route === "/api/filter/write") return await this.reglerFiltration(q);
      const envoi = this.commande(route, q);
      if (envoi) return await this.envoyer(envoi);
    } catch (e) {
      console.error("spa-carte", route, e);
    }
    return {ok: false, msg: "absent de Home Assistant"};
  }

  // ---------- commandes : [domaine, service, entité, données]
  commande(route, q) {
    const e = this.etat(), bascule = (nom, marche) => ["switch", marche ? "turn_off" : "turn_on", nom];
    if (route === "/api/cmd") {
      const touche = {
        // Petite vitesse : l'appui passe en grande vitesse, comme sur le clavier.
        jet1: () => ["select", "select_option", "select.spa_pompe1", {option: e.p1l >= 2 ? "Arrêt" : "Marche"}],
        jet2: () => bascule("switch.spa_pompe2", e.p2l > 0),
        jet3: () => bascule("switch.spa_pompe3", e.p3 > 0),
        aux: () => bascule("switch.spa_blower", e.bl > 0),
        light: () => ["light", e.light ? "turn_off" : "turn_on", "light.spa_eclairage"],
        invert: () => ["button", "press", "button.spa_inverser"],
      }[q.get("a")];
      return touche && touche();
    }
    if (route === "/api/target") return ["climate", "set_temperature", this.lien.thermostat, {temperature: +q.get("t")}];
    if (route === "/api/mode") return ["climate", "set_preset_mode", this.lien.thermostat, {preset_mode: MODES[q.get("m")]}];
    if (route === "/api/couleur") return ["button", "press", "button.spa_couleur"];
    if (route === "/api/finish") return ["button", "press", "button.spa_fini"];
    if (route === "/api/bath/cancel") return ["button", "press", "button.spa_bain_annuler"];
    if (route === "/api/clock/fread") return ["button", "press", "button.spa_filtration_relire"];
    const json = c => ["text", "set_value", "text.spa_bain_carte", {value: JSON.stringify(c)}];
    if (route === "/api/bath") return json({cmd: "bath", start: +q.get("start"), at: +q.get("at"), goal: +q.get("goal"), back: +q.get("back")});
    if (route === "/api/clock/sync") return json({cmd: "clock_sync"});
    if (route === "/api/clock") return json({cmd: "clock_auto", on: +q.get("auto")});
    if (route === "/api/config") return json({cmd: "conso", ...JSON.parse(q.get("cfg")).conso});
    return null;
  }

  // Une commande à la fois : le module compte ses réponses (cn) et donne la dernière (cv acceptée, cr raison).
  envoyer(envoi) {
    const suite = (this.enCours || Promise.resolve()).then(() => this.executer(envoi));
    this.enCours = suite.catch(() => {});
    return suite;
  }

  async executer([domaine, service, entite, donnees]) {
    if (this.horsDepuis()) return {ok: false, msg: "offline"};
    this.entite(entite);
    const avant = this.etat().cn;
    await this._hass.callService(domaine, service, donnees || {}, {entity_id: entite});
    for (const fin = Date.now() + ATTENTE_REPONSE_MS; Date.now() < fin;) {
      const e = this.etat();
      if (e.cn !== avant) return {ok: e.cv, msg: e.cr || "ok"};
      await new Promise(f => setTimeout(f, 100));
    }
    return {ok: false, msg: "sans réponse"};
  }

  // ---------- historique, lu dans Home Assistant
  historique(heures) { return heures > 168 ? this.parJour(heures) : this.detail(heures); }

  // Jusqu'à 7 jours : les états enregistrés, relus à intervalle fixe comme les relevés du module.
  async detail(heures) {
    const ids = ["sensor.spa_temperature", "sensor.spa_consigne", "binary_sensor.spa_chauffe"].map(id => this.entite(id));
    const now = Math.floor(Date.now() / 1000), pas = heures > 24 ? 600 : 300, t0 = now - heures * 3600;
    const [r, jours] = await Promise.all([
      this._hass.callWS({
        type: "history/history_during_period", start_time: new Date(t0 * 1000).toISOString(), end_time: new Date(now * 1000).toISOString(),
        entity_ids: ids, minimal_response: true, no_attributes: true, significant_changes_only: false,
      }),
      this.jours().catch(() => []),  // seulement pour la date du premier relevé
    ]);
    const lecteur = id => {
      const l = r[id] || [];
      let i = -1;
      return t => { while (i + 1 < l.length && (l[i + 1].lu || l[i + 1].lc) <= t) i++; return i < 0 ? "" : l[i].s; };
    };
    const [eau, consigne, chauffe] = ids.map(lecteur), nombre = x => x === "" || isNaN(x) ? null : +x, p = [];
    for (let t = t0; t <= now; t += pas) p.push([t - t0, nombre(eau(t)), chauffe(t) === "on" ? 1 : 0, 0, nombre(consigne(t))]);
    const app = this.attributs(this.lien.carte).app;
    return {iv: pas / 60, cap: 0, from: jours.length ? jours[0][0] : 0, now, t0, fv: app.fv, diff: app.spaD || 0, p};
  }

  // Au-delà : les statistiques, que Home Assistant ne supprime jamais. Un point par jour.
  async parJour(heures) {
    const jours = await this.jours(), now = Math.floor(Date.now() / 1000);
    return {now, from: jours.length ? jours[0][0] : 0, vitesse: this.valeur("sensor.spa_vitesse_chauffe"), jours: jours.filter(j => j[0] >= now - heures * 3600 - JOUR)};
  }

  // [début du jour, moyenne, mini, maxi, heures de chauffe], gardé 10 min
  jours() {
    if (this.lesJours && Date.now() - this.lesJours.lu < 600000) return this.lesJours.promesse;
    const eau = this.entite("sensor.spa_temperature"), chauffe = this.entite("sensor.spa_chauffe_cumul");
    const promesse = this._hass.callWS({
      type: "recorder/statistics_during_period", start_time: new Date(0).toISOString(), statistic_ids: [eau, chauffe], period: "day",
      types: ["mean", "min", "max", "change"], units: {temperature: "°C", duration: "h"},
    }).then(r => {
      const h = new Map((r[chauffe] || []).map(x => [x.start, x.change || 0]));
      return (r[eau] || []).filter(x => x.mean != null).map(x => [x.start / 1000, x.mean, x.min, x.max, h.get(x.start) || 0]);
    });
    this.lesJours = {lu: Date.now(), promesse};
    promesse.catch(() => { this.lesJours = null; });
    return promesse;
  }
}

if (!customElements.get("spa-carte")) customElements.define("spa-carte", SpaCarte);
window.customCards = window.customCards || [];
window.customCards.push({type: "spa-carte", name: "Spa", description: "L'Accueil, l'Historique et les réglages d'usage de l'application du spa."});
