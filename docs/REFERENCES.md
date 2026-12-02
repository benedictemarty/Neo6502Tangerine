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

## Site de Geoff MacDonald (geoff.org.uk/microtan)

Récupéré par `scripts/fetch_references.sh` dans `references/geoff-site/` (non versionné) :
- `MicrotanFull.zip` : ancien émulateur Windows v1.1 (2000, freeware) : `Microtan.ROM` (16 Ko, **identique
  à notre `microtan_original.rom`**, SHA1 `3ee0755d…`), `CharSet.ROM` (= `charset.rom`), 13 jeux `.m65`,
  `ReadMe.txt` (formats `.M65`, `.DMP`, `.TAP`, `.HEX`). Machine émulée : 6502 à 0,75/1,5/3 MHz, 44 Ko,
  XBUG, BASIC, 2 × AY8910, son Space Invasion.
- `GamePack1.zip`, `GamePack2.zip` : les mêmes jeux.
- `TANDOSManual.pdf`, `TANDOSManualAppA.pdf` : manuel TANDOS(-R) et annexe.
- `microtan_users_manual.pdf` : manuel utilisateur (scanné, corrigé par Neal Crook).
- `Tansoft_Gazette.pdf` : Tansoft Gazette n° 1 (oct./nov. 1981), scan sans texte : routine cassette
  appelant XBUG (p. 16), carte haute résolution, logiciels.
- En ligne : manuels TANEX, XBUG, BASIC (OCR de Fabrice Frances, sans les schémas), carte mémoire,
  variables système, sous-programmes du moniteur ; schémas Colour VDU, Mousepacket, RTC ETI.

### Comparaison des `.m65` du projet et de TOSEC (2026-12-02)

Les 13 jeux TOSEC (`references/oriclib-microtan/…/Games - [M65]`) ont tous la taille 8 263 octets (format `.DMP`). Onze sont identiques aux `.m65` de `references/microtan65/programs`. Trois cas :

- **Space Invasion** (`invaders.m65` du projet) : 5 octets de différence, tous l'opérande bas d'une instruction sur le port son : `$BC04` (TOSEC, adresse d'origine) contre `$BC80` (microtan65 actuel). Rien d'autre ne change ; voir `docs/MATERIEL.md`.
- **Astro Fighter** : 1 octet, en `$15B2` : `LDA #$FF` (TOSEC) contre `LDA #$00` (projet) avant `STA $BFC3` (registre de direction du port A de la VIA n° 1). Ce code n'est pas exécuté dans les 9 millions de premiers cycles (RAM identique hors cet octet). **Je ne sais pas quelle valeur est la bonne.**
- **« Adventure 7.1 [a] » de TOSEC = `gobbler.m65`** (même SHA-1 `a1a51a85…`) : l'« Adventure 7.1 » non marqué (`adventure.m65`) affiche bien le titre de l'aventure ; le fichier `[a]` affiche l'écran de Gobbler. C'est donc l'étiquette TOSEC qui est mauvaise, pas `gobbler.m65`.

### Formats de fichiers (ReadMe de l'émulateur v1.1)

| Format | Contenu |
|---|---|
| `.M65` | version (2), taille RAM (2), RAM, 6522 n° 1 `$BFC0` (16), 6522 n° 2 `$BFE0` (16), E/S `$BFF0` (16), son Invaders `$BC04` (1), chunky on/off (1), 2 × 16 registres AY8910, 64 octets de bits chunky, registres CPU (PCL, PCH, P, A, X, Y, S) ; démarre seul. **Taille 8 263 octets = format `.DMP`** |
| `.DMP` | (Fabrice Frances) 8 Ko bas de RAM, 64 octets de bits chunky, 7 octets de registres ; démarre seul |
| `.TAP` | nom (8 octets), adresse de fin (2, poids fort d'abord), adresse de début (2, poids fort d'abord), données |
| `.HEX` | Intel HEX (ou « Zillion Hex ») |

## ROMs (`roms/`)

| Fichier | Taille | Contenu | Conforme MAME |
|---|---|---|---|
| `mt65/tanbug3b.k3` | 2 Ko | TANBUG V3B, extrait de `$F800–$FFFF` de `microtan.rom` | ✅ SHA1 `b37cddf9…` |
| `mt65/charset.rom` | 2 Ko | jeu de caractères | ✅ SHA1 `a3a2f741…` |
| `microtan.rom` | 16 Ko | BASIC D3 modifié + XBUG + TANBUG V3B | – |
| `mt65/tanex.rom` | 14 Ko | `$C000-$F7FF` de `microtan_original.rom` : BASIC (`basl`, `basm`, `bash`), Toolkit, XBUG — ROM TANEX de `mt_host --tanex` et du firmware | ✅ sauf XBUG (autre version) |
| `microtan_original.rom` | 16 Ko | ROM de l'émulateur Windows v1.1 de Geoff (`Microtan.ROM`) ; TANBUG non identifié (CRC `75e32d40`) ; blocs BASIC `basl`, `basm`, `bash` et `toolkit` identiques à MAME | ❌ inconnu |
| `mt65/tanbug_orig.k3` | 2 Ko | moniteur extrait de `$F800–$FFFF` de `microtan_original.rom` ; fonctionne sur la carte seule | ✅ TANBUG V2.3 « patched » : `tanbug_2.rom` (`$F800`, CRC `7e215313`) + `tanbug.rom` (`$FC00`, CRC `c8221d9e`) du BIOS `tanbug23p` de MAME |
| `tandos.rom` | 4 Ko | contrôleur TANDOS | – |
| `saa5050.chr` | 2240 o | police SAA5050 (Colour VDU) | – |

`Tanbug1.rom` (archive `FrancesMicrotan65.zip` d'oriclib, 1 Ko, SHA-1 `a21e509eae3d7e39f383bda45c3575f7a1086b75`), **identifiée en partie, non ajoutée au dépôt** (2026-12-02) :
moniteur pour `$FC00-$FFFF` (vecteurs NMI `$0007`, RESET `$FC00`, IRQ `$0004`, comme `tanbug_orig.k3`). Placée dans les 1 Ko hauts d'une ROM de 2 Ko, `mt_host` démarre dessus : bannière « TANBUG », invite `.`, commande `MFC00` → `A2`. Aucune empreinte de `microtan.cpp` (MAME) ne lui correspond ; elle diffère de 134 octets sur 1 024 de la moitié `$FC00` de `tanbug_orig.k3` (TANBUG V2.3 patched), donc une version voisine, **dont je ne sais pas le numéro**. La licence de l'archive n'est pas connue : décision d'ajout laissée à bmarty.

Non disponibles : TANBUG V2.3, V2.3 patchée, V3.1, TUGBUG V1.1 (non téléchargés : statut juridique douteux).

L'adresse de chargement `$C000–$FFFF` de `microtan.rom` est déduite (16 Ko, moniteur en fin), non documentée.
