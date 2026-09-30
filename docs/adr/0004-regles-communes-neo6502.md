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
| 3 | `DVI_VERTICAL_REPEAT` = 2 | **1** : 256 lignes Microtan ne tiennent pas dans 480 / 2 = 240 ; mise à l'échelle 480/256 (ADR 0003) | **écart justifié** |
| 4 | `PICO_HEAP_SIZE=0x5800` | ajouté en v0.6.1 | ✅ |
| 5 | code par cycle en RAM | `run_cycles`, `mt_*`, `via_*`, rendu de ligne : `.time_critical` / `__not_in_flash_func` | ✅ |
| 6 | donnée de lecture tenue jusqu'à la descente de PHI2 ; PIO par défaut | donnée tenue (v0.6.1) ; bus en **bit-bang SIO** | ✅ / **écart** : le bit-bang permet la co-simulation par `cosim_bb` de Phosphoneo sans modification (le PIO du socle permettrait aussi `mt_tick` à chaque cycle) ; 750 kHz laisse ≈ 390 cycles RP2040 par cycle 6502 |
| 7 | TinyUSB 0.21.0, énumération 512, etc. | TinyUSB **0.21.0** (`~/neo-deps/tinyusb-0.21`, sinon celui de reload ; v0.6.2), `CFG_TUH_ENUMERATION_BUFSIZE` 512 (v0.6.1) ; clavier seul | ✅ ; pour la clé USB (TANDOS, `.TAP`) : montage hors rappels, délai par transfert, tables par emplacement |
| 8 | son : horloge fractionnaire, mélange entier | `audio.c` et `ay38910psg.h` du socle (`socle-2026-10-01-2`, `scripts/fetch_socle.sh`) ; horloge fractionnaire (`audio_pwm_rate_q8`), mélange entier des 2 AY | ✅ ; `audio_init` sur le cœur 0 (écart : son IRQ appelle `memset` en flash) |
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

La VIA `src/via6522.c` est la 4ᵉ implémentation du parc (reload, Telestrat, Vic20) : elle entre dans
l'arbitrage de la VIA unique (étape 4b), avec les tests VICE du Vic20 comme référence ; la session
reload-emulator préviendra au début de l'arbitrage.
