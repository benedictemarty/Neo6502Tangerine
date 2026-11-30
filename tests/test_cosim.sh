#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Co-simulation du firmware RP2040 (libemul + 65C02 de Phosphoneo) : même RAM que mt_host
# après le démarrage de TANBUG, et frappe clavier par le vrai chemin du firmware.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ELF="$ROOT/build/pico/microtan.elf"
COSIM="$ROOT/build/mt_cosim"
HOST="$ROOT/build/mt_host"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
fail=0; pass=0
check() { if "${@:2}" >/dev/null 2>&1; then echo "PASS  $1"; pass=$((pass+1)); else echo "FAIL  $1"; fail=$((fail+1)); fi; }

for f in "$ELF" "$COSIM" "$HOST"; do
    [ -e "$f" ] || { echo "SKIP  co-simulation ($f absent)"; exit 0; }
done

"$COSIM" "$ELF" 1500000 --dump-ram "$TMP/cosim.bin" --screen-text "$TMP/boot.txt" 2>"$TMP/boot.log"
# Le firmware est construit avec TANEX (option CMake MT_TANEX, par défaut).
"$HOST" --tanex "$ROOT/roms/mt65/tanex.rom" --cycles 1500000 --dump-ram "$TMP/host.bin"
check "firmware (TANEX) : RAM \$0000-\$1FFF identique à mt_host après 1,5 M cycles" cmp -s "$TMP/cosim.bin" <(head -c 8192 "$TMP/host.bin")
check "firmware : bannière TANBUG" grep -qx "TANBUG *" "$TMP/boot.txt"
check "firmware : message de démarrage sur l'UART (TANEX)" grep -q "Microtan 65 sur Neo6502 : RAM 8192 octets, 750000 Hz, TANEX" "$TMP/boot.log"

"$COSIM" "$ELF" 3000000 --type-at '1500000:MFC00\n' --screen-text "$TMP/m.txt" 2>/dev/null
check "firmware : clavier (file, IRQ GPIO25) -> MFC00,4C," grep -q "^MFC00,4C," "$TMP/m.txt"

# Menu à l'écran (OSD, F1 = code HID 3A) : le Microtan tourne derrière, le clavier va au menu. Page principale
# de la variante de base : Cassette lecture, enregistrement, vitesse, Jeux, Relire, Réinitialiser, Reprendre ;
# Bas (51) trois fois puis Entrée (28) ouvre les jeux, H lance Invaders.
"$COSIM" "$ELF" 2600000 --hid-at 1500000:3A --type-at '1600000:MFC00\n' --screen-text "$TMP/osd.txt" 2>/dev/null
check "firmware : F1 ouvre le menu, les frappes ne vont plus à TANBUG" bash -c "grep -qx 'TANBUG *' '$TMP/osd.txt' && ! grep -q 'MFC00' '$TMP/osd.txt'"
"$COSIM" "$ELF" 2800000 --hid-at 1500000:3A --hid-at 1600000:29 --type-at '1700000:MFC00\n' --screen-text "$TMP/esc.txt" 2>/dev/null
check "firmware : Échap referme le menu, TANBUG reprend sans reset (MFC00,4C,)" bash -c "grep -qx 'TANBUG *' '$TMP/esc.txt' && grep -q '^MFC00,4C,' '$TMP/esc.txt'"
if grep -q "MT_GAME_COUNT 14" "$ROOT/build/pico/mt_games.h" 2>/dev/null; then
    "$COSIM" "$ELF" 4500000 --hid-at 1500000:3A --hid-at 1520000:51 --hid-at 1540000:51 --hid-at 1560000:51 --hid-at 1580000:28 --type-at 1620000:H --screen-text "$TMP/inv.txt" 2>"$TMP/inv.log"
    check "firmware : menu > Jeux > H : jeu démarré par l'amorce (SPACE INVASION)" grep -q "SPACE INVASION" "$TMP/inv.txt"
    check "firmware : UART « jeu INVADERS »" grep -q "^jeu INVADERS" "$TMP/inv.log"
    "$COSIM" "$ELF" 3000000 --hid-at 1500000:3A --hid-at 1520000:51 --hid-at 1540000:51 --hid-at 1560000:51 --hid-at 1580000:28 --type-at 1620000:H --hid-at 2500000:45 --screen-text "$TMP/f12.txt" 2>"$TMP/f12.log"
    check "firmware : F12 après un jeu : TANBUG, écran vidé" bash -c "grep -qx 'TANBUG *' '$TMP/f12.txt' && ! grep -q 'SPACE' '$TMP/f12.txt'"
    # Sur la carte, 16 cycles de RESB bas ne suffisaient pas toujours (3 échecs sur 10), 255 oui (0 sur 20).
    check "firmware : RESET tenu au moins 1 000 cycles (jeu puis F12 : 2 impulsions)" awk '/^RESET : 2 impulsion/ { ok = $(NF-1) >= 1000 } END { exit !ok }' "$TMP/f12.log"
else
    echo "SKIP  jeux du menu (firmware construit sans les 14 jeux)"
fi

echo "---- co-simulation : $pass réussi(s), $fail échec(s)"
[ "$fail" -eq 0 ]
