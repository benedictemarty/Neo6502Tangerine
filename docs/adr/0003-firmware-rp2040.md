# ADR 0003 – Firmware RP2040 : bus bit-bang, DVI 800×480, co-simulation Phosphoneo

- Statut : accepté
- Date : 2026-09-30

## Contexte

L'ADR 0001 fixe l'architecture : le W65C02S réel exécute TANBUG, le RP2040 joue la carte Microtan.
Il reste à choisir comment servir le bus, comment afficher l'image 256×256, et comment tester sans carte.

## Décisions

1. **Bus en bit-bang GPIO sur core0** (protocole de `wdc65C02cpu.h`, zlib, utilisé par reload-emulator
   sur Neo6502), plutôt que le programme PIO du firmware Neo6502 :
   - un appel `mt_tick` par cycle : NMI retardée de `$BFF1` au cycle près, comme dans `mt_host` ;
   - protocole déjà co-simulé par Phosphoneo (`cosim_bb.c`) pour les firmwares reload BBC et Oric :
     aucune modification de Phosphoneo nécessaire ;
   - 750 kHz est lent pour le RP2040 (≈ 390 cycles système par cycle 6502 à 295,2 MHz).
2. **Cadence** : lots de 15 000 cycles (20 ms), échéances absolues (comme reload). Le 65C02 ne tourne
   donc pas à 750 kHz régulier mais par rafales ; la vitesse moyenne est exacte tant qu'un lot tient dans 20 ms.
   *Constat du 2026-11-30 (carte) : un débordement 32 bits donnait des lots de 2 115 cycles (14 %) jusqu'à v0.31.4 ;
   corrigé, le firmware de base atteint 731 kHz (98 %) à 372 MHz, cœur 0 saturé.*
3. **DVI 800×480 à 60 Hz** (horloge 295,2 MHz, 1,20 V), le mode utilisé par reload sur Olimex, via
   PicoDVI (fork vsladkov, BSD-3, `olimex_neo6502_cfg`) en monochrome (`DVI_MONOCHROME_TMDS`),
   sans répétition verticale. Image : ×3 horizontalement (768 px, marge 16), plus proche voisin
   verticalement (256 → 480 lignes : chaque ligne affichée 1 ou 2 fois). Écarté : 640×480 ×2/×1,875
   (même non-uniformité, image plus petite) ; 256 lignes ×2 ne tiennent pas dans 480.
4. **Fichier de carte propre** (`pico/boards/olimex_neo6502.h`) : UART0 sur GPIO28/29 (la carte `pico`
   par défaut mettrait l'UART sur GPIO0/1, le bus de données), flash 2 Mo en lecture 03h, diviseur 8.
5. **Co-simulation** (`tests/cosim/mt_cosim.c`) : `microtan.elf` sur libemul (`~/loci/emul`), face au
   65C02 de Phosphoneo, via `cosim_bb.c`. Le firmware exporte `state`, `diag_layout` et
   `kbd_raw_key_down` (mêmes conventions que reload) ; DVI, USB et core1 sont court-circuités (HLE).

## Révision (v0.13.0, 2026-10-01)

Pour la Colour VDU (768 × 500, 8 couleurs), le firmware passe en **960 × 544 à 60 Hz** (372 MHz, 1,30 V, mode du
Telestrat validé sur la carte et l'écran de bmarty), avec la répétition verticale 2 de PicoDVI (règle 3 commune) et
3 plans de couleur (règle 1). L'écran de base y gagne une mise à l'échelle exacte (×3, ×2) ; le budget par tampon
double (~59 µs). Le choix 800 × 480 (point 3 ci-dessus) est donc remplacé.

## Révision (v0.32.0, 2026-12-01) : coût d'un cycle

La vitesse moyenne exacte (point 2) demande qu'un lot tienne dans 20 ms avec de la marge pour l'USB. Les fonctions
du chemin de chaque cycle sont désormais développées dans la boucle du bus, avec un chemin court pour la RAM et la
ROM ; les circuits sans événement à un cycle donné ne coûtent qu'un décompte. La co-simulation estime ce coût
(`--mesure`) et un test le borne (voir docs/FIRMWARE.md, « Coût d'un cycle »). Contrepartie : `mt_machine` a ses
champs chauds avant la RAM 6502, que les outils lisent à `state + diag_layout[0]`.

## Conséquences

- Vérifié sans carte : RAM `$0000-$03FF` du firmware identique à `mt_host` (donc à MAME) après
  1,5 M cycles ; frappe `MFC00` → `4C` par le chemin clavier du firmware (file → IRQ GPIO25).
- Vérifié sur carte le 2026-09-30 (v0.7.x) : TANBUG, BASIC, clavier USB réel, image DVI 800×480 à
  295,2 MHz acceptée par l'écran de bmarty. **Non mesurés** : marges de temps du bit-bang, charge du core0.
- PicoDVI demande un correctif pour pico-sdk 2.x (`tcr` → `dbg_tcr`), appliqué par
  `scripts/fetch_pico_deps.sh` sous forme conditionnelle (`PICO_SDK_VERSION_MAJOR`) : le firmware
  compile avec le SDK 2.2.0 et avec le 1.5.1 des autres projets Neo6502 (`make firmware-sdk15`).
