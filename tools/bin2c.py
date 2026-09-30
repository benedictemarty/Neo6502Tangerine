#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Convertit des fichiers binaires en tableaux C : bin2c.py sortie.h nom=fichier[:taille] ..."""
import sys


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__, file=sys.stderr)
        return 2
    out = ["/* Généré par tools/bin2c.py : ne pas modifier. */", "#pragma once", "#include <stdint.h>", ""]
    for arg in sys.argv[2:]:
        name, _, spec = arg.partition("=")
        path, _, size = spec.partition(":")
        data = open(path, "rb").read()
        if size and len(data) != int(size, 0):
            print(f"bin2c : {path} fait {len(data)} octets, {int(size, 0)} attendus", file=sys.stderr)
            return 1
        out.append(f"static const uint8_t {name}[{len(data)}] = {{")
        for i in range(0, len(data), 16):
            out.append("    " + ", ".join(f"0x{b:02X}" for b in data[i:i + 16]) + ",")
        out.append("};")
        out.append("")
    open(sys.argv[1], "w").write("\n".join(out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
