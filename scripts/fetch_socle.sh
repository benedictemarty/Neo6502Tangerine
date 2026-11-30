#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Briques du socle Neo6502 (dépôt Neo6502Socle, ADR 0004 révisé le 2026-11-11) extraites d'une étiquette épinglée, sans
# modification, dans build/socle/ (arborescence du socle conservée : audio.c inclut hid_media.h en relatif).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# Dépôt du socle : Neo6502Socle (étiquettes socle-2026-11-11-N et suivantes) ; RELOAD_DIR : ancien nom de la variable
SOCLE_REPO="${SOCLE_REPO:-${RELOAD_DIR:-$HOME/Projets/Neo6502Socle}}"
SOCLE_TAG="${SOCLE_TAG:-socle-2026-11-11-29}"
OUT="$ROOT/build/socle"
FILES="src/chips/ay38910psg.h src/chips/via6522.c src/chips/via6522.h src/devices/hid_media.h src/devices/wd1793.h src/devices/oric_dsk.h src/systems/bbc_teletext_font.h
 platforms/rp2040/src/audio.c platforms/rp2040/src/audio.h
 src/osd/osd.h src/osd/osd_font.h src/osd/osd_panel.h src/osd/osd_browser.h src/osd/osd_cfgfile.h src/osd/osd_netcfg.h src/osd/osd_lang.h src/devices/neo_wifi_ap.h
 src/devices/neo_storage.h src/devices/neo_tnfs.h src/devices/neo_esp_at.h src/devices/neo_dgram_serial.h
 platforms/pc/neo_storage_posix.h platforms/pc/neo_tnfs_udp.h
 platforms/rp2040/src/msc_app.c platforms/rp2040/src/neo_storage_fatfs.c platforms/rp2040/src/neo_cdc_serial.c
 platforms/rp2040/src/neo_net.c platforms/rp2040/src/neo_net.h
 platforms/rp2040/patches/tinyusb-data-seq.sh"
# FatFs (R0.15, licence de type BSD) : répertoire entier
DIRS="platforms/rp2040/lib/fatfs"
git -C "$SOCLE_REPO" rev-parse -q --verify "refs/tags/$SOCLE_TAG" >/dev/null \
    || { echo "fetch_socle : étiquette $SOCLE_TAG absente de $SOCLE_REPO" >&2; exit 1; }
for f in $FILES; do
    mkdir -p "$OUT/$(dirname "$f")"
    git -C "$SOCLE_REPO" show "$SOCLE_TAG:$f" > "$OUT/$f.tmp" && mv "$OUT/$f.tmp" "$OUT/$f"
done
for d in $DIRS; do
    rm -rf "$OUT/$d"; mkdir -p "$OUT/$d"
    git -C "$SOCLE_REPO" archive "$SOCLE_TAG" "$d" | tar -x -C "$OUT"
done
echo "$SOCLE_TAG $(git -C "$SOCLE_REPO" rev-parse --short "$SOCLE_TAG^{commit}")" > "$OUT/SOCLE"
echo "socle : $(cat "$OUT/SOCLE") -> $OUT"
