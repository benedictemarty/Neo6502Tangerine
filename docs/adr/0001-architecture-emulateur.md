# ADR 0001 – Architecture de l'émulation Microtan 65 sur Neo6502

- Statut : accepté
- Date : 2026-09-30

## Contexte

Le Neo6502 (Olimex) associe un vrai **W65C02S** à un **RP2040** qui sert, via PIO,
chaque accès bus depuis un tableau de 64 Ko en RAM, et fournit vidéo HDMI/DVI, clavier USB et son.
Le firmware d'origine (paulscottrobson/neo6502-firmware) expose une API en `$FF00-$FF0F`
et un noyau en `$FC00-$FEFF`, incompatibles avec la carte mémoire du Microtan.

Carte mémoire du Microtan 65 (source : MAME `microtan.cpp`, `microtan_m.cpp`) :

| Adresse | Rôle |
|---|---|
| `$0000-$01FF` | RAM (page zéro, pile) |
| `$0200-$03FF` | RAM vidéo 32×16 ; chaque écriture mémorise aussi le bit « chunky » courant |
| `$BFF0` | lecture : active les graphismes chunky ; écriture : efface l'interruption clavier |
| `$BFF1` | écriture : NMI retardée (8 cycles) – pas à pas de TANBUG |
| `$BFF2` | écriture : colonne du clavier hexa |
| `$BFF3` | lecture : code clavier (bit 7 = drapeau d'interruption) ; écriture : désactive le chunky |
| `$F800-$FFFF` | ROM TANBUG (2 Ko) |

Horloge : 6 MHz / 8 = **750 kHz**. Vidéo : 32×16 caractères de 8×16 pixels (256×256).
Les registres `$BFF0-$BFF3` sont répétés sur `$BFF0-$BFFF` (`offset & 3`).

Précédent : **perparsek/uk101-neo6502** (MIT) transforme le Neo6502 en Compukit UK101 :
firmware RP2040 dédié (PIO repris du firmware Neo6502), table de classes par page de 256 octets,
PicoDVI 640×480, clavier USB TinyUSB, horloge réglable (`BUS_CLKDIV`, ~1 MHz par défaut),
et un cœur portable testé sur PC avec un 6502 émulé (`m6502.h`).

## Options

**A. Firmware RP2040 dédié (vrai 6502, machine Microtan simulée par le RP2040)** – retenue.
Le W65C02 exécute TANBUG sans modification ; le RP2040 décode `$0200-$03FF` et `$BFF0-$BFFF`.

**B. Programme 6502 sous le firmware Neo6502 standard.**
Rejetée : `$BFF0-$BFFF` et `$0200-$03FF` n'ont pas d'effet matériel, il faudrait patcher
TANBUG et chaque programme ; la fidélité au Microtan serait perdue.

**C. Émulateur 6502 complet sur le RP2040 (le W65C02 ne sert pas).**
Rejetée : n'exploite pas le vrai processeur, qui est l'intérêt du Neo6502.

## Décision

Option A, sur le modèle de uk101-neo6502 :

```
src/     cœur portable C : décodage bus, registres BFFx, rendu vidéo, clavier (sans dépendance Pico)
host/    exécutable PC : cœur + 6502 émulé, pour tests et comparaison avec MAME
pico/    firmware RP2040 : PIO bus, PicoDVI, TinyUSB, CMake + pico-sdk
tests/   tests unitaires du cœur + comparaison de traces avec MAME (Lua)
```

Horloge cible : 750 kHz (identique à MAME) pour la comparaison ; vitesse accrue en option.

## Conséquences

- Le cœur `src/` est testable sur PC et comparable à MAME `mt65 -bios tanbug3b` (traces, RAM vidéo).
- Le firmware Neo6502 standard est remplacé (flash UF2 ; retour possible en reflashant l'original).
- Code d'uk101-neo6502 (MIT) et PIO du firmware Neo6502 réutilisables en respectant leurs licences ;
  aucun code de geo255/microtan65 (pas de licence).

## Risques à vérifier

- ~~**IRQ/NMI**~~ **vérifié le 2026-09-30** : netlist Olimex `Neo6502_Rev_B1.net`, IRQB, RESB et NMIB
  du W65C02 (U4 broches 43, 38, 1) sont reliées à GPIO25, GPIO26 et GPIO27 du RP2040 (U2)
  via le micro-interrupteur `SWITCH1` (DSHP04TS-S, 4 positions). Ces GPIO sont partagés avec le
  connecteur UEXT (SPI1). Brochage identique dans `neo6502-firmware` (`PICO_NEO6502`) et
  `uk101-neo6502`. **Les interrupteurs correspondants doivent être fermés.**
- **Lectures à effet de bord** (`$BFF0`, `$BFF3`) : le PIO doit signaler l'adresse lue au cœur à temps.
- **Chunky** : 9ᵉ bit par cellule vidéo à stocker à côté de la RAM vidéo.
- Extensions (TANEX, son, Hi-res, TANDOS) : hors périmètre du premier incrément.

## Sources

- MAME : https://github.com/mamedev/mame/tree/master/src/mame/tangerine
- uk101-neo6502 : https://github.com/perparsek/uk101-neo6502
- Firmware Neo6502 : https://github.com/paulscottrobson/neo6502-firmware
- Carte mémoire Neo6502 : https://neo6502.com/reference/memory/
