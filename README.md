# Neo6502Tangerine

Projet d'émulation du **Tangerine Microtan 65** pour le Neo6502.

> ⚠️ Avertissement : ce programme est un programme généré par Claude Code sous la supervision d'un être humain : il a été utilisé pour améliorer, développer, rendre compatible ou traduire ce logiciel.

## Émulateurs de référence (« golden »)

| Référence | Usage | Source |
|---|---|---|
| MAME, driver `mt65` | CPU, carte mère, vidéo de base, ROMs TANBUG (débogueur, traces, Lua). Son non émulé. | [mamedev/mame](https://github.com/mamedev/mame) – `src/mame/tangerine/microtan.cpp` |
| microtan65 (Geoff MacDonald) | Extensions : TANEX, son AY8910, Hi-res, Colour VDU, TANDOS, RTC ETI | [geo255/microtan65](https://github.com/geo255/microtan65) (aucune licence : consultation uniquement) |

Voir [docs/REFERENCES.md](docs/REFERENCES.md) et la décision d'architecture [docs/adr/0001-architecture-emulateur.md](docs/adr/0001-architecture-emulateur.md).

## Démarrage

```bash
make references   # clone les émulateurs de référence dans references/
make roms         # copie les ROMs dans roms/ et extrait le jeu MAME mt65
make test         # vérifie les ROMs et le cœur Microtan (compilateur C requis)
```

Lancer MAME sur la ROM disponible (TANBUG V2.3 par défaut absent) :

```bash
mame mt65 -rompath roms -bios tanbug3b
```

## Arborescence

- `src/` : cœur portable de la carte Microtan (voir [docs/CORE.md](docs/CORE.md))
- `scripts/` : récupération des références et extraction des ROMs
- `tests/` : tests automatisés
- `docs/` : documentation
- `roms/` : ROMs (non versionnées, sauf `SHA1SUMS`)
- `references/` : clones des émulateurs de référence (non versionnés)
