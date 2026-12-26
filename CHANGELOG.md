# Historique des versions

Chaque section s'affiche comme note lors de la mise à jour en ligne (Réglages et informations → Rechercher une mise à jour).

## 5.9.2

- **Commandes de Home Assistant au journal** : la ligne dit le résultat lu sur le spa, par exemple « Pompe 1 allumée » ou « Éclairage éteint », au lieu de « pompe1 : fait ». La consigne, le mode, « J'ai fini », l'heure et la filtration indiquent la valeur vérifiée, aussi en mode production.
- **Journal** : « Mémoire au plus bas » n'est écrit que sous 30 Ko. Au-dessus, la valeur se lit en tête du fichier du journal.

## 5.9.1

- **Température de l'eau** : elle n'est plus remplacée par la consigne quand le spa ferme l'affichage de la consigne, ce qui arrivait à chaque redémarrage. « Prêt pour… » pouvait alors lancer la chauffe trop tard.
- **Lecture au démarrage** de l'heure et de la filtration : refaite toutes les 2 minutes si elle échoue (5 essais au plus), au lieu d'être abandonnée.

## 5.9.0

- **Mode production** : une fois Home Assistant connecté, le module peut ne garder que le spa, ses programmes et Home Assistant. Ses pages, l'historique et l'espion s'arrêtent, ce qui libère de la mémoire. « Prêt pour… » continue de calculer l'heure de mise en route. L'historique déjà enregistré est conservé. Se quitte aussi depuis Home Assistant (interrupteur « Mode production »).
- **Tableau de bord Home Assistant** : l'horloge du spa et la consommation se règlent aussi depuis l'onglet Plus. La filtration affiche l'étape en cours, le résultat et la date de lecture.
- **Nom du spa** : le nom choisi dans « Affichage de l'accueil » est maintenant celui de l'en-tête et de Home Assistant.
- Vitesses de chauffe et de refroidissement gardées quand l'historique récent ne permet pas de les mesurer.
- Socle commun 0.39.0 : alertes, mise à jour et mode production dans Home Assistant partagés avec les radiateurs, et une seule clé de signature pour les modules. La mémoire affichée ne compte plus que celle qui est utilisable : environ 41 Ko de moins qu'avant, sans perte réelle.
- Retrait de fonctions qui ne servaient plus (trames dans le journal, envoi brut, effacement du journal).

## 5.8.0

