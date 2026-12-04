#!/usr/bin/env python3
"""
check_btl_contract.py — bootloader-triggeren i App2 skal matche BTL'ens (#22, PRD §4.13, FR-1101).

`drv_sysio.c` skriver et mønster på en fast RAM-adresse og laver et software-reset, når appen vil
have bootloaderen til at blive stående (FR-1100). Mønster, adresse og længde er en kopi af BTL'ens
værdier. Appen inkluderer ikke bootloaderens header, for de to projekter bygges hver for sig, så
denne vagt er det eneste, der holder kopien fast. Driver den, fejler håndtrykket tavst: appen
resetter, og bootloaderen hopper lige tilbage til appen.

Vagten er porteret fra D333 (`SW_U3_REBUILD/tools/check_btl_contract.py` @ `fe1787d`) med tre
forskelle:
  - Mangler en BTL-fil, er det en fejl (exit 2). BTL ligger i samme repo (PRD §8). D333's vagt
    springer over med exit 0.
  - Mønstret læses også fra den kode, der faktisk sammenligner (`BTL/src/app.c`), ikke kun fra
    eksemplet i kommentaren i `bootloader_common.h`. Antallet af ord, BTL'en sammenligner, tjekkes.
  - App2 har endnu intet persistent slot i `.persist`. D333's tjek af slottet (#338) er derfor
    ikke porteret. Dukker der et slot op i App2/src, fejler vagten, indtil den del er porteret.

Brug:  python3 tools/check_btl_contract.py [--drv <fil>] [--btl-header <fil>] [--btl-app <fil>]
                                           [--src-root <mappe>]
       (default: repoets egne filer)
Exit:  0 = kontrakten holder, 1 = drift, 2 = en fil mangler.
"""
import argparse
import re
import sys
from pathlib import Path

APP2 = Path(__file__).resolve().parent.parent
REPO = APP2.parent
DEFAULT_DRV = APP2 / "src" / "drv" / "drv_sysio.c"
DEFAULT_BTL_HEADER = REPO / "BTL" / "src" / "config" / "default" / "bootloader" / "bootloader_common.h"
DEFAULT_BTL_APP = REPO / "BTL" / "src" / "app.c"
DEFAULT_SRC_ROOT = APP2 / "src"

BYTES_PER_WORD = 4
NUM = r"\(?\s*(0[xX][0-9A-Fa-f]+|\d+)[uUlL]*\s*\)?"
KVA1 = r"KVA0_TO_KVA1\(\s*(0[xX][0-9A-Fa-f]+)[uUlL]*\s*\)"

# Et persistent slot i App2 kræver resten af D333's vagt (.persist først i kseg0_data_mem,
# cachelinje-alignment, størrelse og magic != mønster, PRD §9.60).
PERSIST_USE = re.compile(r'section\s*\(\s*"\.persist|__attribute__\s*\(\(\s*persistent')
EXCLUDED_DIRS = {"config"}   # MCC-genereret


class ContractError(Exception):
    pass


def _define(text: str, name: str, value: str, path: Path) -> int:
    m = re.search(r"^[ \t]*#[ \t]*define[ \t]+" + name + r"[ \t]+" + value, text, re.M)
    if not m:
        raise ContractError(f"kan ikke finde eller tolke `#define {name}` i {path.as_posix()}")
    return int(m.group(1), 0)


def read_drv(text: str, path: Path) -> dict:
    return {
        "pattern": _define(text, "DRVSYSIO_BTL_PATTERN", NUM, path),
        "ram": _define(text, "DRVSYSIO_BTL_RAM_START", KVA1, path),
        "words": _define(text, "DRVSYSIO_BTL_WORDS", NUM, path),
    }


def read_btl(header: str, header_path: Path, app: str, app_path: Path) -> dict:
    # Eksemplet i headerens kommentar er MCC's dokumentation af mønstret (D333 læser det samme).
    documented = [int(v, 16) for v in re.findall(r"sram\[\d+\]\s*=\s*0[xX]([0-9A-Fa-f]+)", header)]
    if not documented:
        raise ContractError(f"kan ikke finde mønstret (`sram[n] = 0x…`) i {header_path.as_posix()}")
    # Ordene, bootloader_Trigger() sammenligner med mønstret.
    compared = sorted({int(i) for i in
                       re.findall(r"BTL_TRIGGER_PATTERN\s*==\s*ramStart\[(\d+)\]", app)})
    if not compared:
        raise ContractError("kan ikke finde sammenligningen `BTL_TRIGGER_PATTERN == ramStart[n]` "
                            f"i {app_path.as_posix()}")
    return {
        "pattern": _define(app, "BTL_TRIGGER_PATTERN", NUM, app_path),
        "documented": documented,
        "compared": compared,
        "ram": _define(header, "BTL_TRIGGER_RAM_START", KVA1, header_path),
        "len": _define(header, "BTL_TRIGGER_LEN", NUM, header_path),
    }


