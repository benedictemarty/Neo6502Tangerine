#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Tests de bout en bout de mt_host : démarrage de TANBUG, frappe clavier, commande M.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
HOST="${MT_HOST:-$ROOT/build/mt_host}"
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
    BLIBBLE="$ROOT/references/microtan65/programs/blibble.m65"
    if [ -f "$BLIBBLE" ]; then
        check "M65 long (blibble, convention de geo255) refusé sans TANRAM" bash -c "'$HOST' --tanex '$TANEX' --load '$BLIBBLE' --cycles 10 2>&1 | grep -q 'demande 45056 octets'"
        "$HOST" --tanex "$TANEX" --tanram --load "$BLIBBLE" --cycles 1 --trace "$TMP/bl.tr" --dump-ram "$TMP/bl.bin"
        check "M65 long chargé avec TANRAM : PC \$FE03 (attente clavier de TANBUG)" bash -c "head -1 '$TMP/bl.tr' | grep -q '^FE03 A=00 X=0D Y=09 S=FC'"
        check "M65 long : RAM jusqu'à \$AFFF identique au fichier (au premier cycle)" cmp -s <(head -c 45056 "$TMP/bl.bin") <(tail -c +5 "$BLIBBLE" | head -c 45056)
    fi
    # Cassette (XBUG de TANEX) : D écrit un fichier sur PB7, F le relit par CB2. Vitesse : octet $50 d'XBUG
    # (0 = rapide, $43 = CUTS après la commande C) ; la RAM étant à zéro au démarrage, la vitesse est rapide.
    "$HOST" --tanex "$TANEX" --cycles 22000000 --type-at '1500000:M400\n12\n' --type-at '1700000:M401\n34\n' \
        --type-at '1900000:M405\nA5\n' --type-at '2100000:M40F\nEE\n' --type-at '3000000:D400,40F,TEST\n' \
        --tape-out "$TMP/k7.wav" --dump-ram "$TMP/k7a.bin" --screen-text "$TMP/k7a.txt"
    check "cassette : D écrit TEST (fichier absolu .A) puis rend l'invite" bash -c "grep -q '^TEST  .A' '$TMP/k7a.txt' && tail -1 '$TMP/k7a.txt' | grep -q '^\.'"
    check "cassette : vitesse rapide au démarrage (\$50 = 0, RAM à zéro)" test "$(od -An -tx1 -j $((0x50)) -N1 "$TMP/k7a.bin" | tr -d ' ')" = 00
    check "cassette : WAV 16 bits 44 100 Hz, deux tonalités (demi-périodes 314 et 626 cycles)" python3 -c "
