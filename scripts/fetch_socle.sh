#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Briques du socle Neo6502 (reload-emulator, ADR 0004) extraites d'une étiquette épinglée, sans
# modification, dans build/socle/ (arborescence de reload conservée : audio.c inclut hid_media.h en relatif).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
RELOAD_DIR="${RELOAD_DIR:-$HOME/reload-emulator}"
SOCLE_TAG="${SOCLE_TAG:-socle-2026-10-01-23}"
OUT="$ROOT/build/socle"
FILES="src/chips/ay38910psg.h src/chips/via6522.c src/chips/via6522.h src/devices/hid_media.h src/devices/wd1793.h src/devices/oric_dsk.h src/systems/bbc_teletext_font.h
 platforms/rp2040/src/audio.c platforms/rp2040/src/audio.h
 src/osd/osd.h src/osd/osd_font.h src/osd/osd_panel.h
 src/devices/neo_storage.h src/devices/neo_tnfs.h src/devices/neo_esp_at.h src/devices/neo_dgram_serial.h
 platforms/pc/neo_storage_posix.h platforms/pc/neo_tnfs_udp.h
 platforms/rp2040/src/msc_app.c platforms/rp2040/src/neo_storage_fatfs.c platforms/rp2040/src/neo_cdc_serial.c"
# FatFs (R0.15, licence de type BSD) : répertoire entier
DIRS="platforms/rp2040/lib/fatfs"
git -C "$RELOAD_DIR" rev-parse -q --verify "refs/tags/$SOCLE_TAG" >/dev/null \
    || { echo "fetch_socle : étiquette $SOCLE_TAG absente de $RELOAD_DIR" >&2; exit 1; }
for f in $FILES; do
    mkdir -p "$OUT/$(dirname "$f")"
    git -C "$RELOAD_DIR" show "$SOCLE_TAG:$f" > "$OUT/$f.tmp" && mv "$OUT/$f.tmp" "$OUT/$f"
done
for d in $DIRS; do
    rm -rf "$OUT/$d"; mkdir -p "$OUT/$d"
    git -C "$RELOAD_DIR" archive "$SOCLE_TAG" "$d" | tar -x -C "$OUT"
done
echo "$SOCLE_TAG $(git -C "$RELOAD_DIR" rev-parse --short "$SOCLE_TAG^{commit}")" > "$OUT/SOCLE"
echo "socle : $(cat "$OUT/SOCLE") -> $OUT"
