// ---------- Home Assistant : ce qui dépend du socle, placé par outils/carte_ha.py à la fin de la page.
{
  // Plus : seulement l'usage du spa. Les réglages de l'application et du module restent dans l'application.
  document.querySelectorAll("#v-plus .grp").forEach(g => {
    if (["Application", "Module"].includes(g.textContent)) g.hidden = g.nextElementSibling.hidden = true;
  });
  appliquerTheme = () => document.documentElement.classList.toggle("dark", CARTE.sombre());
  // La liaison est celle du module avec Home Assistant, pas celle de cette page.
  SOCLE.vuesCommande = ["home", "pret", "absence", "filtration", "horloge", "conso"];
  SOCLE.liaison = () => {};
  // Sous la météo : version et heure de démarrage du module, comme sur la carte des radiateurs.
  const ligneModule = document.createElement("section");
  ligneModule.className = "wxcard";
  ligneModule.id = "version";
  $("wx").after(ligneModule);
  const jourHeure = d => {
    const hier = new Date();
    hier.setDate(hier.getDate() - 1);
    const jour = d.toDateString() === new Date().toDateString() ? "aujourd'hui" : d.toDateString() === hier.toDateString() ? "hier" : "le " + d.toLocaleDateString("fr-FR", {day: "numeric", month: "short"});
    return jour + " à " + pad(d.getHours()) + ":" + pad(d.getMinutes());
  };
  // Filtration : où en est le réglage. Appelé par la page (loadClock) avec la réponse de la carte.
  const suivi = document.createElement("div");
  suivi.id = "fSuivi";
  suivi.setAttribute("role", "status");
  $("fvInfo").after(suivi);
  window.suiviFiltration = r => {
    const h = r.fv, quand = t => t ? jourHeure(new Date(t * 1000)) : "";
    if (h.f1s) $("fvInfo").textContent = (r.demande ? "Demandé" : "Lu sur le spa " + quand(h.at)) + " : F1 " + h.f1s + "–" + h.f1e + ", F2 " + h.f2s + "–" + h.f2e;
    const enCours = {fwrite: "Réglage en cours, environ 1 min.", fcheck: "Vérification en cours.", fread: "Relevé en cours."}[r.job];
    // « last » est la dernière séquence au clavier du spa : l'horloge a sa page.
    const fini = !r.job && /filtration|réglage|relevé|clavier/i.test(r.last) ? r.last : "";
    suivi.textContent = enCours ? enCours + " Ne touchez pas au clavier du spa." : fini;
    suivi.className = fini && (r.lastOk ? "ok" : "ko");
  };
  const afficherVersion = () => {
    const {version, demarre} = CARTE.module();
    ligneModule.innerHTML = "<span>Module" + (version ? " version <b>" + esc(version) + "</b>" : "") + " · " + (demarre ? "démarré " + jourHeure(new Date(demarre)) : "heure de démarrage inconnue") + "</span>";
  };
  const duSocle = afficherModule;
  afficherModule = () => {
    const hors = CARTE.horsDepuis(), d = new Date(hors);
    SOCLE.enLigne = !hors;
    duSocle();
    afficherVersion();
    SOCLE.injoignable = !!hors;
    SOCLE.vuesCommande.forEach(v => $("v-" + v).classList.toggle("fige", !!hors));
    $("horsLigne").classList.toggle("show", !!hors);
    $("horsLigne").textContent = hors ? "Module déconnecté depuis " + (d.toDateString() === new Date().toDateString() ? pad(d.getHours()) + ":" + pad(d.getMinutes()) : "le " + heureTxt(hors / 1000)) +
      ". Voici les dernières valeurs reçues. S'il est alimenté, il continue ses programmes, mais les commandes sont bloquées ici." : "";
  };
}
