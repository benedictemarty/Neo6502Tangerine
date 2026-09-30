# mt_host – Microtan 65 sur PC

Exécutable headless : cœur 65C02 de Phosphoneo (ADR 0002) + cœur Microtan (`src/`).

```bash
make host
./build/mt_host --cycles 3000000 --type-at '1500000:MFC00\n' --screen-text ecran.txt
```

| Option | Rôle |
|---|---|
| `--rom F` | ROM moniteur 2 Ko (défaut `roms/mt65/tanbug_orig.k3`) |
| `--charset F` | jeu de caractères (défaut `roms/mt65/charset.rom`) |
| `--ram N` | RAM depuis `$0000` (défaut 1024) |
| `--cycles N` | durée en cycles (750 000 = 1 s) |
| `--type-at C:TEXTE` | frappe à partir du cycle C ; `\n` = RETURN ; une touche après acquittement et 20 000 cycles |
| `--screen-text F` | écran 32×16 en texte (`.` non imprimable, `#` chunky) |
| `--screenshot F` | écran en PGM 256×256 |
| `--trace F` | une ligne par instruction : PC, registres, cycles |
| `--dump-ram F` | 64 Ko vus par le CPU, sans effet de bord |

## ROMs moniteur

| ROM | Carte seule | Remarque |
|---|---|---|
| `tanbug_orig.k3` | ✅ bannière « TANBUG », clavier, commandes | fin de `microtan_original.rom` ; version non identifiée (CRC `75e32d40`) |
| `tanbug3b.k3` | ❌ pas d'affichage des caractères | lit la largeur de ligne de la Colour VDU en `$A640` ; sans carte, lit `$FF`. microtan65 contourne par un correctif ad hoc, MAME non |

Exemple : `MFC00` affiche `MFC00,4C,` (octet de la ROM en `$FC00`).

## Comparaison avec MAME (`make test-golden`)

`tests/test_golden_mame.sh` lance MAME 0.277 (`mt65`, carte seule : `-keyboard "" -tanbus:tanex ""
-tanbus:0 "" -tanbus:2 ""`) et `mt_host` pendant 1 500 000 cycles, puis compare `$0000-$03FF`
octet par octet. `tests/mame/dump_ram.lua` met la RAM vidéo à zéro avant la première instruction
(MAME la remplit au hasard). Résultat : identique pour les deux ROMs.

Limite : MAME sans carte clavier ne permet pas de taper ; la frappe n'est vérifiée que côté `mt_host`
(le clavier `mt009` de MAME exige `ascii_v1.bin`, non disponible).
