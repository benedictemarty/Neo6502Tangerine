# Cassette du Microtan 65 : ce qui est vérifié

## Cassette d'époque (2026-11-30, v0.30.0)

« Space Invasion » de Microtanic Software, numérisée (faces A et B, 44 100 Hz, 16 bits) ; l'étiquette porte la
commande `F,SPACE`. Fichiers : `references/oriclib-microtan/` (non versionnés).

| Essai | Résultat |
|---|---|
| `tools/wav2tap.py`, faces A et B | ✅ `SPACE .A` `$0400-$0C50` (2 129 octets), CUTS, aucune erreur de parité, 16 sommes justes ; les deux faces donnent le même fichier |
| `mt_host --tap`, puis `G400` | ✅ le jeu démarre (« PRESS "G" KEY ») |
| `mt_host --tape-in` (vitesse d'origine, 750 kHz), `C` puis `F,SPACE` | ❌ rien n'est chargé |
| `mt_host --tape-in … --tape-speed 50` (demi-vitesse, v0.31.0 ; en v0.30.0, en-tête du WAV modifié), `C` puis `F,SPACE` | ✅ `SPACE .A  0400`, les 2 129 octets identiques à ceux du décodeur |

Les périodes mesurées (≈ 646 et 1 259 cycles à 1,5 MHz, soit ≈ 2 320 et 1 190 Hz) correspondent à la routine
d'XBUG exécutée à **1,5 MHz**, pas à 750 kHz (voir « Question ouverte : l'horloge » : cette cassette va dans le
sens de 1,5 MHz pour son enregistrement ; je ne sais pas pourquoi MAME donne 750 kHz). Conséquence : cette
cassette ne se charge pas à vitesse normale dans l'émulateur. Deux moyens :

- **la lire à demi-vitesse** (v0.31.0) : `mt_host --tape-speed 50`, ou menu F1 > cassette > « Lecture :
  demi-vitesse (K7 d'époque) » (gardé dans `MICROTAN.CFG` : `bande=demi`) ; le réglage ne touche que la
  lecture, et un enregistrement fait par l'émulateur se relit à vitesse normale ;
- la convertir en `.TAP` avec `wav2tap.py`, qui reconnaît les deux horloges et ignore les parasites précédant
  l'amorce (chargement immédiat).

Une seule cassette d'époque a été essayée. Sur la carte (2026-11-30), la face A réduite à 11 025 Hz 8 bits, lue
depuis la clé, charge les 2 129 octets à l'identique (voir docs/FIRMWARE.md).

**Émulée depuis v0.17.0** (`src/tape.c`, câblage de MAME) : sortie = PB7 de la VIA n° 1 (±pleine échelle),
entrée = CB2 de la même VIA, échantillonnée à 20 kHz avec un seuil de ±0,07 (hystérésis), moteurs non suivis.
`mt_host --tape-out F.wav` (16 bits, 44 100 Hz), `--tape-in F.wav` (PCM 8/16 bits, aussi `net:/…`), `--tape-at C`.
Firmware (v0.18.0) : menu F1, entrées « lecture » (bande `.wav` de la clé ou du réseau) et « enregistrement »
(`K7_NNN.WAV` sur la clé, 22 050 Hz). Enregistrement essayé sur la carte (2026-12-01) : en v0.32.1 un fichier relu à
l'identique, puis un plantage USB ; en v0.33.0 huit enregistrements relus à l'identique, sans plantage (docs/FIRMWARE.md).
Vérifié sur PC : `D400,40F,TEST` écrit un fichier (tonalités de 314 et 626 cycles), `F,TEST` le relit à
l'identique, en vitesse rapide et (depuis v0.24.0) en CUTS après la commande `C`. **Correction (v0.24.0)** :
jusqu'à v0.23.0, les deux essais annoncés « CUTS et rapide » étaient tous deux en vitesse rapide (octet
`$50` d'XBUG à 0 : la RAM de l'émulateur est à zéro au démarrage) ; l'aller-retour CUTS n'avait pas été
vérifié. Cassette rapide : `.TAP` (`--tap`, menu F1) et `tools/wav2tap.py` (voir plus bas). **Pas de comparaison avec MAME** : MAME tourne ici sans
clavier (`ascii_v1.bin` absent), on ne peut pas y taper les commandes d'XBUG.

