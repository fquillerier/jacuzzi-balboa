# Spa Balboa GL/EL – pilotage depuis le téléphone (version française)

Firmware ESP32 qui se branche sur la carte de commande d'un spa Balboa des séries GL/EL (GL2000, GL2001, GL8000, EL2000, EL8000…) par un port clavier principal libre, et qui fournit une page web pour piloter le spa depuis un téléphone, sans Home Assistant.

Ce dépôt est une **traduction française** du projet [zaiclopz/jacuzzi-balboa](https://github.com/zaiclopz/jacuzzi-balboa) (interface d'origine en roumain), lui-même basé sur [netmindz/balboa_GL_ML_spa_control](https://github.com/netmindz/balboa_GL_ML_spa_control) (décodage du protocole, communication RS485).

Changements par rapport à l'original :

- interface, journal, messages d'erreur et portail Wi-Fi traduits en français ;
- tuiles renommées selon l'équipement réel : **Pompe 1**, **Pompe 2**, **Blower**, **Éclairage** ;
- mises à jour en ligne tirées de **ce** dépôt (sinon une mise à jour réinstallerait la version roumaine).

## Ce que fait le module

- Page web pour téléphone : température de l'eau, consigne (+/−), chauffe, pompes 1 et 2, blower, éclairage, mode Standard / Économie / Veille.
- Température extérieure et météo pour la ville indiquée dans la page. C'est le téléphone qui la récupère auprès du service gratuit [Open-Meteo](https://open-meteo.com) (usage non commercial) : elle n'apparaît que si le téléphone a Internet.
- Codes d'erreur (facultatif, case « Codes d'erreur » dans Personnalisation, désactivée par défaut) : quand l'afficheur du spa montre un code (OHH, dr, SnA, LF…), il apparaît sous le graphique avec son explication. Les codes inconnus apparaissent tels quels. Le format exact des messages d'erreur sur le bus n'est pas confirmé sur toutes les cartes.
- Graphique de la température de l'eau sur 24 h (un point toutes les 5 minutes, perdu au redémarrage du module).
- Personnalisation depuis la page : nom affiché, ville pour la météo, nom et affichage de chaque fonction. Les réglages sont enregistrés dans le module et valent pour tous les téléphones.
- Icône sur l'écran du téléphone (Chrome : ⋮ → « Ajouter à l'écran d'accueil » ; Safari : Partager → « Sur l'écran d'accueil »).
- Mise à jour en temps réel (WebSocket), sans recharger la page.
- Configuration Wi-Fi depuis le téléphone, sans mot de passe dans le code.
- Home Assistant par MQTT, en option.
- Mise à jour du firmware par Wi-Fi.

## Matériel

| Article | Remarque |
|---|---|
| ESP32 DevKit (ESP-WROOM-32), USB-C | 30 ou 38 broches, les deux conviennent |
| Module TTL–RS485 à contrôle **automatique** de direction | broches TXD, RXD, VCC, GND, **sans** RE/DE |
| Câble Molex **Micro-Fit 3.0**, 8 broches (prise 43025-0800), fils nus | pas de 3 mm, vérifié sur la prise du ML700 |
| **3 résistances de 4,7 kΩ** (ou tout couple de rapport 1:2 entre 1 et 47 kΩ) | pont diviseur du signal de sélection (circuit 2) |
| Chargeur USB 5 V + câble USB-C | alimentation pour le test |
| Câbles Dupont, gaine thermorétractable, boîtier IP65, presse-étoupe PG7 | montage final |
| *Facultatif :* abaisseur 5 V à sortie USB, entrée dès 6 V | pour alimenter l'ESP32 par le spa (circuit 6), voir « Alimentation » |

## Branchements (spa Balboa GL8000M3, port J70)

Les ports clavier « MAIN PANELS » sont **J70 à J73**. Sur ce spa, le clavier ML700 est sur **J72** ; le module se branche sur **J70**, qui est libre. Ne pas utiliser les ports « AUX. PANELS » (6 broches), ni de câble en Y.

### Repérage des broches de J70 (numérotation Molex)

**Ce README utilise la numérotation officielle Molex** des circuits de la prise Micro-Fit 3.0 : le **circuit 1** est repéré par le **petit triangle imprimé sur la carte** (en haut à droite de J70) et par le **« 1 » gravé ou la nervure** sur la prise du câble. Les circuits sont numérotés **rangée par rangée** : 1 à 4 dans la colonne de droite (de haut en bas), 5 à 8 dans la colonne de gauche.

Sur la carte, la prise est verticale, avec **l'ergot à gauche**.

![Brochage de J70 sur la carte GL8000 (numérotation Molex)](docs/brochage-J70.jpg)

