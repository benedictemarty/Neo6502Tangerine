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
| `--tanex F` | ajoute TANEX avec la ROM `F` (14 Ko, `roms/mt65/tanex.rom`) ; RAM portée à 8 Ko |
| `--load F` | instantané `.dmp`/`.m65` appliqué au cycle 0 à la place du reset (voir plus bas) |
| `--no-keyboard` | pas de clavier : `$BFF3` lit `$7F` (connecteur vide de MAME) |
| `--sound` | carte son Bulldog (2 × AY-3-8910 en `$BC00-$BC03`) |
| `--colour-vdu` | Colour VDU de Mousepacket (`$A000-$A7FF`, MC6845 en `$A7F0`/`$A7F1`) : TANBUG V3B y affiche « TANBUG V3B » en 64 colonnes |
| `--tape-in F` | cassette : WAV PCM 8/16 bits lu sur CB2 de la VIA n° 1 (exige `--tanex`) ; voir docs/CASSETTE.md |
| `--tap F` | cassette rapide : `.TAP` (format de Geoff MacDonald) chargé directement en RAM, sans lancement ; `tools/wav2tap.py` en fabrique à partir d'un WAV d'XBUG |
| `--hex F` | listing `.HEX` annoté (blocs entre accolades, pas de l'Intel HEX) chargé en RAM, sans lancement ; voir docs/CASSETTE.md |
| `--tape-at C` | départ de la bande au cycle `C` (défaut 0) |
| `--tape-speed N` | lecture de la bande à N % : 100 (défaut) ou 50, pour une cassette enregistrée par un Microtan à 1,5 MHz (docs/CASSETTE.md) |
| `--tape-out F` | enregistre la sortie cassette (PB7) en WAV 16 bits 44 100 Hz (`D<début>,<fin>,<nom>` d'XBUG) |
| `--tandos F` | carte TANDOS avec la ROM `F` (4 Ko, défaut `roms/tandos.rom` si `--disk` seul) ; exige TANBUG V3B pour être vue |
| `--disk U[/S]:F` | image `.img` dans l'unité TANDOS `U` (0-7 = lecteur × 2 + face), `S` = 9 ou 10 secteurs par piste (défaut : d'après la taille) ; lue et écrite **en flux** (écritures immédiates, comme sur la carte) ; `F` = `net:/NOM` : fichier du serveur TNFS |
| `--disk-ro U[/S]:F` | même chose en lecture seule (TANDOS répond « RO Disc ? ») |
| `--net HÔTE[:PORT]` | monte un serveur TNFS (UDP, port 16384 par défaut) en volume `net:` (`neo_tnfs.h` du socle) |
| `--vdu-text F` | texte de la Colour VDU (R6 rangées de R1 caractères depuis R12-R13) |
| `--screenshot-vdu F` | écran de la Colour VDU en PPM 768 × 500, 8 couleurs (rendu SAA5050, `src/teletext.c`) |
| `--wav F` | sortie de la carte son en WAV (22 050 Hz, 8 bits, mono) ; implique `--sound` |
| `--io-log F` | journal des accès `$BF00-$BFFF` (cycle, R/W, adresse, valeur) ; même format que `tests/mame/io_log.lua` (`MT_IOLOG`, `MT_IOLOG_END`) pour chercher la première divergence avec MAME |
| `--ay-log F` | journal des écritures `$BC00-$BC03` (cycle, adresse, valeur) |
| `--load-boot F` | instantané démarré comme sur la carte : reset puis amorce en `$BF00` ; mêmes écrans que `--load` (14 jeux, 29 cycles plus tard) |
| `--cycles N` | durée en cycles (750 000 = 1 s) |
| `--type-at C:TEXTE` | frappe à partir du cycle C ; `\n` = RETURN ; une touche après acquittement du clavier et 20 000 cycles ; répétable (8 au plus) |
| `--screen-text F` | écran 32×16 en texte (`.` non imprimable, `#` chunky) |
| `--screenshot F` | écran en PGM 256×256 |
| `--trace F` | une ligne par instruction : PC, registres, cycles |
| `--dump-ram F` | 64 Ko vus par le CPU, sans effet de bord |

## TANDOS

```bash
cp references/microtan65/disks/tandos_master.img maitre.img
./build/mt_host --rom roms/mt65/tanbug3b.k3 --tanex roms/mt65/tanex.rom --colour-vdu \
    --tandos roms/tandos.rom --disk 0:maitre.img --cycles 8000000 --type-at '2000000:DIR\n' --vdu-text dir.txt
```

Disquette neuve : `head -c 184320 /dev/zero > neuve.img`, puis `--disk 1/9:neuve.img` et
`FORMAT 1:`, RETURN, `INIT 1:`, RETURN, nom (voir `tests/test_host.sh`). FORMAT dure ~60 M cycles.

Fichiers par neo_storage (socle), comme sur la carte : volume 0 = dossier du PC (à la place de la clé USB),
volume 1 = serveur TNFS. Essai réseau : `make tnfsd` compile le tnfsd de référence (spectranet, MIT) sur le
port 16485 (`build/tnfsd/bin/tnfsd DOSSIER`), puis `--net 127.0.0.1:16485 --disk 0:net:/MAITRE.IMG`.
Note : DIR, FORMAT, INIT… sont des utilitaires chargés depuis la disquette système (unité 0).

## ROMs moniteur

| ROM | Carte seule | Remarque |
|---|---|---|
| `tanbug_orig.k3` | ✅ bannière « TANBUG », clavier, commandes | fin de `microtan_original.rom` : **TANBUG V2.3 « patched »** (BIOS `tanbug23p` de MAME : `tanbug_2.rom` + `tanbug.rom`, SHA1 identiques) |
| `tanbug3b.k3` | ❌ pas d'affichage des caractères | lit la largeur de ligne de la Colour VDU en `$A640` ; sans carte, lit `$FF`. microtan65 contourne par un correctif ad hoc, MAME non |

Exemple : `MFC00` affiche `MFC00,4C,` (octet de la ROM en `$FC00`).

## BASIC (TANEX)

```bash
./build/mt_host --tanex roms/mt65/tanex.rom --cycles 20000000 --type-at '1500000:GE2ED\n' \
    --type-at '3000000:\n' --type-at '4500000:\n' --type-at '12000000:PRINT 6*7\n' --screen-text ecran.txt
```

`GE2ED` lance le BASIC Microsoft (« (C) 1980 MICROSOFT ») ; `MEMORY SIZE?` et `TERMINAL WIDTH?` acceptent
RETURN ; `PRINT 6*7` affiche ` 42`. Le test de mémoire du BASIC prend plusieurs millions de cycles : espacer
les frappes.

## Jeux (`.dmp`, `.m65`)

```bash
./build/mt_host --tanex roms/mt65/tanex.rom --load references/microtan65/programs/invaders.m65 \
    --cycles 3000000 --screenshot invaders.pgm
```

Chargement comme MAME (`microtan_m.cpp`, `snapshot_copy`) : octets écrits par le bus, puis registres du
6502. Conventions de MAME reprises pour la comparaison : instantané appliqué au cycle 0 sans séquence de
reset ; premier opcode lu sans cycle (`m6502_device::state_import`) ; bits B et E de P forcés à 1.
Écart volontaire : MAME ne saute que 4 des 16 octets d'E/S `$BFF0-$BFFF` d'un vrai `.M65` (les champs
suivants sont décalés de 12) ; nous suivons le format documenté (16), comme l'émulateur de Geoff.
Les `.DMP` (8 263 octets) ne sont pas concernés.

Les 14 jeux `.dmp` de microtan65 se chargent et s'affichent (`make test-host`) ; `blibble.m65` demande
de la RAM jusqu'à `$AFFF` : `--tanex --tanram` (TANRAM, depuis v0.22.0).

## Sanitizers (`make test-sanitize`)

`mt_host` est recompilé avec AddressSanitizer et UndefinedBehaviorSanitizer (`build/mt_host_san`) et rejoue les scénarios de `test_host.sh` et `test_golden_mame.sh` (variable `MT_HOST`). Toute erreur interrompt le programme et fait échouer le test. Aucune erreur détectée en v0.35.1.

## Comparaison avec MAME (`make test-golden`)

`tests/test_golden_mame.sh` lance MAME 0.277 (`mt65`, carte seule : `-keyboard "" -tanbus:tanex ""
-tanbus:0 "" -tanbus:2 ""`) et `mt_host` pendant 1 500 000 cycles, puis compare `$0000-$03FF`
octet par octet. `tests/mame/dump_ram.lua` met la RAM vidéo à zéro avant la première instruction
(MAME la remplit au hasard). Résultat : identique pour les deux ROMs.

Avec TANEX (`-tanbus:0 "" -tanbus:2 ""`, TANEX gardée) : `tanex.rom` découpée sous les noms de MAME
(`basl.j2`, `basm.h2`, `bash.d3`, `toolkit.e2`, `xbug.g2` ; notre XBUG n'a pas l'empreinte de MAME,
simple avertissement), ROMs optionnelles remplacées par des zéros ; RAM `$0000-$1FFF` identique.

MAME tourne sans clavier (`-keyboard ""`) : `$BFF3` y lit `$7F`, d'où `--no-keyboard` côté `mt_host`.
Pour les jeux, RAM `$0000-$1FFF` comparée **au cycle exact** où MAME l'a lue (fin de la première trame
après 2 s, 1 512 576 cycles, instant écrit par `tests/mame/dump_ram.lua`).