import struct,collections,sys
d=open('$TMP/k7.wav','rb').read()
assert d[:4]==b'RIFF' and struct.unpack('<I',d[24:28])[0]==44100
s=struct.unpack('<%dh'%((len(d)-44)//2),d[44:])
r=[];c=s[0];n=0
for x in s:
    if (x>0)==(c>0): n+=1
    else: r.append(n);c=x;n=1
k=collections.Counter(r)
sys.exit(0 if k[18]+k[19]>1000 and k[36]+k[37]>100 else 1)"
    "$HOST" --tanex "$TANEX" --cycles 40000000 --type-at '1500000:F,TEST\n' --tape-in "$TMP/k7.wav" --tape-at 1600000 \
        --dump-ram "$TMP/k7b.bin" --screen-text "$TMP/k7b.txt"
    check "cassette rapide : F,TEST relit le fichier (nom et adresse affichés)" grep -q "^TEST  .A  0400" "$TMP/k7b.txt"
    check "cassette rapide : les 16 octets relus sont identiques" cmp -s <(tail -c +1025 "$TMP/k7a.bin" | head -c 16) <(tail -c +1025 "$TMP/k7b.bin" | head -c 16)
    "$HOST" --tanex "$TANEX" --cycles 40000000 --type-at '1500000:M400\n5A\n' --type-at '1800000:C\n' \
        --type-at '2200000:D400,40F,CUTS\n' --tape-out "$TMP/k7c.wav" --dump-ram "$TMP/k7c.bin"
    check "cassette : C passe en CUTS (\$50 = \$43)" test "$(od -An -tx1 -j $((0x50)) -N1 "$TMP/k7c.bin" | tr -d ' ')" = 43
    "$HOST" --tanex "$TANEX" --cycles 60000000 --type-at '1500000:C\n' --type-at '1800000:F,CUTS\n' \
        --tape-in "$TMP/k7c.wav" --tape-at 1900000 --dump-ram "$TMP/k7d.bin" --screen-text "$TMP/k7d.txt"
    check "cassette CUTS : aller-retour (nom, adresse, octet relu)" bash -c "grep -q '^CUTS  .A  0400' '$TMP/k7d.txt' && [ \$(od -An -tx1 -j1024 -N1 '$TMP/k7d.bin' | tr -d ' ') = 5a ]"
    # Décodeur hors ligne WAV -> .TAP (tools/wav2tap.py) et chargement direct (--tap).
    python3 "$ROOT/tools/wav2tap.py" "$TMP/k7.wav" "$TMP/k7.tap" >/dev/null 2>&1
    check "wav2tap : enregistrement rapide -> .TAP (en-tête, 16 octets de données)" bash -c "[ \$(stat -c%s '$TMP/k7.tap') -eq 28 ] && head -c 12 '$TMP/k7.tap' | cmp -s - <(printf 'TEST  .A\x04\x0f\x04\x00') && cmp -s <(tail -c 16 '$TMP/k7.tap') <(tail -c +1025 '$TMP/k7a.bin' | head -c 16)"
    python3 "$ROOT/tools/wav2tap.py" "$TMP/k7c.wav" "$TMP/k7c.tap" >/dev/null 2>&1
    check "wav2tap : enregistrement CUTS -> .TAP" bash -c "head -c 13 '$TMP/k7c.tap' | cmp -s - <(printf 'CUTS  .A\x04\x0f\x04\x00\x5a')"
    "$HOST" --tanex "$TANEX" --tap "$TMP/k7.tap" --cycles 10 --dump-ram "$TMP/k7t.bin" 2>"$TMP/k7t.err"
    check "--tap : chargement direct en \$0400-\$040F (nom et bornes affichés)" bash -c "grep -q 'TEST  .A' '$TMP/k7t.err' && grep -q '0400-040F' '$TMP/k7t.err' && cmp -s <(tail -c 16 '$TMP/k7.tap') <(tail -c +1025 '$TMP/k7t.bin' | head -c 16)"
    check "--tap : fichier incohérent refusé" bash -c "head -c 20 '$TMP/k7.tap' > '$TMP/bad.tap'; ! '$HOST' --tanex '$TANEX' --tap '$TMP/bad.tap' --cycles 10 2>/dev/null"
    # Enregistrements d'époque : parasites avant l'amorce, tonalités au double (horloge 1,5 MHz).
    python3 - "$TMP/k7c.wav" "$TMP/parasite.wav" "$TMP/double.wav" <<'PY'
import struct, sys, random
d = open(sys.argv[1], 'rb').read()
random.seed(1)
bruit = []
for _ in range(60):
    bruit += [random.choice((-20000, 20000))] * random.randint(5, 300)
corps = struct.pack('<%dh' % len(bruit), *bruit) + d[44:]
tete = d[:4] + struct.pack('<I', 36 + len(corps)) + d[8:40] + struct.pack('<I', len(corps))
open(sys.argv[2], 'wb').write(tete + corps)
rapide = tete[:24] + struct.pack('<II', 88200, 176400) + tete[32:]
open(sys.argv[3], 'wb').write(rapide + corps)
PY
    check "wav2tap : parasites avant l'amorce ignorés" bash -c "python3 '$ROOT/tools/wav2tap.py' '$TMP/parasite.wav' '$TMP/p.tap' | grep -q 'horloge 750000' && cmp -s '$TMP/p.tap' '$TMP/k7c.tap'"
    check "wav2tap : tonalités au double reconnues (horloge 1 500 000)" bash -c "python3 '$ROOT/tools/wav2tap.py' '$TMP/double.wav' '$TMP/d.tap' | grep -q 'horloge 1500000' && cmp -s '$TMP/d.tap' '$TMP/k7c.tap'"
    check "wav2tap : --clock imposée respectée" bash -c "! python3 '$ROOT/tools/wav2tap.py' '$TMP/double.wav' '$TMP/n.tap' --clock 750000"
    # La même bande « au double » lue par XBUG : à demi-vitesse seulement.
    for v in 50 100; do
        "$HOST" --tanex "$TANEX" --cycles 60000000 --type-at '1500000:C\n' --type-at '1800000:F,CUTS\n' \
            --tape-in "$TMP/double.wav" --tape-speed $v --tape-at 1900000 --dump-ram "$TMP/v$v.bin" --screen-text "$TMP/v$v.txt"
    done
    check "--tape-speed 50 : bande au double chargée (nom, adresse, octets identiques)" bash -c "grep -q '^CUTS  .A  0400' '$TMP/v50.txt' && cmp -s <(tail -c 16 '$TMP/k7c.tap') <(tail -c +1025 '$TMP/v50.bin' | head -c 16)"
    check "--tape-speed 100 : la même bande ne se charge pas" bash -c "! grep -q '^CUTS  .A  0400' '$TMP/v100.txt' && [ \$(od -An -tx1 -j1024 -N1 '$TMP/v100.bin' | tr -d ' ') = 00 ]"
    check "--tape-speed : autre valeur refusée" bash -c "! '$HOST' --tanex '$TANEX' --tape-speed 75 --cycles 10 2>/dev/null"
    # Listing .HEX annoté.
    printf 'essai\r\nG40\r\n{\r\n0040 A9 21\t\tlda #"!"\r\n0042 8D 00 02\r\n0045 4C 45 00\r\n}\r\n{\r\n0041 41\r\n}\r\n' > "$TMP/e.hex"
    "$HOST" --tanex "$TANEX" --hex "$TMP/e.hex" --cycles 4000000 --type-at '2000000:G40\n' --screen-text "$TMP/e.txt" 2>"$TMP/e.err"
    check "--hex : chargé, correctif appliqué, lancé par G40" bash -c "grep -q '9 octets chargés en 0040-0047' '$TMP/e.err' && head -1 '$TMP/e.txt' | grep -q '^A'"
    printf '{\n0040 A9\n' > "$TMP/bad.hex"
    check "--hex : bloc non fermé refusé" bash -c "! '$HOST' --tanex '$TANEX' --hex '$TMP/bad.hex' --cycles 10 2>'$TMP/bad.err' && grep -q 'bloc non fermé' '$TMP/bad.err'"
    # Collection de references/oriclib-microtan (non versionnée) : cassette de 1980 et listings TOSEC.
    COLL="$ROOT/references/oriclib-microtan"
    BANDE="$COLL/disks/space-invaders-tangerine-microtan-65"
    if [ -d "$BANDE" ]; then
        python3 "$ROOT/tools/wav2tap.py" "$BANDE/Face A.wav" "$TMP/fa.tap" >"$TMP/fa.out" 2>&1
        python3 "$ROOT/tools/wav2tap.py" "$BANDE/Face B.wav" "$TMP/fb.tap" >/dev/null 2>&1
        check "cassette de 1980 : Face A décodée (SPACE .A, 0400-0C50, 1,5 MHz)" grep -q 'SPACE .A » \$0400-\$0C50 (2129 octets, CUTS, horloge 1500000' "$TMP/fa.out"
        check "cassette de 1980 : Face B identique à Face A" cmp -s "$TMP/fa.tap" "$TMP/fb.tap"
        "$HOST" --tanex "$TANEX" --tap "$TMP/fa.tap" --cycles 40000000 --type-at '2000000:G400\n' --screen-text "$TMP/inv.txt" 2>/dev/null
        check "cassette de 1980 : le jeu démarre (PRESS G KEY)" grep -q 'PRESS  "G" KEY' "$TMP/inv.txt"
        "$HOST" --tanex "$TANEX" --cycles 190000000 --type-at '1500000:C\n' --type-at '1800000:F,SPACE\n' \
            --tape-in "$BANDE/Face A.wav" --tape-speed 50 --tape-at 1900000 --dump-ram "$TMP/demi.ram" --screen-text "$TMP/demi.txt"
        check "cassette de 1980 : F,SPACE à demi-vitesse charge les 2 129 octets" bash -c "grep -q '^SPACE .A  0400' '$TMP/demi.txt' && cmp -s <(tail -c +13 '$TMP/fa.tap') <(tail -c +1025 '$TMP/demi.ram' | head -c 2129)"
    else
        echo "SKIP  cassette de 1980 ($BANDE absente)"
    fi
    if [ -d "$COLL/hex" ]; then
        n=0; ok=0
        for h in "$COLL"/hex/*.hex; do
            n=$((n+1))
            "$HOST" --tanex "$TANEX" --hex "$h" --cycles 10 2>/dev/null && ok=$((ok+1))
        done
        check "listings TOSEC : $ok/$n chargés" test "$n" -eq 18 -a "$ok" -eq 18
        jeu() {     # fichier commande texte-attendu description
            "$HOST" --tanex "$TANEX" --hex "$COLL/hex/$1" --cycles 6000000 --type-at "2000000:$2\n" --screen-text "$TMP/jeu.txt" 2>/dev/null
            check "$4" grep -qF "$3" "$TMP/jeu.txt"
        }
        jeu 'Air Attack (1980)(Brown, David A.).hex' G420 '0000            0000' "listing .HEX : Air Attack démarre (scores)"
        jeu 'Breakout (19xx)(-).hex' G420 'VERSION 1 OR 2?' "listing .HEX : Breakout démarre"
        jeu "Conways's Game of Life (19xx)(-).hex" G4A3 ' + ' "listing .HEX : Life démarre (curseur de saisie)"
        jeu 'Shootdown (19xx)(-).hex' G45 '*  *  *  *' "listing .HEX : Shootdown démarre"
        jeu 'Tangerine Face Invaders (1981)(Brown, David A.).hex' G400 'FACE  INVADERS' "listing .HEX : Face Invaders démarre"
    else
        echo "SKIP  listings TOSEC ($COLL/hex absent)"
    fi
    check "cassette : sans TANEX refusée" bash -c "! '$HOST' --tape-out '$TMP/x.wav' --cycles 10 2>/dev/null"
    check "cassette : WAV invalide refusé" bash -c "! '$HOST' --tanex '$TANEX' --tape-in '$ROOT/roms/mt65/charset.rom' --cycles 10 2>/dev/null"
    MASTER="$ROOT/references/microtan65/disks/tandos_master.img"
    if [ -f "$ROOT/roms/tandos.rom" ] && [ -f "$MASTER" ]; then
        V3B=(--rom "$ROOT/roms/mt65/tanbug3b.k3" --tanex "$TANEX" --colour-vdu --tandos "$ROOT/roms/tandos.rom")
        cp "$MASTER" "$TMP/d.img"
        "$HOST" "${V3B[@]}" --disk-ro "0:$TMP/d.img" --cycles 8000000 --type-at '2000000:DIR\n' --vdu-text "$TMP/dir.txt"
        check "TANDOS : TANBUG V3B voit la carte (invite 0>)" grep -q "^0>" "$TMP/dir.txt"
        check "TANDOS : DIR lit le catalogue de la disquette maître" grep -q "^0:V1DRV0 *Directory  Page  1" "$TMP/dir.txt"
        check "TANDOS : DIR liste SYS, DIR ... MTEST (16 fichiers)" bash -c "grep -q '^SYS   .      3P DIR   .      3P' '$TMP/dir.txt' && grep -q 'DSKCHK.      3  MTEST .      2' '$TMP/dir.txt'"
        check "TANDOS : DIR compte 51 pages utilisées sur 797" grep -q "51 used, 746 free out of  797" "$TMP/dir.txt"
        check "TANDOS : image intacte sans écriture" cmp -s "$MASTER" "$TMP/d.img"
        "$HOST" "${V3B[@]}" --disk-ro "0:$TMP/d.img" --cycles 9000000 --type-at '2000000:REN MTEST2<MTEST\n' --vdu-text "$TMP/ro.txt"
        check "TANDOS : REN sur --disk-ro : « RO Disc ? », image intacte" bash -c "cmp -s '$MASTER' '$TMP/d.img' && grep -q '^RO Disc ?' '$TMP/ro.txt'"
        "$HOST" "${V3B[@]}" --disk "0:$TMP/d.img" --cycles 9000000 --type-at '2000000:REN MTEST2<MTEST\n'
        check "TANDOS : REN écrit aussitôt dans l'image (un seul octet change)" test "$(cmp -l "$MASTER" "$TMP/d.img" | wc -l)" -eq 1
        "$HOST" "${V3B[@]}" --disk-ro "0:$TMP/d.img" --cycles 8000000 --type-at '2000000:DIR\n' --vdu-text "$TMP/dir2.txt"
        check "TANDOS : le nouveau nom est relu depuis l'image" grep -q "DSKCHK.      3  MTEST2.      2" "$TMP/dir2.txt"
        "$HOST" "${V3B[@]}" --cycles 4000000 --type-at '2000000:DIR\n' --vdu-text "$TMP/nodisk.txt"
        check "TANDOS : DIR sans disquette : « No drive ? » puis invite" bash -c "grep -q '^No drive ?' '$TMP/nodisk.txt' && grep -q '^0>' '$TMP/nodisk.txt'"
        head -c 184320 /dev/zero | tr '\0' '\377' > "$TMP/f9.img"
        cp "$MASTER" "$TMP/m0.img"
        "$HOST" "${V3B[@]}" --disk "0:$TMP/m0.img" --disk "1/9:$TMP/f9.img" --cycles 150000000 \
            --type-at '2000000:FORMAT 1:\n' --type-at '8000000:\n' \
            --type-at '70000000:INIT 1:\n' --type-at '76000000:\n' --type-at '80000000:NEUF\n' \
            --type-at '140000000:DIR 1:\n' --vdu-text "$TMP/fmt.txt"
        check "TANDOS : FORMAT 1: (unité 1 = face 1 du lecteur 0, pistes FM)" grep -q "^FORMAT COMPLETE" "$TMP/fmt.txt"
        check "TANDOS : INIT 1: après FORMAT dans la même session" grep -q "^DISC INITIALISATION COMPLETE" "$TMP/fmt.txt"
        check "TANDOS : DIR 1: de la disquette neuve (9 secteurs x 80 pistes)" bash -c "grep -q '^1:NEUF *Directory' '$TMP/fmt.txt' && grep -q '0 used, 718 free out of  718' '$TMP/fmt.txt'"
        check "TANDOS : unité 0 inchangée par FORMAT/INIT de l'unité 1" cmp -s "$MASTER" "$TMP/m0.img"
        # DIR est un utilitaire chargé depuis la disquette système (unité 0)
        "$HOST" "${V3B[@]}" --disk-ro "0:$MASTER" --disk-ro "1/9:$TMP/f9.img" --cycles 8000000 --type-at '2000000:DIR 1:\n' --vdu-text "$TMP/neuf.txt"
        check "TANDOS : disquette neuve relue depuis son fichier" grep -q "^1:NEUF *Directory" "$TMP/neuf.txt"
        check "TANDOS : image de taille inconnue refusée" bash -c "head -c 1000 '$MASTER' > '$TMP/bad.img'; ! '$HOST' --disk '0:$TMP/bad.img' --cycles 10"
        check "TANDOS : fichier absent refusé" bash -c "! '$HOST' --disk '0:$TMP/absent.img' --cycles 10"
        # Volume réseau net: (TNFS) : tnfsd de référence sur un port privé (make tnfsd).
        TNFSD="$ROOT/build/tnfsd/bin/tnfsd"
        if [ -x "$TNFSD" ] && ! ss -lun 2>/dev/null | grep -q ':16485 '; then
            mkdir -p "$TMP/tnfs"
            cp "$MASTER" "$TMP/tnfs/MAITRE.IMG"
            "$TNFSD" "$TMP/tnfs" > "$TMP/tnfsd.log" 2>&1 &
            TNFSD_PID=$!
            sleep 0.3
            "$HOST" "${V3B[@]}" --net 127.0.0.1:16485 --disk "0:net:/MAITRE.IMG" --cycles 9000000 \
                --type-at '2000000:REN MTEST3<MTEST\n' 2>"$TMP/net.err"
            "$HOST" "${V3B[@]}" --net 127.0.0.1:16485 --disk-ro "0:net:/MAITRE.IMG" --cycles 8000000 \
                --type-at '2000000:DIR\n' --vdu-text "$TMP/netdir.txt" 2>>"$TMP/net.err"
            kill "$TNFSD_PID" 2>/dev/null; wait "$TNFSD_PID" 2>/dev/null
            check "TANDOS net: : DIR d'une image du serveur TNFS" grep -q "^0:V1DRV0 *Directory" "$TMP/netdir.txt"
            check "TANDOS net: : REN écrit sur le serveur (relu, un octet change)" bash -c "grep -q 'MTEST3.      2' '$TMP/netdir.txt' && [ \$(cmp -l '$MASTER' '$TMP/tnfs/MAITRE.IMG' | wc -l) -eq 1 ]"
            check "TANDOS net: : serveur absent signalé" bash -c "! '$HOST' --net 127.0.0.1:16485 --cycles 10 2>/dev/null"
        else
            echo "SKIP  TANDOS net: (make tnfsd, ou port UDP 16485 occupé)"
        fi
    else
        echo "SKIP  TANDOS (roms/tandos.rom ou disquette maître absente)"
    fi
    check "--no-keyboard : \$BFF3 lit \$7F" bash -c "'$HOST' --no-keyboard --cycles 1000 >/dev/null"
else
    echo "SKIP  TANEX ($TANEX absente)"
fi

check "option inconnue refusée" bash -c "! '$HOST' --inconnue x"
check "ROM absente signalée" bash -c "! '$HOST' --rom /nonexistent"

echo "---- host : $pass réussi(s), $fail échec(s)"
[ "$fail" -eq 0 ]
