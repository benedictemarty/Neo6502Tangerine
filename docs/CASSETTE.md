# Cassette du Microtan 65 : ce qui est vérifié

État au 2026-09-30. Non émulée. Aucune référence ne l'émule : ni MAME, ni microtan65 (geo255, recherche
de « cassette », « tape », « CUTS » : rien).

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
de Neo6502TeleStrat), **pas** pour reproduire le signal audio. Aucun `.TAP` trouvé à ce jour (les jeux
sont en `.m65`).

## À trouver avant d'émuler

Désassembler `$F510` (émission) et `$F575` (réception) : valeur de T1 pour le bit 1 et en vitesse
rapide, trame (bits de départ/arrêt, parité), en-tête de fichier (nom, adresses), somme de contrôle.
Émulation visée : la 6522 de TANEX (PB7/T1 en sortie, CB2 en entrée), puis cassette rapide `.TAP`.
