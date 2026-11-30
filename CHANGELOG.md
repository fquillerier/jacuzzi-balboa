# Historique des versions

Chaque section s'affiche comme note lors de la mise à jour en ligne (Réglages et informations → Rechercher une mise à jour).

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
