# Neo6502Tangerine

Projet d'émulation du **Tangerine Microtan 65** pour le Neo6502.

**Téléchargement** : les firmwares prêts à flasher (standard et Colour VDU) sont publiés sur le serveur Prophet : https://prophet.3617.fr/app/tangerine . Ils embarquent les ROM TANBUG, BASIC et TANEX (propriété de leurs auteurs, licence inconnue) ; le dépôt Git, lui, n'en contient aucune.

**État (v0.35.7)** :

- **Vitesse sur la carte** (v0.32.1, 2026-12-01) : **750 kHz**, au repos comme pendant la lecture d'une cassette
  (v0.31.5 : 734 et 631 kHz ; jusqu'à v0.31.4 : 14 %).
- Corrigé en v0.32.1 et vérifié sur la carte : Othello et Lunar Lander démarrent à coup sûr (40 chargements sur 40 ;
  avant, TANBUG redémarrait souvent à la place du jeu).
- **Essayé sur la carte Olimex Neo6502** : le vrai W65C02 exécute TANBUG, le BASIC Microsoft de TANEX et les jeux
  du menu F1, clavier USB (jusqu'à v0.9.x) ; HDMI 960 × 544, son (carte Bulldog), Colour VDU (variante
  `make firmware-vdu`) et affichage du menu F1 (v0.24.0 / v0.25.0), tous à la vitesse réduite.
  En v0.31.5 (2026-11-30, par la sonde) : clé USB (`MICROTAN.CFG` écrit et relu), `.TAP`, listings `.HEX`, jeu
  `.M65` de la clé, cassette `.wav` de 1980 à demi-vitesse, F12 (0 échec sur 40) ; fichiers rejoués en v0.32.1,
  avec une somme de la ROM calculée par le BASIC (3 passes justes).
- **Enregistrement sur cassette** (v0.33.0, essayé sur la carte le 2026-12-01) : 8 enregistrements relus à
  l'identique, 6502 à **741-744 kHz** pendant l'écriture (329 en v0.32.1), plus de plantage USB. ⚠️ Limites : après un
  échange de clé abandonné, la clé elle-même cesse de répondre jusqu'au redémarrage de la carte (provoqué par des
  délais forcés ; le reste du bus répond, cause inconnue) ; ouvrir un enregistrement prend ≈ 4,4 s ; rien n'est garanti sur la clé avant l'arrêt de
  l'enregistrement par le menu. Détail dans `docs/FIRMWARE.md`.
- **Testé sur PC ou en co-simulation, pas encore sur la carte** : disquettes TANDOS (`.img`, WD1793), serveur TNFS
  `net:` (modem Wi-Fi), page « Réseau » du menu F1.

> ⚠️ Avertissement : ce programme est un programme généré par Claude Code sous la supervision d'un être humain : il a été utilisé pour améliorer, développer, rendre compatible ou traduire ce logiciel.

## Émulateurs de référence (« golden »)

| Référence | Usage | Source |
|---|---|---|
| MAME, driver `mt65` | CPU, carte mère, vidéo de base, ROMs TANBUG (débogueur, traces, Lua). Son non émulé. | [mamedev/mame](https://github.com/mamedev/mame) – `src/mame/tangerine/microtan.cpp` |
| microtan65 (Geoff MacDonald) | Extensions : TANEX, son AY8910, Hi-res, Colour VDU, TANDOS, RTC ETI | [geo255/microtan65](https://github.com/geo255/microtan65) (aucune licence : consultation uniquement) |

Matériel du Microtan (E/S, périphériques) : [docs/MATERIEL.md](docs/MATERIEL.md).

Voir [docs/REFERENCES.md](docs/REFERENCES.md) et la décision d'architecture [docs/adr/0001-architecture-emulateur.md](docs/adr/0001-architecture-emulateur.md).

## Démarrage

```bash
make references   # clone les émulateurs de référence dans references/
make roms         # copie les ROMs dans roms/ et extrait le jeu MAME mt65
make host         # exécutable PC (exige ~/Phosphoneo, voir docs/HOST.md)
make pico-deps    # PicoDVI pour le firmware
make socle        # briques du socle Neo6502Socle à l'étiquette épinglée (son)
make tinyusb      # TinyUSB 0.21.0 du projet, corrigée (fait par make firmware)
make firmware     # build/pico/microtan.uf2 pour la carte (voir docs/FIRMWARE.md)
make test         # versions, ROMs, cœur, clavier, mise à l'échelle, mt_host, golden MAME, co-simulation du firmware
```

Démarrer TANBUG sur PC :

```bash
./build/mt_host --cycles 3000000 --type-at '1500000:MFC00\n' --screen-text ecran.txt
```

Lancer MAME sur les ROMs disponibles (TANBUG V2.3 non patché, BIOS par défaut, absent) : `tanbug3b`, ou
TANBUG V2.3 « patched » (`tanbug_orig.k3`, BIOS `tanbug23p` : ses deux moitiés de 1 Ko sous les noms de MAME,
`tanbug_2.rom` et `tanbug.rom`, comme le fait `tests/test_golden_mame.sh`) :

```bash
mame mt65 -rompath roms -bios tanbug3b
```

## Arborescence

- `src/` : code portable : cœur Microtan ([docs/CORE.md](docs/CORE.md)) et ses cartes, disquettes et cassette,
  menu F1, clavier USB → ASCII, mise à l'échelle DVI
- `pico/` : firmware RP2040 pour la carte (voir [docs/FIRMWARE.md](docs/FIRMWARE.md))
- `host/` : exécutable PC `mt_host` (voir [docs/HOST.md](docs/HOST.md))
- `scripts/` : récupération des références et extraction des ROMs
- `tests/` : tests automatisés, dont la co-simulation du firmware (`tests/cosim/`) ; les tests unitaires sont
  compilés avec AddressSanitizer et UndefinedBehaviorSanitizer (variable `SANITIZE` du Makefile)
- `tools/` : `bin2c.py` (ROMs → en-tête C), `games2c.py` (jeux → en-tête C), `carte.py` (carte par la sonde
  SWD : flasher, écran, frappe, menu, jeu, reset), `wav2tap.py` (enregistrement de cassette → `.TAP`)
- `docs/` : documentation
- `roms/` : ROMs (non versionnées, sauf `SHA1SUMS`)
- `references/` : clones des émulateurs de référence (non versionnés)

## Licence

[EUPL-1.2](LICENSE). Les ROMs (firmware Tangerine d'origine) ne sont pas distribuées ; seules leurs empreintes le sont (`roms/SHA1SUMS`).