État au 2026-09-30 (avant l'émulation). **MAME l'émule**
(`tanex.cpp` : PB7 de la VIA n° 1 → sortie, CB2 ← entrée, images `.wav`/`.flac`, média `cass`) :
référence pour la suite. microtan65 (geo255) ne l'émule pas.

## Vérifié dans les manuels d'origine (oric.free.fr/microtan : XBUG, BASIC, TANEX)

- Deux vitesses : **CUTS 300 bauds** et un format **« TANGERINE » d'environ 2400 bauds** (XBUG).
  La polarité du signal n'a pas d'importance (le magnétophone peut l'inverser).
- **XBUG** (EPROM en G2 sur TANEX) est indispensable ; sans lui, SAVE/LOAD du BASIC plantent.
- Commandes TANBUG + XBUG : `C` = vitesse CUTS (par défaut à la mise sous tension), `F` = vitesse rapide ;
  `D<début>,<fin>,<nom>` = écrire (nom ≤ 8 caractères A-Z, 0-9, `.`, suffixe ` A` = fichier absolu) ;
  `E,<nom>` = comparer bande et mémoire ; `F,<nom>` = lire en mémoire.
- Erreurs : `F(n)` nom illisible, `P(n)` parité, `C(n)` somme de contrôle (fin de fichier), `M(n)` mémoire.
  En vitesse rapide, un défilement de l'écran peut provoquer une erreur de parité.
- Interruptions masquées pendant les accès cassette ; sortie par RESET.
- BASIC : `SAVE`/`LOAD`, question `FAST?`, nom ≤ 6 caractères, suffixe `.B` ; `EXAM?` pour comparer.
  Fichiers de données : `POKE 14,0` rapide, `POKE 14,1` CUTS ; `POKE 22,255/254` écriture avec en-tête
  long/court, `POKE 22,1/2` lecture.
- Matériel (manuel BASIC) : **la cassette passe par une 6522 de TANEX** ; PB5 = moteur du lecteur,
  PB6 = moteur de l'enregistreur (actifs bas) ; prises cassette 0 (lecture) et 1 (enregistrement) sur
  le mini-rack. La 6551 de TANEX est l'option **série** (quartz 1,8432 MHz).
  Wikipedia attribue la cassette à la 6551 : le manuel BASIC le contredit.
- Table de sauts d'XBUG en `$F000` (`JMP $F4AA`, `JMP $F5E6`, …), lue dans notre ROM.

## Mécanisme matériel et points d'entrée XBUG (Tansoft Gazette n° 1, oct./nov. 1981, p. 16)

« Cassette formating routine » (J. Rew) : routine réelle appelant XBUG. Chaque adresse a été vérifiée
dans notre ROM (`microtan_original.rom`) : ce sont bien des débuts de routines.

| Adresse | Rôle (Gazette) | Notre ROM |
|---|---|---|
| `$F4AA` | initialise la 6522 : « square wave on PB7 from Timer 1 » ; interruptions permises | `SEI`, 7 registres écrits depuis les tables `$F4BA`/`$F4C1` ; entrée n° 1 de la table de sauts (`$F000`) |
| `$F4D3` | tonalité d'amorce (Y = `$10`, X = `$FF` : amorce courte) | boucle `JSR $F4DA` ; entrée `$F009` |
| `$F510` | envoie un octet sur la bande | `STA $51`, sauvegarde X/Y, `LDY #$09` (9 bits : 8 + parité ?) ; entrée `$F00F` |
| `$F575` | lit un octet de la bande | appels `$F53D`/`$F559` |
| `$E6D7` | temporisation | boucle `LDX #$FF` (ROM BASIC haute, `bash.d3`) |
| `$E710` / `$E6E3` | attend l'amorce courte / longue | idem |

Registres utilisés (6522 n° 1, `$BFC0`) : `$BFC0` (ORB) = `$20` enregistreur en marche, `$40` lecteur en
marche, `$00` arrêt ; `$BFC2` (DDRB) ; `$BFCB` (ACR) remis à 0 à la fin. Page zéro : `$50` = 0 vitesse
rapide, 1 CUTS ; `$40/$41` = pointeur de données. Interruptions : « timed interrupts from CB2 » en lecture.

Initialisation de la VIA par `$F4AA` (tables lues dans notre ROM) :

| Registre | Valeur | Sens (fiche 6522) |
|---|---|---|
| ACR `$BFCB` | `$C0` | Timer 1 en roue libre, **sortie carrée sur PB7** (= sortie cassette) |
| T1 `$BFC4/5` | `$0138` (312) | demi-période ≈ 314 cycles → **≈ 1 194 Hz à 750 kHz** (calcul, compatible avec le 1200 Hz du CUTS ; non mesuré) |
| PCR `$BFCC` | `$40` | **CB2 en entrée**, interruption sur front montant (= entrée cassette) |
| DDRB `$BFC2` | `$FF` | port B en sortie |
| T2 `$BFC8` | `$0C` | (rôle à déterminer) |
| IER `$BFCE` | `$7F` | toutes les interruptions de la VIA coupées |

Contradiction à lever : le manuel BASIC donne PB5 = lecteur, PB6 = enregistreur ; la Gazette écrit `$20`
(PB5) pour l'enregistreur et `$40` (PB6) pour le lecteur.

## Faux (vérifié dans notre ROM XBUG)

Des textes générés (collés le 2026-09-30) annonçaient des routines `TAPEL1 $F62C`, `TAPEL2 $F631`,
`GETBYT $F713`, `OUTBYT $F756`, une commande `S début fin` et un format `$02`/adresses/`$03`/somme :

| Adresse | Contenu réel (désassemblé) |
|---|---|
| `$F62C` | milieu d'instruction ; `$F62D` : `LDY #'F'` (impression de l'erreur F) |
| `$F631` | `LDY #'M'` : impression de l'erreur M (`$F635` P, `$F639` C) |
| `$F713` | milieu d'une boucle (`BNE $F704`) |
| `$F756` | milieu d'instruction |

La commande d'écriture est `D`, pas `S`. Les fréquences « 3700 Hz / 2400 Hz » ne figurent dans aucun
manuel consulté (le CUTS standard utilise 1200/2400 Hz, **non vérifié pour le Microtan**).
Notre XBUG n'a pas l'empreinte de `xbug.g2` de MAME (CRC `9fd233ee` contre `4a875dda`) : autre version.

## Fichiers `.TAP` (émulateur Windows v1.1 de Geoff MacDonald)

« Direct dumps of Microtan tapes » : nom (8 octets), adresse de fin puis de début (2 octets chacune,
poids fort d'abord), données. C'est le **contenu logique** d'un fichier XBUG (nom de 8 caractères, bornes
de la commande `D`) : utilisable pour une cassette « rapide » (chargement direct, comme la cassette rapide
de Neo6502TeleStrat), **pas** pour reproduire le signal audio. Aucun `.TAP` d'origine trouvé à ce jour
(les jeux sont en `.m65`).

Depuis v0.24.0 : `src/tapfile.c` charge un `.TAP` directement en RAM (`mt_host --tap F`, menu F1 >
cassette > lecture : un `.tap` est chargé aussitôt, sans lancement, comme chez Geoff) ; les données vont
de début à fin incluses (fichier = 12 + fin − début + 1 octets). `tools/wav2tap.py ENTREE.wav SORTIE.tap`
décode un enregistrement d'XBUG (CUTS ou rapide, détection automatique, parité et somme de contrôle
vérifiées) en `.TAP` : vérifié sur des enregistrements de `mt_host` dans les deux vitesses.

