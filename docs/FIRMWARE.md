# Firmware Neo6502 (`pico/`)

Le W65C02S de la carte exécute TANBUG ; le RP2040 joue la carte Microtan (ADR 0001, ADR 0003).

## Construire

```bash
make pico-deps      # PicoDVI (fork vsladkov, commit 7e15fb8) dans pico/lib, correctif pico-sdk 2.x
make firmware       # build/pico/microtan.uf2 (pico-sdk 2.2.0 dans ~/pico-sdk, TinyUSB 0.21.0, arm-none-eabi-gcc)
```

TinyUSB : 0.21.0 ; la 0.18.0 du pico-sdk 2.2.0 n'est plus utilisée. `make tinyusb` (lancé par `make firmware`)
copie `~/neo-deps/tinyusb-0.21`, sinon la TinyUSB de Neo6502Socle (`TINYUSB_SRC=…` pour une autre source), dans
`build/tinyusb` et y applique `patches/tinyusb-data-seq.sh` du socle ; la source n'est pas modifiée
(`-DPICO_TINYUSB_PATH=…` pour une autre copie). Sans ce correctif, une erreur de séquence de données de l'hôte USB
arrête la carte (`panic("Data Seq Error")`, constaté par le socle avec clavier et clé derrière le hub) ; avec, la
commande échoue et `msc_app.c` réinitialise la clé puis recommence (3 essais). Depuis v0.33.0, le même script écrit
aussi l'abandon d'un transfert, sans lequel une clé muette arrêtait la carte (voir « Corrections de la v0.33.0 »).
`make test-tinyusb` vérifie que le firmware les contient. **Essayé sur la carte le 2026-12-01 : plus de plantage, mais voir les limites de « Essais sur la carte (v0.33.0) ».**

SDK : 2.2.0 par défaut ; le firmware compile aussi avec le 1.5.1 des autres projets Neo6502
(`make firmware-sdk15`, SDK et TinyUSB de reload-emulator).

### Correctif PicoDVI (`dma_debug_channel_hw_t.tcr`)

Le pico-sdk 2.0 a renommé `tcr` en `dbg_tcr`. `scripts/fetch_pico_deps.sh` remplace l'accès dans
`libdvi/dvi.c` par une macro choisie à la compilation :

```c
#if PICO_SDK_VERSION_MAJOR >= 2
#define DVI_DMA_DBG_TCR dbg_tcr
#else
#define DVI_DMA_DBG_TCR tcr
#endif
```

Les autres projets de l'auteur compilent avec le SDK 1.5.1 ; le même correctif y a été reporté le 2026-09-30
pour le jour où ils passeront au SDK 2.x :
- Neo6502Trinity : `firmware/patches/picodvi-dbg-tcr.sh`, appelé par `apply-picodvi.sh` (T-99, commit `80103fd`) ;
- reload-emulator : `platforms/rp2040/patches/picodvi-dbg-tcr.sh`, lancé par CMake (commit `3d8e417`) ;
  Neo6502TeleStrat et Neo6502nes compilent la copie de PicoDVI de reload et en profitent.

Options CMake : `-DMT_ROM=…` (ROM moniteur 2 Ko, défaut `roms/mt65/tanbug_orig.k3`),
`-DMT_CHARSET=…`, `-DMT_RAM_SIZE=…` (défaut `0x400`), `-DMT_TANEX=ON|OFF` (défaut `ON` : BASIC, XBUG,
VIA, RAM jusqu'à `$1FFF`), `-DMT_TANEX_ROM=…` (défaut `roms/mt65/tanex.rom`), `-DMT_GAMES_DIR=…` (jeux intégrés, défaut
`references/microtan65/programs`, non versionnés).

## Installer

1. **Fermer les 4 positions du micro-interrupteur `SWITCH1`** : elles relient IRQB, RESB et NMIB du
   65C02 aux GPIO25/26/27 (et le son). Sans cela, ni clavier ni reset.
2. Maintenir BOOTSEL, brancher l'USB, copier `build/pico/microtan.uf2` sur le lecteur `RPI-RP2`.
3. Écran HDMI (960×544 à 60 Hz), clavier USB (QWERTY US), UART 115200 bauds sur GPIO28/29 (messages).

Revenir au firmware Neo6502 : recopier son `.uf2` de la même façon.

## Fonctionnement