def compare(drv: dict, btl: dict) -> list:
    problems = []
    if drv["pattern"] != btl["pattern"]:
        problems.append(f"mønster: drv_sysio=0x{drv['pattern']:08X}, BTL app.c=0x{btl['pattern']:08X}")
    wrong_doc = sorted({v for v in btl["documented"] if v != btl["pattern"]})
    if wrong_doc:
        problems.append("mønster: bootloader_common.h dokumenterer "
                        + ", ".join(f"0x{v:08X}" for v in wrong_doc)
                        + f", men BTL app.c sammenligner med 0x{btl['pattern']:08X}")
    if drv["ram"] != btl["ram"]:
        problems.append(f"RAM-adresse: drv_sysio=0x{drv['ram']:08X}, BTL=0x{btl['ram']:08X}")
    drv_len = drv["words"] * BYTES_PER_WORD
    if drv_len != btl["len"]:
        problems.append(f"længde: drv_sysio={drv_len} B ({drv['words']} ord), "
                        f"BTL_TRIGGER_LEN={btl['len']} B")
    if btl["compared"] != list(range(drv["words"])):
        problems.append(f"ord: BTL sammenligner ramStart{btl['compared']}, "
                        f"drv_sysio skriver ord 0..{drv['words'] - 1}")
    return problems


def find_persist_use(src_root: Path) -> list:
    hits = []
    for path in sorted(src_root.rglob("*")):
        if path.suffix.lower() not in (".c", ".h") or not path.is_file():
            continue
        if EXCLUDED_DIRS.intersection(path.relative_to(src_root).parts):
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for n, line in enumerate(text.splitlines(), 1):
            if PERSIST_USE.search(line):
                hits.append(f"{path.as_posix()}:{n}")
    return hits


def main(argv) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    ap.add_argument("--drv", type=Path, default=DEFAULT_DRV)
    ap.add_argument("--btl-header", type=Path, default=DEFAULT_BTL_HEADER)
    ap.add_argument("--btl-app", type=Path, default=DEFAULT_BTL_APP)
    ap.add_argument("--src-root", type=Path, default=DEFAULT_SRC_ROOT)
    args = ap.parse_args(argv[1:])

    for path in (args.drv, args.btl_header, args.btl_app):
        if not path.is_file():
            print(f"check_btl_contract: finder ikke {path} — vagten kan ikke springes over, "
                  "for BTL ligger i samme repo (PRD §8).", file=sys.stderr)
            return 2
    if not args.src_root.is_dir():
        print(f"check_btl_contract: finder ikke {args.src_root}", file=sys.stderr)
        return 2

    def text(path):
        return path.read_text(encoding="utf-8", errors="replace")

    try:
        drv = read_drv(text(args.drv), args.drv)
        btl = read_btl(text(args.btl_header), args.btl_header, text(args.btl_app), args.btl_app)
    except ContractError as e:
        print(f"check_btl_contract: FEJL — {e}")
        return 1

    problems = compare(drv, btl)
    if problems:
        print("check_btl_contract: FEJL — drv_sysio's bootloader-trigger driver fra BTL'ens:")
        for p in problems:
            print(f"  - {p}")
        print("Kontrakten er BTL 1.0's og flytter sig ikke (PRD §4.13). Ret kopien i drv_sysio.c, "
              "ellers fejler reset-til-bootloader tavst.")
        return 1

    persist = find_persist_use(args.src_root)
    if persist:
        print("check_btl_contract: FEJL — App2 har fået persistent RAM, men vagtens tjek af slottet "
              "er ikke porteret:")
        for hit in persist:
            print(f"  - {hit}")
        print("Slottet deler adresse med triggeren. Portér #338-delen af D333's "
              "check_btl_contract.py (.persist først i kseg0_data_mem, alignment, størrelse, "
              "magic != mønster, PRD §9.60).")
        return 1

    print(f"check_btl_contract: OK — mønster=0x{drv['pattern']:08X}, RAM=0x{drv['ram']:08X}, "
          f"{drv['words'] * BYTES_PER_WORD} B matcher BTL'en. Intet persistent slot i App2 endnu.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