## Listings `.HEX` annotés (v0.30.0)

La collection TOSEC « Tangerine Microtan 65 » contient 18 listings texte (5 jeux, 4 démos, 9 utilitaires), qui ne
sont pas de l'Intel HEX : texte libre, et blocs entre `{` et `}` de lignes `AAAA OO OO ...`, commentées après une
tabulation. Les blocs s'appliquent dans l'ordre (les derniers corrigent les premiers : clavier au lieu du pavé,
plein écran, délais) ; les correctifs désactivés sont précédés de `//`. `src/hexfile.c` vérifie tout le fichier
avant d'écrire en RAM et ne lance rien : `mt_host --hex`, ou menu F1 > cassette > lecture. Lancement par `G`
(adresse donnée dans le texte). Sur PC, les 18 se chargent avec TANEX ; les 5 jeux démarrent (Air Attack `G420`,
Breakout `G420`, Life `G4A3`, Shootdown `G45`, Face Invaders `G400`). Démos et utilitaires : chargement seul
vérifié.

### Exécution des démos et utilitaires `.hex` sur PC (2026-12-02)

`mt_host --tanex … --hex F --type-at '1500000:G<adresse>\n'`, 6 M cycles (adresse de lancement donnée par le texte du listing) :

| Résultat | Listings |
|---|---|
| Tournent, écran conforme à la description | Border (`G4B`), Chessboard (`G44`), Graphics Subroutine (`G100`), Hi-res Pattern (`G541`), Hi-res Square (`G85`), Pattern (`G78`), Phase Pattern (`G400`), Message (`G40`, « HELLO » répété), Timed (`G4C`, « TIMED » répété) |
| Calcule juste | 256 Digit Factorials (`G44D`, puis `10` + CR : `3628800` affiché, en 60 M cycles) |
| Effacent l'écran (3 lignes de moniteur avant, seule la ligne de registres après) | Screen Clear (`G40`), Scroller Clearscreen (`G40`) |
| **Ne décale pas l'écran** tel que listé | Scroll Downwards (`G1CE`) : dump de la RAM juste avant et juste après la routine (cycles 6 080 700 et 6 081 256) : seule la ligne du haut est effacée (`$20`), les autres lignes ne bougent pas. Cause lue dans le code : `LDX #$FF` puis `DEX` / `BPL` ; X passe à `$FE` (bit 7 à 1), le `BPL` n'est pas pris et chaque boucle ne copie qu'un octet (`$03FF`→`$041F`, `$02FE`→`$021E`). Mêmes opcodes sur un vrai 6502 : le listing est probablement mal transcrit (`BNE` ou test différent) ; **je ne sais pas ce que disait l'original** |

