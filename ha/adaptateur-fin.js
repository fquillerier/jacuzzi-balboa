// ---------- Home Assistant : ce qui dépend du socle, placé par outils/carte_ha.py à la fin de la page.
{
  // Plus : ses pages règlent le module, elles restent dans l'application.
  document.querySelector("[data-tab=plus]").style.display = "none";
  appliquerTheme = () => document.documentElement.classList.toggle("dark", CARTE.sombre());
  // La liaison est celle du module avec Home Assistant, pas celle de cette page.
  SOCLE.vuesCommande = ["home", "pret"];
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
