# ADR 0004 – Règles communes des émulateurs Neo6502 : application et écarts

- Statut : **accepté — option B** (décision de bmarty du 2026-09-30, consignée par la session reload-emulator
  dans `~/reload-emulator/docs/FUSION-ORIC-TELESTRAT.md`, section Tangerine, commit `295fd83`)
- Date : 2026-09-30
- Référence : `~/reload-emulator/docs/STRATEGIE-NEO6502.md` (session reload-emulator, 2026-09-30), section 6,
  étape 7 : « Tangerine : adopter le socle, ou appliquer les règles de la section 3 (ADR) ».

## Contexte

La session reload-emulator a signalé trois points dans `pico/`, vus dans le code (non mesurés) : impulsion
OE3 brève en lecture, pas de tas réservé, TinyUSB du SDK. Les deux premiers sont corrigés (v0.6.1) ; le
troisième est réglé en v0.6.2 (TinyUSB 0.21.0).

## État règle par règle (section 3 de la stratégie)

| # | Règle | Tangerine | |
|---|---|---|---|
| 1 | 8 couleurs en 3 plans de 1 bit | image monochrome : `tmds_encode_1bpp`, `DVI_MONOCHROME_TMDS` | ✅ (sans objet pour la couleur) |
| 2 | `dvi_init` avec verrous dédiés | `spin_lock_claim_unused(true)` ×2 | ✅ |
| 3 | `DVI_VERTICAL_REPEAT` = 2 | 2 depuis v0.13.0 (960 × 544 : 256 lignes doublées) ; 1 avant | ✅ |
| 4 | `PICO_HEAP_SIZE=0x5800` | ajouté en v0.6.1 | ✅ |
| 5 | code par cycle en RAM | `run_cycles`, `mt_*`, `via_*`, rendu de ligne : `.time_critical` / `__not_in_flash_func` | ✅ |
| 6 | donnée de lecture tenue jusqu'à la descente de PHI2 ; PIO par défaut | donnée tenue (v0.6.1) ; bus en **bit-bang SIO** | ✅ / **écart** : le bit-bang permet la co-simulation par `cosim_bb` de Phosphoneo sans modification (le PIO du socle permettrait aussi `mt_tick` à chaque cycle) ; 750 kHz laisse ≈ 390 cycles RP2040 par cycle 6502 |
| 7 | TinyUSB 0.21.0, énumération 512, etc. | TinyUSB **0.21.0** (v0.6.2), copiée dans `build/tinyusb` avec le correctif `tinyusb-data-seq.sh` du socle (v0.29.0, `scripts/fetch_tinyusb.sh`), `CFG_TUH_ENUMERATION_BUFSIZE` 512 (v0.6.1) ; clavier seul | ✅ ; pour la clé USB (TANDOS, `.TAP`) : montage hors rappels, délai par transfert, tables par emplacement |
| 8 | son : horloge fractionnaire, mélange entier | `audio.c` et `ay38910psg.h` du socle (`socle-2026-10-01-4`, `scripts/fetch_socle.sh`) ; horloge fractionnaire (`audio_pwm_rate_q8`), mélange entier des 2 AY | ✅ ; `audio_init` sur le cœur 0 (écart : son IRQ appelle `memset` en flash) |
| 9 | démarrage sans clé ; Pause → firmware Neo6502 | pas de clé ; pas de multiboot | Pause/multiboot à faire |
| 10 | sonde SWD : protocole commun | pas encore d'essai sur carte | à suivre |

## Options

- **A. Adopter le socle** (`reload-emulator/platforms/rp2040/src`, via `RELOAD_DIR`) : bus, USB, son,
  stockage, menu, multiboot partagés. Coûts : pico-sdk 1.5.1 du socle (le firmware compile déjà avec,
  `make firmware-sdk15`) ; interface système (`*_tick`, `render_line`) à respecter ; bus PIO par défaut.
  Précision de la session reload-emulator (2026-09-30) : le bus PIO du socle sert aussi chaque cycle de PHI2
  (le BBC y fait tourner VIA et interruptions au cycle), donc `mt_tick` par cycle y reste possible ; seule la
  co-simulation serait à adapter (`cosim.c` de Phosphoneo gère le PIO du firmware Neo6502, pas `cosim_bb`).
