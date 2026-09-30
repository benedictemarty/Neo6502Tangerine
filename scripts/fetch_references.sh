#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Récupère les émulateurs de référence (non versionnés) dans references/.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
REF="$ROOT/references"
mkdir -p "$REF"

if [ ! -d "$REF/microtan65/.git" ]; then
    git clone https://github.com/geo255/microtan65.git "$REF/microtan65"
else
    git -C "$REF/microtan65" pull --ff-only
fi

# MAME : clone partiel limité au driver Tangerine.
if [ ! -d "$REF/mame/.git" ]; then
    git clone --depth 1 --filter=blob:none --sparse https://github.com/mamedev/mame.git "$REF/mame"
    git -C "$REF/mame" sparse-checkout set src/mame/tangerine src/devices/bus/tanbus
else
    git -C "$REF/mame" pull --ff-only
fi

# Firmware Neo6502 (MIT) et UK101 sur Neo6502 (MIT) : modèles pour le firmware RP2040.
for repo in paulscottrobson/neo6502-firmware perparsek/uk101-neo6502; do
    dir="$REF/${repo#*/}"
    if [ ! -d "$dir/.git" ]; then
        git clone --depth 1 "https://github.com/$repo.git" "$dir"
    else
        git -C "$dir" pull --ff-only
    fi
done