| Circuit Molex (position) | Rôle | Relié à | Mesuré (spa sous tension) |
|---|---|---|---|
| **1** (haut, droite, triangle) | masse | GND commun | 0 V ✅ |
| **2** (2ᵉ rang, droite) | signal de sélection du clavier (5 V) | **GPIO18 par le pont diviseur** | 4,16 V ✅ (moyenne d'un signal 5 V) |
| **3** (3ᵉ rang, droite) | RS485 A | module RS485 **A** | 4,16 V ✅ |
| **4** (bas, droite) | RS485 B | module RS485 **B** | 0,8 V ✅ (A > B : bus au repos, polarité confirmée) |
| **5** (haut, gauche) | masse | (inutile si le 1 est branché) | 0 V ✅ |
| **6** (2ᵉ rang, gauche) | ≈ 9 V | rien pour le test (plus tard : abaisseur 5 V) | 9 V ✅ |
| 7 et 8 (gauche, en bas) | — | non connectés | — |

**Les positions et les tensions sont mesurées ; les numéros Molex sont déduits** du plan Molex (rangée par rangée, circuit 1 repéré). À la réception du câble, vérifier que le « 1 » gravé de sa prise tombe bien **en haut à droite, côté triangle**. En cas de doute, **se fier aux positions et aux tensions**, pas aux numéros.

<details>
<summary>Correspondance avec la numérotation du projet d'origine (netmindz / zaiclopz)</summary>

Les documentations du projet d'origine utilisent leur propre numérotation (« broche 5 = panel select »…). Elle ne suit pas Molex :

| Circuit Molex | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| Projet d'origine | 7 | 5 | 3 | 1 | 8 | 6 | 4 | 2 |
| Rôle | masse | sélection | A | B | masse | 9 V | — | — |

Dans le code, `PIN_5_PIN_DEF` (GPIO18) désigne ce signal de sélection : c'est le **circuit Molex 2**.

Le fil de discussion à l'origine du projet ([ccutrer/balboa_worldwide_app #14](https://github.com/ccutrer/balboa_worldwide_app/issues/14), GL2000 + ML400 sur J70) utilise aussi cette ancienne numérotation : « 6 = alimentation 9-10 V » et « 7 et 8 = masse » y correspondent à nos circuits **6**, puis **1 et 5**. Les hypothèses de ce fil antérieures au décodage (protocole non RS485, trames de 64/71 octets) sont dépassées.
</details>

### Schéma complet

Schéma pour le matériel acheté : ESP32 DevKitC V4 (WROOM-32U, USB-C), module TTL–RS485 à sens automatique (bornier A+ / B− / ⏚, connecteur VCC TXD RXD GND), câble Micro-Fit 8 points à fils nus.

![Câblage exact](docs/cablage.png)

| De | Vers | Remarque |
|---|---|---|
| Câble circuit 1 (masse) | ESP32 **GND** (colonne droite, 6ᵉ broche) | et bas de R2 |
| Câble circuit 2 (sélection) | **R1 4,7 kΩ** → ESP32 **GPIO18** | R2 (2 × 4,7 kΩ) entre GPIO18 et masse |
| Câble circuit 3 (A) | module **A+** | |
| Câble circuit 4 (B) | module **B−** | inverser A/B si aucune trame |
| Câble circuits 5, 6, 7, 8 | isolés | 6 = 9 V, jamais sur l'ESP32 |
| Module **RXD** | ESP32 **GPIO19** | pas la broche « RX » |
| Module **TXD** | ESP32 **GPIO23** | pas la broche « TX » |
| Module **VCC** | ESP32 **3V3** | pas 5V |
| Module **GND** | ESP32 **GND** (colonne gauche, sous 19) | |
| Module **⏚** | rien | |

Schéma de principe (ancienne version, toujours valable) :

![Schéma de montage complet](docs/montage.svg)

| Module RS485 | ESP32 |
|---|---|
| RXD | GPIO19 |
| TXD | GPIO23 |
| VCC | 3V3 |
| GND | GND |

### Pont diviseur du signal de sélection, circuit 2 (obligatoire)

Le circuit 2 (signal de sélection du clavier) est un signal en **5 V** (mesuré : 4,16 V en moyenne). L'ESP32 accepte **3,6 V au maximum** sur ses entrées. Le projet d'origine le relie directement au GPIO18 ; ici, on protège l'ESP32 avec **3 résistances de 4,7 kΩ** :

```
Circuit 2 (sélection) ──[ R1 4,7 kΩ ]──┬── GPIO18 (ESP32)
                                       │
                                  [ R2a 4,7 kΩ ]
                                       │
                                  [ R2b 4,7 kΩ ]   (R2 = 2 × 4,7 kΩ en série = 9,4 kΩ)
                                       │
Circuit 1 (masse) ─────────────────────┴── GND (ESP32)
```

Tension sur le GPIO18 : 5 V × 9,4 / (4,7 + 9,4) = **3,33 V** à l'état haut, bien reconnue par l'ESP32.

- **Vérification avant de brancher l'ESP32**, spa sous tension : au point milieu (côté GPIO18), le multimètre doit afficher **environ 2,8 V** (moyenne d'un signal qui monte à 3,3 V), **jamais plus de 3,5 V**.
- **Autres valeurs possibles** (rapport 1:2) : 1 kΩ + 2,2 kΩ, 2,2 kΩ + 4,7 kΩ, 3,3 kΩ + 6,8 kΩ, 4,7 kΩ + 10 kΩ, 10 kΩ + 22 kΩ, ou 3 résistances identiques entre 1 et 47 kΩ (1 en haut, 2 en série en bas).
- **À éviter** : deux résistances identiques seulement (2,5 V, trop juste), des valeurs **sous 1 kΩ** (trop de courant tiré sur le signal du spa), et le branchement direct.

### Alimentation

Deux solutions possibles. On commence **toujours** par la première.

**Solution 1 : chargeur USB (pour le test, et en définitif si une prise est disponible)**
- Un chargeur USB 5 V et un câble USB-C branché sur l'ESP32.
- Le circuit 6 du spa n'est **pas** branché.

**Solution 2 : alimentation par le spa (circuit 6, ≈ 9 V)**

Un petit module abaisseur transforme les 9 V du circuit 6 en 5 V, sur une **sortie USB** : on y branche directement le câble USB-C de l'ESP32, sans souder sur la broche 5V.