Les ressemblances « conforme » reposent sur le texte de l'écran de `mt_host` (les caractères graphiques y sont rendus par `#`), pas sur une comparaison avec MAME ou un vrai Microtan. Chargement `.hex` sur la carte : toujours non flashé.

## Format décodé (désassemblage d'XBUG, `microtan_original.rom`, 2026-09-30)

### Signal

- Sortie : PB7, carré produit par le Timer 1 en roue libre. `$F4C8` attend une bascule (drapeau T1 de
  l'IFR `$BFCD`). `$F4E1` choisit la demi-période : **C = 1 → latch `$0138` (314 cycles)**,
  **C = 0 → latch `$0270` (626 cycles)**, soit deux tonalités dans un rapport 2.
- Entrée : front montant sur CB2 (IFR bit 3). `$F53D` mesure une **période complète** avec le Timer 2
  (relancé à `$FF0C`) : C = 1 si ≤ ≈ 780 cycles (tonalité haute), C = 0 sinon (tonalité basse).
- **CUTS** (`$50` ≠ 0) : bit 1 = 16 demi-périodes hautes (8 périodes), bit 0 = 8 demi-périodes basses
  (4 périodes) : ≈ 5 016 cycles par bit. En lecture, majorité sur les périodes suivantes (`$F559`).
- **Rapide** (`$50` = 0) : une demi-période haute puis une demi-période de la tonalité du bit :
  bit 1 = 628 cycles, bit 0 = 940 cycles ; une période mesurée par bit.
- Amorce : tonalité haute continue (`$F4D1` : 32 × X demi-périodes à l'écriture ; `$F5A3` attend
  12 × X périodes hautes consécutives à la lecture).

### Octet (`$F510` émission, `$F575` réception)

`0` (départ) · 8 bits de données, **poids faible d'abord** · **parité impaire** · `1 1 1` (3 bits d'arrêt).
En réception : attente de la première période basse (départ), C = 1 au retour si la parité est bonne
(sinon erreur `P`).

### Fichier (commande `D`, `$F6DF` → `$F7C0` → `$F5FF`, `$F6F3`)

1. amorce (≈ 7 900 demi-périodes hautes) ;
2. **nom : 8 octets** (`$52-$59` ; au plus 6 caractères, complété d'espaces, puis `.A` pour un fichier
   absolu, écrit en `$58-$59`) ;
3. **adresse de fin** (poids fort, poids faible) puis **adresse de début** (poids fort, poids faible) ;
4. silence de 255 demi-périodes hautes ;
5. **données** de début à fin incluses ;
6. **somme de contrôle** : somme des octets de données modulo 256, **écrite 16 fois**.

C'est exactement l'ordre du format `.TAP` de l'émulateur de Geoff (nom 8, fin, début, données), sans la
somme de contrôle. Lecture (`E`, `F`) : `$F722` attend l'amorce, lit et affiche le nom (erreur `F`),
les adresses, puis `$F771` lit/compare chaque octet (erreurs `P`, `M`) et la somme (erreur `C`).
Commandes de vitesse : `C` → `$50` = `$43` (CUTS, vérifié dans l'émulateur), `F` → `$50` = 0 (rapide, d'après
le manuel). Le manuel donne CUTS à la mise sous tension ; dans l'émulateur, la RAM est à zéro au démarrage,
donc `$50` = 0 (rapide) tant que `C` n'est pas tapé.

### Question ouverte : l'horloge

À **750 kHz** (horloge du Microtan d'après MAME et Wikipedia), ces durées donnent des tonalités de
**1 194 Hz et 599 Hz**, un CUTS à **≈ 150 bauds** et un mode rapide de 800 à 1 200 bits/s. À **1,5 MHz**,
elles donnent **2 389 Hz et 1 198 Hz**, un CUTS à **≈ 300 bauds** (norme CUTS : 1 200/2 400 Hz) et un
mode rapide de 1 600 à 2 400 bits/s, ce qui correspond aux « 300 bauds » et « ≈ 2 400 bauds » des
manuels. Soit XBUG suppose une horloge de 1,5 MHz (l'émulateur de Geoff propose 0,75/1,5/3 MHz), soit
une donnée m'échappe. **Non résolu** ; sans effet sur une émulation fidèle au cycle (le signal suit l'horloge).

## Émulation visée

6522 de TANEX (Timer 1 et PB7 en sortie, Timer 2 et CB2 en entrée), puis cassette rapide `.TAP`
(chargement direct, avec la somme de contrôle recalculée), puis signal réel (fichiers WAV).