- **B. Rester autonome et appliquer les règles** : cet ADR tient la liste des écarts ; les correctifs du
  socle doivent être reportés à la main (le risque que la stratégie veut éliminer).

## Décision

**Option B, avec reprise des briques du socle.** Tangerine reste autonome : pico-sdk 2.2.0, PicoDVI et
TinyUSB 0.21.0, bus bit-bang (co-simulation Phosphoneo). Les écarts `DVI_VERTICAL_REPEAT` 1 et bus SIO
sont acceptés.

Quand une brique est nécessaire, reprendre le fichier du socle (`reload-emulator/platforms/rp2040/src`)
plutôt que d'en garder une copie modifiée, en épinglant une étiquette `socle-*` (la plus récente au
2026-09-30 : `socle-2026-09-30-5`, locale dans `~/reload-emulator`) :
- `msc_app.c` pour la clé USB (`MSC_VOLUMES`, emplacements attribués au montage) : TANDOS, `.TAP`, jeux ;
- `audio.c` pour le son (AY-3-8910) ;
- `neo_multiboot.h` pour Pause → firmware Neo6502.

VIA unique (étape 4b, v0.19.0, décision de bmarty) : notre `src/via6522.c` (4ᵉ implémentation du parc,
calée sur MAME) est remplacée par celle du socle (`src/chips/via6522.c`, validée par les tests VICE du
Vic20), réglée comme MAME là où le matériel n'est pas mesuré (compteurs en marche à l'allumage, latch
`$B5F3`) ; la fin d'un monostable suit le matériel : son de berzerk en écart connu du golden MAME.

## Révision du 2026-11-11 : le socle devient Neo6502Socle

reload-emulator a été découpé en quatre projets voisins (Neo6502Socle, Neo6502Oric, Neo6502BBC, Neo6502Apple2). Tangerine **garde l'option B**
(pico-sdk 2.2.0, PicoDVI, TinyUSB 0.21.0, bus bit-bang, co-simulation Phosphoneo) mais reprend ses briques de `~/Projets/Neo6502Socle` à
l'étiquette `socle-2026-11-11-4` (au lieu de `~/reload-emulator` à `socle-2026-10-01-23`) : `scripts/fetch_socle.sh` (`SOCLE_REPO`, `SOCLE_TAG`),
`make socle`, `PICO_SDK15_PATH`, `PICO_TINYUSB15_PATH`, `tools/core1_flash.py`. La police `bbc_teletext_font.h` a été remontée de Neo6502BBC dans le
socle à cette occasion (elle sert aux deux). `neo_net.[ch]` (montage réseau commun) remplace la copie de `net_poll` de `ui.c` (2026-11-11). Socle `socle-2026-11-11-24` (2026-11-12) : page « Réseau » du menu (`osd_netcfg.h`). Socle `socle-2026-11-11-26` : montage et recherche Wi-Fi de `neo_net` sans blocage. Socle `socle-2026-11-11-29` (2026-11-30) : `osd_lang.h` ajouté aux briques extraites (requis par la page Réseau et le sélecteur ; français par défaut) ; `neo_cdc_set_idle` (-27) et le correctif PicoDVI `picodvi-late-line` (-29) ne sont pas utilisés. Autres nouveautés du socle disponibles, mesures et écriture différée optionnelle de `neo_storage_fatfs.c`, correctifs des puces (lots L1 à L6). Socle `socle-2026-11-11-30` (2026-12-01) : `hcd_edpt_abort_xfer` écrit par `tinyusb-data-seq.sh` et abandon à l'expiration du délai dans `msc_app.c` (plantage de la carte à l'enregistrement sur cassette) ; Tangerine active l'écriture différée (`NEO_FATFS_SYNC_DELAY_MS=500`).