| Module | Prix | Remarque |
|---|---|---|
| [JZK 12/24 V → 5 V 5 A, sortie USB (Amazon.co.uk)](https://www.amazon.co.uk/dp/B071ZRXKJY) | ≈ 14,60 € | celui que recommande le projet netmindz ; **non livrable en France** (vérifié le 22/11/2026) |
| [Lot de 2 abaisseurs 6–24 V → 5 V USB 3 A (Amazon.fr)](https://www.amazon.fr/dp/B07JLTTZXL) | ≈ 5,13 € les 2 | **équivalent conseillé** : entrée dès 6 V, bonne marge avec les 9 V du circuit 6 |

Branchement : circuit **6** du spa → entrée **+** du module, circuit **1** (ou 5) → entrée **−**, puis câble USB du module → ESP32.

- **À éviter :** les modules annoncés « 9 V–24 V → 5 V ». Avec 9 V mesurés sur le circuit 6, ils sont à la limite et risquent de ne pas donner 5 V stables.
- **Ne jamais brancher le chargeur USB et le module en même temps.**
- Le circuit 6 a un **courant limité**, dont la valeur n'est pas documentée par Balboa. Estimation côté 9 V, avec un abaisseur à 85 % de rendement : environ **60 à 80 mA en moyenne**, et des pointes brèves vers **200 mA** quand le Wi-Fi émet. Le projet netmindz alimente ainsi son module sans problème signalé. Si le module ou le clavier redémarre tout seul, revenir à la solution 1 (ou à une batterie USB).

#### Montage final alimenté par le spa (sans prise de courant à proximité)

**Couleurs du câble Micro-Fit utilisé** (relevées au multimètre ; elles suivent le code des résistances) :

| Circuit | Couleur | Rôle | Raccordement |
|---|---|---|---|
| 1 | noir | masse | ESP32 GND (colonne droite, 6ᵉ) |
| 2 | marron | sélection ≈ 5 V | R1 4,7 kΩ → GPIO18 ; R2 2 × 4,7 kΩ vers la masse |
| 3 | **rouge** | RS485 **A** (données, pas une alimentation) | module A+ |
| 4 | orange | RS485 B | module B− |
| 5 | jaune | masse | abaisseur IN− |
| 6 | **vert** | **+9 V** (pas une masse) | abaisseur IN+ |
| 7, 8 | bleu, violet | inutilisés, mais **≈ 4,35 V** tous les deux (probablement reliés entre eux sur la carte) | isolés **chacun sous sa gaine** ; ne pas s'en servir comme alimentation |

Contrôle avant soudure (prise sur J70, spa sous tension, référence fil noir), valeurs relevées sur ce spa : marron 4,8 V, rouge 3,8 V, orange 1,1 V, jaune 0 V, vert 9,56 V, bleu 4,35 V, violet 4,35 V.

![Montage final alimenté par le spa](docs/cablage-spa.png)

Mise en service, dans cet ordre :

1. **Au bureau, sur l'ordinateur :** première installation du firmware par USB (installation complète), puis réglage du Wi-Fi de la maison. Débrancher l'USB.
2. **Contrôler l'abaisseur seul**, avant de le relier au spa : alimenter son entrée avec une pile 9 V (ou toute source de 9 à 12 V) et mesurer **5,0 à 5,2 V** sur sa sortie USB (fils extrêmes d'un câble USB coupé, ou testeur USB). Vérifier la polarité IN+ / IN−.
3. **Premier essai au spa sans charger le circuit 6** (conseillé) : alimenter l'ESP32 avec une **batterie USB** et brancher seulement les circuits 1 à 4. Vérifier que la page indique « signal de sélection détecté » et que les trames arrivent. Ainsi, un éventuel problème de bus ne se confond pas avec un problème d'alimentation.
4. **Spa coupé au disjoncteur**, brancher l'abaisseur : circuit **6** → IN+, circuit **5** → IN−, sortie USB → USB-C de l'ESP32. Plus aucune batterie ni ordinateur sur l'USB-C.
5. **Remise sous tension** et contrôles :
   - le clavier ML700 fonctionne normalement (affichage, rétroéclairage, touches) ;
   - au multimètre, le circuit 6 reste vers **9 V** (au moins 8,5 V) avec l'ESP32 en marche ;
   - la page répond, et au bout de 24 h le compteur de **démarrages** (Réglages → informations) n'a pas augmenté.
6. **Si le clavier clignote, se réinitialise, ou si le module redémarre en boucle :** couper le spa, débrancher l'abaisseur et revenir à une alimentation séparée.

Les **mises à jour** se font ensuite par Wi-Fi ; il n'est plus nécessaire de rebrancher un ordinateur.

## Quand tout est reçu : déroulé du montage

1. **Préparer le câble Micro-Fit :** repérer le « 1 » gravé sur la prise, puis au multimètre (continuité) le fil des circuits **1, 2, 3 et 4** (et 6 si alimentation par le spa). Les couleurs des fils ne veulent rien dire. Isoler les fils inutilisés (5, 7, 8, et 6 pour le test).
   - *Contrôle conseillé, spa coupé :* au multimètre en continuité, **les circuits 1 et 5 de J70 doivent être reliés** (ce sont les deux masses), et le circuit 6 ne doit être relié à aucun des deux. Notez aussi si 7 et 8 sont reliés à la masse (sans importance pour le montage). Ce contrôle confirme le repérage avant tout branchement.
2. **Souder le pont diviseur** (R1 = 4,7 kΩ, R2 = 2 × 4,7 kΩ en série) et vérifier les valeurs au multimètre.
3. **Câbler** l'ESP32 et le module RS485 selon le schéma, avec une masse commune.
4. **Installer le firmware** sur l'ESP32 depuis l'ordinateur (voir plus bas), **avant** de le brancher au spa.
5. **Couper le spa au tableau**, brancher la prise sur **J70**, ergot à gauche comme celle du ML700 sur J72, le « 1 » gravé côté triangle (en haut à droite).
6. Remettre le spa sous tension. Avant de brancher l'ESP32, **mesurer le point milieu du pont diviseur** : environ 2,8 V, jamais plus de 3,5 V.
7. Brancher l'ESP32 sur le **chargeur USB**, se connecter au Wi-Fi « Jacuzzi-Setup », puis ouvrir **http://spa.local**.
8. **Test en lecture seule :** la température et le mode affichés doivent correspondre au ML700.
   - Aucune donnée : **inverser les fils A et B**.
   - « Signal de sélection non détecté » : vérifier le fil du circuit 2 et le pont diviseur.
9. **Apprentissage guidé des touches** du ML700 (voir ci-dessous), puis tester un changement de mode Économie → Standard depuis la page.
   - Puis **Programmation → « Mettre le spa à l'heure maintenant »** (cela active la mise à l'heure automatique), et **« Relever les cycles de filtration »** : exporter le journal pour la suite.
