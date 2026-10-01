# Matériel du Microtan 65 : E/S et périphériques

Sources : Wikipedia « Tangerine Microtan 65 » (consulté le 2026-09-30) ; MAME `src/mame/tangerine/*`,
`src/devices/bus/tanbus/*` ; microtan65 (geo255) `src/system.c`, `src/colour_vdu.c`.
Colonne « Projet » : ✅ émulé, – non émulé.

## Carte de base

| Élément | Détail | Projet |
|---|---|---|
| CPU | 6502 NMOS à 750 kHz (6 MHz / 8 : horloge pixel de 6 MHz, seul le 6502 à 1 MHz existait) | ✅ (W65C02S réel sur carte ; 65C02 Phosphoneo sur PC) |
| RAM | 1 Ko (`$0000-$03FF`, dont vidéo `$0200-$03FF`) | ✅ |
| ROM | moniteur TANBUG 1 Ko, puis 2 Ko (`$F800-$FFFF`) | ✅ |
| Vidéo | 32×16 texte monochrome, 64×64 en graphismes chunky ; modulateur RF ; sans scintillement (accès vidéo pendant les cycles internes du 6502) | ✅ (HDMI) |
| Clavier | ASCII (MT009) ou pavé hexa 20 touches (MT006) | ✅ ASCII via USB ; – pavé hexa |
| Registres | `$BFF0-$BFF3` (répétés jusqu'à `$BFFF`), voir [CORE.md](CORE.md) | ✅ |

TANBUG : `M` (examiner/modifier la mémoire), `L` (lister un bloc), `G` (exécuter), `R` (registres),
`S` (pas à pas), plus points d'arrêt et copie de mémoire (Wikipedia).

## Extensions Tangerine

| Carte | Contenu | Adresses (MAME) | Projet |
|---|---|---|---|
| TANEX | 7 Ko RAM ; 5 supports d'EPROM (BASIC, XBUG…) ; 2 VIA 6522 dont une pour la **cassette** (CUTS 300 bauds et ≈ 2400 bauds, voir [CASSETTE.md](CASSETTE.md)) ; UART 6551 : **liaison série** | RAM `$0400-$1FFF`, VIA `$BFC0`/`$BFE0`, ACIA `$BFD0`, ROM `$C000-$F7FF` | ✅ RAM, ROM, 2 VIA (VIA unique du socle) ; ACIA minimale (pas de série) ; ✅ cassette (WAV) |
| TANRAM | 40 Ko (32 Ko dynamique + 8 Ko statique) ; jusqu'à 48 Ko au total | `$2000-$BBFF` | ✅ (`--tanram`, `MT_TANRAM`) |
| Graphismes haute résolution | 256×256 monochrome, 8 Ko de RAM statique (aussi utilisable comme mémoire), 32 octets par ligne, bit de poids fort à gauche ; 3 cartes = couleur (une par canon) ; interrupteurs d'adresse (conseillé `$8000-$9FFF`), bloc/inhibition RAM ; modulateur propre ; TANBUG V2.3 `$FB14` écrit en mode page (Tansoft Gazette n° 1) | `$8000-$9FFF` (conseillé) | – |
| TANDOS 65 | contrôleur FD1793 (ou MB8877A), jusqu'à 4 lecteurs 35 à 80 pistes, simple ou double face ; FM simple densité IBM 3740, 9 puis 10 secteurs de 256 octets par piste (manuel TANDOS-R) ; TANFORTH sur disque | FDC `$BF90-$BF93`, carte `$BF94` | – |
| Carte mère système | 12 connecteurs d'extension ; boîtier « System Rack » noir et argent | – | – |

## Divers (Tansoft Gazette n° 1, 1981)

- TANBUG V2.3 et XBUG V5.2 annoncés ; bogues du BASIC (`GET`, `FRE`).
- TELESOUND 82 (F. Woodcock) : son vers le téléviseur, branché sur TANEX.
- Microtanic Software : Toolkit (EPROM 2716 sur TANEX : RENUMBER, APPEND, graphismes chunky…),
  assembleur 2 passes, jeux sur cassette ; « Microtan Companion » (points d'entrée BASIC et XBUG).
- Carte d'interface analogique à 6522 (Original Microsystems) pour MICROTAN/TANEX.

## Cartes d'autres fabricants (MAME, microtan65)

Son : Bulldog (2 × AY-3-8910, `$BC00-$BC03`, **émulée** depuis v0.10.0 : `src/bulldog.c`, AY du socle ; voir
[FIRMWARE.md](FIRMWARE.md)), ETI (3 PIA + 6 DAC0800). Horloges : ETI RTC
(`$BC30-$BC3F`), Microtanic RTC. Vidéo : Colour VDU Mousepacket (`$A000-$A7FF`, visée par TANBUG V3B ; **carte émulée** depuis v0.11.0 : RAM, MC6845 —
rendu SAA5050 à venir ; MAME 0.277 plante avec `mt65 -tanbus:1 mpvdu`, pas de référence exécutable),
Colour VDU Ralph Allen, Microtanic Video 80/82. Mémoire : TUG 64K, Ralph Allen 32K, cartes TUG.
Disquettes : Ralph Allen (FD1793). Graphismes : TUG Programmable Graphic Module.

## Non vérifié

- Son « Space Invasion » : `$BC04` d'après MAME (« (?) ») **et** le format `.M65` de l'émulateur v1.1 de Geoff
  (1 octet « Invaders sound (0xbc04) ») ; microtan65 (actuel) le place en `$BC80`.
- Brochage détaillé des VIA de TANEX (MAME : joystick 4 directions sur le port A du VIA n° 1).
- Prix de 1981 (Wikipedia) : 79,35 £ en kit, 90,85 £ monté.
