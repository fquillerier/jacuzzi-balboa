// ---------- Home Assistant : l'application du spa, alimentée par Home Assistant au lieu du module.
// Placé par outils/carte_ha.py en tête de page, avant tout le reste. frameElement.carte : la carte (ha/carte.js).
const CARTE = frameElement.carte;
{
  const vraiFetch = window.fetch.bind(window);
  // Tout ce que la page demandait au module passe par la carte ; le reste (météo) part normalement.
  window.fetch = async (chemin, o) => {
    chemin = String(chemin);
    if (chemin[0] !== "/") return vraiFetch(chemin, o);
    const [route, q] = chemin.split("?");
    const reponse = await CARTE.repondre(route, new URLSearchParams(o && o.body || q));
    return new Response(JSON.stringify(reponse), {headers: {"Content-Type": "application/json"}});
  };
  // L'état arrivait du module par WebSocket : la carte le pousse à chaque changement.
  let liaison = null;
  window.WebSocket = function () {
    liaison = this;
    this.readyState = 1;
    this.close = () => {};
    setTimeout(() => { if (this.onopen) this.onopen(); pousser(); }, 0);
  };
  const pousser = () => {
    if (liaison && liaison.onmessage) liaison.onmessage({data: JSON.stringify({type: "status", data: CARTE.etat()})});
  };
  window.actualiser = () => { appliquerTheme(); afficherModule(); pousser(); CARTE.pret(); };  // appelée par la carte
  addEventListener("load", () => window.actualiser());
}
