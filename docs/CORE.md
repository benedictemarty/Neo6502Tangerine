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

## TANEX (`microtan.c` et VIA unique du socle, d'après MAME `tanex.cpp`, `mos6551.cpp`)

- **VIA unique du socle** (`src/chips/via6522.c` de reload, étiquette `socle-2026-10-01-20`, depuis v0.19.0 ;
  décision de bmarty) à la place de notre VIA. Validée par les tests VICE (VIC-20). Réglée comme MAME là où
  le matériel n'est pas mesuré : compteurs T1/T2 qui décomptent dès la mise sous tension et après un reset
  (`via_set_free_counters`, nécessaire à mooncresta), latch T1 à `$B5F3` à l'allumage (MAME : relevé sur un
  VIC-20) ; reset : latches, compteurs et registre à décalage gardés (fiche Rockwell) ; entrée CB2 au repos
  haut (MAME `write_cb2(1)`). Fin d'un monostable de T1 : **comme le matériel** (rechargement depuis le latch,
  mesuré par les tests VICE), MAME repart de FFFF : d'où l'écart connu du son de berzerk (golden).
  Calage des timers : VICE (période N + 2) ; le décalage d'un cycle de lecture avec MAME n'a aucun effet
  sur le golden (mesure de la session reload).
- Ordre dans `mt_host` et le firmware : l'accès est servi, puis `mt_tick` avance d'un cycle.
- Port A de la VIA n° 1 : joystick, `$FF` au repos (actif bas : bouton 1, 2, gauche, haut, droite, bas
  sur les bits 2-7).
- ACIA 6551 : statut lu `$60` (comme MAME sans périphérique série), donnée `$00`, commande et contrôle
  mémorisés ; aucune transmission.
- La VIA du socle modélise aussi le registre à décalage, le comptage d'impulsions PB6 et les poignées de main.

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

## TANDOS (`src/tandos.c`, d'après MAME `tandos.cpp`, `wd_fdc.cpp` ; WD1793 du socle)

- ROM de 4 Ko (2732) : `$B000-$B7FF` TANDOS (moitié basse), `$A800-$AFFF` DBASIC (moitié haute, A12 ignorée) ;
  1 Ko de RAM en `$B800-$BBFF` ; RAM système inhibée de `$A800` à `$BBFF`. WD1793 en `$BF90-$BF93`.
- `$BF94`/`$BF96` : écriture = contrôle (bit 0 IRQ permise, bits 2-3 lecteur, bit 4 face, bit 5 densité,
  bit 6 tête, bit 7 DRQ vers SO) ; lecture = DRQ (7), HLD (6), contrôle & `$3E`, INTRQ (0). `$BF95`, `$BF97`,
  `$BF98-$BF9F` (GPIB absent) lisent `$FF`. Reset : contrôle à 0.
- INTRQ -> IRQ si le bit 0 est mis. DRQ -> SO non câblé (SOB n'est pas relié au RP2040) : la ROM interroge
  `$BF94` bit 7. HLD comme MAME : type I selon le bit h, types II/III la lèvent, tombe après 15 tours sans
  commande (3 s) ; sans HLD, TANDOS attend ~1,1 s avant chaque commande.
- Contrôleur : `wd1793.h` + `oric_dsk.h` du socle (inchangés), horloge de 4/3 µs par cycle de 750 kHz.
- **Unités logiques 0-7 = lecteur × 2 + face** (table ROM `$B1CB`, comme geo255) ; chaque unité est une image
  `.img` brute simple face (secteurs de 256 octets numérotés depuis 1). Les deux unités d'un lecteur forment un
  disque MFM_DISK virtuel double face de 85 pistes (course de la tête), pistes synthétisées à la lecture
  (CRC compris) et rangées dans l'image à l'écriture ; unité absente : lecteur non prêt (« No drive ? »).
- Images **en flux** (`td_insert` : lecture et écriture à position, signature d'`oric_dsk` / `neo_storage`) :
  une piste lue d'un bloc (2 560 octets) ; à l'écriture, seuls les secteurs modifiés sont réécrits (copie de
  la dernière piste lue). `td_insert_mem` : image en mémoire. `src/disks.c` : images ouvertes par
  `neo_storage` (clé USB ou `net:/…`), configuration `MICROTAN.CFG`.
- Géométrie d'après la taille comme geo255 (10 secteurs, sinon 9 ; 35 à 80 pistes) ou imposée
  (`td_insert(..., sectors, ...)`) : 80 × 9 (184 320 octets) se lirait 72 × 10.
- FORMAT de TANDOS 65 v1.0 écrit des pistes **FM** de **9** secteurs (pas d'octets A1) et **81** pistes (0 à
  80) : l'analyse des pistes écrites accepte les marques FM ; le cache de piste est relu après un WRITE TRACK ;
  les pistes au-delà de l'image se lisent formatées et vides, ce qu'on y écrit est perdu. La disquette maître
  publiée a 10 secteurs par piste : le manuel TANDOS-R l'explique (« The original TANDOS laid down 9 sectors
  [...] This was subsequently increased to 10 sectors per track. TANDOS-R formats disks with 10 »).
- Validé avec TANBUG V3B + TANEX + Colour VDU : DIR de la disquette maître, REN (un octet change), FORMAT,
  INIT et DIR d'une disquette neuve (718 pages). Pas de comparaison MAME (la Colour VDU y plante).

## Instantanés (`src/snapshot.c`)

- `.DMP` (8 263 octets) et `.M65`. Le champ de taille d'un `.M65` est lu des deux façons connues : adresse
  de fin incluse (MAME, n + 1 octets) ou nombre d'octets (geo255 ; seul `.M65` long connu : `blibble.m65`,
  45 213 octets pour `$B000`) ; la taille du fichier tranche. Version ≥ 1 (geo255) : 4 plans haute
  résolution de 8 Ko à la fin, ignorés. Chargement en flux (`mt_snapshot_load_stream`, tampon de 256 octets).
- `blibble.m65` demande 44 Ko de RAM (TANEX + TANRAM) ; il a été pris pendant l'attente clavier de TANBUG
  (PC `$FE03`) : l'adresse de lancement du programme n'est pas connue.

## TANRAM (`mt_enable_tanram`, MAME `tanram.cpp`)

- 40 Ko de RAM en `$2000-$BBFF`, indépendante de TANEX (`$0400-$1FFF`) ; les cartes d'E/S (Colour VDU,
  TANDOS) restent prioritaires.

## Écarts connus avec MAME

- MAME remplit la RAM vidéo au hasard au démarrage ; le cœur la met à zéro (déterminisme).
- Clavier hexa (`$BFF2`) : colonne mémorisée, lecture de rangée non émulée.
- TANEX est comparée à MAME ; TANRAM et la carte son sont retirées de MAME pour la comparaison.
