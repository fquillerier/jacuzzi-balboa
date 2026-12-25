// ---------- Home Assistant : ce qui dépend du socle, placé par outils/carte_ha.py à la fin de la page.
{
  // Plus : ses pages règlent le module, elles restent dans l'application.
  document.querySelector("[data-tab=plus]").style.display = "none";
  appliquerTheme = () => document.documentElement.classList.toggle("dark", CARTE.sombre());
  // La liaison est celle du module avec Home Assistant, pas celle de cette page.
  SOCLE.vuesCommande = ["home", "pret"];
  SOCLE.liaison = () => {};
  const duSocle = afficherModule;
  afficherModule = () => {
    const hors = CARTE.horsDepuis(), d = new Date(hors);
    SOCLE.enLigne = !hors;
    duSocle();
    SOCLE.injoignable = !!hors;
    SOCLE.vuesCommande.forEach(v => $("v-" + v).classList.toggle("fige", !!hors));
    $("horsLigne").classList.toggle("show", !!hors);
    $("horsLigne").textContent = hors ? "Module déconnecté depuis " + (d.toDateString() === new Date().toDateString() ? pad(d.getHours()) + ":" + pad(d.getMinutes()) : "le " + heureTxt(hors / 1000)) +
      ". Voici les dernières valeurs reçues. S'il est alimenté, il continue ses programmes, mais les commandes sont bloquées ici." : "";
  };
}
