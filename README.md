# Neo6502Tangerine

Projet d'émulation du **Tangerine Microtan 65** pour le Neo6502.

**État (v0.16.0)** : fonctionne sur la carte Olimex Neo6502 (validé jusqu'à v0.9.x) : le vrai W65C02 exécute
TANBUG, le BASIC Microsoft de TANEX et les jeux du menu F1 ; clavier USB. Depuis : son (carte Bulldog), Colour VDU
(Télétexte 64 × 25, variante `make firmware-vdu`), HDMI 960 × 544 en couleur — à essayer sur la carte. TANDOS (disquettes `.img`, WD1793), menu à
l'écran F1 (OSD) avec images sur clé USB ou serveur TNFS `net:` (modem Wi-Fi) — co-simulés, à essayer sur la carte.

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
make socle        # briques du socle reload-emulator à l'étiquette épinglée (son)
make firmware     # build/pico/microtan.uf2 pour la carte (voir docs/FIRMWARE.md)
make test         # ROMs, cœur, clavier, mise à l'échelle, mt_host, golden MAME, co-simulation du firmware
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

- `src/` : code portable : cœur Microtan ([docs/CORE.md](docs/CORE.md)), clavier USB → ASCII, mise à l'échelle DVI
- `pico/` : firmware RP2040 pour la carte (voir [docs/FIRMWARE.md](docs/FIRMWARE.md))
- `host/` : exécutable PC `mt_host` (voir [docs/HOST.md](docs/HOST.md))
- `scripts/` : récupération des références et extraction des ROMs
- `tests/` : tests automatisés, dont la co-simulation du firmware (`tests/cosim/`)
- `tools/` : `bin2c.py` (ROMs → en-tête C), `games2c.py` (jeux → en-tête C), `carte.py` (carte par la sonde
  SWD : flasher, écran, frappe, menu, jeu, reset)
- `docs/` : documentation
- `roms/` : ROMs (non versionnées, sauf `SHA1SUMS`)
- `references/` : clones des émulateurs de référence (non versionnés)

## Licence

[EUPL-1.2](LICENSE). Les ROMs (firmware Tangerine d'origine) ne sont pas distribuées ; seules leurs empreintes le sont (`roms/SHA1SUMS`).