10. Installation définitive dans le boîtier IP65, câble passé par un presse-étoupe.

⚠️ **Coupez l'alimentation du spa au tableau avant tout branchement ou débranchement.** Les mesures sous tension se font uniquement dans la zone des connecteurs basse tension, à droite de la carte, loin des borniers et des relais.

## Installer le firmware

### Méthode simple (depuis le navigateur)

> **Depuis la version 1.8.1, la mémoire flash est organisée autrement** (1,9 Mo pour le programme). La première installation doit être faite par USB avec `jacuzzi-full-install.bin`. Une mise à jour par Wi-Fi depuis une version plus ancienne garderait l'ancienne organisation.

1. Ouvrez [Releases](../../releases) et téléchargez `jacuzzi-full-install.bin` (installation complète). `jacuzzi-update.bin` sert aux mises à jour par Wi-Fi. Sans version publiée, prenez l'artefact `jacuzzi-firmware` du dernier build réussi dans [Actions](../../actions) (conservé 90 jours).
2. Branchez l'ESP32 à l'ordinateur en USB et ouvrez dans Chrome ou Edge : https://espressif.github.io/esptool-js/
3. Cliquez sur **Connect** et choisissez le port de l'ESP32.
4. Dans **Flash Address**, saisissez `0x0`, choisissez `jacuzzi-full-install.bin`, puis cliquez sur **Program**.

### Méthode pour développer (PlatformIO)

```
cd sensor
pio run -e esp32dev -t upload
pio device monitor
```

La page web est la page commune du socle (esp32-socle, `web/`), complétée par les écrans du spa dans `sensor/web/appareil.html`. Le fichier `sensor/src/webui.h` est régénéré à chaque compilation (assemblage par `outils/assembler.py` du socle, au commit épinglé dans `platformio.ini`).

Le décodage des trames du bus (`sensor/src/glframe.h`) est testé sur le PC avec les captures de `reverse-engineering/dumps` : `cd sensor && pio test -e native` (aussi lancé par la compilation automatique sur GitHub). Les icônes se refont avec `python sensor/web/make_icons.py` (nécessite Pillow).

## Premier démarrage

1. Alimentez l'ESP32. Sur le téléphone, le réseau Wi-Fi **Jacuzzi-Setup** apparaît : connectez-vous-y.
2. La page de configuration s'ouvre (sinon, allez sur `http://192.168.4.1`). Choisissez votre réseau et saisissez son mot de passe. Laissez les champs MQTT vides si vous n'utilisez pas Home Assistant.
3. L'ESP32 redémarre et rejoint votre réseau.
4. Page du spa : **http://spa.local** (ou l'adresse IP de l'ESP32 indiquée par la box).
5. **Adresse IP fixe (conseillé)** : le module reçoit son adresse de la box (DHCP, dans votre plage 192.168.1.x). Il apparaît dans la liste des appareils de la box sous le nom **Jacuzzi-Spa-Balboa**. Dans la box, réservez-lui une adresse (« bail statique » / « IP fixe », par exemple 192.168.1.50) ; l'adresse IP et l'adresse **MAC** sont aussi affichées dans **Réglages → Réseau et module**. Note : 192.168.4.1 ne sert qu'à la première configuration, sur le Wi-Fi « Jacuzzi-Setup ».
6. **Choix du réseau Wi-Fi** : **Réglages → Réseau et module → Rechercher les réseaux** liste les réseaux visibles avec leur force. Repère : meilleur que −60 dBm excellent, −60 à −70 bon, −70 à −80 faible (coupures possibles), au-delà de −80 inutilisable. Choisir un réseau puis saisir son mot de passe : si la connexion échoue en 25 s, le module revient seul à l'ancien réseau.

Si le réseau enregistré est indisponible au démarrage, le point d'accès Jacuzzi-Setup reste ouvert 5 minutes, puis l'ESP32 redémarre et réessaie.

## Utilisation

