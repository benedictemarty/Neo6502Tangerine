# Cœur portable Microtan (`src/microtan.[ch]`)

C11, sans dépendance : utilisé tel quel par l'exécutable PC (`host/`) et le firmware RP2040 (`pico/`,
où `MT_PICO` place les fonctions appelées à chaque cycle en RAM).
Le cœur ne contient **pas** de 6502 : il répond aux accès bus du processeur (réel ou émulé).

## API

| Fonction | Rôle |
|---|---|
| `mt_init(m, rom, charset, ram_size)` | ROM 2 Ko, jeu de caractères 2 Ko, RAM depuis `$0000` (bornée entre `$0400` et `$BFF0`) |
| `mt_reset(m)` | coupe le chunky, l'IRQ clavier et la NMI en attente, remet les VIA et l'ACIA à zéro ; la RAM est conservée |
| `mt_enable_tanex(m, rom)` | ajoute TANEX : ROM 14 Ko en `$C000-$F7FF`, RAM jusqu'à `$1FFF`, VIA `$BFC0`/`$BFE0`, ACIA `$BFD0` |
| `mt_read(m, addr)` | lecture CPU, avec effets de bord (`$BFF0` active le chunky) |
| `mt_peek(m, addr)` | lecture sans effet de bord (débogueur, tests) |
| `mt_write(m, addr, v)` | écriture CPU ; ROM et bus ouvert ignorés |
| `mt_key(m, ascii)` | frappe : code sur 7 bits, lève l'IRQ |
| `mt_irq(m)` | état de la ligne IRQ : clavier, VIA n° 1 et n° 2 |
| `mt_tick(m, cycles)` | avance le temps (VIA comprises) ; renvoie `true` une fois quand la NMI retardée doit partir |
| `mt_render(m, pixels)` | image 256×256, un octet (0/1) par pixel |
| `mt_render_line(m, y, bytes)` | ligne y : 32 octets, bit 7 à gauche (rendu ligne à ligne du firmware) |

## Comportement (d'après MAME `microtan_m.cpp`, `microtan_v.cpp`, `tanbus.cpp`)

| Adresse | Lecture | Écriture |
|---|---|---|
| `$BFF0` (+4n) | active le chunky, renvoie `$FF` | acquitte l'IRQ clavier |
| `$BFF1` (+4n) | `$FF` | NMI 8 cycles plus tard |
| `$BFF2` (+4n) | `$FF` | colonne du clavier hexa |
| `$BFF3` (+4n) | code clavier, bit 7 = IRQ en cours | désactive le chunky |
| bus ouvert | `$FF` | ignorée |

- Sans clavier (`kbd_absent`), `$BFF3` lit `$7F` (connecteur vide de MAME) ; avec clavier au repos, `$00`.
- Chaque écriture en RAM vidéo mémorise le mode chunky courant pour la cellule.
- Chunky : le code est découpé en 4 paires de bits (bits 0-1 en haut) ; chaque paire donne une bande
  de 4 lignes : `00` vide, `01` bloc gauche, `10` bloc droit, `11` plein.
- Codes `$80-$FF` hors chunky : générateur de caractères programmable, non émulé (vide).
- Vecteurs de TANBUG V3B : NMI → `$0007`, RESET → `$FC00`, IRQ → `$0004` (sauts en page zéro).

## TANEX (`src/via6522.c` et `microtan.c`, d'après MAME `tanex.cpp`, `6522via.cpp`, `mos6551.cpp`)

- VIA 6522 avancée à chaque cycle, synchronisation des timers de MAME : interruption N + 3 cycles après
  l'écriture du compteur, relecture = cycles restants − 3 ; roue libre avec PB7 ; T2 monocoup ;
  lignes CA1, CB1, CB2 (fronts selon le PCR) ; latches à la mise sous tension `$B5F3`/`$FFFF` (MAME) ;
  écrire l'ACR en roue libre relance T1 depuis son compteur (MAME).
- Ordre dans `mt_host` et le firmware : l'accès est servi, puis `mt_tick` avance d'un cycle.
- Port A de la VIA n° 1 : joystick, `$FF` au repos (actif bas : bouton 1, 2, gauche, haut, droite, bas
  sur les bits 2-7).
- ACIA 6551 : statut lu `$60` (comme MAME sans périphérique série), donnée `$00`, commande et contrôle
  mémorisés ; aucune transmission.
- Non modélisés : registre à décalage de la VIA, comptage d'impulsions PB6, poignées de main CA2/CB2.

## Colour VDU (`src/mpvdu.c`, d'après MAME `mpvdu.cpp`, `mc6845.cpp`)

- 2 Ko de RAM en `$A000-$A7FF`, prioritaire sur la RAM système ; MC6845 en `$A7F0` (adresse ; statut lu `$00`)
  et `$A7F1` (registre ; seuls R14-R17 se relisent), répétés modulo 2 jusqu'à `$A7FF` ; les écritures en
  `$A7Fx` vont aussi dans la RAM vidéo (comme MAME). Masques d'écriture des registres du MC6845.
- TANBUG V3B programme le MC6845 depuis sa table `$FEA6` : 64 colonnes, 25 rangées de 10 lignes (R9 = 9),
  non entrelacé, curseur clignotant ; largeur de ligne mémorisée en `$A640` (= 64).
- Pas de référence exécutable : MAME 0.277 (paquet système) plante (SIGSEGV) avec `mt65 -tanbus:1 mpvdu`,
  avec ou sans script ; microtan65 n'a pas de mode sans fenêtre.

## Télétexte (`src/teletext.c`, d'après MAME `saa5050.cpp` et `mpvdu.cpp`)

- 12 × 20 pixels par caractère, 768 × 500 ; police Bedstead (CC0, `bbc_teletext_font.h` du socle) copiée en RAM
  (le cœur 1 la lira) ; arrondi des caractères, mosaïques contiguës et séparées, maintien graphique, double
  hauteur (la rangée suivante reprend les données), clignotement (`image & $30`), fond (0x1C, 0x1D),
  dissimulation ; codes de couleur appliqués à la case suivante (set-after) ; bit 7 : couleurs inversées.
- Au-delà de MAME (qui lit 25 × 64 octets depuis 0 et n'affiche pas de curseur) : adresse de début R12-R13 et
  curseur R14-R15 du MC6845 (lignes R10-R11, modes de clignotement de R10).
- Police : Bedstead redessine le SAA5050, ce n'est pas la ROM d'origine (non disponible).

## Écarts connus avec MAME

- MAME remplit la RAM vidéo au hasard au démarrage ; le cœur la met à zéro (déterminisme).
- Clavier hexa (`$BFF2`) : colonne mémorisée, lecture de rangée non émulée.
- TANEX est comparée à MAME ; TANRAM et la carte son ne sont pas émulées (retirées de MAME pour la comparaison).
