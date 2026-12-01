#!/usr/bin/env python3
"""
check_utf8.py — håndhæver PRD NFR-017: kildefiler er UTF-8 (#6).

Legacy-filerne i App/ er Windows-1252 (fx app.c), så æ, ø og å i kommentarer bliver ødelagt,
når de kopieres ind i 2.0 uden konvertering. Compileren opdager det ikke — kommentarer
oversættes ikke — så vagten er den eneste maskinelle spærre.

Tjekker alle tekstfiler (TEXT_SUFFIXES) under de givne rødder, undtagen config/ (MCC-genereret,
ejes ikke af os) og build/ (byggeoutput). Siden review af #6 er scripts og docs med, ikke kun
.c/.h: de har også æøå og kan kopieres fra legacy. En rod kan også være en enkelt fil (fx
App2/CMakeLists.txt, hvis mappe ikke scannes rekursivt). En fil, der ikke kan afkodes som UTF-8,
er et fund. BOM er tilladt (gyldig UTF-8).

Brug:  python3 tools/check_utf8.py [<rod eller fil> ...]
       (default: App2/src, App2/tests, App2/tools og App2/CMakeLists.txt)
Exit:  0 = rent, 1 = fund, 2 = en rod findes ikke.
"""
import sys
from pathlib import Path

APP2 = Path(__file__).resolve().parent.parent
DEFAULT_ROOTS = (APP2 / "src", APP2 / "tests", APP2 / "tools", APP2 / "CMakeLists.txt")
EXCLUDED_DIRS = {"config", "build"}
TEXT_SUFFIXES = (".c", ".h", ".py", ".ps1", ".md", ".txt", ".cmake")


def iter_sources(root: Path):
    if root.is_file():
        yield root
        return
    for path in sorted(root.rglob("*")):
        if path.suffix.lower() not in TEXT_SUFFIXES or not path.is_file():
            continue
        if EXCLUDED_DIRS.intersection(path.relative_to(root).parts):
            continue
        yield path


def check_file(path: Path):
    data = path.read_bytes()
    try:
        data.decode("utf-8")
    except UnicodeDecodeError as e:
        line = data.count(b"\n", 0, e.start) + 1
        return (f"{path.as_posix()}:{line}: ikke gyldig UTF-8 (byte 0x{data[e.start]:02X}) — "
                f"konvertér filen (fx fra Windows-1252), NFR-017")
    return None


def main(argv) -> int:
    roots = [Path(a).resolve() for a in argv[1:]] or list(DEFAULT_ROOTS)
    for root in roots:
        if not root.exists():
            print(f"check_utf8: finder ikke {root}", file=sys.stderr)
            return 2

    findings, scanned = [], 0
    for root in roots:
        for path in iter_sources(root):
            scanned += 1
            msg = check_file(path)
            if msg:
                findings.append(msg)

    for msg in findings:
        print(msg)
    if findings:
        print(f"\ncheck_utf8: {len(findings)} fil(er) er ikke UTF-8 (NFR-017).")
        return 1
    print(f"check_utf8: OK — {scanned} kildefiler, alle UTF-8.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
