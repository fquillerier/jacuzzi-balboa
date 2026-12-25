#!/usr/bin/env python3
"""Fabrique la carte de Home Assistant à partir de la page du module, assemblée par le socle.

  carte_ha.py chemin/esp32-socle build/spa-carte.js

La page reste celle de l'application. Seuls changent : la source des données (ha/adaptateur.js), l'onglet Plus (les programmes
et les réglages du spa seulement, avec le suivi du réglage de la filtration), et dans l'Historique les durées 30 jours et 1 an, le
chargement et l'erreur, et la carte « Relevé ».
Chaque repère doit exister une seule fois : si la page change, la fabrication s'arrête au lieu de produire une carte fausse.
"""
import json, os, sys

ICI = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(sys.argv[1], "outils"))
from assembler import assembler

def lire(chemin):
    return open(chemin, encoding="utf-8").read()

def ha(nom):
    return lire(os.path.join(ICI, "ha", nom))

def remplacer(texte, repere, nouveau):
    if texte.count(repere) != 1:
        sys.exit("repère absent ou en double : " + repere)
    return texte.replace(repere, nouveau)

page = assembler(os.path.join(sys.argv[1], "web"), os.path.join(ICI, "sensor/web/appareil.html"), "Spa")
page = "\n".join(l for l in page.split("\n") if not l.startswith(('<link rel="', '<meta name="apple-', '<meta name="mobile-')))
page = remplacer(page, "</style>\n</head>", ha("page.css") + "</style>\n<script>\n" + ha("adaptateur.js") + "</script>\n</head>")
fin = page.rindex("</script>")
page = page[:fin] + ha("adaptateur-fin.js") + page[fin:]
page = page.replace("location.reload()", "CARTE.recharger()")  # un cadre sans adresse ne se recharge pas partout

# Historique : durées, chargement, erreur
page = remplacer(page, '<div class="seg mini n3g" id="gSeg">', '<div class="seg mini n5" id="gSeg">')
page = remplacer(page, '<button data-g="168">7 j</button></div></div>',
    '<button data-g="168">7 j</button><button data-g="720">30 j</button><button data-g="8760">1 an</button></div></div>'
    '<div class="squel" id="hAtt" role="status" aria-label="Chargement de l\'historique"></div>'
    '<div id="hErr" class="hide" role="alert"><b>Historique indisponible</b><div class="small">Home Assistant n\'a pas répondu. '
    'Les commandes du spa restent utilisables.</div><button class="btn sm" id="hRe">Réessayer</button></div>')
page = remplacer(page, "[24,48,168].indexOf(gh)>=0", "[24,48,168,720,8760].indexOf(gh)>=0")
page = remplacer(page, "    if(!D){ svg.innerHTML=''; return; }\n",
    "    $('hAtt').classList.toggle('hide',!!D||!!GR.err); $('hErr').classList.toggle('hide',!GR.err||!!D);\n"
    "    if(!D){ svg.innerHTML=''; $('histHint').textContent=''; sansTuiles(); return; }\n"
    "    if(D.jours){ dessinerJours(D,svg); return; }\n")
page = remplacer(page, "$('histHint').textContent='Collecte en cours : un point toutes les '+GR.iv+' min.'; return;",
    "sansTuiles(); $('histHint').textContent='Aucune mesure de l\\'eau sur cette durée : en Veille, le spa ne la mesure que pendant la filtration.'; return;")
page = remplacer(page, "      if(r && r.p && r.iv){ GR.iv=r.iv;",
    "      GR.err=!r||!(r.p||r.jours); if(GR.err){ drawChart(); return; }\n"
    "      if(r.from) $('hPrem').textContent=new Date(r.from*1000).toLocaleDateString('fr-FR',{day:'numeric',month:'long',year:'numeric'});\n"
    "      if(r.jours){ GR.data[h]=r; drawChart(); return; }\n"
    "      if(r && r.p && r.iv){ GR.iv=r.iv;")
page = remplacer(page, "GR.h=+b.dataset.g; try", "GR.h=+b.dataset.g; GR.err=false; try")
page = remplacer(page, "  function loadHistory(){", ha("jours.js") + "  function loadHistory(){")
# Filtration : la carte suit le réglage jusqu'à sa vérification
page = remplacer(page, "      var fs=r.fr&&r.fr.steps||[]", "      suiviFiltration(r);\n      var fs=r.fr&&r.fr.steps||[]")
# « Relevé » règle la mémoire du module : ici, seule la date du premier relevé a un sens. Le curseur reste, caché.
page = remplacer(page, '<div class="chead"><div class="label">Relevé</div><span class="cst" id="hIvVal">5 min</span></div>',
    '<div class="label">Relevé</div><p class="small" style="margin:6px 0 0">Premier relevé : <span id="hPrem">--</span><br>'
    'Conservé par Home Assistant.</p>\n    <div hidden><span id="hIvVal"></span>')
page = remplacer(page, 'id="hIvSave">Enregistrer</button>', 'id="hIvSave">Enregistrer</button></div>')

carte = remplacer(ha("carte.js"), "// @HISTORIQUE@\n", lire(os.path.join(sys.argv[1], "ha/historique.js")))
carte = remplacer(carte, '"@PAGE@"', json.dumps(page, ensure_ascii=False))
os.makedirs(os.path.dirname(os.path.abspath(sys.argv[2])), exist_ok=True)
open(sys.argv[2], "w", encoding="utf-8").write(carte)
print("carte : %d octets" % len(carte.encode("utf-8")))
