# ADR 0002 – Cœur 65C02 de l'exécutable PC : Phosphoneo

- Statut : accepté
- Date : 2026-09-30

## Contexte

L'exécutable PC `host/mt_host` doit faire tourner TANBUG sur un 6502 émulé branché sur le cœur
`src/microtan.c`, pour tester sans carte et comparer à MAME.

## Décision

Utiliser le cœur **WDC 65C02 de Phosphoneo** (`~/Phosphoneo/src/cpu/cpu65c02.c`), émulateur golden
du Neo6502 du même auteur :
- validé à 100 % contre l'oracle SingleStepTests 65C02, soit le même processeur (W65C02S) que la carte ;
- un accès bus par cycle, via des callbacks : chaque cycle fait avancer `mt_tick`, d'où une NMI
  retardée de `$BFF1` comptée au cycle près ;
- **lié depuis `$(PHOSPHONEO)`** (défaut `~/Phosphoneo`), pas copié : une seule source de vérité.

Écarté : `m6502.h` (Andre Weissflog, utilisé par uk101-neo6502) : correct mais pas le cœur de référence
des projets Neo6502 de l'auteur, et non validé dans cet écosystème.

## Conséquences

- `make host` exige un clone de Phosphoneo (variable `PHOSPHONEO`).
- **Licence** : Phosphoneo est sous EUPL-1.2. Le binaire `mt_host` lie ce code ; la licence du projet
  Neo6502Tangerine reste à choisir (EUPL-1.2 serait cohérente).
- Le firmware RP2040 (`pico/`) n'utilise pas ce cœur : sur carte, le 6502 est réel.