- **Consigne :** appuyez sur + ou − ; la valeur est envoyée après 1,5 s sans appui. Si la consigne est « Inconnue », un appui la lit dans le spa.
- **Pompes, blower, éclairage :** chaque appui équivaut à la touche correspondante du clavier.
- **Mode :** Standard / Économie / Veille. Pour un spa peu utilisé : laissez-le en Économie et passez en Standard la veille du bain.
- **Onglets** (en bas de l'écran sur téléphone) : **Accueil** pour l'usage courant, **Historique**, et **Plus** qui ouvre les pages Prêt pour…, Semaine type, Absence, Filtration, Horloge du spa, Touches du clavier, Réseau, Mise à jour, Application et Dépannage.

## Aperçu de la page web

Captures de la page **http://spa.local** sur un téléphone, **avec des données simulées** (températures, trames et journal sont des exemples, pas des relevés de votre spa). Depuis la version 4.0, la page a **trois onglets** (Accueil, Historique, Plus) et un **thème clair ou sombre** (Plus → Application : Auto suit le réglage du téléphone). Chaque page a sa propre adresse, à mettre en favori : `http://spa.local/#pret`, `#historique`, `#menu`, `#filtration`, `#horloge`, `#reseau`, `#journal`, `#espion`… Les adresses de la 3.x (`#programmes`, `#reglages`) mènent à la page correspondante.

<table>
<tr>
<td width="50%" valign="top"><b>Accueil</b> : cadran de l'eau par rapport à la consigne (vert à ±1 °C, bleu en dessous, rouge au-dessus), prochain bain, bouton <b>Prêt pour…</b>, mode et consigne, équipements avec <b>Inverser l'écran</b>, météo. En-tête : connexion, <b>heure du spa</b> et <b>FR / EN</b>.<br><img src="docs/ecrans/v4-accueil.png" width="300" alt="Accueil"></td>
<td width="50%" valign="top"><b>Prêt pour…</b> : un créneau en un appui (ou un autre jour et une autre heure), la température voulue, et la phrase « Votre spa commencera la mise en route … pour être prêt … ».<br><img src="docs/ecrans/v4-pret.png" width="300" alt="Prêt pour"></td>
</tr>
<tr>
<td valign="top"><b>Historique</b> : courbe 24 h / 48 h / 7 j (bande jaune : filtration, barre orange : chauffe, pointillés : consigne), mini, maxi, vitesse de chauffe mesurée, fréquence du relevé.<br><img src="docs/ecrans/v4-historique.png" width="300" alt="Historique"></td>
<td valign="top"><b>Plus</b> : chaque page avec son état en un coup d'œil. Dépannage (essai des touches) demande le code 0000, à taper dans le menu.<br><img src="docs/ecrans/v4-plus.png" width="300" alt="Plus"></td>
</tr>
<tr>
<td valign="top"><b>Thème sombre</b> : Auto, Clair ou Sombre, gardé sur chaque téléphone.<br><img src="docs/ecrans/v4-accueil-sombre.png" width="300" alt="Accueil en thème sombre"></td>
<td valign="top"><b>Dépannage</b> (thème sombre) : journal et espion du bus, avec <b>Copier les trames</b>.<br><img src="docs/ecrans/v4-depannage-sombre.png" width="300" alt="Dépannage"></td>
</tr>
</table>

## Vérifier les codes de votre clavier (premier test)

Les codes des touches par défaut viennent de claviers de GL2000 ; celui de **Heure** a même un en-tête différent des autres. Avant de compter dessus, faites l'**apprentissage guidé** :

1. **Dépannage → « Apprentissage guidé »**.
2. Pour chaque touche (Chaud, Froid, Mode / Prog, Éclairage, Pompe 1, 2, 3, Blower, Heure), la page vous demande d'**appuyer une fois sur cette touche du clavier du spa** et indique ce que le spa doit faire.
3. Le code relevé s'affiche, comparé au code enregistré : identique, différent (il le remplacera) ou nouveau. Un avertissement apparaît si deux touches donnent le même code.
4. **« Tester ce code »** l'envoie au spa ; répondez si le spa a réagi comme avec la touche. Un code testé sans réaction n'est pas enregistré.
5. **« Passer »** pour une touche absente (par exemple un blower commandé par un bouton à air, hors du clavier).
6. À la fin, un **résumé** liste chaque touche et son état ; **« Copier le résumé »** pour me l'envoyer. Pensez à arrêter les pompes ou l'éclairage restés en marche.

Les appuis sur Chaud, Froid, Mode / Prog et Heure ne font qu'afficher (consigne, mode, heure) : rien n'est modifié. Éclairage et Pompe 1, 2, 3 changent l'état de l'éclairage ou des pompes.

<img src="docs/ecrans/9-apprentissage.png" width="300" alt="Apprentissage : code relevé"> <img src="docs/ecrans/9-apprentissage-resume.png" width="300" alt="Apprentissage : résumé">

Méthode manuelle, toujours disponible : **Dépannage → « Capturer les touches du clavier »** ; les codes apparaissent avec la lettre **P**, dont l'avant-dernière paire est le numéro de la touche, à choisir dans « Boutons de l'application ».

## Programmation des modes de chauffe

Section **Programmation** de la page. Le module change le mode (Standard / Économie / Veille) à l'heure dite, en simulant les touches du clavier :

- **Chaque semaine** : jours, heure, mode (8 horaires au maximum). Exemple : Standard le vendredi à 18:00, Économie le dimanche à 20:00.
- **Une seule fois** : date, heure, mode (6 dates au maximum), supprimée une fois exécutée.
- Le **prochain changement** s'affiche sous le mode de chauffe, sur la page d'accueil.
- Le module prend l'heure sur Internet (heure de France, passage été/hiver automatique). Sans Internet, il attend que l'heure soit connue (elle est aussi donnée par le téléphone à l'ouverture de la page).
- Si le changement est impossible sur le moment (mode inconnu, commandes en cours), le module réessaie pendant 15 minutes.
- Cette programmation est celle du **module** : c'est lui qui suit l'heure exacte et envoie les ordres au spa.

### Veille hors-gel (consigne abaissée en veille)

En mode **Veille**, le spa ne chauffe que pendant ses cycles de filtration, jusqu'à **la consigne − 11 °C** (manuel ML700). Avec la consigne au minimum (26 °C), l'eau est maintenue vers **15 °C** au lieu de 23 °C avec 34 °C.

- **Passage en Veille** (bouton de la page, programmation ou clavier) : le module met d'abord la consigne à **26 °C**, vérifie qu'elle est prise, puis passe en Veille.
- **Sortie de veille** : mode choisi, puis consigne **de retour** (34 °C par défaut). Cette valeur est remplacée automatiquement par la consigne en cours à chaque passage en veille : si vous étiez à 36 °C, c'est 36 °C qui revient.
- **Changement au clavier du spa** (option cochée par défaut) : si le mode passe en Veille ou en sort au clavier et reste stable 1 min, le module applique la même règle (6 fois par jour au maximum).
- Chaque étape est relue sur le bus (consigne, mode) et refaite jusqu'à 4 fois. Les autres commandes attendent pendant la séquence (une vingtaine de secondes).
- Remontée de 15 °C à 34 °C : environ 22 kWh pour 1 000 L d'eau, soit **au moins 8 h** avec le chauffage de 3 kW, plutôt **12 à 24 h en hiver**. Programmez la sortie de veille en conséquence.

<img src="docs/ecrans/8-veille.png" width="300" alt="Veille hors-gel">

### Horloge du spa (mise à l'heure automatique)

Le spa a sa propre horloge, qui commande ses **cycles de filtration**. Le module la tient à l'heure exacte d'Internet, **changements d'heure été/hiver compris** :

Sur ce spa (GL8000 + ML700), les trames d'état **ne contiennent pas l'heure**. Le module la lit donc sur l'écran du spa, qui l'affiche après un appui sur **Heure**.

- Bouton **« Mettre le spa à l'heure maintenant »** : *Heure* (lecture de l'heure) ; si l'écart dépasse 1 min : *Mode / Prog* → heures → *Mode / Prog* → minutes → *Heure*. Les heures et les minutes sont réglées **en boucle fermée** : un appui Warm ou Cool, lecture de la valeur affichée, et ainsi de suite jusqu'à la cible. Puis *Heure* à nouveau pour vérifier. Si l'heure n'a pas été enregistrée, second essai en sortant par *Mode / Prog* (à travers les cycles de filtration, sans les modifier).
- **Mise à l'heure automatique** (case cochée par défaut) : contrôle **5 min après le démarrage** puis **chaque nuit entre 3 h 05 et 3 h 30**, juste après les changements d'heure été/hiver. Au maximum 3 essais par jour, pause de 2 h après un échec, jamais pendant que la pompe 2, la pompe 1 en vitesse 2 ou l'éclairage sont en marche.
- Le réglage automatique ne démarre **qu'après une première mise à l'heure réussie avec le bouton** : c'est la preuve que les codes des touches Heure, Mode / Prog, Chaud et Froid sont bons sur votre spa.
- **Sécurités** : chaque touche attend l'accusé de réception du spa. Avant chaque Chaud/Froid, le module vérifie que le spa est **dans le menu attendu** (47 pour l'heure) ; sinon il s'arrête sans rien appuyer de plus et le menu se referme seul. Une valeur qui ne bouge pas, ou trop d'appuis, arrête aussi la séquence. Pendant la séquence, les autres commandes sont refusées (« réessayez »).
- Le journal garde le détail (codes de menu et affichage à chaque étape).

