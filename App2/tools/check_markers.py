#!/usr/bin/env python3
"""
check_markers.py — håndhæver CONVENTIONS §6's markør-vokabular i produktionskode.

HELIOS-PORT (#6). Kopieret fra D333 `SW_U3_REBUILD/tools/` @ fe1787d og parametriseret til
`App2/src`. Historikken nedenfor (issue-numre, filnavne som #179) er
D333's og forklarer reglernes oprindelse; reglerne selv gælder Helios via CONVENTIONS.md §1.

Baggrund (#179): §6's markør-nøgleord findes udelukkende for at kunne skelnes ved en grep og i
review. Under #179 nåede tre uautoriserede varianter ind i træet før de blev fanget manuelt, og
en `gæld:`-markør uden issue-nummer er en TODO uden ejer. Grep alene rækker ikke: markørerne er
flerlinjede, så nøgleord og issue-nummer står sjældent på samme linje.

Tjekker, kun i kommentarer under en src-rod (ekskl. config/ = genereret kode). Både /* */ og
// tæller; på hinanden følgende //-linjer læses som én blok (Helios, review af #6):

  1. Nøgleord i MARKØR-POSITION (lige efter "/*", eller først på en fortsættelseslinje) skal
     være ét af de fire sanktionerede og efterfulgt af kolon.
  2. Forbudte, tidligere brugte ad-hoc-formuleringer optræder ikke.
  3. En kommentarblok med `gæld:` indeholder en issue-reference (#NNN) et sted i blokken.

Ordene må frit bruges som almindelig prosa midt i en sætning — kun markør-positionen håndhæves.

Brug:  python3 tools/check_markers.py [<src-dir>]
       (default: App2/src, udledt af scriptets placering — uafhængigt af cwd.)
Exit 0 = rent, 1 = fund (og en linje pr. fund på stdout), 2 = src-roden findes ikke.
"""
import re
import sys
from pathlib import Path

SANCTIONED = ("best-effort", "accepteret-tab", "gæld", "ingen-fejlsti")

# Ad-hoc-formuleringer der har været i træet og ikke må vende tilbage (#179).
FORBIDDEN = (
    (re.compile(r"BEVIDST UMARKERET"), "brug gæld: i stedet"),
    (re.compile(r"[Ii]ngen mark(ø|o)r:"), "brug ingen-fejlsti: i stedet"),
    (re.compile(r"retry.?er internt|driveren retry|internt retry", re.I),
     "intern driver-retry er ikke en fangst-mekanisme (§6)"),
)

# Et ord i markør-position: lige efter "/*" eller først på en fortsættelseslinje.
MARKER_POS = re.compile(r"(?:/\*+\s*|^\s+)([A-Za-zÆØÅæøå][A-Za-zÆØÅæøå0-9-]*)\s*:")
ISSUE_REF = re.compile(r"#\d+")


def iter_comments(text):
    """(linjenr, kommentartekst) for hver kommentar i `text`, i /* */-form.

    /* */-blokke gives uændret. //-kommentarer (review af #6: før slap `// gæld:` igennem) samles,
    så linjer med KUN en //-kommentar lige efter hinanden bliver én blok — en gæld:-markør må have
    sit issue-nummer på næste linje, som i /* */. Blokken omskrives til /* */-form: første "//"
    bliver "/*", de følgende til indrykning, så MARKER_POS ser markør- og fortsættelsespositioner
    præcis som i en blokkommentar. Strenge og tegn-literaler springes over, så "//" i en streng
    eller inde i /* */ ikke tælles.
    """
    i, n = 0, len(text)
    run = None           # [startlinje, sidste linje, [linjer]] for den igangværende //-gruppe
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if c == "/" and nxt == "*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            yield text.count("\n", 0, i) + 1, text[i:j]
            i = j
        elif c == "/" and nxt == "/":
            j = text.find("\n", i)
            j = n if j < 0 else j
            line = text.count("\n", 0, i) + 1
            line_start = text.rfind("\n", 0, i) + 1
            alone = text[line_start:i].strip() == ""
            body = text[i + 2:j]
            if run and alone and line == run[1] + 1:
                run[1] = line
                run[2].append("   " + body)
            else:
                if run:
                    yield run[0], "\n".join(run[2])
                run = [line, line, ["/*" + body]]
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            i = j + 1
        else:
            i += 1
    if run:
        yield run[0], "\n".join(run[2])


def iter_sources(root: Path):
    for path in sorted(root.rglob("*.[ch]")):
        if "config" in path.parts:
            continue          # MCC/Legato-genereret — ejes ikke af os
        yield path


def check_file(path: Path):
    findings = []
    text = path.read_text(encoding="utf-8", errors="replace")

    for line_no, body in iter_comments(text):

        for pattern, hint in FORBIDDEN:
            if pattern.search(body):
                findings.append((line_no, f"forbudt formulering — {hint}"))

        has_gaeld = False
        for line in body.splitlines():
            m = MARKER_POS.search(line)
            if not m:
                continue
            word = m.group(1)
            if word == "gæld":
                has_gaeld = True
            # Kun ord der LIGNER et nøgleord håndhæves; almindelige ledetekster
            # ("Bemærk:", "FORBEHOLD:") er ikke markører.
            lowered = word.lower()
            if lowered in SANCTIONED:
                continue
            for kw in SANCTIONED:
                if lowered.replace(" ", "-") == kw or lowered.startswith(kw.split("-")[0]):
                    findings.append(
                        (line_no, f"'{word}:' ligner et §6-nøgleord men er ikke sanktioneret "
                                  f"(tilladt: {', '.join(SANCTIONED)})"))
                    break

        # Nøgleord uden kolon i markør-position.
        for line in body.splitlines():
            m = re.search(r"(?:/\*+\s*|^\s+)(" + "|".join(SANCTIONED) + r")(?![:a-zæøå-])", line)
            if m:
                findings.append((line_no, f"'{m.group(1)}' i markør-position uden kolon"))

        if has_gaeld and not ISSUE_REF.search(body):
            findings.append((line_no, "gæld:-markør uden issue-reference (#NNN) — gæld skal have en ejer"))

    return findings


DEFAULT_SRC = Path(__file__).resolve().parent.parent / "src"     # App2/src


def main(argv) -> int:
    root = Path(argv[1]).resolve() if len(argv) > 1 else DEFAULT_SRC
    if not root.is_dir():
        print(f"check_markers: finder ikke {root}", file=sys.stderr)
        return 2

    total = 0
    for path in iter_sources(root):
        for line_no, msg in check_file(path):
            print(f"{path.as_posix()}:{line_no}: {msg}")
            total += 1

    if total:
        print(f"\ncheck_markers: {total} fund — se CONVENTIONS.md §6, "
              f"'Markør-vokabularet — LUKKET liste'.")
        return 1

    print("check_markers: OK — markør-vokabularet er overholdt.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
