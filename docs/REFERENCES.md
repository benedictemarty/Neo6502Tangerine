# Émulateurs et ROMs de référence

## MAME – driver `microtan.cpp`

Machines : `mt65` (1979), `micron` (1980), `spinveti` (1980), `mt6809` (1984).

BIOS de `mt65` : `tanbug23` (défaut), `tanbug23p`, `tanbug31` (TANDOS), `tanbug3b` (MPVDU), `tugbug11` (VID8082).

Formats : snapshots `.dmp` / `.m65`, quickload `.hex`. Toutes les machines sont marquées `MACHINE_NO_SOUND`.

## microtan65 (geo255)

Émulateur C/SDL2 : Microtan 65 (chunky, minuscules), TANEX (7 Ko, 2×6522, XBUG, BASIC),
son 2×AY8910 et Space Invaders, RAM 64 Ko, clavier hexa et ASCII, joystick, 4 cartes Hi-res,
Colour VDU, TANDOS, RTC ETI. Formats `.m65`, Intel HEX, images disque brutes.

Limites annoncées : clavier hexa incomplet, pas de série, Gobbler et Space Rocks non fonctionnels.
Aucun fichier de licence : ne pas en copier de code.

## ROMs (`roms/`)

| Fichier | Taille | Contenu | Conforme MAME |
|---|---|---|---|
| `mt65/tanbug3b.k3` | 2 Ko | TANBUG V3B, extrait de `$F800–$FFFF` de `microtan.rom` | ✅ SHA1 `b37cddf9…` |
| `mt65/charset.rom` | 2 Ko | jeu de caractères | ✅ SHA1 `a3a2f741…` |
| `microtan.rom` | 16 Ko | BASIC D3 modifié + XBUG + TANBUG V3B | – |
| `microtan_original.rom` | 16 Ko | version antérieure (TANBUG non identifié, CRC `75e32d40`) | ❌ inconnu |
| `mt65/tanbug_orig.k3` | 2 Ko | moniteur extrait de `$F800–$FFFF` de `microtan_original.rom` ; fonctionne sur la carte seule | ❌ inconnu (se comporte comme MAME) |
| `tandos.rom` | 4 Ko | contrôleur TANDOS | – |
| `saa5050.chr` | 2240 o | police SAA5050 (Colour VDU) | – |

Non disponibles : TANBUG V2.3, V2.3 patchée, V3.1, TUGBUG V1.1 (non téléchargés : statut juridique douteux).

L'adresse de chargement `$C000–$FFFF` de `microtan.rom` est déduite (16 Ko, moniteur en fin), non documentée.
