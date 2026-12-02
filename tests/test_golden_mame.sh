#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Comparaison golden : MAME mt65 contre mt_host. MAME tourne sans clavier (-keyboard "", l'ASCII exige
# ascii_v1.bin absent) : $BFF3 y lit $7F, d'où --no-keyboard côté mt_host.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
HOST="${MT_HOST:-$ROOT/build/mt_host}"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
fail=0; pass=0

command -v mame >/dev/null || { echo "SKIP  golden MAME (mame absent)"; exit 0; }
[ -x "$HOST" ] || { echo "SKIP  golden MAME (build/mt_host absent)"; exit 0; }

# TANBUG V2.3 « patched » de MAME (BIOS tanbug23p) : tanbug_orig.k3 = tanbug_2.rom ($F800, CRC 7e215313)
# + tanbug.rom ($FC00, CRC c8221d9e), deux ROM de 1 Ko aux empreintes de MAME.
bios_files() {   # bios_files BIOS DOSSIER
    case "$1" in
        tanbug23p) head -c 1024 "$ROOT/roms/mt65/tanbug_orig.k3" > "$2/tanbug_2.rom"
                   tail -c 1024 "$ROOT/roms/mt65/tanbug_orig.k3" > "$2/tanbug.rom" ;;
        tanbug3b)  cp "$ROOT/roms/mt65/tanbug3b.k3" "$2/tanbug3b.k3" ;;
    esac
    cp "$ROOT/roms/mt65/charset.rom" "$2/"
}

# rom locale : nom de BIOS MAME (empreintes identiques)
for pair in tanbug3b.k3:tanbug3b tanbug_orig.k3:tanbug23p; do
    rom="${pair%%:*}"; bios="${pair##*:}"
    [ -f "$ROOT/roms/mt65/$rom" ] || { echo "SKIP  $rom absente"; continue; }
    mkdir -p "$TMP/$bios/mt65"
    bios_files "$bios" "$TMP/$bios/mt65"
    MT_DUMP="$TMP/$bios.mame" mame mt65 -bios "$bios" -rompath "$TMP/$bios" \
        -keyboard "" -tanbus:tanex "" -tanbus:0 "" -tanbus:2 "" \
        -video none -sound none -nothrottle -skip_gameinfo -seconds_to_run 5 \
        -autoboot_script "$ROOT/tests/mame/dump_ram.lua" >/dev/null 2>&1
    "$HOST" --no-keyboard --rom "$ROOT/roms/mt65/$rom" --cycles 1500000 --dump-ram "$TMP/$bios.host"
    if [ -s "$TMP/$bios.mame" ] && cmp -s "$TMP/$bios.mame" <(head -c 1024 "$TMP/$bios.host"); then
        echo "PASS  $rom : RAM \$0000-\$03FF identique à MAME"; pass=$((pass+1))
    else
        echo "FAIL  $rom : RAM différente de MAME"; fail=$((fail+1))
        [ -s "$TMP/$bios.mame" ] && cmp -l "$TMP/$bios.mame" <(head -c 1024 "$TMP/$bios.host") | head -5
    fi
