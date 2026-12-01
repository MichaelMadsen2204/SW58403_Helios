#!/usr/bin/env python3
"""Regenerer src/gui/gui_stubs.c fra de Legato-genererede skaerm-headere.

HELIOS-PORT (#5). Kopieret fra D333 `SW_U3_REBUILD/tools/gen_gui_stubs.py` @ fe1787d. Kun
stierne er aendret: stub-filen ligger i `App2/src/gui/`, og scriptet finder `App2/src` ud fra
sin egen placering, uafhaengigt af cwd.

Koeres efter hver Legato-regenerering, hvor widgets/events er aendret:

    python tools/gen_gui_stubs.py        (fra App2/)

Scriptet udelader funktioner, der allerede er implementeret i en gui_*.c-fil
(saa implementerede skaerme ikke faar dobbeltdefinitioner).
"""

import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src")
GUI = os.path.join(SRC, "gui")
SCREEN_DIR = os.path.join(SRC, "config", "default", "gfx", "legato", "generated", "screen")
OUT = os.path.join(GUI, "gui_stubs.c")

HOOK_RE = re.compile(r"\bevent_|_OnShow\b|_OnHide\b")


def implemented_symbols():
    """Funktionsnavne defineret i haandskrevne gui-moduler.

    Skanner baade SRC/gui_*.c og SRC/gui/*.c (hvor skaerm-modulerne bor), saa
    implementerede Legato-hooks udelades fra den genererede stub-fil.
    """
    syms = set()
    paths = glob.glob(os.path.join(SRC, "gui_*.c")) + glob.glob(os.path.join(GUI, "*.c"))
    for path in paths:
        if os.path.basename(path) == "gui_stubs.c":
            continue
        text = open(path, encoding="utf-8", errors="replace").read()
        for m in re.finditer(r"^void\s+([A-Za-z0-9_]+)\s*\(", text, re.M):
            syms.add(m.group(1))
    return syms


def main():
    headers = sorted(glob.glob(os.path.join(SCREEN_DIR, "le_gen_screen_*.h")))
    if not headers:
        sys.exit("Ingen le_gen_screen_*.h fundet - er stien korrekt?")

    done = implemented_symbols()
    out = ["""/*******************************************************************************
  gui_stubs.c - Tomme Legato event-handlers (AUTOGENERERET - ret ikke i haanden)

  Regenereres med: python tools/gen_gui_stubs.py   (fra App2/)
  Flyt funktioner til gui_<screen>.c naar skaermen implementeres; scriptet
  udelader dem automatisk ved naeste koersel.
*******************************************************************************/

"""]
    for h in headers:
        out.append('#include "gfx/legato/generated/screen/%s"\n' % os.path.basename(h))
    out.append("\n")

    total = skipped = 0
    for h in headers:
        screen = os.path.basename(h)[len("le_gen_screen_"):-2]
        body = []
        for line in open(h, encoding="utf-8", errors="replace"):
            line = line.strip()
            if not line.startswith("void ") or not HOOK_RE.search(line):
                continue
            decl = line.split(";")[0].strip()
            name = decl.split("(")[0].split()[-1]
            if name in done:
                skipped += 1
                continue
            params = decl[decl.index("(") + 1:decl.rindex(")")].strip()
            casts = []
            if params and params != "void":
                for p in params.split(","):
                    casts.append("    (void)%s;" % p.strip().split()[-1].lstrip("*"))
            body.append(decl + "\n{\n" + ("\n".join(casts) + "\n" if casts else "") + "}\n\n")
            total += 1
        if body:
            out.append("/* ---- %s ---- */\n" % screen)
            out.extend(body)
            out.append("\n")

    os.makedirs(GUI, exist_ok=True)
    open(OUT, "w", encoding="utf-8", newline="\n").write("".join(out))
    print("gui_stubs.c: %d stubs genereret, %d udeladt (allerede implementeret)" % (total, skipped))


if __name__ == "__main__":
    main()