| core | Rôle |
|---|---|
| core0 | bus 6502 en bit-bang (`bus.h`, donnée de lecture tenue jusqu'à la descente de PHI2), lots de 15 000 cycles toutes les 20 ms (750 kHz), TinyUSB, file de touches ; vitesse : voir « Coût d'un cycle » |
| core1 | DVI 960 × 544 à 60 Hz (372 MHz, 1,30 V), répétition verticale 2 (272 tampons, ~59 µs chacun), 3 plans de couleur encodés 1 bpp, 4 tampons TMDS. Écran de base : 256 lignes doublées, ×3 en largeur ; Colour VDU : `tt_render_planes`, 250 tampons (lignes paires du Télétexte) |

Depuis v0.13.0 (avant : 800 × 480 monochrome à 295,2 MHz, sans répétition verticale). **Variante Colour VDU**
(`make firmware-vdu`, `-DMT_COLOUR_VDU=ON`) : TANBUG V3B, Colour VDU affichée au démarrage, **F2** bascule entre
les deux écrans ; le menu F1 bascule sur l'écran de base. Mode 960 × 544 essayé sur la carte le
2026-10-02 (voir « Essais sur la carte du 2026-10-02 »).

### Traits rouges (v0.9.4)

PicoDVI émet une ligne rouge quand aucune ligne n'est prête (`dvi.c` : « No valid scanline was ready »).
Signalés par bmarty pendant la frappe et certains jeux. Mesures sur la carte (`carte.py video`, compteur
SysTick du cœur 1) : `sc_line` appelait **`memset`, en flash** (et GCC recréait l'appel à partir d'une
boucle de mise à zéro) ; dès que le cœur 0 sollicitait la flash, la ligne prenait jusqu'à 70 µs pour 31 µs
disponibles. Corrigé : `sc_line` écrit chaque mot une fois (accumulateur), aucun appel en flash dans le
chemin du cœur 1 (vérifié à l'objdump) ; une ligne se rend en 12,6 µs (24 avant). Sans répétition verticale,
3 tampons ne laissent qu'une ligne d'avance (2 sont retenus par le pipeline DMA) : `DVI_N_TMDS_BUFFERS=6`.
Écartés par la mesure : IRQ en flash sur le cœur 1 (seule `DMA_IRQ_0`, en RAM), verrous PicoDVI partagés
(dédiés). Jeux : 0 ligne rouge en régime établi (Defender, Invaders, Moon Cresta). **Frappe au clavier :
plus aucun trait (constat bmarty, 2026-10-01).** La priorité mémoire du cœur 1
(`BUSCTRL_BUS_PRIORITY_PROC1_BITS`, remède de Trinity) est en place depuis v0.5.0. Diagnostic commun :
`~/reload-emulator/docs/STRATEGIE-NEO6502.md`, section 3 bis.

- Clavier : les touches entrent dans une file de 16 ; la suivante n'est délivrée qu'après
  l'acquittement de la précédente par TANBUG (écriture `$BFF0`). Lettres en majuscules, Maj pour
  les minuscules, Ctrl+lettre pour les codes de contrôle, Retour arrière = `$7F`.
  Disposition **QWERTY US** (défaut) ou **AZERTY français** : menu F1, entrée « Clavier », ou
  `clavier=azerty` dans `MICROTAN.CFG`. AZERTY : rangée des chiffres comme sur le clavier (chiffres avec
  Maj), é è ç à (absents de l'ASCII du Microtan) donnent 2 7 9 0, AltGr donne ~ # { [ | ` \ ^ @ ] }.
- **F1** : **menu à l'écran** (OSD du socle, `src/mt_menu.c` + `pico/ui.c`, 120 × 34 cellules de 8 × 8 en
  960 × 544, rendu par le cœur 1 à la place de l'image, police en RAM). Présentation commune avec le
  panneau de contrôle de l'Oric : brique `osd_panel.h` du socle (depuis v0.26.0, `socle-2026-10-01-23` ;
  toute modification passe par un diff validé par reload), même géométrie (zone 100 × 30 centrée). Le Microtan **continue de tourner**
  derrière le menu (l'horloge du 65C02 n'est pas arrêtée : la co-simulation a besoin de cycles de bus) ; le
  clavier va au menu. Entrées : unités TANDOS 0: à 7: (variante Colour VDU), jeux intégrés (lettres A à N ou
  Entrée : RAM chargée, amorce en `$BF00` — vecteur de reset détourné, `snapshot.h` —, reset du 65C02), relire
  la clé et le réseau, réinitialiser, reprendre. **Échap** ou **F1** referme le menu, sans reset.
  **F12** : reset à tout moment (écran vidé ; RESB tenu bas 1 024 cycles depuis v0.31.5, 16 avant, trop peu). Hors du menu, Échap est une touche du Microtan (`$1B`).
- **Jeux de la clé et du réseau** : menu F1, entrée « Jeux de la clé USB et du réseau » : `.m65`/`.dmp`
  lus en flux puis démarrés par l'amorce, comme les jeux intégrés ; refus si la RAM manque (`MT_TANRAM`,
  option CMake, OFF par défaut : 40 Ko en `$2000-$BBFF`).
- **Disquettes TANDOS** (option CMake `MT_TANDOS`, ON avec `MT_COLOUR_VDU`, car seul TANBUG V3B s'en sert) :
  dans le menu, une unité (lecteur × 2 + face), Entrée : sélecteur des `.img`/`.dsk` de la **clé USB** (FatFs,
  `msc_app.c` du socle) et du **réseau** (`net:/…`) ; Suppr : éjecter ; L : lecture seule ; G : géométrie
  (auto, 9, 10 secteurs). Les images sont lues et écrites **en flux** (une piste par lecture, seuls les secteurs
  modifiés réécrits) ; pendant un accès, le 65C02 attend (cœur statique). Clé retirée : ses unités passent en
  attente et reviennent quand elle est rebranchée.
- **Cassette** (avec TANEX) : dans le menu, « lecture » : Entrée choisit une bande `.wav` (PCM 8/16 bits) de la
  clé ou du réseau, qui défile aussitôt (comme MAME : moteurs non suivis) ; Suppr la retire. Un `.tap`
  (cassette rapide) est chargé aussitôt en RAM, sans lancement, de même qu'un listing `.hex` annoté (v0.30.0,
  `src/hexfile.c`, docs/CASSETTE.md ; lancement par la commande `G` de TANBUG). « Lecture : vitesse normale /
  demi-vitesse » (v0.31.0, Entrée bascule ; essayé sur la carte le 2026-11-30) : la demi-vitesse sert aux `.wav`
  enregistrés par un Microtan à 1,5 MHz, comme la cassette de 1980 essayée sur PC.
  « enregistrement » : Entrée crée `K7_001.WAV`… (16 bits, 22 050 Hz) sur la clé et enregistre la sortie PB7
  jusqu'à une nouvelle pression. Lectures et écritures en flux (`src/wavfile.c`). Depuis v0.33.0, l'écriture se
  fait sur deux tampons de 4 Ko : le tampon plein est écrit entre deux lots de cycles (`wv_service`, appelée par
  `ui_poll`), jamais pendant un cycle de bus, sauf si le second se remplit avant.
- **Écritures sur la clé** (depuis v0.33.0, `NEO_FATFS_SYNC_DELAY_MS=500`) : `f_sync` 500 ms après la dernière
  écriture, ou à la fermeture du fichier, au lieu d'un après chaque écriture. **Conséquence** : retirer la clé ou
  couper le courant moins d'une demi-seconde après une écriture (disquette TANDOS) peut la perdre ; pendant un
  enregistrement sur cassette, rien n'est garanti avant son arrêt par le menu.
- **`MICROTAN.CFG`** (racine de la clé, lu au montage, réécrit à chaque changement d'unité, de clavier ou de vitesse de bande) :
  `uniteN=CHEMIN`, `lectureN=1`, `secteursN=9|10`, `reseau=HÔTE[:PORT]`, `wifi=SSID`, `wifi_mdp=MOT`,
  `clavier=azerty|qwerty`, `bande=normale|demi` ;
  commentaires et clés inconnues conservés. **1 023 octets au plus** (v0.31.3, `dk_config_load`) : au-delà,
  seules les lignes entières qui tiennent sont lues ; un fichier illisible (erreur d'accès, octet nul, par exemple
  un enregistrement en UTF-16) ne donne aucun réglage. Dans les deux cas le menu le signale et le fichier **n'est
  pas réécrit** : les réglages changés au menu valent pour la session. Les refus sont vérifiés sur PC ; sur la
  carte, seule la lecture d'un fichier normal est essayée.
- **Page « Réseau » du menu F1** : serveur TNFS, Wi-Fi (liste des réseaux visibles par le modem, Entrée sur le champ Wi-Fi) et mot de passe, par `osd_netcfg.h` du socle ; enregistrés dans MICROTAN.CFG (`reseau=`, `wifi=`, `wifi_mdp=`), montage relancé aussitôt. La recherche des
  réseaux ne bloque pas (`neo_net_scan_start` puis `neo_net_scan_poll` à chaque image, `net_scan_service` de
  `pico/ui.c`) ; Échap l'annule à l'écran. Limite : une nouvelle recherche demandée avant la fin de la précédente
  affiche « modem absent ou occupé ». **Non essayée sur carte.**
- **Réseau `net:`** : serveur TNFS par le modem Wi-Fi **Neo6502picowifi** (Pico W) branché sur le hub USB
  (`neo_cdc_serial.c`, `neo_esp_at.h`, `neo_dgram_serial.h`, `neo_tnfs.h` du socle ; port TNFS du modem s'il
  existe, sinon UDP par commandes AT ; voir `docs/RESEAU-NEO6502.md` de Neo6502Socle). Montage par `neo_net` du
  socle, sans bloquer (quelques octets lus par image) ; les échanges de fichiers restent bloquants. Une tentative
  par branchement du modem, si `reseau=` est donné. **Non essayé sur carte.**
- **Son** (option CMake `MT_SOUND`, ON) : carte Bulldog, 2 × AY-3-8910 en `$BC00-$BC03` à 750 kHz ; sortie PWM
  sur GPIO20 par `audio.c` du socle (22 050 Hz, échantillons à la fréquence réelle de la PWM,
  `audio_pwm_rate_q8`). `audio_init` tourne sur le **cœur 0** (reload : cœur 1) car l'IRQ DMA d'`audio.c` appelle
  `memset` en flash. Haut-parleur : position « son » de `SWITCH1` fermée. Essayé sur la carte le 2026-10-02.
- IRQ : GPIO25 suit le drapeau clavier ; NMI (`$BFF1`) : GPIO27 bas pendant 2 cycles, 8 cycles après l'écriture.
- Reset : RESB bas pendant 1 024 cycles (bus servi sans effet de bord ; 16 jusqu'à v0.31.4, trop court).

## Coût d'un cycle (v0.32.0)

À 750 kHz et 372 MHz, le cœur 0 dispose de **496 cycles du RP2040 par cycle 6502**, bus, circuits, USB et partage de
la mémoire avec la vidéo compris. Estimation par `build/mt_cosim --mesure` (durées des instructions du Cortex-M0+ ;
la contention de la SRAM et les attentes de la flash ne sont pas modélisées : au repos, la v0.31.5 donnait 493
estimés pour environ 507 constatés sur la carte, soit 734 kHz) :

| Cas | v0.31.5 | v0.32.0 |
|---|---|---|
| Firmware de base, TANBUG au repos | 492,7 | **232,0** |
| Firmware de base, bande en lecture (hors lectures de la clé) | 521,1 | **298,2** |
| Variante Colour VDU au repos | 637,0 (soit au mieux 78 % de la vitesse) | **292,0** |
| Variante Colour VDU, bande en lecture | non mesuré | **358,2** |

Ces chiffres sont des **estimations sur PC**. Sur la carte, la v0.32.1 atteint 750 kHz au repos et pendant la
lecture d'une bande (voir les essais du 2026-12-01).

Ce qui a changé :

- champs lus à chaque cycle placés en tête de `mt_machine` (derrière les 64 Ko de RAM, chaque accès demandait de
  calculer l'adresse). La RAM 6502 n'est donc plus au début de la structure : la lire à `state + diag_layout[0]`
  (`tools/carte.py` et la co-simulation le font) ;
- chemin court pour la RAM et la ROM dans `mt_read` / `mt_write` (E/S, cartes et amorce : `mt_read_io`,
  `mt_write_io`) ; `mt_cycle` et `mt_irq` développés dans la boucle du bus ;
- carte son : les cycles sans événement sont seulement décomptés (`bd_event` aux canaux, à l'enveloppe et aux
  échantillons) ;
- cassette : appelée seulement en lecture ou en enregistrement, en RAM, sans division de 64 bits ; fréquences
  `.wav` limitées à 1 MHz ;
- TANDOS, Colour VDU et lecture WAV : code du chemin de chaque cycle en RAM.

Le 65C02 exécute désormais son lot de 20 ms en environ la moitié du temps, puis attend, horloge à l'état haut (le
W65C02S est statique). Les phases basses de PHI2 et la capture de la donnée n'ont pas changé (`bus.h`) ; la phase
haute est plus courte. Sur la carte (v0.32.0), la RAM après démarrage est identique à celle de `mt_host` et les
essais de fichiers passent.

## Essais sur la carte (2026-09-30, sonde SWD, `tools/carte.py`)

Firmware v0.6.3 (TANEX, TinyUSB 0.21.0), flashé par la sonde (`tools/carte.py flasher`), vérifié par
lecture de la RAM vidéo dans `state` et frappe déposée dans la file de touches (`tools/carte.py ecran|taper`) :

| Essai | Résultat |
|---|---|
| Démarrage du vrai W65C02 (bus bit-bang, reset, ROM) | ✅ bannière `TANBUG` |
| Clavier : file → IRQ GPIO25 → TANBUG (`SWITCH1` fermé) | ✅ `MFC00,4C,` |
| BASIC TANEX : `GE2ED`, RETURN ×2, `PRINT 6*7` | ✅ `MICROTAN BASIC`, `(C) 1980 MICROSOFT`, ` 42` |
| Menu des jeux (v0.9.1, demande posée par la sonde : `carte.py menu`) | ✅ 14 jeux listés |
| Jeux démarrés par l'amorce sur le vrai 65C02 (`carte.py jeu N`) | ✅ Invaders, Adventure, Moon Cresta, Defender |
| Clavier USB : F1, lettres, F12, jeux jouables | ✅ constaté par bmarty (v0.9.1) |
| Échap **pendant un jeu** | transmis au jeu (comme sur le Microtan) : retour au moniteur avec les graphismes du jeu affichés en caractères ; quitter proprement par F1 puis Échap, ou F12 (écran vidé depuis v0.9.3) |
| Image HDMI (800×480 à 295,2 MHz) | ✅ constaté par bmarty sur son écran |
| Clavier USB physique | ✅ constaté par bmarty |

### Traits rouges en jeu (v0.10.1)

Signalés de nouveau par bmarty pendant les jeux. `tools/core1_flash.py` (reload-emulator) a trouvé la table
des motifs chunky (`pattern` dans `chunky_row`) **en flash**, lue par le cœur 1 à chaque case chunky : les
jeux (graphismes chunky) déclenchaient des lectures XIP sur le cœur 1, TANBUG (texte) non ; les mesures par la
sonde de v0.9.4 portaient sur l'écran texte. Corrigé : motif calculé sans table. `make test-core1` vérifie
désormais qu'aucune fonction ni table du cœur 1 n'est en flash. Compteur `diag_late` : total cumulé des
hausses du compteur de PicoDVI (mesure commune des projets Neo6502). **Non encore mesuré sur carte.**

### Son : limites de l'AY du socle (signalées, corrigées dans `socle-2026-10-01-4`)

- Jusqu'à `socle-2026-10-01-2`, l'AY (`ay38910psg.h`) avançait ses compteurs **tous les 64 cycles, de 8** : une demi-période ne vaut qu'un
  multiple de 64 cycles. Plafond 750 000 / 128 ≈ 5 859 Hz ; une période de 0 ou 1 (≈ 47 kHz, inaudible sur
  un vrai AY) devient un sifflement à 5,86 kHz ; les aigus sont faussés (période 17 : ≈ 1 953 Hz au lieu de
  2 757). Constaté sur berzerk : mêmes écritures AY que MAME (84/84), fréquences ≈ 2,1 fois plus hautes.
- L'IRQ DMA d'`audio.c` appelait `memset` (en flash) ; `critical_section_init` prenait un verrou « striped »
  partagé (cf. Trinity T-77).
- `socle-2026-10-01-4` (reload `237c17c`, utilisé depuis v0.10.1) : reste du compteur conservé (fréquence moyenne
  exacte), périodes < 8 mélangées à mi-volume (plus de sifflement), IRQ sans `memset`, verrou réservé.

## Essais sur la carte du 2026-10-02 (v0.24.0 / v0.25.0, sonde SWD)

Mesure commune des traits rouges (`tools/carte.py video` : durée maximale du rendu d'une ligne / lignes
rouges cumulées), 960 × 544 à 60 Hz, budget ≈ 59 µs par tampon :

| Variante, phase | Ligne la plus longue | Lignes rouges |
|---|---|---|
| Base (TANEX + son) : démarrage | 22,5 µs | 0 |
| Base : 60 s de jeu (Invaders, puis berzerk) | 22,7 µs | 0 |
| Base : frappe (commandes TANBUG) | 22,5 µs | 0 |
| Base : menu F1 affiché (OSD) | 46,3 µs | 0 |
| Colour VDU, v0.24.0 (arrondi calculé à chaque ligne) | **80,9 µs** | **46 244** |
| Colour VDU, v0.25.0 (motifs précalculés en RAM) : démarrage puis frappe | 54,9 µs | 0 |

- Son : berzerk audible (cartes AY) ; Invaders muet, comme attendu (son en `$BC04`, non émulé).
- Colour VDU : TANBUG V3B s'affiche (blanc sur noir : TANBUG n'écrit aucun code de couleur).
- Sonde : depuis v0.25.0, la file de touches du menu (`menu_key_head`…) a un nom distinct de celle du
  Microtan (`key_head`…) ; avant, `carte.py taper` écrivait dans celle du menu.

## Essais sur la carte du 2026-11-30 (v0.29.0, sonde distante RP3Sonde)

Firmware de base (TANEX + son) flashé à 200 kHz par la sonde Raspberry Pi 3, vérifié (`program … verify`).
Contrôle par SWD avec les fonctions de `tools/carte.py`, adressées au port Tcl de la sonde :

| Essai | Résultat |
|---|---|
| Démarrage après reset par la sonde | ✅ les 2 cœurs `running`, bannière `TANBUG` |
| Frappe injectée dans la file → IRQ → TANBUG, BASIC : `GE2ED`, RETURN ×2, `PRINT 6*7` | ✅ `7167 BYTES FREE`, `MICROTAN BASIC`, ` 42` |
| Vidéo (au repos, puis sous BASIC) | ligne la plus longue 22,5 µs ; 0 ligne rouge sur chaque mesure de 10 s et en cumul |
| Clé USB | détectée (`usb_mounted`, adresse 1) ; lecture : voir « Menu F1 et clé » |
| Compteurs `hcd_rp2040_data_seq_errors`, `msc_recoveries`, `msc_io_errors` | 0 |

Un RETURN envoyé avant que l'invite suivante de BASIC soit affichée est sans effet : attendre quelques secondes
entre deux envois.

**Menu F1 et clé** (touches posées dans `diag_ui_key`, écran relu dans `osd_surfaces`) :

| Essai | Résultat |
|---|---|
| Ouverture, déplacement de la sélection, retour, fermeture | ✅ ; BASIC inchangé après fermeture |
| Jeux de la clé et du réseau | ✅ « Aucun fichier de ce type à la racine » (`.m65`, `.dmp`) |
| Sélecteur de cassettes | ✅ `AIGLE.TAP` (54 Ko), `RLCARTE.TAP` et `RLSIEVE.TAP` (1 Ko) listés |
| Chargement de `RLSIEVE.TAP` | refusé : « .TAP illisible ou incohérent » ; attendu, le fichier est une cassette **Oric** (`16 16 16 24`, relu dans le tampon FatFs) |
| Menu affiché | ligne la plus longue 46,3 µs ; 0 ligne rouge |
| Compteurs USB après ces lectures | 0 |

Une lecture de la surface prise pendant un rafraîchissement peut être incohérente : relire en cas de doute.
Non essayés : démarrage à froid, image à l'écran, son, clavier USB physique, chargement réussi d'un fichier de la
clé, écriture sur la clé, TANDOS, cassette, réseau.

## Essais sur la carte du 2026-11-30 (v0.31.0, sonde distante)

Firmware de base flashé à 200 kHz par la sonde, vérifié (53,8 s), après sauvegarde des 2 Mio de flash (deux
lectures identiques, ≈ 205 s chacune). Pi de la sonde sous-alimenté pendant toute l'opération.

| Essai | Résultat |
|---|---|
| Après reset (F12 injecté) | ✅ les 2 cœurs `running`, bannière `TANBUG` |
| BASIC : `GE2ED`, RETURN ×2, `PRINT 6*7` | ✅ `7167 BYTES FREE`, ` 42` |
| Vidéo | 22,5 µs au plus sous BASIC, 46,3 µs menu affiché ; 0 ligne rouge (le « 60,1 images/s » relevé alors venait d'une mesure imprécise : voir ci-dessous) |
| Menu F1, panneau « Cassette » | ✅ ligne « Lecture : vitesse normale » affichée et sélectionnable ; fermeture, BASIC inchangé |
| Clé USB | montée ; compteurs `hcd_rp2040_data_seq_errors`, `msc_recoveries`, `msc_io_errors` à 0 |

**Vitesse de la cassette et `MICROTAN.CFG`** (première écriture sur la clé ; aucun fichier n'était chargé avant) :

| Essai | Résultat |
|---|---|
| Entrée sur « Lecture : vitesse normale » | ✅ « demi-vitesse (K7 d'époque) », message de confirmation, aucune erreur d'écriture |
| Reset par la sonde | ✅ `bande=demi` relu sur la clé (`cfg_text`), menu sur demi-vitesse |
| Retour à la vitesse normale, puis reset | ✅ `bande=normale` relu ; `clavier=qwerty` gardé |
| Compteurs USB | à 0 ; 0 ligne rouge |

La clé porte désormais un `MICROTAN.CFG` de 125 octets (vitesse normale, clavier QWERTY).
Non essayés : lecture d'une bande `.wav`, chargement `.hex`.

## Essais sur la carte du 2026-11-30 (v0.31.3, sonde distante)

Non-régression, sans écriture sur la clé. Flashé à 200 kHz et vérifié (50,3 s), après sauvegarde des 2 Mio de
flash (deux lectures identiques).

| Essai | Résultat |
|---|---|
| Lecture de `MICROTAN.CFG` au montage | ✅ 125 octets, `cfg_status` = 0 (lu), `bande=normale`, `clavier=qwerty` ; message « Clé USB montée » |
| Menu F1 | ✅ « Lecture : vitesse normale », « Clavier : QWERTY (US) » |
| F12 puis BASIC : `GE2ED`, RETURN ×2, `PRINT 6*7` | ✅ `7167 BYTES FREE`, ` 42` |
| Vidéo | 59,42 à 59,45 images/s sur 3 × 30 s (attendu 59,43 : 37,2 MHz / (1104 × 567)) ; 46,3 µs au plus ; 0 ligne rouge |
| Compteurs USB | à 0 |

La cadence se mesure avec le compteur de µs du RP2040 (`TIMERAWL`, `0x40054028`) lu dans la même commande
OpenOCD que `diag_frames` : l'horodatage par le PC, à travers le VPN, fausse le résultat (57,9 à 60,2 relevés).

Non essayés : refus d'un `MICROTAN.CFG` trop long ou illisible, écriture avec cette version, lecture d'une bande
`.wav`, chargement `.hex`.

## Essais sur la carte du 2026-11-30 (v0.31.3 : fichiers déposés sur la clé, vitesse, reset)

**Dépôt des fichiers** : Trinity 0.16.118 flashé par la sonde (`~/neo-carte/trinity-0.16.118-USB.uf2`, identique à ce
que la carte portait le matin), puis `depot_cle.py` de RP3Sonde (aucun fichier existant, relecture identique), puis
Tangerine v0.31.3. Après Tangerine, le simple `reset run` laisse Trinity en double faute : il faut un reset complet par
le watchdog (`mww 0x40010008 0x0001fffc` puis `mww 0x40058000 0x80000000`). Déposés à la racine : `SPACE.WAV` (face A
de la cassette de 1980, réduite à 11 025 Hz 8 bits, 104 s), `SPACE.TAP`, `AIRATT.HEX`, `BREAKOUT.HEX`, `LIFE.HEX`,
`SHOOT.HEX`, `FACEINV.HEX`, `OTHELLO.M65`.

| Essai | Résultat |
|---|---|
| `SPACE.TAP`, puis `G400` | ✅ 2 129 octets identiques, « PRESS "G" KEY » |
| Les 5 `.HEX`, puis leur commande `G` | ✅ chargés et lancés |
| `OTHELLO.M65` (jeux de la clé) | ✅ écran de titre |
| `SPACE.WAV` à demi-vitesse, `C` puis `F,SPACE`, puis `G400` | ✅ 2 129 octets identiques en ≈ 4 min 40, avec la vitesse corrigée **en RAM** (voir ci-dessous) |
| Clé USB, vidéo | compteurs à 0, 0 ligne rouge, 46,3 µs au plus |

**Défaut 1 – le 6502 tournait à 14 % de sa vitesse, depuis le premier firmware.** `BATCH_CYCLES` débordait sur
32 bits (750 000 × 20 000) : 2 115 cycles par lot de 20 ms au lieu de 15 000, soit **105 750 Hz** (mesuré : 106 kHz ;
cœur 0 endormi 85 % du temps). Tous les essais précédents de ce document ont été faits à cette vitesse, qui n'avait
jamais été mesurée. Corrigé en v0.31.5 (produit sur 64 bits, assertion à la compilation). Constante remplacée en RAM
sur la carte : **731 kHz (98 %)**, son actif, sans bande ; le cœur 0 est alors toujours occupé.

**Défaut 2 – F12 parfois sans effet.** L'écran se vide mais le programme continue (surtout après Othello ; reproduit
aux deux vitesses ; le lancement d'un jeu, qui tient RESB bas bien plus longtemps, marchait toujours). RESB bas 100 ms
par la sonde récupère à chaque fois (5 sur 5) ; impulsion de 255 cycles au lieu de 16 : **0 échec sur 20**, contre
3 sur 10 avec 16. Corrigé en v0.31.5 (1 024 cycles, vérifié en co-simulation).

La v0.31.3 portait ces deux défauts ; la carte a ensuite reçu la v0.31.5.

## Essais sur la carte du 2026-11-30 (v0.31.5, sonde distante)

Flashée à 200 kHz et vérifiée (49,9 s), après sauvegarde des 2 Mio (deux lectures identiques). Aucune modification
en RAM pendant ces essais, hors frappes, touches du menu et effacement de la zone de chargement avant les cassettes.

| Essai | Résultat |
|---|---|
| Vitesse du 65C02 au repos (TANBUG, son actif), 5 × 5 s | ✅ **733,8 kHz (97,8 %)** ; 105,75 kHz jusqu'à v0.31.4 |
| Vitesse pendant la lecture d'une bande, 3 × 10 s (`tape.play_cycles`) | ⚠️ **631 kHz (84 %)** |
| F12 après un jeu : Othello × 25, Invaders, Hangman, Lunar Lander × 5 | ✅ **0 échec sur 40** |
| `SPACE.WAV` à demi-vitesse, `F,SPACE`, `G400` | ✅ 2 129 octets identiques en 255 s ; le jeu démarre |
| `SPACE.TAP`, 5 `.HEX`, `OTHELLO.M65` | ✅ chargés et lancés |
| Clé USB, vidéo | compteurs à 0, 0 ligne rouge, 46,3 µs au plus |

Non essayés : son à l'oreille, image HDMI, clavier USB physique, variante Colour VDU (vitesse non mesurée).

**Mesurer la vitesse par la sonde** : au démarrage, `t2_counter - pending` de la VIA n° 1 décompte au rythme du
65C02 ; lire compteur, `pending`, compteur dans une même commande et écarter le relevé si le compteur a changé, ne
compter que les intervalles de moins de 30 ms, horodater avec `TIMERAWL` (`0x40054028`). Sans ces précautions les
résultats varient de ± 20 %. La méthode ne marche plus quand la VIA est mise à jour à chaque cycle (après une
lecture de cassette) ; pendant la lecture, utiliser `tape.play_cycles`. Profil du cœur 0 sans l'arrêter :
`DWT_PCSR` (`0xE000101C`).

## Essais sur la carte du 2026-12-01 (v0.32.0, sonde distante)

Flashée et vérifiée (50,1 s) après sauvegarde des 2 Mio (deux lectures identiques).

| Essai | Résultat |
|---|---|
| RAM `$0000-$1FFF` après démarrage, comparée à `mt_host --tanex` | ✅ 0 octet différent sur 8 192 |
| Vitesse du 65C02 au repos (TANBUG, son actif), 5 × 5 s | ✅ **749,2 à 751,7 kHz** |
| Profil du cœur 0 au repos (3 000 relevés) | `sleep_us` 51,4 %, `run_cycles` 44,1 %, son 4,5 % |
| F12 après un jeu : Othello × 25, Invaders, Hangman, Lunar Lander × 5 | ✅ 0 échec sur 40 (retour à TANBUG seulement vérifié) |
| `SPACE.WAV` à demi-vitesse, `F,SPACE`, `G400` | ✅ 2 129 octets identiques en 194 s (255 s en v0.31.5) |
| `SPACE.TAP`, 5 `.HEX` | ✅ chargés et lancés |
| Othello, jeu intégré (6) et `OTHELLO.M65` (5, plus 1) | ❌ **TANBUG redémarre** au lieu du jeu |
| Clé USB, vidéo | compteurs à 0, 0 ligne rouge, 46,3 µs au plus |

Non faits : vitesse mesurée directement pendant la cassette, son à l'oreille, image HDMI, clavier USB physique,
variante Colour VDU.

**Défaut d'Othello (présent depuis le démarrage par l'amorce, corrigé en v0.32.1).** La carte a été remise en
v0.31.5 pour comparer : échec 2 fois sur 4, puis 3 sur 6. Othello et Lunar Lander reprennent en `$FE05`, dans la
boucle clavier de TANBUG. Au reset, le W65C02 relit l'adresse où il se trouvait ; le firmware prenait cette lecture
pour l'arrivée dans le jeu, retirait l'amorce avant qu'elle serve, et TANBUG redémarrait. Vérifié sur la carte avant
correction : chargement pendant que le 6502 boucle en `$1F00`, 12 réussites sur 12 ; depuis TANBUG au repos, 3 échecs
sur 6. Les « ✅ » d'`OTHELLO.M65` notés en v0.31.3 et v0.31.5 relevaient donc du hasard. La co-simulation ne le
voyait pas, le 65C02 de Phosphoneo n'émettant pas ces lectures : `mt_cosim --reset-lecture FE05` les ajoute et
reproduit l'écran de la carte. Correction : l'adresse de reprise n'est guettée qu'après le `JMP` de l'amorce.
La v0.32.1 a ensuite été flashée (ci-dessous).

## Essais sur la carte du 2026-12-01 (v0.32.1, sonde distante)

Flashée et vérifiée (50,0 s) après sauvegarde des 2 Mio (deux lectures identiques).

| Essai | Résultat |
|---|---|
| RAM `$0000-$1FFF` après démarrage, comparée à `mt_host --tanex` | ✅ 0 octet différent |
| Vitesse au repos, 5 × 5 s | ✅ 748,7 à 750,9 kHz |
| Vitesse pendant la lecture d'une bande, 5 × 10 s (`tape.play_cycles`) | ✅ **749,6 à 750,3 kHz** (631 en v0.31.5) |
| Profil du cœur 0 pendant la lecture | `run_cycles` 44,8 %, `sleep_us` 26,7 %, `tp_tick` 11,8 %, USB environ 10 % |
| Othello et Lunar Lander intégrés, après F12, depuis TANBUG au repos | ✅ 12 sur 12 chacun |
| Les mêmes, l'un après l'autre sans F12 | ✅ 10 sur 10 |
| `OTHELLO.M65` de la clé, après F12 | ✅ 6 sur 6 (plus 1) |
| `SPACE.WAV` à demi-vitesse, `F,SPACE`, `G400` | ✅ 2 129 octets identiques en ≈ 3 min 10 |
| `SPACE.TAP`, 5 `.HEX` | ✅ chargés et lancés |
| BASIC : somme des 14 336 octets de la ROM TANEX par `PEEK`, 3 passes (≈ 95 s chacune) | ✅ 1 838 522, valeur calculée sur le PC |
| Clé USB, vidéo | compteurs à 0, 0 ligne rouge, 46,3 µs au plus |

La série F12 de 40 essais n'a pas été rejouée (0 échec en v0.32.0). Non vérifiés : son à l'oreille, image HDMI,
clavier USB physique, variante Colour VDU, TANDOS, réseau, enregistrement sur cassette.

## Enregistrement sur cassette sur la carte du 2026-12-01 (v0.32.1) : plantage USB

Premier essai de l'enregistrement sur la carte. 1 024 puis 256 octets aléatoires posés en `$0400` par la sonde,
sauvegardés par la commande `D` d'XBUG pendant un enregistrement du menu F1.

| Essai | Résultat |
|---|---|
| Enregistrement rapide (`D400,7FF,ESSAI`), `K7_001.WAV` | ✅ fermé sans erreur |
| Relecture de `K7_001.WAV` par `F,ESSAI` | ✅ 1 024 octets identiques |
| Vitesse du 6502 pendant cet enregistrement | ❌ 329 kHz en moyenne (21,9 s émulées en 50 s) |
| Enregistrement CUTS (`D400,4FF,LENT`), `K7_002.WAV` | ❌ **carte figée** |
| Pile du cœur 0 après ces écritures | jamais sortie de ses 2 Ko |

**Relevé sur la carte figée** (avant tout reset) : cœur 0 arrêté sur
`panic("buf_ctrl @ 0x50100080 already available")`, dans l'interruption USB (`epx_switch_ep`) ; compteurs
`msc_io_errors` 4, `msc_recoveries` 3, erreurs de séquence 0 ; le point de terminaison EPX portait encore un tampon
de sortie de 31 octets armé (`0xd41f`), la taille d'un paquet de commande SCSI.

**Cause lue dans le code** : un transfert de la clé n'a pas abouti dans le délai d'une seconde de `msc_app.c`
(socle). La reprise appelle `tuh_msc_abort`, qui compte sur `hcd_edpt_abort_xfer` ; dans TinyUSB 0.21.0, cette
fonction **n'est pas implémentée** pour le RP2040 (`hcd_rp2040.c`, elle renvoie `false`). La couche supérieure
libère quand même le point de terminaison, le matériel reste armé, et le transfert suivant provoque le `panic()`.
**Je ne sais pas pourquoi la clé n'a pas répondu** (clé occupée à écrire, ou autre chose).

D'après le code, tout transfert de la clé dépassant ce délai suivrait le même chemin (lecture, disquette TANDOS,
`MICROTAN.CFG`) ; observé seulement pendant un enregistrement. Corrigé en v0.33.0 (ci-dessous).

**Lenteur** : chaque écriture de 4 Ko est suivie d'un `f_sync` (`NEO_FATFS_SYNC_DELAY_MS` à 0), dans le lot de
cycles du 6502. Compteurs depuis le démarrage (`neo_fatfs_stats`, plantage compris) : 381 écritures, 40 ms en
moyenne ; 381 synchronisations, 98 ms en moyenne, 3,4 s au plus.

**Après `reset run` par la sonde** : clé montée, `MICROTAN.CFG` intact, `SPACE.TAP`, 5 `.HEX`, `OTHELLO.M65` et
`K7_001.WAV` relus correctement, compteurs à 0. `K7_001.WAV` et `K7_002.WAV` (incomplet) restent sur la clé ; son
système de fichiers n'a pas pu être contrôlé à distance. La carte est laissée en v0.32.1, sur TANBUG.

## Corrections de la v0.33.0 (essais sur PC ; essais sur la carte plus bas)

- **Clé muette après un abandon : courant du port coupé** (v0.35.0, socle `socle-2026-11-11-32`) : si la requête Bulk-Only Reset de la reprise ne reçoit pas de réponse, `msc_app.c` coupe puis rétablit le courant du port du hub (0,5 s) ; la clé se réénumère comme à un débranchement. Inutile pour une clé sans hub ou sur un hub sans commutation par port. **Non essayé sur la carte** (compteur `msc_port_cycles`).

- **Délai d'abandon USB à 5 s** (v0.34.0, socle `socle-2026-11-11-31`) : `MSC_IO_TIMEOUT_US` est redéfinissable ; Tangerine le porte de 1 s à 5 s (`pico/CMakeLists.txt`) pour éviter l'abandon quand la clé est seulement lente, car un abandon la rend muette jusqu'au redémarrage. **Non essayé sur la carte.**

- **Clé muette** (socle `socle-2026-11-11-30`) : `tinyusb-data-seq.sh` écrit `hcd_edpt_abort_xfer` pour les points
  de terminaison de contrôle et en bloc (pas ceux d'interruption) ; `msc_app.c` abandonne la commande dès que le
  délai expire, y compris au dernier essai, et abandonne aussi un transfert de contrôle de la reprise. Le socle
  l'essaie avec le vrai pilote face à un contrôleur USB simulé : sans le correctif, le `panic()` constaté sur la
  carte apparaît ; avec, la reprise aboutit ; 7 fautes volontaires détectées. Un contrôleur simulé ne reproduit pas
  tout le matériel : **seule la carte peut confirmer**.
- **Lenteur** : `f_sync` différé et écritures hors du lot de cycles (ci-dessus). La vitesse pendant un
  enregistrement a été mesurée sur la carte : 741 à 744 kHz (voir plus bas). Pendant une écriture, le 65C02
  attend toujours ; un retard de moins de 100 ms est ensuite rattrapé.
- **Autre voie, non retenue ici** : un TinyUSB plus récent (`3174e76`, tinyusb #4166 et #4177, utilisé par
  Neo6502TeleStrat) écrit lui-même cet abandon. Il réussit le même essai ; le correctif du socle laisse alors sa
  fonction en place. Tangerine reste sur la 0.21.0 publiée.

## Essais sur la carte du 2026-12-01 (v0.33.0, sonde distante)

Sauvegarde préalable de la flash (deux lectures identiques, contenait la v0.32.1) :
`~/neo-carte/sauvegarde-flash-carte-avant-tangerine-v0.33.0-20261201-1143.bin`, SHA-1
`a2d534b7cdff811152b1d24d98ff21410106b986`. `microtan.uf2` v0.33.0 : SHA-1 `dc8c9e81937dc12866aaa10ad3d3c8fac99c4291`.

| Essai | Résultat |
|---|---|
| RAM `$0000-$1FFF` après démarrage, comparée à `mt_host --tanex` | ✅ 0 octet différent |
| Vitesse au repos, 5 × 5 s | ✅ 745,6 à 750,1 kHz |
| Cassette de 1980 (`SPACE.WAV`, demi-vitesse), `.TAP`, 5 `.HEX`, `OTHELLO.M65` | ✅ chargés, 2 129 octets identiques |
| Enregistrements (XBUG `D`) : 5 en vitesse rapide (1 Ko ×4, 4 Ko), 3 en CUTS (256 octets) | ✅ fermés sans erreur, relus à l'identique |
| Vitesse du 6502 pendant l'écriture | ✅ **741,1 à 744 kHz** (329 en v0.32.1) |
| Écritures FatFs, plus longue depuis le démarrage | 733 ms (14 ms en moyenne sur une série) |
| Pile du cœur 0, après ces écritures | ✅ jamais sortie de ses 2 Ko |
| Erreurs USB, lignes rouges | ✅ aucune |
| Ouverture d'un enregistrement (10 fichiers `K7_nnn.WAV` déjà sur la clé) | ⚠️ 4,4 s (le 6502 attend) ; cause non cherchée |
| Délais d'échange de la clé forcés très courts (firmware d'essai, **lectures** seulement) | ✅ plus de plantage : 15 échanges abandonnés et 10 reprises, les deux cœurs tournent |
| La clé est-elle relisible ensuite, au délai normal ? | ❌ **non**, jusqu'au redémarrage de la carte |

**Clé illisible après un abandon : étudiée le 2026-12-02 (v0.33.0, firmwares d'essai à délai réglable par SWD).**

| Essai | Résultat |
|---|---|
| Requêtes de la reprise une à une sur une clé saine, sans abandon (réinitialisation Bulk-Only, CLEAR_FEATURE IN et OUT, reprise complète) | ✅ chacune réussit en 3 à 11 ms, la clé reste lisible |
| Délai d'échange forcé à 20, 100, 250, 400, 600, 900 µs, correctif du socle | ❌ clé bloquée dans les 6 cas (série arrêtée par sa limite de temps) |
| Même essai à 20, 400, 1 300 µs avec l'abandon de TinyUSB `3174e76` (amont) | ❌ clé bloquée dans les 3 cas : **même résultat** |
| `GET_STATUS` pendant le blocage : hub, modem, deux périphériques HID | ✅ répondent en 5 ms ; lecture du descripteur du hub réussie |
| `GET_STATUS` à la clé pendant le blocage | ❌ aucune réponse après 1 s |
| Redémarrage de la carte (réinitialisation du bus) | ✅ clé de nouveau lisible, sans débranchement (5 fois) |

**Conclusion** : le pilote et le bus sont sains ; **c'est la clé qui cesse de répondre** (même sur son point de
terminaison de contrôle) dès qu'un transfert a été abandonné, quelle que soit l'implémentation de l'abandon. Les
instantanés à cœurs suspendus montraient déjà le bon appareil, le bon point de terminaison et les bons tampons.
**Je ne sais pas pourquoi cette clé se bloque** (firmware de la clé ? paquet tronqué par l'arrêt de la transaction ?).
Non essayé : un dépassement réel d'une seconde (je ne sais pas en provoquer un), une autre clé. À noter : lors du
plantage d'origine (v0.32.1), le premier dépassement de délai est survenu **sans abandon préalable** : la clé a
d'elle-même cessé de répondre plus d'une seconde pendant l'écriture, ce qui laisse penser qu'elle était lente
(entretien interne de sa mémoire flash) et qu'un délai plus long aurait pu éviter l'abandon.

**Remèdes possibles, non faits** (touchent le socle, partagé avec d'autres projets) : (1) un délai d'échange plus
long, au moins pour les écritures, de façon à abandonner moins souvent ; (2) en dernier recours de la reprise,
réinitialiser ou couper le courant du port du hub (`hub_port_reset`/alimentation du port, nouvelle énumération,
remontage de FatFs, fichiers ouverts perdus) : invasif, et dépend du hub ; (3) essayer une autre clé.

**Après la série** : firmware v0.33.0 reflashé et vérifié (`SPACE.TAP` conforme, compteurs à 0). Onze fichiers
`K7_001.WAV` à `K7_011.WAV` (environ 24 Mo, dont `K7_010.WAV` de 9,4 Mo laissé ouvert par erreur d'un script puis
refermé) restent sur la clé, le menu ne permettant pas de les supprimer ; `K7_002.WAV` est l'enregistrement
interrompu par le plantage de la v0.32.1. Le système de fichiers de la clé n'a pas pu être contrôlé à distance.

## Tester sans carte (`make test-cosim`)

`build/mt_cosim` exécute `microtan.elf` sur libemul (émulateur RP2040, `~/loci/emul`) face au 65C02 de
Phosphoneo (`cosim_bb.c`). Environ 190 pas ARM par cycle 6502, soit ≈ 70 000 cycles/s.

| Test | Résultat |
|---|---|
| RAM `$0000-$1FFF` après 1,5 M cycles (TANEX) | identique à `mt_host --tanex` (et donc à MAME) |
| Bannière | `TANBUG` |
| UART | message de démarrage |
| Clavier `MFC00` | `MFC00,4C,` |
| Othello avec `--reset-lecture FE05` (relecture du W65C02 au reset) | le jeu s'affiche, pas de redémarrage de TANBUG |
| Coût au repos, variantes de base et Colour VDU | au plus 300 cycles estimés par cycle 6502, aucune instruction en flash |
| Coût pendant une bande simulée (variables du firmware écrites par `--poke`) | au plus 380 cycles, moins d'une instruction en flash par cycle |

Non couvert par la co-simulation : DVI (core1 non lancé), USB réel, temps réel du bit-bang.