done
# TANEX : ROMs découpées sous les noms de MAME (notre XBUG n'a pas son empreinte : avertissement seulement) ;
# les ROMs optionnelles absentes (FORTH, assembleur, toolkits) sont remplacées par des zéros, non utilisées.
T="$ROOT/roms/mt65/tanex.rom"
if [ -f "$T" ]; then
    R="$TMP/tanex/mt65"; mkdir -p "$R"
    bios_files tanbug23p "$R"
    for part in basl.j2:0:4096 basm.h2:4096:4096 bash.d3:8192:2048 toolkit.e2:10240:2048 xbug.g2:12288:2048; do
        IFS=: read -r name skip count <<<"$part"
        tail -c +$((skip + 1)) "$T" | head -c "$count" > "$R/$name"
    done
    for f in fforth.j2:4096 fforth.h2:4096 assem12.j2:4096 hrgtkt.e2:2048 vdutkt.e2:2048 pgmtkt.e2:2048; do
        head -c "${f#*:}" /dev/zero > "$R/${f%:*}"
    done
    MT_DUMP="$TMP/tanex.mame" MT_DUMP_END=0x1FFF mame mt65 -bios tanbug23p -rompath "$TMP/tanex" \
        -keyboard "" -tanbus:0 "" -tanbus:2 "" \
        -video none -sound none -nothrottle -skip_gameinfo -seconds_to_run 5 \
        -autoboot_script "$ROOT/tests/mame/dump_ram.lua" >/dev/null 2>&1
    "$HOST" --no-keyboard --rom "$ROOT/roms/mt65/tanbug_orig.k3" --tanex "$T" --cycles 1500000 --dump-ram "$TMP/tanex.host"
    if [ -s "$TMP/tanex.mame" ] && cmp -s "$TMP/tanex.mame" <(head -c 8192 "$TMP/tanex.host"); then
        echo "PASS  TANEX : RAM \$0000-\$1FFF identique à MAME"; pass=$((pass+1))
    else
        echo "FAIL  TANEX : RAM différente de MAME"; fail=$((fail+1))
    fi
    # Jeux .DMP (8 Ko de RAM + TANEX) de microtan65 : chargés par -dump (MAME) et --load (mt_host), RAM
    # $0000-$1FFF comparée au cycle exact où MAME l'a lue (fin de la première trame après 2 s).
    # Écarts connus (docs/HOST.md) : hangman (JMP (ind) : 6 cycles sur 65C02, 5 sur le 6502 NMOS de MAME) ;
    # berzerk et defender : artefact de MAME après 1 s émulée (750 kHz n'a pas de période entière en
    # attosecondes : le 6502 de MAME est un peu avant la seconde 1 après 750 000 cycles, et attotime_to_clocks
    # compte alors un cycle de moins pour les timers libres de la VIA, lus une unité trop haut). Ces deux jeux
    # sont donc aussi comparés à 0,9 s, où ils doivent être identiques (vérification exacte ci-dessous).
    KNOWN=" hangman berzerk defender "
    EARLY=" berzerk defender "
    for game in "$ROOT"/references/microtan65/programs/*.m65; do
        [ "$(stat -c%s "$game")" -eq 8263 ] || continue
        name=$(basename "$game" .m65)
        MT_NO_CLEAR=1 MT_DUMP="$TMP/$name.mame" MT_DUMP_END=0x1FFF mame mt65 -bios tanbug23p -rompath "$TMP/tanex" \
            -keyboard "" -tanbus:0 "" -tanbus:2 "" -dump "$game" \
            -video none -sound none -nothrottle -skip_gameinfo -seconds_to_run 5 \
            -autoboot_script "$ROOT/tests/mame/dump_ram.lua" >/dev/null 2>&1
        if [ ! -s "$TMP/$name.mame.cycles" ]; then echo "FAIL  jeu $name : MAME n'a rien produit"; fail=$((fail+1)); continue; fi
        "$HOST" --no-keyboard --rom "$ROOT/roms/mt65/tanbug_orig.k3" --tanex "$T" --load "$game" \
            --cycles "$(cat "$TMP/$name.mame.cycles")" --dump-ram "$TMP/$name.host"
        if cmp -s "$TMP/$name.mame" <(head -c 8192 "$TMP/$name.host"); then
            echo "PASS  jeu $name : RAM \$0000-\$1FFF identique à MAME ($(cat "$TMP/$name.mame.cycles") cycles)"; pass=$((pass+1))
        elif [[ "$KNOWN" == *" $name "* ]]; then
            if [[ "$EARLY" == *" $name "* ]]; then
                MT_DUMP_AT=0.9 MT_NO_CLEAR=1 MT_DUMP="$TMP/$name.early.mame" MT_DUMP_END=0x1FFF mame mt65 -bios tanbug23p \
                    -rompath "$TMP/tanex" -keyboard "" -tanbus:0 "" -tanbus:2 "" -dump "$game" \
                    -video none -sound none -nothrottle -skip_gameinfo -seconds_to_run 5 \
                    -autoboot_script "$ROOT/tests/mame/dump_ram.lua" >/dev/null 2>&1
                "$HOST" --no-keyboard --rom "$ROOT/roms/mt65/tanbug_orig.k3" --tanex "$T" --load "$game" \
                    --cycles "$(cat "$TMP/$name.early.mame.cycles" 2>/dev/null || echo 0)" --dump-ram "$TMP/$name.early.host"
                if [ -s "$TMP/$name.early.mame" ] && cmp -s "$TMP/$name.early.mame" <(head -c 8192 "$TMP/$name.early.host"); then
                    echo "PASS  jeu $name : RAM identique à MAME à 0,9 s ($(cat "$TMP/$name.early.mame.cycles") cycles, avant l'artefact de 1 s)"; pass=$((pass+1))
                elif [ ! -s "$TMP/$name.early.mame" ]; then
                    echo "FAIL  jeu $name : MAME n'a rien produit à 0,9 s"; fail=$((fail+1))
                else
                    echo "FAIL  jeu $name : RAM différente de MAME dès 0,9 s ($(cat "$TMP/$name.early.mame.cycles" 2>/dev/null) cycles, $(cmp -l "$TMP/$name.early.mame" <(head -c 8192 "$TMP/$name.early.host") | wc -l) octets)"
                    cmp -l "$TMP/$name.early.mame" <(head -c 8192 "$TMP/$name.early.host") | head -3
                    fail=$((fail+1))
                fi
            fi
            echo "CONNU jeu $name : $(cmp -l "$TMP/$name.mame" <(head -c 8192 "$TMP/$name.host") | wc -l) octets différents (écart documenté)"
        else
            echo "FAIL  jeu $name : $(cmp -l "$TMP/$name.mame" <(head -c 8192 "$TMP/$name.host") | wc -l) octets différents"
            fail=$((fail+1))
        fi
    done
    # Carte son : écritures $BC00-$BC03 de berzerk identiques à MAME (carte Bulldog présente), 3 s.
    B="$ROOT/references/microtan65/programs/berzerk.m65"
    if [ -f "$B" ]; then
        MT_AYLOG="$TMP/ay.mame" mame mt65 -bios tanbug23p -rompath "$TMP/tanex" -keyboard "" -tanbus:0 "" -dump "$B" \
            -video none -sound none -nothrottle -skip_gameinfo -seconds_to_run 3 \
            -autoboot_script "$ROOT/tests/mame/ay_log.lua" >/dev/null 2>&1
        "$HOST" --no-keyboard --rom "$ROOT/roms/mt65/tanbug_orig.k3" --tanex "$T" --load "$B" --sound \
            --ay-log "$TMP/ay.host" --cycles 2250000
        n=$(wc -l < "$TMP/ay.host")
        # Écart connu (v0.19.0, décision de bmarty) : la VIA unique du socle termine un monostable de T1 comme
        # le matériel (rechargement depuis le latch, mesuré sur un VIC-20 par les tests VICE), MAME par FFFF ;
        # le son de berzerk en dépend. Échec si le son ne joue plus (moins de 50 écritures AY).
        if [ "$n" -gt 50 ] && cmp -s <(cut -d' ' -f2- "$TMP/ay.host") <(head -n "$n" "$TMP/ay.mame" | cut -d' ' -f2-); then
            echo "PASS  son : $n écritures AY de berzerk identiques à MAME"; pass=$((pass+1))
        elif [ "$n" -gt 50 ]; then
            d=$(paste -d'|' <(cut -d' ' -f2- "$TMP/ay.host") <(head -n "$n" "$TMP/ay.mame" | cut -d' ' -f2-) | awk -F'|' '$1 != $2 { print NR; exit }')
            echo "CONNU son : écritures AY de berzerk ($n) différentes de MAME à partir de la n° ${d:-?} (monostable T1, écart documenté)"
        else
            echo "FAIL  son : berzerk n'écrit plus sur l'AY ($n écritures)"; fail=$((fail+1))
        fi
    fi
else
    echo "SKIP  TANEX ($T absente)"
fi
echo "---- golden MAME : $pass réussi(s), $fail échec(s)"
[ "$fail" -eq 0 ]