<img src="docs/ecrans/7-horloge.png" width="300" alt="Horloge du spa">

### Cycles de filtration

Les cycles sont exécutés **par le spa**, selon son horloge (2 cycles par jour : F1 et F2, début et fin, par pas de 5 min ; souvent 8:00–10:00 et 20:00–22:00 par défaut).

Page **Plus → Filtration** :

- Les champs sont **pré-remplis avec les valeurs lues sur le spa** (bouton **« Relire depuis le spa »**), avec la durée totale par jour.
- **« Envoyer au spa »** : le module ouvre les menus (*Heure*, *Mode / Prog* ×3 jusqu'à « début F1 »), règle chaque valeur **en lisant l'écran à chaque appui** (menus 48 = début F1, 49 = fin F1, 4a = début F2, 4b = fin F2), enregistre par un dernier *Mode / Prog*, puis **relit tout** pour vérifier. Environ une minute ; ne touchez pas au clavier pendant ce temps.
- Durée conseillée : **3 à 4 h par jour en deux cycles**. En Économie et en Veille, le spa ne chauffe que pendant ces cycles.

## Codes des touches et pompe 3

**Dépannage → Boutons de l'application** : clavier et touche envoyés au spa par chaque bouton de la page et de Home Assistant. Touchez une ligne, choisissez le clavier (ML700, ML400, ML5xx ou un identifiant libre) et la touche, puis **Essayer** (un envoi) et **Enregistrer**. **Code par défaut** annule la modification. La page prévient si la touche sert déjà à un autre bouton.

La tuile **Pompe 3** apparaît dès que le code de **Pompe 3** est renseigné (il n'a pas de valeur par défaut).

**Attention, relevé du 2 décembre 2026 sur ce spa :** le code « Blower/Aux » (`…0a…`, accusé 0d) démarre en fait la **pompe 3**. **Trouvé le 23 décembre 2026 :** le même code avec l'en-tête du clavier ML400, `fb06034306000af57a` (accusé 10), démarre et arrête le **blower**. C'est le code par défaut depuis la 5.6.11. Avec l'interrupteur B6 de la carte sur ON, l'en-tête du ML700 (`64d406`) donne la pompe 3 à la place du blower. L'état de la pompe 3 et du blower est maintenant lu dans les trames (quartet haut de l'octet des pompes).

## Espion du bus (analyse des trames)

Section **Espion du bus (trames)** en bas de la page.

| Mode | Ce qui est enregistré |
|---|---|
| **Simple** | une trame seulement si elle diffère de la précédente du même type : idéal pour voir ce qui change |
| **Avancé** | toutes les trames (FA, AE, FB), de tous les ports |

- Le module garde les dernières trames dans un **tampon tournant en mémoire vive** (300 trames, soit environ 5 s en mode avancé ; rien n'est écrit en mémoire flash). Quand il est plein, les plus anciennes sont écrasées.
- **C'est le téléphone qui accumule tout l'historique**, tant que la section est ouverte. Gardez l'écran allumé ; si le téléphone se met en veille, les trames manquées sont signalées « perdues ».
- Le compteur **trames/s** indique le débit réel du bus : en mode avancé, 10 minutes ≈ 600 × ce nombre de trames (≈ 70 octets chacune dans le fichier).
- **Ajouter un repère** : note horodatée dans l'historique (« démarrage pompe 3 »…), pour retrouver le moment d'une action.
- **Enregistrer sur le téléphone** : fichier texte `espion-spa-AAAAMMJJ-HHMMSS.txt`, à envoyer pour analyse. Colonnes : n°, heure, ms du module, **N** (notre tour, J70) ou **A** (autre port), type, trame en hexadécimal.
- Les octets **surlignés** sont ceux qui ont changé depuis la trame précédente du même type.

**Méthode pour identifier un équipement** (pompe 3, blower, ozone) : mode simple, repère « avant », démarrer l'équipement, repère « marche », l'arrêter, repère « arrêt », puis enregistrer le fichier.

Limite : en dehors de notre tour, le module ne sait pas à quel port une trame est destinée (seul le signal de sélection de J70, circuit 2, lui est relié).

## Mise à jour du firmware par Wi-Fi

**En ligne :** **Réglages → Rechercher une mise à jour**, choisir la version dans la liste (la plus récente est proposée par défaut), puis **Installer**. Le module télécharge la version choisie dans les [Releases de ce dépôt](https://github.com/fquillerier/jacuzzi-balboa/releases), vérifie le fichier (SHA-256) et redémarre. La liste permet aussi de **revenir à une version plus ancienne** (jusqu'à la 1.7.0, première version avec la mise à jour en ligne) ou de réinstaller la version actuelle ; les réglages sont gardés. Le téléphone doit avoir Internet. Historique des versions : [CHANGELOG.md](CHANGELOG.md).

**Versions signées (5.6.7) :** la CI signe le firmware avec la clé privée du secret GitHub `SPA_CLE_SIGNATURE`, et le module le vérifie avec la clé publique du socle (`src/socle/cle_publique.h`), la même pour tous les modules. Sans ce secret, rien n'est publié. Les versions antérieures, non signées, s'installent seulement par envoi du fichier.

**Manuelle :** **Réglages → Mise à jour manuelle (fichier)** (ou `http://spa.local:8080/update`), puis envoyez `jacuzzi-update.bin`.

## Home Assistant (MQTT)

Le module publie l'état du spa en MQTT et **apparaît tout seul** dans Home Assistant (découverte automatique) : température, consigne, mode, pompes, éclairage… Réglages dans **Réglages → Home Assistant (MQTT)** (le module redémarre pour les appliquer).

- **Home Assistant chez vous**, avec un serveur MQTT sur le réseau local (module Mosquitto…) : port **1883**. La liaison n'est pas chiffrée : le mot de passe MQTT circule en clair sur votre réseau, donnez au spa un compte MQTT réservé.
- **Home Assistant en ligne** (hébergé chez Render, Oracle…) : il ne peut pas joindre le module, qui est sur votre réseau local. Le module et Home Assistant se connectent alors tous les deux à un **serveur MQTT en ligne** (par exemple HiveMQ Cloud, offre gratuite) sur le port **8883** : la connexion est **chiffrée (TLS)**.
  1. Créez le serveur MQTT en ligne et un identifiant (utilisateur et mot de passe) pour le module.
  2. Dans la page du spa : serveur (par exemple `xxxx.s1.eu.hivemq.cloud`, sans `https://`), port 8883, utilisateur, mot de passe, puis **Enregistrer et redémarrer**. L'état doit passer à « Connecté (chiffré) ».
  3. Dans Home Assistant : ajoutez l'intégration **MQTT** avec le même serveur, le port 8883 et l'option TLS. Le spa apparaît dans les appareils.

Le certificat du serveur MQTT n'est pas vérifié : la connexion est chiffrée, mais le module ne contrôle pas l'identité du serveur.

La température de l'eau est envoyée toutes les 30 min, à l'ouverture de la carte puis toutes les 5 min tant qu'elle est affichée, et dès que le spa commence ou cesse de l'afficher. Les autres états partent dès qu'ils changent.

**Carte du spa (5.8.0) :** `spa-carte.js` affiche dans Home Assistant la vraie page du module, avec l'historique de Home Assistant (24 h à 1 an) et un onglet Plus limité à l'usage : Prêt pour…, Absence, Filtration, Horloge et Consommation (5.9.0). Elle se génère avec `python3 outils/carte_ha.py <dossier esp32-socle> <sortie>/spa-carte.js`, à refaire quand la page change. Sources : `ha/`.

**Mode production (5.9.0) :** se règle dans la page Home Assistant du module, une fois la liaison connectée, ou par l'interrupteur « Mode production » de Home Assistant. Le module ne garde que le spa, ses programmes, Home Assistant, le Wi-Fi, la mise à jour et les erreurs du journal. Ni pages, ni historique, ni espion. « Prêt pour… » garde les vitesses de chauffe et de refroidissement, corrigées à chaque période mesurée. L'historique déjà en flash est conservé pour le retour au mode complet.

## Sécurité

Le module n'a **aucun mot de passe** (page, API, mise à jour manuelle sur le port 8080, telnet sur le port 23). N'importe quel appareil de votre réseau local peut donc le piloter ou y installer un autre firmware.

- L'onglet **Dépannage** demande le code **0000** : c'est un garde-fou contre les manipulations involontaires (tests de codes, envoi de trames), pas une protection. Le module lui-même reste accessible sans mot de passe depuis le réseau local.
- N'ouvrez **jamais** de port vers le module sur votre box.
- Pour un accès hors de chez vous, passez par le **VPN de votre box** (WireGuard…).
- Idéalement, placez le module sur un réseau invité ou dédié aux objets connectés.
- Avec un serveur MQTT **en ligne**, toute personne qui a l'identifiant MQTT du module peut piloter le spa : utilisez un mot de passe long et propre au module.

## API (pour les intégrations)

| Adresse | Rôle |
|---|---|
| `GET /api/status` | État en JSON |
| `GET /api/info` | Informations fixes : version, adresse IP et MAC, nom réseau, redémarrages, MQTT (sorties de `/api/status` en 3.0.0) |
| `GET /api/mem` | Mémoire libre (actuelle, minimum depuis le démarrage, plus grand bloc) |
| `GET /api/bath` | Bain programmé avec « Prêt pour… » : début de la mise en route, heure du bain, remise en veille, température, étape |
| `POST /api/bath?start=&at=&back=&goal=` | Programme le bain (heures en secondes Unix, température en °C) |
| `POST /api/bath/cancel` | Annule le bain ; après la mise en route, remet le spa en Veille |
| `POST /api/finish` | « J'ai fini » : arrête pompes et éclairage, annule le bain programmé, Veille à la consigne hors-gel |
| `GET /api/init` | Ce que la page charge à l'ouverture, en une requête (info, config, keys, sched, veille) |
| `GET /api/cmd?a=up\|down\|light\|jet1\|jet2\|aux\|mode\|time` | Un appui de touche |
| `POST /api/key/test?id=64d406&k=0a` | Essai d'une touche (00 à ff) avec l'identifiant de clavier `id` ; `msg` donne son numéro, le résultat est dans l'état (`tn`, `te`) |
| `GET /api/labels`, `POST /api/labels?id=64d406&k=0a` (champ `t`) | Libellés des touches, par identifiant de clavier (texte vide : nom d'origine) |
| `GET /api/target?t=37.5` | Réglage de la consigne (26–40 °C, pas de 0,5) |
| `GET /api/mode?m=0\|1\|2` | Standard / Économie / Veille |
| `GET /api/config` / `POST /api/config` | Réglages de la page (fonctions affichées, consommation) ; le nom : `POST /api/titre?t=` |
| `GET /api/history` | Température des dernières 24 h (un point toutes les 5 min), cycles de filtration lus sur le spa |
| `GET /api/hist?h=48&max=600` | Relevés du fichier des températures sur les h dernières heures (heure, température, chauffe, mode, consigne) |
| `GET /api/hist/cfg` · `POST /api/hist/cfg?iv=5` | Intervalle des relevés (1 à 30 min), taille du fichier ; `clear=1` l'efface |
| `GET /api/history7` | Température des 7 derniers jours (un point par demi-heure, gardé après un redémarrage) et part du temps en chauffe |
| `GET /api/mqtt` / `POST /api/mqtt` | Réglages MQTT (le mot de passe n'est jamais renvoyé ; l'envoi redémarre le module) |
| `GET /api/wifi` · `POST /api/wifi/scan` · `POST /api/wifi/connect` | Réseau actuel, scan des réseaux et de leur force, changement de réseau (retour à l'ancien en cas d'échec) |
| `GET /api/clock` · `POST /api/clock/sync` · `POST /api/clock/fread` | Horloge du spa et cycles de filtration lus, mise à l'heure, relevé |
| `POST /api/filter/write?f1s=08:00&f1e=10:00&f2s=20:00&f2e=22:00` | Réglage des cycles de filtration (pas de 5 min) |
| `POST /api/wifireset` | Efface le réseau Wi-Fi et redémarre en mode configuration |
| WebSocket port 81 | État en temps réel |

## Limites connues

- Les commandes sont des appuis de touches simulés. L'état affiché est celui que renvoie la carte du spa : il change après confirmation par la carte.
- Les codes des pompes viennent du projet d'origine et y sont signalés comme non vérifiés sur tous les modèles.
- Le **blower** est lu et commandé par la carte : son état dit qu'elle l'alimente, pas que l'air sort (fusible ou moteur en panne).
- La consigne n'est connue qu'après un passage de la carte dans le menu de réglage de la température.

## Équipements non gérés

Le message d'état décodé ne contient que : température, pompes 1 et 2 (2 bits chacune), chauffe, éclairage, mode, heure et texte de l'afficheur. Pour ajouter un équipement, il faut :

1. **Son code de touche** : à capturer avec la fonction « Capturer les touches » ci-dessus (pour la pompe 3 : touche Pompe 3 du clavier).
2. **Son état** : repérer quel octet du message change quand il démarre. Le journal affiche les messages bruts (lettre **R**) : notez l'heure, démarrez l'équipement, comparez.

L'ozonateur ne se commande pas depuis le clavier : il est géré par la carte. Seul son état est affiché (pastille O3, « Ozonateur » dans Home Assistant) : bit 3 de l'octet 8. Il tourne pendant la filtration et s'arrête quand la pompe 1 passe en grande vitesse. Les cycles F1 et F2 sont les bits 1 et 2 de l'octet 12.
