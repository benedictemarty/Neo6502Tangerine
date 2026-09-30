#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Intègre les instantanés .dmp (8 263 octets) d'un dossier : games2c.py sortie.h dossier [max]"""
import os
import sys


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__, file=sys.stderr)
        return 2
    out, folder = sys.argv[1], sys.argv[2]
    limit = int(sys.argv[3]) if len(sys.argv) > 3 else 26
    games = []
    if os.path.isdir(folder):
        for name in sorted(os.listdir(folder)):
            path = os.path.join(folder, name)
            if name.lower().endswith((".m65", ".dmp")) and os.path.getsize(path) == 8263:
                games.append((os.path.splitext(name)[0].upper()[:26], open(path, "rb").read()))
    games = games[:limit]
    lines = ["/* Généré par tools/games2c.py : ne pas modifier. */", "#pragma once", "#include <stdint.h>", ""]
    for i, (_, data) in enumerate(games):
        lines.append(f"static const uint8_t mt_game_{i}[{len(data)}] = {{")
        for k in range(0, len(data), 16):
            lines.append("    " + ", ".join(f"0x{b:02X}" for b in data[k:k + 16]) + ",")
        lines.append("};")
    lines.append(f"#define MT_GAME_COUNT {len(games)}")
    lines.append("static const struct { const char *name; const uint8_t *data; uint32_t size; } mt_games[] = {")
    for i, (name, data) in enumerate(games):
        lines.append(f'    {{ "{name}", mt_game_{i}, {len(data)} }},')
    if not games:
        lines.append('    { "", 0, 0 },')
    lines.append("};")
    open(out, "w").write("\n".join(lines) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