- Home Assistant : la carte du spa (Accueil et Historique de l'application) peut lire tout ce qu'elle affiche, même module déconnecté.
- Pompes, blower et éclairage depuis Home Assistant : l'état réel est contrôlé avant chaque appui. Deux demandes rapprochées ne s'annulent plus, et une pompe ne reste plus en grande vitesse à la place de l'arrêt.
- Nouvelles entités : Changer de couleur, Énergie estimée, Temps de chauffe, Dernière alerte.
- Température envoyée à Home Assistant toutes les 30 min, et toutes les 5 min tant que la carte est affichée : beaucoup moins de lignes dans son historique. Les autres états partent dès qu'ils changent.
- L'historique du module continue de s'enregistrer quand Home Assistant est connecté.
- Mise à jour : le module redémarre et n'installe que la nouvelle version, avec toute sa mémoire. Le spa n'est pas lu pendant l'installation.

## 5.7.1

- **Enregistrement de l'historique plus rapide** (socle 0.33.1) : toutes les 30 min, les relevés sont écrits en un seul passage au lieu d'un par un. Le module se bloquait 1,4 s à chaque fois pendant la filtration. Le fichier est d'abord écrit à côté, puis remplace l'ancien : une coupure de courant pendant l'écriture ne peut plus l'abîmer. L'historique déjà enregistré est conservé.

## 5.7.0

- **Changer de réseau Wi-Fi** : le mot de passe se saisit même si le module est injoignable, et il n'est plus effacé. « Connecter » réessaie seul pendant 2 min, la recherche reprend après une coupure, et « Autre réseau : saisir son nom » évite la recherche.
- **Boutons** : les boutons secondaires ont un contour et un texte verts, les actions à risque un contour rouge.
- **Wi-Fi** (socle 0.33.0) : la radio ne se met plus en veille, canal de 20 MHz. Si les pertes durent, le module relance le Wi-Fi ou passe en mode simplifié (802.11g).
- **Boucle principale** : les étapes de plus de 0,5 s sont notées au journal. Un démarrage figé plus de 3 min redémarre le module.
- **Installation en ligne** : un téléchargement coupé reprend là où il s'est arrêté, moins de mémoire utilisée, redémarrage préalable seulement si besoin, et la vraie erreur est affichée.

## 5.6.16

- **« J'ai fini »** ne change plus la « Consigne au retour » (page Absence) quand le spa est déjà en Veille. Avant, la consigne du moment, par exemple 26,5 °C, remplaçait la consigne de bain. En partant du mode Standard ou Économie, la consigne en cours est toujours retenue.

## 5.6.15

- **Un seul nom par touche, écrit partout pareil** : Pompe 1, Pompe 2, Pompe 3, Blower, Éclairage, Chaud, Froid, Heure, Mode / Prog, Temp. ±, Inverser l'écran. Les restes « Jets 3 », « pompe 3 », « lumière » ou « Chaud (consigne +) » sont remplacés dans le journal, les essais, l'apprentissage guidé et « J'ai fini ».
- **Tout remettre par défaut** (Dépannage) : remet en une fois les noms des touches, les touches des boutons et les noms des tuiles de l'accueil. La carte indique ce qui est modifié, ou que tout est par défaut.
- Les entités de Home Assistant et les anciennes lignes du journal ne changent pas.

## 5.6.14

- **Boutons de l'application** (Dépannage) : une seule liste montre le clavier et la touche envoyés par chaque bouton. On y choisit une autre touche, on l'essaie, on l'enregistre ou on revient au code par défaut, sans recopier de trame. La page prévient si la touche sert déjà à un autre bouton ou ne fait rien.
- **Mêmes noms partout, en français** : Pompe 1, 2 et 3, Blower, Éclairage, Chaud, Froid, Mode / Prog, Heure, Inverser l'écran. Les noms des touches 00 à 0F suivent les essais faits sur le spa. La touche 05 est « Temp. ± » : le premier appui affiche la consigne, les suivants la changent, dans un sens puis dans l'autre à chaque série. « Ignorée » : le spa ne répond pas ; « Sans effet » : il répond sans rien changer. Les libellés déjà modifiés et les entités de Home Assistant ne changent pas.
- Cette liste remplace « Associer les touches à l'application » et les champs de codes. L'apprentissage guidé reste disponible.
- Une touche affectée ici sert aussi à Home Assistant et aux programmes.

## 5.6.13

- **Dépannage** est une ligne de la carte « Le spa » ; le code d'accès se tape directement à droite et la page s'ouvre au dernier chiffre.
- **Essai des touches sans attente ni confirmation** : un appui, un envoi. Les touches de menu (Warm, Cool, Time, Mode/Prog) demandent deux appuis en moins de 3 s environ : l'ancienne attente de 10 s les en empêchait.
- **Clavier simulé au choix** : ML700, ML400, compatible ML5xx ou un identifiant libre de 3 octets. Le module calcule la fin de la trame. Touches 00 à 0F, et un champ pour une autre touche.
- État du spa en direct, dernière trame et liste des essais avec l'écho et l'effet, à copier.
- **Libellé modifiable pour chaque touche et chaque clavier**, enregistré dans le module (200 au plus, hors sauvegarde des paramètres).
- Une touche essayée que le spa ignore est abandonnée au bout de 1,5 s au lieu de 10, sans vider la file.
- Attention aux suites rapides : Time, Jets 1, Warm verrouille le clavier (Time, Jets 1, Cool le déverrouille) ; Warm ou Cool puis Jets 2 arrête le spa jusqu'à 1 h ; Warm, Jets 1, Light mène au test du différentiel.

## 5.6.12

- **Équipements sur deux lignes** : les pompes en haut, Blower et Éclairage en dessous. Une tuile désactivée dans les réglages laisse sa place aux autres de sa ligne.
- « Changer de couleur » est maintenant dans la tuile Éclairage. Il est grisé quand la lumière est éteinte (il ne faisait alors que l'allumer) et disparaît avec la tuile.
- Pompes : la vitesse et le temps restant ont chacun leur ligne ; la tuile garde la même hauteur en marche et à l'arrêt.

## 5.6.11

- **Filtration et O3** étaient inversés, dans la page et dans Home Assistant. O3 s'éteint maintenant avec la pompe 1 en grande vitesse, comme au clavier, et Filtration reste allumée pendant tout le cycle (F1 ou F2).
- Pompe 1 en grande vitesse pendant la filtration : la tuile affiche « Vitesse 2 » et le temps restant. « Filtration suspendue » est retiré : c'est l'ozone qui s'arrête, pas le cycle.
- **Blower dans Home Assistant** : un interrupteur « Blower » avec son état réel, lu sur le spa. Le module vérifie cet état avant d'appuyer, car la même touche démarre et arrête.
- **Code du blower trouvé**, mis par défaut (Dépannage → Touches) : la tuile Blower commande maintenant le vrai blower. « J'ai fini » l'arrête aussi. Les textes qui le disaient non commandable sont corrigés.

## 5.6.10

- **Page ouverte sur un appareil parti** (téléphone hors du Wi-Fi ou verrouillé) : elle ne bloque plus le module 10 s à chaque envoi de l'état. L'appareil est sauté tout de suite, puis déconnecté au bout de 5 s (« Page déconnectée » au journal).

## 5.6.9

- Historique lu par paquets au lieu d'un relevé à la fois : 5 ouvertures du fichier au lieu de 300. Le module se bloquait 2 à 14 s à l'ouverture de la page, puis toutes les 5 min avec la page ouverte, et toutes les 30 min. Les relevés enregistrés sont gardés (socle 0.28.2).
- Contrôle de la box : cinq pings au lieu d'un, nouvel essai toutes les 2 min, relance du Wi-Fi au 3e échec, et redémarrage seulement après environ 30 min sans réponse.
- Journal : « Envoi abandonné » donne la vraie adresse de l'appareil, ou « appareil déconnecté ».

## 5.6.8

- Journal : début et fin de chaque cycle de filtration (F1 et F2) avec sa durée, marche et arrêt des pompes 1, 2, 3 et du blower. Ce qui change en même temps tient sur une ligne : « Arrêt : pompe 2, pompe 3 (1 min 0 s) ». La pompe 1 en petite vitesse n'est pas notée quand elle tourne pour la filtration ou la chauffe.
- Journal : tout blocage du module de plus de 2 s est noté, avec ce qui tournait à ce moment-là.
- Espion, mode Simple : la carte envoie son état en plusieurs copies qui peuvent différer en permanence (octet 11). Chaque copie est comparée à la même copie du tour précédent, et ces différences ne remplissent plus la mémoire. Le mode Avancé montre toujours tout.

## 5.6.7

- Mises à jour signées, comme celles des radiateurs : le module refuse en ligne un fichier qui ne vient pas de ce dépôt.
- Les versions précédentes ne sont pas signées : pour y revenir, télécharger leur fichier `jacuzzi-update.bin`, puis l'envoyer depuis la page Mise à jour (envoi d'un fichier).
- Trames abîmées (parasites, deux trames collées) : le module vérifie l'octet de contrôle et ne les prend plus pour l'état du spa. Elles restent visibles dans l'espion, et le journal le signale à partir de 10 en une minute.

## 5.6.5

- L'accueil se lit sans mot de passe : la connexion n'est demandée que pour une action.
- Module injoignable : valeurs grisées avec leur heure, commandes en pause (socle 0.27.0).
- Le temps de chauffe restant s'affiche (« Prêt dans environ… »).
- Changement de mode : un bouton Annuler reste affiché 10 s.
- Puissance, prix du kWh et durée minimale sont enregistrés dans le module, donc communs à tous les téléphones.
- Veille : « environ 15 °C » partout, et « Consigne hors-gel » devient « Consigne en veille » (aussi dans Home Assistant).
- Libellés harmonisés, nombres avec une virgule, températures extérieures en double retirées de l'accueil.
- Clavier et lecteurs d'écran : onglets, menus et fenêtres utilisables sans souris ; contrastes renforcés.
- « Prêt pour… » : un calendrier remplace la liste des jours, le même que « J'arrive le… » des radiateurs (socle 0.28.0).
- Bain prévu longtemps à l'avance : la chauffe ne démarre plus des jours trop tôt. Le calcul tient compte de la Veille, qui garde l'eau vers 15 °C.
- Espion du bus : il prend 11 Ko de mémoire au lieu de 54 (300 trames au lieu de 1 500) et refuse de démarrer s'il ne reste pas 90 Ko libres ; le module était descendu à 11 Ko. L'historique long reste dans la page, à enregistrer avant de la fermer.
- Espion en mode Simple : la page indique depuis quand rien n'a changé et combien de trames identiques ont été ignorées.

## 5.6.4

- Correction d'une erreur de la 5.6.3 : après une connexion coupée par un téléphone, les suivantes pouvaient être jetées avant d'être servies, et la page ne répondait plus du tout (socle 0.25.7).

## 5.6.3

- Page de nouveau accessible sur iPhone : la 5.6.2 fermait trop tôt les connexions qu'iOS ouvre d'avance ; elles attendent maintenant dans une file et la première qui parle est servie (socle 0.25.6).
- Le module redémarre en 5 min environ si sa page se fige (au lieu de 30), et garde les lignes de démarrage après une coupure de courant.

## 5.6.2

- Page plus réactive, surtout sur iPhone et Safari : une connexion ouverte d'avance sans rien demander ne bloque plus les autres requêtes jusqu'à 5 s (socle 0.25.4).

## 5.6.1

- Prêt pour… : 35 °C et remise en veille 12 h après, proposés par défaut.
- Port série : plus d'avertissements de la bibliothèque web (« content length is zero »), seulement les erreurs.

## 5.6.0

- Éclairage : petit bouton « Changer de couleur » sous les équipements, qui éteint puis rallume la lumière pour passer à l'effet suivant.
- Pompes : le temps restant avant l'arrêt automatique du spa s'affiche (« Vitesse 2 · encore 14 min »), d'après une durée réglable dans Plus › Le spa › Consommation (20 min par défaut). Le journal note la durée réelle à chaque arrêt (« Pompe 2 arrêtée après 19 min 58 s »).

## 5.5.8

- Plus de redémarrage par le chien de garde quand un téléphone arrête de lire en pleine réponse (écran éteint, répéteur Wi-Fi) : la connexion est fermée après 10 s au lieu de bloquer le module jusqu'à 30 s, et le journal le note (« Envoi abandonné »). Concerne la page, l'historique, le journal et l'espion (socle 0.25.3).

## 5.5.7

- Page plus rapide à ouvrir : le navigateur garde la page et le module ne la renvoie que si elle a changé (socle 0.25.2).
- Journal : la ligne « Sélection (circuit 2) : N impulsions/s » n'est plus écrite à chaque variation (le rythme varie normalement de 12 à 40/s), seulement après le démarrage et si le signal devient anormal. Plus de faux « signal absent » juste après le démarrage.
- Mise à jour sans redémarrage seulement avec 120 Ko libres et un bloc de 80 Ko (le 20/12, la mémoire est descendue à 3 Ko pendant l'installation de la 5.5.6).

## 5.5.6

- La puissance du réchauffeur et le prix du kWh passent de la carte Relevé de l'historique à une page **Plus › Le spa › Consommation**.

## 5.5.5

- Historique : deux cartes au-dessus d'Énergie estimée, comme sur les radiateurs. « Puissance » affiche la puissance consommée en ce moment (réchauffeur à la puissance réglée, plus les pompes). « Coût » affiche le coût sur la période affichée, avec le prix du kWh réglable dans la carte Relevé (0,20 € par défaut, enregistré sur le téléphone).

## 5.5.4

- Journal : plus de ligne « RS485 dernière minute : N octets inconnus » au démarrage (le module prend le bus en pleine trame) ni pour quelques octets parasites ; elle n'apparaît qu'à partir de 50 octets inconnus en une minute ou d'un message incomplet.
- Plus de lignes en double au démarrage (« Historique : N enregistrements ») ni de ligne « Mémoire libre », déjà donnée par le Bilan.
- Prêt pour… : avant la mise en route, l'heure de début est recalculée toutes les 15 min avec la température du moment, et avancée si l'eau a refroidi plus vite que prévu (jamais reculée). Sans baisse mesurée dans l'historique, le calcul compte 0,5 °C/h de refroidissement au lieu de 0, et la dernière température connue est vieillie du temps écoulé depuis sa mesure.
- Mise à jour sans redémarrage préalable quand la mémoire suffit (socle 0.25.1).

## 5.5.3

- Journal épuré : il ne garde que les informations importantes. Les trames du spa (lignes R) n'y vont plus, elles restent dans l'Espion, et la case « Enregistrer les trames du spa » disparaît. Une commande acceptée du premier coup n'est plus notée, seuls les échecs et les commandes renvoyées plusieurs fois le sont.
- Démarrage noté comme sur les radiateurs : nombre de relevés en flash, et une ligne « Bus RS485 prêt ».
- Comme « pilotage » sur les radiateurs, une ligne « Spa : mode …, consigne … °C » quand le mode ou la consigne change (page, clavier ou programme), une fois la valeur stable 10 s.

## 5.5.2

- Le logo du spa revient (onglet du navigateur et écran d'accueil du téléphone) : depuis la 5.5.0, la page affichait la maison générique du socle.

## 5.5.1

- Socle 0.25.0, qui comprend la 0.24.1 : la page web est contrôlée toutes les 10 s et relancée si elle ne répond plus après une coupure du Wi-Fi (redémarrage du module au bout de 2 min), et le point d'accès de réglage ne s'ouvre qu'après 5 min sans Wi-Fi.
- Le module répond à http://spa.local (l'ancienne adresse jacuzzi.local marche encore). Home Assistant et MQTT ne changent pas. Socle 0.25.0.

## 5.5.0

- La page du spa est maintenant la page commune du socle, la même que celle des radiateurs : menu Plus, État du module, journal, Mise à jour (avec ses étapes), Réseau Wi-Fi, Home Assistant, Sécurité, Apparence et météo viennent du socle ; le spa garde ses écrans (accueil, Prêt pour…, absence, filtration, horloge, affichage de l'accueil, espion, dépannage).
- La ville de la météo est celle du socle (Plus › Apparence et météo) : à ressaisir une fois.
- La page n'existe plus qu'en français, au format 24 h.
- Sauvegarde des paramètres complète : en plus des réglages du module, les réglages du spa (programmes, veille hors-gel, codes des touches, affichage de l'accueil). Socle 0.24.0.

## 5.4.0

- Journal et Espion présentés comme sur les radiateurs : dans État du module, les 10 dernières lignes du journal et les 5 dernières trames de l'espion, avec « Tout voir ».
- Journal sur sa propre page : note, Pause, Vider, Copier, Exporter, filtre Tout / Commandes / Spa / Erreurs, plus récentes en haut, séparateur à chaque démarrage.
- Espion sur sa propre page, plus récentes en haut, avec une étiquette colorée par type de trame (FA état, AE message, FB touches) et « notre tour ». Le choix Arrêt / Simple / Avancé est dans État du module.
- Prêt pour… : bouton « Modifier » à côté d'« Annuler » (et sur l'accueil) : il reprend l'heure, la température et la remise en veille du bain programmé et les remplace, sans annuler le bain ni toucher au mode du spa.
- Prêt pour… : choix rapides « Aujourd'hui » puis « Demain » à 17 h, 19 h et 21 h ; « Autre moment » reste pour toute autre heure.
- Plus de boîtes « OK » du navigateur : les confirmations s'affichent dans la page (Annuler / Confirmer) ; un repère de l'espion s'ajoute sans question.
- Historique : « Énergie estimée » et « Temps de chauffe » comme sur les radiateurs, calculés sur la période affichée d'après la chauffe relevée et la puissance du réchauffeur (réglable, 3 kW par défaut).
- Menu Plus aligné sur les radiateurs : groupe Application (Affichage de l'accueil, Apparence) et groupe Module (État du module, Mise à jour, Réseau Wi-Fi, Home Assistant, Sécurité).
- La ville de la météo est dans Plus › Apparence et météo, comme sur les radiateurs.
- État du module : sauvegarde et restauration des paramètres du module (fichier), comme sur les radiateurs.
- Après une mise à jour, une page restée ouverte se recharge d'elle-même dès que le module annonce la nouvelle version (plus besoin de vider le cache).
- Dépannage ne contient plus que les touches (toujours derrière le code d'accès).

## 5.3.3
- Le **journal** passe dans **État du module** (comme sur les radiateurs), sans code d'accès. Dépannage garde l'espion du bus et les touches.

## 5.3.2
- **Correction** : le socle refusait 23 de ses propres routes, faute de place après les 46 du spa (« trop de routes web » au journal). Le mot de passe, la connexion, le réseau Wi-Fi, le réglage MQTT, la mise à jour par Home Assistant et le contrôle du serveur web (/api/vie) ne répondaient pas. Socle 0.23.1 : 96 routes.

## 5.3.1
- **Correction importante** : au premier démarrage après une version 4.x, la reprise de l'ancien historique écrivait les relevés un par un dans la mémoire flash. Cela prenait 10 à 20 minutes, pendant lesquelles la page restait injoignable alors que le Wi-Fi était connecté. La reprise se fait maintenant en une seule copie, en quelques secondes.
- Écran de mise à jour : les étapes suivent l'installation par le socle (téléchargement avec son pourcentage réel, vérification et écriture, redémarrage), et une dernière étape **« Mise à jour réussie »** s'affiche quand la page revient avec la nouvelle version.

## 5.3.0
- **Home Assistant revient**, avec la nouvelle liste de 52 entités, toutes en `spa_…` : le thermostat (consigne et mode Standard, Économie ou Veille), les pompes, l'éclairage, « Prêt pour… » (jour, heure, température, remise en veille), « J'ai fini », la veille hors-gel, les horaires de filtration (appliquer, relire), les mesures et le diagnostic. Il passe par le MQTT du socle, réglé dans la page.
- Le module fait lui-même les appuis sur les touches et vérifie l'afficheur, comme pour la page. « Dernière commande » dit si une demande a été faite ou refusée, et pourquoi.
- Pour les scripts, le sujet `jacuzzi/cmd` accepte `{"cmd":"bath","at":…,"goal":38,"back":…}` et `{"cmd":"bath_cancel"}`.

## 5.2.0
- **Mot de passe de la page** (Réglages › Module › Mot de passe) : sans mot de passe, tout appareil branché sur votre Wi-Fi peut piloter le spa. Une fois défini, la page reste lisible par tous, mais la première commande depuis un appareil demande le mot de passe, puis l'appareil reste connecté 10 jours. On peut déconnecter cet appareil ou tous les appareils.
- Cinq mauvais mots de passe bloquent la connexion pendant 1 minute. Changer le mot de passe déconnecte les autres appareils.

## 5.1.0
- **Un seul historique** : les relevés de température sont enregistrés dans l'historique commun du socle (fichier de la mémoire flash, 4096 relevés). Les courbes de 24 h et de 7 jours sont calculées à partir de lui : les deux copies tenues à part dans la mémoire des réglages disparaissent.
- Si la mémoire flash refuse une écriture, les relevés restent en attente (64 au plus) et le journal le signale, au lieu de les perdre sans rien dire.
- Au premier démarrage, les relevés de l'ancien fichier (versions 4.x) sont repris, puis l'ancien fichier est effacé.

## 5.0.0
- **Le module passe sur le socle commun** (le même que les radiateurs) : Wi-Fi, page, journal, mise à jour, surveillance et réglages MQTT sont ceux du socle. Le bus du spa, les commandes, « Prêt pour… », « J'ai fini », la veille hors-gel, l'horloge et la filtration ne changent pas.
- **Le bus reste prioritaire** : la page, le réseau et la mise à jour ne sont servis que quand le bus est libre, avec au moins un tour par seconde pendant l'envoi des commandes, comme avant.
- **Un seul firmware** : la version de secours disparaît. **La Semaine type est retirée.** Home Assistant revient dans une prochaine version, avec une nouvelle liste d'entités.
- Mise à jour manuelle : le fichier s'envoie depuis la page (Mise à jour › Depuis un fichier .bin), le port 8080 disparaît, tout comme l'accès telnet.
- Journal : celui du socle (120 lignes, gardé après un redémarrage et une coupure de courant). L'ancien fichier du journal est effacé.
- Au premier démarrage, les réglages MQTT et le nom affiché sont repris par le socle. Les autres réglages du spa restent en place.
- Le module surveille lui-même le réseau, la page et la mémoire (socle) : après 30 min sans Wi-Fi au lieu de 5, il redémarre.

## 4.2.0
- **Deux firmwares publiés à chaque version, à partir du même code :**
  - `jacuzzi-update.bin` : version complète, avec l'application du module (inchangée) ;
  - `jacuzzi-light-update.bin` : **version de secours**, pour piloter le spa depuis Home Assistant. Sa page ne contient que l'état du spa (lecture seule), le réseau Wi-Fi, les réglages MQTT, la mise à jour et le journal. Elle fait 5 Ko compressés au lieu de 63. La Semaine type n'y est pas : une automatisation Home Assistant la remplace.
- On passe d'une version à l'autre depuis la page Mise à jour de la version de secours, ou depuis Home Assistant. Pour un premier passage depuis la version complète, installez `jacuzzi-light-update.bin` avec la mise à jour manuelle (port 8080). Les deux versions utilisent la même mémoire et les mêmes réglages.
- `version.json` décrit les deux fichiers. Home Assistant installe celui qui correspond à la version présente sur le module (attribut `variant` de l'entité Module).

## 4.1.1
- Home Assistant : les identifiants uniques des entités sont maintenant précédés de l'identifiant du module (`<module>_temp`…). C'est avec eux que la carte `spa-carte` retrouve ses entités, même renommées. Elle reste juste si HA ne reprend plus les identifiants `spa_…`, car il abandonne le champ `object_id`.
- Chaque version publiée contient un fichier `version.json` (version, adresse et empreinte SHA-256 du firmware). Home Assistant le lit pour proposer la mise à jour, sans passer par l'API GitHub et sa limite de requêtes.

## 4.1.0
- **Home Assistant : tout ce que montre la page est maintenant publié par MQTT**, en vue d'un tableau de bord HA qui la remplace. Les entités ont des noms français et des identifiants stables (`sensor.spa_temperature`, `select.spa_mode`…) :
  - mesures : température de l'eau, consigne, temps de chauffe, puissance estimée. Elles sont déclarées comme mesures, pour que HA garde un historique long. S'y ajoutent l'heure de la dernière mesure et « Température affichée » (éteint quand le spa affiche ----) ;
  - état en français, message du spa (codes d'erreur), chauffe, filtration, ozonateur, commande en cours ;
  - commandes : mode, pompes, blower, éclairage, thermostat, consigne hors-gel, « J'ai fini », « Inverser l'affichage du spa », « Annuler le bain » ;
  - bain programmé : état (aucun, prévu, en chauffe, prêt), heures, objectif. Les attributs donnent aussi les vitesses de chauffe et de refroidissement mesurées et le sujet MQTT des commandes ;
  - cycles de filtration, horloge du spa, état du module (version, Wi-Fi, mémoire, mise à jour), résultat de la dernière commande.
- **Commandes JSON** sur `aha/<id>/spa_cmd` pour la carte HA : programmer un bain (`{"cmd":"bath","at":…,"goal":38}`, la mise en route est calculée par le module), l'annuler, J'ai fini, inverser l'affichage, installer une mise à jour (`{"cmd":"ota","url":…,"sha":…,"ver":…}`, avec les mêmes contrôles que la page).
- Le module calcule lui-même les vitesses de chauffe et de refroidissement à partir de son historique (7 jours, mêmes règles que la page).
- HA affiche le spa « indisponible » quand le module est éteint ou déconnecté.
- Les capteurs de débogage (trames brutes, file, temps de commande) et les boutons bruts Up, Down, Mode et Time ne sont plus publiés.
## 4.0.18
- **Correction de « J'ai fini »** : la pompe 1 en vitesse 2, la pompe 2 et le blower restaient en marche alors que le journal indiquait leur arrêt. Une pompe en marche remonte le niveau 2 sur le bus, et le nombre d'appuis calculé valait alors 0. Le module appuie maintenant une fois, relit l'état du spa, et recommence si l'équipement tourne encore (3 appuis au plus par équipement, échec noté dans le journal).
- **Signal de sélection bloqué** : quand le circuit 2 ne donne plus d'impulsion pendant 5 s, les commandes sont suspendues et la file est vidée, jusqu'au retour du signal. Avant, un signal bloqué à l'état bas faisait lire tout le bus comme notre tour : le module pouvait parler en même temps que la carte, et la page ne répondait plus jusqu'au redémarrage.

## 4.0.17
- **Contrôle réseau espacé** : toutes les 15 minutes au lieu de chaque minute, avec un seul ping. Le premier contrôle a lieu 1 min après le démarrage.
- Après 2 échecs de suite, soit environ 30 min, le module redémarre et note la raison dans le journal. Il n'y a plus d'étape de reconnexion du Wi-Fi.
- La vérification des connexions libres est interne au module et n'envoie rien sur le réseau. Elle suit le même rythme.

## 4.0.16
- **Nouveau contrôle réseau, toutes les minutes.** Le 06.12, la page ne répondait plus alors que le module tournait et se croyait connecté au Wi-Fi. Aucune sécurité ne s'était déclenchée, car celle de la page vérifie seulement que le programme appelle le serveur web.
  - Le module ping la box. Si elle ne répond plus pendant 3 min, il reconnecte le Wi-Fi ; si elle ne répond toujours pas 3 min plus tard, il redémarre. Ce contrôle ne s'active qu'après une première réponse de la box, au cas où elle ne répondrait jamais au ping.
  - Le module vérifie qu'il lui reste une connexion réseau libre. Après deux échecs de suite, il redémarre.
  - Chaque étape est notée dans le journal, qui est conservé au redémarrage.
- La ligne de vie horaire indique aussi le nombre de pages ouvertes.

## 4.0.15
- **Correction du journal après une coupure de courant.** La copie du journal en mémoire flash échouait sans le dire depuis le 28.11 : la mémoire des réglages (20 Ko) n'avait plus de page libre pour un bloc de 3,9 Ko. Après chaque coupure, le journal repartait donc de la copie du 28.11, et ce qui précédait un blocage était perdu.
  - Le journal est maintenant copié dans un fichier du système de fichiers, avec les 200 lignes au lieu d'une partie.
  - L'ancienne copie est récupérée une fois, puis effacée de la mémoire des réglages, ce qui libère environ 4 Ko pour les autres réglages.
  - Si la copie échoue, une erreur apparaît dans le journal.
- **Ligne de vie toutes les heures** (et 1 min après le démarrage) : durée de marche, mémoire libre, signal Wi-Fi, remplissage de la mémoire des réglages. Elle passe en erreur si la mémoire des réglages est presque pleine.

## 4.0.14
- **Carte « Réglage du spa » remaniée** : la consigne est au centre, en grand, avec de gros boutons − et + faciles à toucher même les mains mouillées.
  - Le mode est affiché dans une pastille en haut à droite. Elle passe à l'orange pendant un changement de mode.
  - Les boutons Standard, Économie et Veille, s'ils sont affichés, sont sur une seule ligne.
  - « Inverser l'affichage du spa » est un lien discret en bas de la carte.
- La consigne s'écrit avec une virgule (26,0 °C), comme le reste de la page. Le texte « consigne hors-gel » apparaît quand le spa est en Veille à cette consigne.

## 4.0.13
- **Nouveau : bouton « J'ai fini »** sur l'accueil, à côté de « Prêt pour… ». Après confirmation, le module :
  - arrête ce qui est en marche : pompes, blower, éclairage. La pompe 1 en petite vitesse pendant la filtration ou la chauffe n'est pas touchée, car c'est le spa qui la fait tourner ;
  - annule le bain programmé s'il y en a un ;
  - passe le spa en Veille, puis règle la consigne hors-gel (26 °C par défaut).
- La fenêtre de confirmation liste ce qui sera fait. Le bouton reste orange (« Mise en veille… ») jusqu'à la fin de la séquence, en général une dizaine de secondes.
- Le journal indique ce qui a été arrêté et le résultat. Nouvelle commande `POST /api/finish` ; l'état contient `fin` pendant la séquence.

## 4.0.12
- **Bouton + de la consigne** : il n'est plus coloré en permanence (c'était un choix de couleur, pas un état, et il paraissait « allumé »). − et + ont la même présentation ; l'éclair orange à l'appui reste.
- **Affichage de l'accueil** : page à part dans Plus → Module (avant, repliée dans Application). Nom du spa, ville de la météo, et un interrupteur par élément : pompes, blower, éclairage, météo, historique, carte Réglage du spa, bandeau des erreurs.
- **Nouveau** : les boutons des modes (Standard, Économie, Veille) peuvent être masqués ; la consigne et « Inverser l'affichage » restent.

## 4.0.11
- **Correction : température affichée alors que le spa montre `----`.** Quand l'écran du spa passait à `----` (Veille ou Économie hors filtration), le module gardait la dernière température lue comme si elle était actuelle : elle apparaissait dans le cercle, était enregistrée dans l'historique et envoyée à Home Assistant. Elle devient maintenant « inconnue » : le cercle affiche `----`, la dernière mesure reste dans le texte avec son heure, l'historique n'enregistre que de vraies mesures (trous en dehors des filtrations), et Home Assistant garde sa dernière valeur sans la renouveler.

## 4.0.10
- **Accueil** : le texte sous « Prêt pour… » est retiré (il répétait la dernière mesure ou le temps de chauffe), l'écran tient à nouveau sur une page. Les pastilles Chauffe, Filtration et O3 restent ; leur ligne disparaît quand aucune n'est allumée.
- **Historique → Relevé** : la carte indique seulement la date du premier relevé conservé (« Premier relevé : … »).

## 4.0.9
- **Accueil** : quand le spa affiche `----` (pas de mesure en cours, en Veille ou Économie hors filtration), le cercle affiche aussi `----`, sans arc. La dernière mesure reste dans le texte à côté, avec son heure : « Dernière mesure : 23,0 °C · aujourd'hui à 04:00 ».
- **Absence** : texte corrigé, l'eau est gardée vers 16 °C (en Veille, le spa chauffe jusqu'à 10 °C sous la consigne, pendant la filtration), et non 15 °C.

## 4.0.8
- **Pompe 1 pendant la filtration** : la tuile affiche « Filtration » au lieu de « Vitesse 1 » (la petite vitesse est alors la filtration elle-même), et « Vitesse 2 · filtration suspendue » après un appui (le spa suspend la filtration tant que la pompe est en grande vitesse ; journal du 3 décembre).
- **Journal exporté** : l'en-tête indique « eau inconnue (dernière : 23.0 °C) » au lieu de « -1.0 °C » quand le spa affiche `----`.
- Pastilles Filtration et O3 confirmées : les deux s'éteignent à la fin du cycle (04:00:39 dans le journal du 3 décembre).

## 4.0.7
- **Correction : pompes et lumière restaient orange « Envoi… » jusqu'à 15–20 s.** La page ne retirait l'orange qu'au message d'état suivant, qui, sans autre changement, n'arrivait qu'avec la mise à jour de la durée de marche (toutes les 15 s). L'orange est maintenant retiré dès que le spa affiche le changement, et l'état est redemandé 1 s et 3 s après chaque commande.
- Pompe 1 (deux vitesses) : le passage de la vitesse 1 à la vitesse 2 est aussi détecté (avant, seul marche / arrêt l'était).

## 4.0.6
- **Changement de mode plus rapide** : le module vérifie le mode dès que le spa est sorti de son menu et l'affiche depuis 1,5 s (2 s au plus tôt, 10 s au plus tard, au lieu de 5 à 20 s).
- **Passage en Veille** : le mode change d'abord, la consigne de la veille hors-gel est réglée ensuite (avant, il fallait attendre la baisse de la consigne, une quinzaine d'appuis, avant de voir le spa passer en Veille). Même ordre pour la remise en veille après un bain.
- **Retour sur la page** (onglet, raccourci de l'écran d'accueil, téléphone déverrouillé) : l'état du spa est redemandé tout de suite, une connexion figée est rouverte, et après 5 min d'absence la page se recharge entièrement.
- **Bouton Actualiser** (↻) en haut de la page, utile dans le raccourci de l'écran d'accueil qui n'a pas de bouton du navigateur.

## 4.0.5
- **Retour visuel orange sur les boutons** : chaque appui fait un éclair orange. Un mode choisi reste orange (avec « Passage en … en cours… » sous le titre) jusqu'à ce que le spa l'affiche, 40 s au plus. Une pompe ou la lumière reste orange (« Envoi… ») jusqu'au changement, 15 s au plus. La consigne en cours d'envoi est aussi en orange.

## 4.0.4
- **Correction : changement de mode pendant la filtration.** Le journal avec trames du 2 décembre (23:49) montre que le spa passait bien en Économie, mais que le module lisait mal le résultat : pendant une filtration, le code du mode a un bit de plus (6c Veille, 69 Standard, 6a Économie). L'ancien décodage lisait « 6a » comme « Cleaning » sans mode, gardait « Standard », puis refaisait un essai qui ramenait le spa en Veille. Le mode est maintenant lu correctement, filtration ou non, et il n'est plus pris en compte pendant que le menu Mode est ouvert.

## 4.0.3
- **Changement de mode plus fiable** : le module attend que le spa soit sorti de son menu et que le mode soit stable 3 s (jusqu'à 20 s) avant de vérifier, et ne refait qu'un seul essai. Le 2 décembre, pendant une filtration, des essais trop rapprochés faisaient osciller le spa entre Standard et Veille.
- **Prêt pour…** : quand il est trop tard pour l'heure voulue, l'heure réaliste est affichée (« Trop tard pour 19:00 … prêt vers 23:15 ») et le bouton devient « Activer quand même ».
- **Touches du clavier** déplacées dans **Dépannage** (derrière le code d'accès), pour éviter les modifications involontaires.
- **Réseau** refait : réseau actuel avec jauge de signal, « Basculer dessus » seulement si un point d'accès plus fort existe, « Changer de réseau Wi-Fi » sur une page à part, adresse MAC et « Oublier ce réseau » dans Avancé.
- **Home Assistant** (MQTT) : page à part dans Plus → Module.
- **Semaine type** : un interrupteur ; les horaires n'apparaissent que si elle est activée. **Absence** : interrupteurs et boutons − / +. **Filtration** : état « En cours », durée de chaque cycle et par jour. **Application** : les éléments affichés à l'accueil sont repliés.
- Cases à cocher remplacées par des interrupteurs dans toute la page.

## 4.0.2
- **Bain gardé dans le module** : programmé avec « Prêt pour… », il est visible et annulable depuis **tous les téléphones**. Un bain programmé avec la 4.0.1 est repris automatiquement.
- **À la mise en route**, le module passe en Standard **et règle la consigne choisie** (vérifiée sur l'écran du spa). **À la remise en veille**, il règle la consigne de la veille hors-gel (la plus basse), puis passe en Veille.
- **Annuler pendant la chauffe ou après l'heure du bain** remet le spa en Veille tout de suite (après confirmation). Avant la mise en route, l'annulation supprime simplement le bain.
- Si l'heure de mise en route calculée est déjà passée, le bain démarre tout de suite au lieu d'être refusé.
- **Accueil** : pastilles **Filtration** et **O3** quand le spa filtre et que l'ozonateur tourne (relevé sur la trame d'état du 2 décembre : bit 3 du mode et octet 12, bit 1 ; à confirmer à la fin d'un cycle).
- **Mise à jour** refaite : une carte qui dit où en est le module (à jour, nouvelle version avec ses nouveautés, installation étape par étape, échec), **recherche automatique à l'ouverture** (au plus toutes les 10 min) ; en cas de manque de mémoire, **Redémarrer et installer** reprend l'installation tout seul. Retour à une autre version et fichier .bin dans des sections repliées.
- **État du module** (nouvelle page) : version, durée de marche, redémarrages, mémoire en jauge, redémarrage. La file d'attente n'apparaît que si des commandes sont bloquées.
- « Changer de réseau Wi-Fi » passe dans Réseau. L'ancienne page `/raw` est supprimée.

## 4.0.1
- **Prêt pour…** : le bain programmé ne dépend plus de la Semaine type. Il fonctionne même quand elle est désactivée, et l'activer ne la rallume plus.
- **Remise en veille automatique** après le bain : 3, 6, 12, 24 ou **48 h** (par défaut) après l'heure prévue, le module repasse le spa en Veille.
- **Accueil** : quand un bain est prévu, les boutons deviennent **Modifier** et **Annuler** ; le sous-titre suit les étapes (mise en route, mise en route faite, remise en veille).
- **Réglage du spa** (ancien « Mode de chauffe ») : l'état du spa juste sous le titre, Standard / Économie / Veille les uns sous les autres à gauche, la consigne à droite avec **Inverser l'affichage** en dessous.
- **Semaine type désactivée par défaut**, et désactivée une fois à l'installation de cette version (vous pouvez la réactiver dans Plus → Semaine type).
- **Journal** : les trames du spa (lignes R) ne sont plus enregistrées par défaut. Case **« Enregistrer les trames du spa »** dans Dépannage → Journal, gardée après un redémarrage. Les lignes utiles (système, commandes, erreurs) restent plus longtemps et la copie du journal en flash est beaucoup moins fréquente. Pour analyser les trames, utilisez l'espion du bus.

## 4.0.0
Nouvelle interface, d'après la maquette C validée le 2 décembre 2026. Toutes les fonctions de la 3.8 sont gardées.
- **Trois onglets** : **Accueil**, **Historique**, **Plus**. Plus ouvre des pages avec un bouton retour : Prêt pour…, Semaine type, Absence (veille hors-gel), Filtration, Horloge du spa, Touches du clavier, Réseau, Mise à jour, Application, Dépannage. Les anciennes adresses (`#programmes`, `#reglages`…) mènent à la bonne page.
- **Accueil** : cadran de l'eau par rapport à la consigne, coloré (vert à ±1 °C, bleu en dessous, rouge au-dessus) ; **prochain bain** programmé ; bouton **Prêt pour…** ; mode en pastilles et consigne − / + sur une ligne ; équipements avec **Inverser l'écran** ; météo.
- **Prêt pour…** (ancien mode automatique) : six créneaux en un appui (ce soir, demain, vendredi, samedi, dimanche), ou un autre jour et une autre heure, puis Activer.
- **Historique** : mini, maxi et vitesse de chauffe mesurée sous la courbe.
- **Filtration** : frise des cycles sur 24 h. **Horloge du spa** : heure du spa en grand.
- **Plus** affiche l'état de chaque page (programmation active, horloge à l'heure, durée de filtration, version…).
- **Thème clair ou sombre** (Plus → Application) : Auto suit le réglage du téléphone, ou toujours Clair, ou toujours Sombre. Gardé sur chaque téléphone.
- Police **Manrope** (chargée depuis Google Fonts ; sans Internet, la police du téléphone est utilisée).
- Dépannage : bouton **Verrouiller** ; sous-onglets Journal et Espion du bus (les touches ont leur propre page).

## 3.8.0
- **Onglet Spa** compacté pour tenir sur un écran de téléphone : mode de chauffe en haut avec l'état en haut à droite, prochain changement sur une ligne ; eau et consigne sans échelle, la **température et la phrase d'état en couleur** (vert à ±1 °C de la consigne, bleu en dessous, rouge au-dessus) ; équipements avec un bouton **Inverser** en haut à droite ; météo.
- **Mode automatique** condensé : jour, heure, température et bouton Activer / Annuler côte à côte, état en haut à droite, et une phrase de conclusion (« Votre spa commencera la mise en route … pour être prêt … »).
- État en haut à droite des cartes Veille hors-gel, Changements de mode, Horloge du spa (« À l'heure », « Décalée de … », « Non lue ») et Filtration (durée par jour). Textes d'explication de l'horloge et de la filtration retirés ; les messages d'état sont gardés.
- **Réglages** : sous-onglets Réseau, Module, Application (ancien « Page », en dernier).

## 3.7.0
- **Codes par défaut = ceux du clavier ML700** relevés sur ce spa : Warm 01, Cool 02, Time 03, Mode/Prog 04, Jets 1 06, Jets 2 07, Jets 3 0A, Light 0B, Inverser l'affichage 0D. Le blower, branché directement sur la carte, n'a plus de code par défaut (sa tuile est masquée). Les codes enregistrés depuis la page restent prioritaires.
- Grille des codes pré-remplie avec tous les tests : 02 Cool, 06 Jets 1 (deux vitesses), 09 allume aussi la lumière (« Fiber » ?), 08 doublon de Jets 3.
- **Onglet Spa** : mode de chauffe en haut, puis températures (sans couleur : la phrase et l'échelle suffisent), équipements, météo.
- **Onglet Historique** rétabli, entre Spa et Programmes (courbe 24 h / 48 h / 7 j, curseur de relevé).
- **Mode automatique** (Programmes → Chauffe) simplifié : « Je veux utiliser mon spa [jour] [heure] à [température] », une phrase de résultat et un bouton Activer.
- **Dépannage protégé par un code (0000)**, demandé une fois par ouverture de la page. Ce code évite les manipulations involontaires ; ce n'est pas une protection du module (voir Sécurité dans le README).

## 3.6.0
Nouvelle présentation, d'après la maquette validée le 2 décembre 2026.
- **Onglet Spa**, de haut en bas : eau et consigne côte à côte, météo, modes de chauffe, équipements, historique (en bas). La température de l'eau est **colorée selon l'écart à la consigne** : bleu (plus de 5 °C en dessous), orange (de 5 à 1 °C en dessous), vert (±1 °C), jaune (de 1 à 2 °C au-dessus), rouge (plus de 2 °C au-dessus, ou 40 °C et plus quelle que soit la consigne), gris (pas encore lue), avec une phrase et l'échelle.
- Bouton **Inverser l'affichage du spa** sous les équipements (code 0D).
- **Programmes → Chauffe** : Mise en route en premier, puis Veille hors-gel, puis les changements de mode.
- **Réglages → Page → Affichage** : format de l'heure **24 h ou 12 h** (AM/PM) pour toute la page (en-tête, courbes, listes d'heures, programmation), et langue. Gardés sur chaque téléphone ; le module garde l'heure en 24 h.
- **Dépannage → Touches → Codes du clavier** : les 15 codes (01 à 0F) avec test, écho, et ce que fait chacun parmi les 12 touches du ML900 (résultats du 02/12 pré-remplis) ; combinaison retenue avec les doubles ; bouton **Appliquer ces codes à l'application** ; résumé à copier.

## 3.5.0
Résultats des tests des codes du clavier ML700 (2 décembre 2026) intégrés à la page.
- Nouvelle touche **Inverser l'affichage** (code 0D du ML700, écho 09) dans Dépannage → Touches, testable et modifiable comme les autres ; `/api/cmd?a=invert`.
- **Doubles codes** : sous chaque touche, les autres codes connus pour la même fonction, avec Utiliser / Tester. Éclairage : code 0B du ML700 (testé : allume la lumière). Jets 3 : code 0A du ML700, et 08 (même écho, doublon probable). Mode, Jets 2, Time, Warm : codes du ML700.
- Blower / Aux : avertissement : le blower de ce spa est branché directement sur la carte et ne se commande pas par le bus (aucun code testé ne donne son écho 10) ; l'ancien code commande la pompe 3.
- Codes non affectés : le relevé du 02/12 s'affiche sous chaque code (05 affiche la température, à confirmer ; 0B lumière ; 0D inverse l'affichage ; 0C et 0F sans effet ; 0E ignoré).

## 3.4.4
- Dernière température connue reprise au démarrage dans **les trois historiques** (courbe 24 h, courbe 7 jours, fichier des températures), le plus récent gagnant. Avant, seul le fichier était lu : tant qu'il était vide (spa en Veille affichant `----`), la page restait à `--`. Le journal note la valeur reprise.

## 3.4.3
- **Toutes les heures en 24 h**, quelle que soit la langue du téléphone : les champs d'heure du navigateur suivent la langue de l'appareil (AM/PM en anglais) et ne peuvent pas être forcés. Ils sont remplacés par des listes 00:00 → 23:55 : cycles de filtration (pas de 5 min), horaires hebdomadaires et dates de la programmation, carte Mise en route (jour + heure par pas de 15 min).

## 3.4.2
- Recherche de mise à jour : la page demande aussi à GitHub sa « dernière version », en plus de la liste des versions. La liste peut garder du retard sur une nouvelle version (la 3.4.1 n'y apparaissait pas), qui restait alors invisible. Contient les corrections de la 3.4.1.

## 3.4.1
- Mise à jour en ligne plus fiable : l'espion du bus est arrêté avant le téléchargement (il occupe environ 54 Ko, et la connexion chiffrée à GitHub en demande environ 45 Ko d'un seul bloc) ; jusqu'à 3 essais de connexion ; en cas d'échec, message clair avec la mémoire libre au lieu de « GitHub a répondu -1 » (ce code négatif venait du module, pas de GitHub).

## 3.4.0
- **Température de l'eau toujours affichée** : quand le spa ne l'affiche pas (en Veille ou Économie il la mesure pendant la filtration, et après un redémarrage du module), la page montre la **dernière température lue, en gris, avec son heure**. Après un redémarrage, elle est reprise dans le fichier des températures. Champs `tempLast` et `tempAt` dans /api/status.
- **Consigne lue automatiquement** à l'ouverture ou au rechargement de la page, et une fois 3 min après le démarrage : un seul appui sur Warm, qui affiche la consigne sans la modifier. Seulement si la consigne est inconnue, l'écran du spa au repos (pas de menu, pas de Standby), aucune autre commande en cours, et au plus une fois par minute (deux téléphones ne peuvent pas provoquer un second appui).
- Dépannage → Touches : nouvel onglet **Codes non affectés** (05, 08, 0B, 0C, 0D, 0E, 0F du clavier ML700) : test un par un (10 s entre deux), **écho du spa** affiché (preuve que la touche est acceptée), note de ce qui a été vu, affectation d'un code à une touche, résumé à copier. Champs `ack` et `echo` dans /api/status.

## 3.3.0
- **Fichier des températures** dans la mémoire flash du module : fichier circulaire de taille fixe (4 096 relevés, 32 Ko ; le plus ancien est remplacé), gardé après un redémarrage. Chaque relevé note l'heure, la température de l'eau, la chauffe, le mode et la consigne.
- **Curseur « Relevé toutes les 1 à 30 min »** sous la courbe : à 1 min le fichier garde environ 68 h, à 5 min 14 jours, à 30 min 85 jours. Changer l'intervalle garde les relevés déjà faits.
- Courbe **24 h, 48 h ou 7 jours**, lue dans ce fichier ; la consigne est tracée telle qu'elle était à chaque instant.
- Nouvelle carte **Mise en route** (onglet Spa) : on indique quand on veut profiter du spa et à quelle température ; la page calcule l'heure de passage en Standard d'après la **montée mesurée** (chauffes d'au moins 40 min) et la **baisse sans chauffe** de votre spa, avec 30 min de marge, et peut **programmer** ce passage en un appui.
- Écritures groupées toutes les 30 min et avant un redémarrage prévu (environ 48 petites écritures par jour) : une coupure de courant fait perdre au plus les 30 dernières minutes. Routes `/api/hist?h=48` et `/api/hist/cfg?iv=5`.

## 3.2.1
- **Au démarrage** (1 min 30 après, dès que le spa est au repos) : relevé automatique de l'**heure du spa** et des **cycles de filtration** (touche Time puis Mode/Prog, aucune valeur modifiée). L'heure du spa s'affiche donc en haut sans action, même avant la première mise à l'heure ; elle affiche `--:--` tant qu'elle n'est pas lue.
- Cycles de filtration lus **gardés en mémoire** : connus dès le redémarrage (page Programmes et bande jaune de la courbe). Avant, après un redémarrage, les champs étaient vides et le téléphone pouvait y afficher 12:00.
- Courbe **24 h** gardée en mémoire flash (sauvegarde chaque demi-heure et avant un redémarrage prévu : mise à jour, bouton Redémarrer) : après un redémarrage, elle reprend avec un trou pour le temps d'arrêt. La courbe 7 jours l'était déjà.
- Dépannage : signal de sélection expliqué (fil marron, circuit 2 du connecteur J70 : il indique au module quand il peut parler sur le bus).

## 3.2.0
- Page réorganisée en **4 onglets** avec sous-onglets : Spa ; Programmes (Chauffe · Spa) ; Réglages (Page · Réseau · Module) ; Dépannage (Journal · Espion · Touches). L'onglet Historique disparaît : la courbe passe sur l'accueil et le code d'erreur s'y affiche en bandeau. Les anciennes adresses (`#historique`, `#journal`, `#espion`) restent valables.
- Courbe de température **24 h ou 7 jours**, heures au format 24 h : bande jaune = cycles de filtration (horaires lus sur le spa, corrigés du décalage de son horloge), barre orange = chauffe, pointillés = consigne actuelle. Historique 7 jours : un point par demi-heure, **gardé après un redémarrage** (route `/api/history7`).
- En-tête : état de la connexion, **heure du spa** (lue sur son écran par la touche Time, puis avancée minute par minute ; en orange si elle s'écarte de l'heure réelle) et choix de langue **FR / EN**. L'anglais traduit les textes fixes de la page ; les messages du journal restent en français.
- Espion du bus : bouton **Copier les trames** (jusqu'à 2 000 lignes, version et heure du spa en tête), pour les coller dans un message. Heures des trames calculées une fois pour toutes à partir de l'horloge du module : elles ne reculent plus.
- Champs `spaM`, `spaAt`, `spaD` (heure du spa lue, moment de la lecture, écart) dans /api/status.

## 3.1.0
- **Wi-Fi** (Réglages → Réseau et module) : liste des réseaux visibles avec leur force (dBm et barres), réseau actuel, bouton « Rejoindre le point d'accès le plus fort » ; changement de réseau depuis la page avec retour automatique à l'ancien réseau si la connexion échoue en 25 s. Au démarrage, le module choisit le point d'accès au meilleur signal parmi ceux qui portent le même nom (répéteurs, mesh). Routes `/api/wifi`, `/api/wifi/scan`, `/api/wifi/connect`, `/api/wifi/strongest`.
- **Horloge du spa** : sur ce spa (ML700), les trames ne contiennent pas l'heure ; le module la lit sur l'écran après un appui sur Time, puis la règle au clavier en vérifiant la valeur affichée à chaque appui (heures puis minutes), et relit l'heure pour confirmer. Contrôle automatique 5 min après le démarrage et chaque nuit entre 3 h 05 et 3 h 30 (couvre les changements d'heure été/hiver), seulement si le spa est au repos.
- **Filtration** : réglage de F1 et F2 depuis l'onglet Programmes (pas de 5 min), réglé au clavier en lisant l'écran à chaque appui, puis relu pour vérification. Champs pré-remplis avec les valeurs lues sur le spa, durée totale affichée. Route `/api/filter/write`.
- Sécurité des séquences au clavier : avant chaque Warm/Cool, le module vérifie que le spa est bien dans le menu attendu (heure ou filtration) ; sinon il s'arrête sans rien appuyer d'autre.
- État de la **pompe 3** et du **blower** lu dans les trames (quartet haut de l'octet des pompes) et affiché sur les tuiles ; champs `p3` et `bl` dans /api/status.

## 3.0.0
Version « optimisation » : le fonctionnement et la page sont les mêmes, le module répond plus vite sur le bus et plusieurs défauts sont corrigés.

Corrections
- Route de débogage `/send` : un code trop long écrasait la mémoire et faisait redémarrer le module. Tous les codes de touche sont maintenant vérifiés avant d'entrer dans la file (18 caractères hexadécimaux « fb06… »).
- Journal telnet (port 23) : les clients connectés ne recevaient presque rien. Ils reçoivent maintenant toutes les lignes.
- Home Assistant : la bibliothèque MQTT était utilisée par deux tâches à la fois (risque de messages corrompus ou de plantage). Une seule tâche s'en sert désormais.
- Home Assistant : les commandes passent par les mêmes contrôles que la page (séquence en cours comme la mise à l'heure, Standby, file pleine, signal de sélection absent). Elles ne peuvent plus perturber une mise à l'heure ou le passage en veille.
- Home Assistant : la température de l'eau du thermostat est mise à jour en continu (elle ne l'était qu'à la connexion).
- Pompes : toutes les combinaisons de vitesses renvoyées par le spa sont lues (certaines laissaient l'état figé).
- Puissance estimée : le chauffage n'est plus compté pendant la simple vérification de la température.

Optimisations
- Les trames du bus sont décodées directement depuis les octets, sans texte intermédiaire : plus d'allocations mémoire dans la boucle du bus.
- La file de commandes ne contient plus de textes mais des trames de 9 octets.
- L'état envoyé à la page par WebSocket est reconstruit 4 fois par seconde au plus, au lieu de plusieurs milliers.
- Le journal de chaque commande est écrit après l'envoi sur le bus, plus pendant le court créneau où le spa attend la réponse.
- La température affichée est lue à chaque trame (avant : jusqu'à une minute de retard).
- Page web compressée (90 Ko → 28 Ko) et gardée en cache par le téléphone tant qu'elle ne change pas.

Page web
- Journal envoyé par morceaux de 2 Ko : le module ne réserve plus jusqu'à 30 Ko d'un seul bloc à chaque ouverture du journal.
- Statut en direct allégé et construit dans un tampon fixe (sans allocation). Les informations fixes (version, adresse IP et MAC, nom réseau, redémarrages, MQTT activé ou non) passent dans la nouvelle route `/api/info`, lue à l'ouverture de la page et après une reconnexion.
- Ouverture de la page : une requête `/api/init` remplace cinq requêtes séparées (infos, personnalisation, codes des touches, programmes, veille).
- Page en arrière-plan plus de 30 s (téléphone verrouillé, autre application) : la connexion en direct est coupée, puis rouverte au retour sur la page.
- Liste des versions gardée 6 h sur le téléphone ; le bouton « Rechercher une mise à jour » interroge toujours GitHub.

Mise à jour en ligne
- Choix de la version à installer : Réglages → Rechercher une mise à jour affiche la liste des versions publiées (la plus récente par défaut). On peut aussi revenir à une version plus ancienne, jusqu'à la 1.7.0, ou réinstaller la version actuelle, après confirmation. Les réglages sont gardés.

Maintenance
- Décodage des trames dans `glframe.h`, testé sur les captures du dépôt (`pio test -e native`, lancé aussi par la compilation sur GitHub).
- Versions des bibliothèques et de la plateforme figées (commits exacts) : une nouvelle compilation ne change plus de bibliothèque toute seule.
- Mémoire libre affichée dans Réglages et informations (actuelle, minimum depuis le démarrage, plus grand bloc ; route `/api/mem`, hors du statut en direct), et notée dans le journal toutes les 6 heures, pour repérer une fuite ou une fragmentation sur plusieurs jours.
- Code mort retiré : branches ESP8266 et RSC3 (qui ne compilaient plus), messages AE ignorés, bibliothèque ArduinoQueue.

## 2.1.0
- Home Assistant hébergé en ligne : connexion MQTT **chiffrée (TLS)** quand le port est 8883, pour utiliser un serveur MQTT en ligne (HiveMQ Cloud…). Le port 1883 reste une connexion simple, pour un serveur sur le réseau local. Le certificat du serveur n'est pas vérifié (même choix que la mise à jour en ligne).
- Réglages → Home Assistant (MQTT) : serveur, port, utilisateur et mot de passe modifiables depuis la page (le module redémarre), sans repasser par « Changer de réseau Wi-Fi ». Le mot de passe enregistré n'est jamais renvoyé par le module.
- État MQTT détaillé : Désactivé, Connecté ou Non connecté, avec la mention « chiffré ». Champs `mqttOk` et `mqttTls` dans /api/status, nouvelle route `/api/mqtt`.

## 2.0.0
- Nouvelle présentation de la page en cinq onglets (Spa, Programmes, Historique, Réglages, Dépannage) à la place des menus repliables : barre d'onglets en bas sur téléphone, en haut sur ordinateur ; une adresse par onglet (`#programmes`, `#historique`, `#reglages`, `#journal`, `#espion`).
- Onglet Spa : température et consigne dans la même carte, prochain changement programmé cliquable (ouvre Programmes), équipements en tuiles.
- Dépannage : état du signal de sélection en tête, bascule Journal / Espion du bus ; l'espion continue d'enregistrer quand on change d'onglet.
- Mise à jour disponible signalée par un point sur l'onglet Réglages. Aucune fonction retirée ; firmware inchangé hors version.

## 1.9.4
- Nom sur le réseau « Jacuzzi-Spa-Balboa » (DHCP) : le module se repère facilement dans la liste des appareils de la box, pour lui réserver une adresse IP fixe. Adresse IP, adresse MAC et nom réseau affichés dans Réglages et informations (et dans /api/status).

## 1.9.3
- Apprentissage guidé des touches (Réglages → Codes des touches) : pour chaque touche, la page demande d'appuyer sur le clavier du spa, relève le code, le compare au code enregistré, le teste en l'envoyant au spa et l'enregistre ; résumé final copiable. Un code testé sans réaction n'est pas enregistré. Nouvelle route `/api/learn` (dernière touche vue sur le bus).

## 1.9.2
- Arrêt temporaire (Standby, menu 0x5A : Warm ou Cool puis Jets 2, retour automatique au bout d'1 h) reconnu et affiché, même quand l'écran du spa n'affiche pas la température. Pendant ce temps, changement de mode, consigne, veille hors-gel et mise à l'heure attendent (un appui ne ferait que sortir du Standby) ; un changement programmé est retenté jusqu'à 75 min.
- Chauffage à trois états : arrêt, chauffe, « contrôle de la température » (la pompe tourne pour mesurer l'eau). Le nouveau champ `heat` (0, 1, 2) s'ajoute à `heater` dans /api/status, avec `standby`.
- Éditeur des codes de touches : avertissement si l'octet 7 n'est pas le complément de l'octet 6 (structure des trames FB06 relevée par le projet netmindz), signe d'un code mal recopié.

## 1.9.1
- Veille hors-gel : au passage en Veille, la consigne est d'abord abaissée à 26 °C (eau maintenue vers 15 °C) ; à la sortie, le mode est rétabli puis la consigne de retour (celle d'avant la veille, 34 °C par défaut). S'applique aux boutons de la page, à la programmation et, en option, aux changements faits au clavier du spa. Réglable dans Programmation → Veille hors-gel.

## 1.9.0
- Horloge du spa : mise à l'heure depuis la page (touches Time, Mode/Prog, Warm, Cool, avec vérification à chaque appui) et mise à l'heure automatique quand l'écart atteint 2 min, changements d'heure été/hiver compris. L'automatique démarre après une première mise à l'heure réussie.
- Relevé des cycles de filtration (lecture seule, Time puis Mode/Prog) : affichage et code de menu notés à chaque étape, pour préparer leur réglage depuis la page.
- Correction : l'accusé de réception des touches est lu dans toutes les trames d'état, y compris quand l'écran n'affiche pas une température (menus heure et filtration). Avant, ces appuis étaient considérés comme perdus.

## 1.8.2
- Numérotation officielle Molex dans la documentation (circuit 1 = triangle imprimé sur la carte) ; les messages parlent du « signal de sélection (circuit 2) » au lieu de la « broche 5 » du projet d'origine.

## 1.8.1
- Programmation : changements de mode de chauffe chaque semaine (ex. Standard le vendredi à 18:00, Économie le dimanche à 20:00) ou à une date précise. Prochain changement affiché sous le mode.
- Codes des touches modifiables depuis Réglages (coller un code capturé, bouton Tester), sans recompiler.
- Tuile Pompe 3, affichée dès que le code de la touche Jets 3 est renseigné.
- Heure du module en heure de France (passage été/hiver automatique) et comparaison avec l'heure du spa.
- Mémoire flash réorganisée (1,9 Mo pour le programme au lieu de 1,25 Mo) : nécessite une installation complète par USB.

## 1.8.0
- Nouvel espion du bus (section « Espion du bus » de la page) : mode simple (seulement les trames qui changent) et mode avancé (toutes les trames).
- Le module garde les dernières trames en mémoire vive (tampon tournant, rien n'est écrit en mémoire flash) ; la page accumule tout l'historique sur le téléphone.
- Bouton « Enregistrer sur le téléphone » (fichier texte à envoyer pour analyse), repères horodatés, filtre par type de trame, octets modifiés surlignés.

## 1.7.0
- Version française : interface, journal, messages d'erreur et portail Wi-Fi traduits.
- Tuiles renommées : Pompe 1, Pompe 2, Blower, Éclairage.
- Les mises à jour en ligne viennent désormais du dépôt fquillerier/jacuzzi-balboa.

## Versions précédentes

Les versions 1.6.1 et antérieures sont celles du projet d'origine (en roumain) : voir [zaiclopz/jacuzzi-balboa](https://github.com/zaiclopz/jacuzzi-balboa/blob/main/CHANGELOG.md).