| Jeux `.dmp` | Résultat |
|---|---|
| adventure, astrofighter, gobbler, hellsbells, invaders, llander, mooncresta, moonrescue, othello, slotmachine, spacerocks | **identiques** à MAME |
| hangman (2 octets) | écart expliqué : 267 `JMP (ind)` en 2 s, 6 cycles sur le W65C02 (carte, Phosphoneo) et 5 sur le 6502 NMOS de MAME |
| berzerk (52 octets), defender (15 octets) | **artefact de MAME** (expliqué le 2026-10-02) : la période de 750 kHz n'est pas entière en attosecondes ; après 750 000 cycles tronqués, le 6502 de MAME est légèrement avant la seconde 1, et `attotime_to_clocks` compte alors un cycle de moins pour les timers libres de la VIA, lus une unité trop haut (defender : 1re lecture de T2 après 1 s, cycle 764 771, `$9D` contre `$9C` pour un décompte régulier ; berzerk : T2 et T1 au cycle 963 846). Timing du processeur identique (journaux `--io-log` / `tests/mame/io_log.lua`). Les deux jeux sont **identiques à MAME à 0,9 s** (vérifié dans le golden). |
| son de berzerk | écart connu depuis v0.19.0 : fin d'un monostable de T1 comme le matériel dans la VIA unique, comme FFFF dans MAME |

Ce qui a rendu mooncresta et spacerocks identiques : `$BFF3` = `$7F` sans clavier, ordre accès puis
avance de la VIA (la lecture d'un compteur voit les cycles écoulés), conventions d'instantané ci-dessus.

Limite : MAME sans carte clavier ne permet pas de taper ; la frappe n'est vérifiée que côté `mt_host`
(le clavier `mt009` de MAME exige `ascii_v1.bin`, non disponible).
