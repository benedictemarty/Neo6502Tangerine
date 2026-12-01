#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Carte Neo6502 par la sonde SWD (OpenOCD de développement), protocole ~/Neo6502TeleStrat/docs/SONDE_SWD.md.

  tools/carte.py flasher          vérifie que l'ELF est plus récent que les sources, puis program/verify/reset
  tools/carte.py ecran            écran Microtan (RAM vidéo lue dans state, sans arrêter les cœurs)
  tools/carte.py taper 'TEXTE'    touches déposées dans la file du firmware (\\n = RETURN, 16 au plus)
  tools/carte.py menu             comme F1 (ouvre ou ferme le menu à l'écran)
  tools/carte.py jeu N            lance le jeu intégré N (0 = A)
  tools/carte.py quitter          comme Échap dans le menu (le referme)
  tools/carte.py reset            comme F12
  tools/carte.py video            mesures du cœur 1 (durée max d'une ligne, images, lignes rouges)

Une session à la fois ; annoncer la prise et la restitution de la carte (bmarty attribue).
"""
import glob
import os
import subprocess
import sys
import tempfile
OCD = os.path.expanduser("~/.local/openocd-dev/bin/openocd")
ELF = os.environ.get("MT_ELF", "build/pico/microtan.elf")   # MT_ELF=build/pico-vdu/microtan.elf : variante Colour VDU

def syms():
    out = subprocess.run(["arm-none-eabi-nm", ELF], capture_output=True, text=True).stdout
    return {l.split()[2]: int(l.split()[0], 16) for l in out.splitlines() if len(l.split()) == 3}

def ocd(tcl):
    with tempfile.NamedTemporaryFile("w", suffix=".tcl", delete=False) as f:
        f.write(tcl); name = f.name
    r = subprocess.run([OCD, "-f", "interface/cmsis-dap.cfg", "-f", "target/rp2040.cfg", "-c", "adapter speed 2000",
                        "-c", "init", "-c", f"source {name}", "-c", "shutdown"], capture_output=True, text=True, timeout=60)
    os.unlink(name)
    return r.stdout + r.stderr

def screen(s):
    out = ocd(f'puts "RAM [read_memory {s["diag_layout"]:#x} 32 1]"')       # offset de la RAM 6502 dans state
    ram = s["state"] + int(next(l for l in out.splitlines() if l.startswith("RAM ")).split()[1], 0)
    out = ocd(f'puts "VRAM [read_memory {ram + 0x200:#x} 8 512]"')
    line = next(l for l in out.splitlines() if l.startswith("VRAM"))
    v = [int(x, 0) for x in line.split()[1:]]
    return "\n".join("|" + "".join(chr(c) if 32 <= c < 127 else "." for c in v[r*32:r*32+32]) + "|" for r in range(16))

def type_text(s, text):
    out = ocd(f'puts "Q [read_memory {s["key_tail"]:#x} 32 1] [read_memory {s["key_head"]:#x} 32 1]"')
    tail, head = [int(x, 0) for x in next(l for l in out.splitlines() if l.startswith("Q ")).split()[1:]]
    codes = [0x0D if c == "\n" else ord(c) for c in text]
    assert len(codes) + tail - head <= 16, "file de touches pleine"
    tcl = "".join(f"mwb {s['key_fifo'] + (tail + i) % 16:#x} {c:#x}\n" for i, c in enumerate(codes))
    tcl += f"mww {s['key_tail']:#x} {tail + len(codes):#x}\n"
    ocd(tcl)

def request(s, name, value):
    """Pose une demande du firmware (variables req_* lues par requests_service entre deux lots)."""
    if name in ("req_game", "diag_ui_key"):
        ocd(f"mww {s[name]:#x} {value:#x}")
    else:
        ocd(f"mwb {s[name]:#x} {value:#x}")


def flash():
    sources = glob.glob("pico/*.[ch]") + glob.glob("src/*.[ch]") + ["pico/CMakeLists.txt"]
    if not os.path.exists(ELF) or os.path.getmtime(ELF) < max(os.path.getmtime(f) for f in sources):
        sys.exit(f"carte.py : {ELF} absent ou plus ancien que les sources (make firmware)")
    r = subprocess.run([OCD, "-f", "interface/cmsis-dap.cfg", "-f", "target/rp2040.cfg", "-c", "adapter speed 5000",
                        "-c", "init", "-c", f"program {ELF} verify reset", "-c", "shutdown"],
                       capture_output=True, text=True, timeout=180)
    out = r.stdout + r.stderr
    if "Verified OK" not in out:
        sys.exit("carte.py : échec du flash\n" + out[-2000:])
    print("flash vérifié, carte redémarrée")


if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[1] not in ("flasher", "ecran", "taper", "menu", "jeu", "reset", "quitter", "video"):
        sys.exit(__doc__)
    if sys.argv[1] == "flasher":
        flash()
    elif sys.argv[1] == "ecran":
        print(screen(syms()))
    elif sys.argv[1] == "menu":
        request(syms(), "diag_ui_key", 0x1000)
    elif sys.argv[1] == "jeu":
        request(syms(), "req_game", int(sys.argv[2]))
    elif sys.argv[1] == "video":
        s = syms()
        out = ocd("".join(f'puts "{n} [read_memory {s[n]:#x} 32 1]"\n' for n in ("diag_line_max", "diag_frames", "diag_late")))
        for l in out.splitlines():
            if l.startswith("diag_"):
                n, v = l.split()
                v = int(v, 0)
                print(f"{n:15} {v:10d}" + (f"  ({v / 372.0:.1f} µs)" if n == "diag_line_max" else ""))
    elif sys.argv[1] == "quitter":
        request(syms(), "diag_ui_key", 0x1B)
    elif sys.argv[1] == "reset":
        request(syms(), "req_reset", 1)
    else:
        type_text(syms(), sys.argv[2].replace("\\n", "\n"))
