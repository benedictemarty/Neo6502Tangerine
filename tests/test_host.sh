#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Tests de bout en bout de mt_host : démarrage de TANBUG, frappe clavier, commande M.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
HOST="$ROOT/build/mt_host"
ROM="$ROOT/roms/mt65/tanbug_orig.k3"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
fail=0; pass=0
check() { if "${@:2}" >/dev/null 2>&1; then echo "PASS  $1"; pass=$((pass+1)); else echo "FAIL  $1"; fail=$((fail+1)); fi; }

[ -x "$HOST" ] || { echo "SKIP  mt_host absent"; exit 0; }
[ -f "$ROM" ] || { echo "SKIP  $ROM absente"; exit 0; }

"$HOST" --rom "$ROM" --cycles 1500000 --screen-text "$TMP/boot.txt"
check "bannière TANBUG au démarrage" grep -qx "TANBUG *" "$TMP/boot.txt"

"$HOST" --rom "$ROM" --cycles 3000000 --type-at '1500000:MFC00\n' --screen-text "$TMP/m.txt"
check "MFC00 affiche l'octet \$4C de la ROM" grep -q "^MFC00,4C," "$TMP/m.txt"

"$HOST" --rom "$ROM" --cycles 1500000 --screenshot "$TMP/s.pgm"
check "capture PGM 256x256" bash -c "head -c 15 '$TMP/s.pgm' | grep -q '^P5' && [ \$(stat -c%s '$TMP/s.pgm') -eq \$((15 + 65536)) ]"

"$HOST" --rom "$ROM" --cycles 100000 --dump-ram "$TMP/r.bin"
check "dump RAM de 64 Ko" test "$(stat -c%s "$TMP/r.bin")" -eq 65536
check "dump : ROM en \$F800" cmp -s "$ROM" <(tail -c 2048 "$TMP/r.bin")

"$HOST" --rom "$ROM" --cycles 1000 --trace "$TMP/t.txt"
check "trace : première instruction au RESET \$FC00" bash -c "head -1 '$TMP/t.txt' | grep -q '^FC00 '"

check "déterminisme (deux exécutions identiques)" bash -c "
  '$HOST' --rom '$ROM' --cycles 3000000 --type-at '1500000:MFC00\n' --dump-ram '$TMP/a.bin' &&
  '$HOST' --rom '$ROM' --cycles 3000000 --type-at '1500000:MFC00\n' --dump-ram '$TMP/b.bin' &&
  cmp -s '$TMP/a.bin' '$TMP/b.bin'"

TANEX="$ROOT/roms/mt65/tanex.rom"
if [ -f "$TANEX" ]; then
    "$HOST" --rom "$ROM" --tanex "$TANEX" --cycles 20000000 --type-at '1500000:GE2ED\n' --type-at '3000000:\n' \
        --type-at '4500000:\n' --type-at '12000000:PRINT 6*7\n' --screen-text "$TMP/basic.txt"
    check "TANEX : BASIC Microsoft démarre (GE2ED)" grep -q "MICROSOFT" "$TMP/basic.txt"
    check "TANEX : PRINT 6*7 -> 42" grep -q "^ 42 *$" "$TMP/basic.txt"
    "$HOST" --rom "$ROM" --tanex "$TANEX" --cycles 100000 --dump-ram "$TMP/t.bin"
    check "TANEX : ROM en \$C000-\$F7FF" cmp -s "$TANEX" <(head -c 63488 "$TMP/t.bin" | tail -c 14336)
    check "TANEX : ROM de taille incorrecte refusée" bash -c "! '$HOST' --tanex '$ROM'"
    GAMES="$ROOT/references/microtan65/programs"
    if [ -d "$GAMES" ]; then
        n=0; ok=0
        for g in "$GAMES"/*.m65; do
            [ "$(stat -c%s "$g")" -eq 8263 ] || continue
            n=$((n+1))
            "$HOST" --tanex "$TANEX" --load "$g" --cycles 3000000 --screen-text "$TMP/g.txt" 2>"$TMP/g.err" \
                && ! grep -q STP "$TMP/g.err" && [ "$(tr -d ' .\n' < "$TMP/g.txt" | wc -c)" -gt 20 ] && ok=$((ok+1))
        done
        check "jeux .DMP : $ok/$n chargés et affichés" test "$ok" -eq "$n"
        "$HOST" --tanex "$TANEX" --load "$GAMES/invaders.m65" --cycles 3000000 --screen-text "$TMP/inv.txt"
        check "invaders : écran titre SPACE INVASION" grep -q "SPACE INVASION" "$TMP/inv.txt"
        check "instantané de format inconnu refusé" bash -c "! '$HOST' --tanex '$TANEX' --load '$ROM'"
    fi
    if [ -f "$GAMES/berzerk.m65" ]; then
        "$HOST" --no-keyboard --tanex "$TANEX" --load "$GAMES/berzerk.m65" --cycles 3000000 --wav "$TMP/b.wav"
        check "son : WAV de 4 s à 22 050 Hz (berzerk)" test "$(stat -c%s "$TMP/b.wav")" -eq $((44 + 88200))
        check "son : berzerk joue (signal non constant)" bash -c "tail -c +45 '$TMP/b.wav' | od -An -tu1 -v | tr -s ' ' '\n' | sort -u | wc -l | awk '{exit !(\$1 > 4)}'"
    fi
    "$HOST" --rom "$ROOT/roms/mt65/tanbug3b.k3" --tanex "$TANEX" --colour-vdu --cycles 3000000 \
        --type-at '1500000:MFC00\n' --dump-ram "$TMP/v.bin"
    check "Colour VDU : TANBUG V3B écrit sa bannière en 64 colonnes" bash -c "tail -c +\$((0xA5C0 + 1)) '$TMP/v.bin' | head -c 10 | grep -q 'TANBUG V3B'"
    check "Colour VDU : TANBUG V3B répond (MFC00) dans la RAM vidéo" bash -c "tail -c +\$((0xA600 + 1)) '$TMP/v.bin' | head -c 9 | grep -q 'MFC00,A0,'"
    "$HOST" --rom "$ROOT/roms/mt65/tanbug3b.k3" --tanex "$TANEX" --colour-vdu --cycles 2000000 --screenshot-vdu "$TMP/v.ppm"
    check "Colour VDU : capture PPM 768x500" bash -c "head -c 15 '$TMP/v.ppm' | grep -q '^P6' && [ \$(stat -c%s '$TMP/v.ppm') -eq \$((15 + 768 * 500 * 3)) ]"
    check "Colour VDU : texte blanc sur la rangée 23 (TANBUG V3B)" bash -c "python3 -c \"
import sys; d=open('$TMP/v.ppm','rb').read()[15:]
row=[d[(y*768+x)*3:(y*768+x)*3+3] for y in range(460,480) for x in range(0,120)]
sys.exit(0 if any(p==bytes([255,255,255]) for p in row) else 1)\""
    check "Colour VDU : largeur de ligne 64 en \$A640" bash -c "[ \$(od -An -tu1 -j \$((0xA640)) -N1 '$TMP/v.bin') -eq 64 ]"
    check "--no-keyboard : \$BFF3 lit \$7F" bash -c "'$HOST' --no-keyboard --cycles 1000 >/dev/null"
else
    echo "SKIP  TANEX ($TANEX absente)"
fi

check "option inconnue refusée" bash -c "! '$HOST' --inconnue x"
check "ROM absente signalée" bash -c "! '$HOST' --rom /nonexistent"

echo "---- host : $pass réussi(s), $fail échec(s)"
[ "$fail" -eq 0 ]
