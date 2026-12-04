#!/usr/bin/env python3
"""
postbuild_app.py — App2's postbuild: hex-vagt og versioneret app-image (#16, FR-1101, PRD §9.61).

Hvorfor: BTL 1.0 skriver bin-filen fra 0x9D000000 uden hegn og overser tavst en fil med et
forkert navn. 1.0's postbuild.cmd lavede bin'en uden at se på hex'en, så et forkert placeret
image blev forskudt eller for stort uden en fejl. Her afvises det, før der skrives en fil.

Danner <binFileName><firmwareVersion>.bin i dist-mappen ud fra App2/src/cfg/cfg_version.h.

Tjek (alle skal holde, ellers skrives ingen fil, og exit er 1):
  - firmwareVersion har formen <maj>.<min> med tal (BTL/src/filenameCheck.c, parse_fw_longname).
  - binFileName er BTL 1.0's FW_PREFIX (samme fil). Mangler BTL-kilden, er det en fejl.
  - Hex'en er gyldig: checksummer, kendte recordtyper, præcis én EOF sidst, ingen byte skrevet to
    gange.
  - Alle bytes ligger i app-flashen 0x1D000000–0x1D1FFFFF, og den laveste adresse er 0x1D000000.
    Ellers begynder bin'en et forkert sted, og BTL 1.0 skriver den forskudt.
  - Hop-ordet på 0x1D000200 findes og er ikke 0xFFFFFFFF (BTL 1.0 starter ellers ikke appen).

Gamle bin-filer slettes først, så et rødt byg aldrig efterlader en fil, der ligner en release
(CONVENTIONS, "Byg-værktøjer"). Et debug-byg laver ingen fil (PS-007: MPLAB laver ingen hex dér).

Bin'en skrives her og ikke med xc32-objcopy som i 1.0 og D333. Huller fyldes med 0x00, som
objcopy gør, så resultatet er det samme, og det er den testede kode, der laver filen.

Den samlede hex med den frosne BTL 1.0-hex (PRD §9.61) laves ikke endnu, se FULL_HEX_ISSUE.

Brug (fra postbuild.cmd):
  python App2/tools/postbuild_app.py <dist-mappe> <basenavn>
  hvor <basenavn>.hex ligger i dist-mappen, og <basenavn> er ${PROJECTNAME}.${IMAGE_TYPE}.
Exit 0 = OK, 1 = fejl (listet på stdout).
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VERSION_HEADER = ROOT / "App2" / "src" / "cfg" / "cfg_version.h"
BTL_FILENAME_SOURCE = ROOT / "BTL" / "src" / "filenameCheck.c"

# Bindingerne fra PRD §4.13 (BTL/src/config/default/bootloader/bootloader_common.h).
APP_FLASH_START = 0x1D000000
APP_FLASH_SIZE = 0x200000
APP_FLASH_END = APP_FLASH_START + APP_FLASH_SIZE  # første adresse efter app-flashen
JUMP_WORD_ADDR = 0x1D000200
JUMP_WORD_SIZE = 4
ERASED_BYTE = 0xFF
GAP_FILL = 0x00  # som xc32-objcopy -O binary

PHYSICAL_MASK = 0x1FFFFFFF  # KSEG0/KSEG1 -> fysisk adresse

REC_DATA, REC_EOF, REC_ELA, REC_START = 0x00, 0x01, 0x04, 0x05

DEBUG_SUFFIX = ".debug"
STALE_PATTERNS = ("FW*_Ver_*.bin", "FW*_Ver_*.bin.tmp")

# Navngiven undtagelse (CONVENTIONS, "Byg-værktøjer"): den samlede hex kræver den frosne
# BTL 1.0-hex i repoet, og den kommer med #22. Fjern undtagelsen dér.
FULL_HEX_ISSUE = 22

_VERSION = re.compile(r"[0-9]+\.[0-9]+")


def parse_hex(text):
    """Intel-HEX -> ({fysisk adresse: byte}, fejlliste)."""
    mem, errors = {}, []
    base = 0
    eof_seen = False
    doubles = 0
    for no, raw in enumerate(text.splitlines(), start=1):
        line = raw.strip()
        if not line:
            continue
        if eof_seen:
            errors.append(f"linje {no}: record efter EOF")
            break
        if not line.startswith(":"):
            errors.append(f"linje {no}: mangler ':'")
            continue
        try:
            rec = bytes.fromhex(line[1:])
        except ValueError:
            errors.append(f"linje {no}: ikke hex")
            continue
        if len(rec) < 5 or len(rec) != rec[0] + 5:
            errors.append(f"linje {no}: forkert længde")
            continue
        if sum(rec) & 0xFF:
            errors.append(f"linje {no}: forkert checksum")
            continue
        count, offset, rtype, data = rec[0], (rec[1] << 8) | rec[2], rec[3], rec[4:-1]
        if rtype == REC_DATA:
            for i, value in enumerate(data):
                addr = (base + offset + i) & PHYSICAL_MASK
                if addr in mem:
                    doubles += 1
                mem[addr] = value
        elif rtype == REC_EOF:
            eof_seen = True
        elif rtype == REC_ELA:
            if count != 2:
                errors.append(f"linje {no}: ELA-record med længde {count}")
                continue
            base = ((data[0] << 8) | data[1]) << 16
        elif rtype == REC_START:
            pass
        else:
            errors.append(f"linje {no}: ukendt recordtype {rtype:02X}")
    if not eof_seen:
        errors.append("ingen EOF-record")
    if doubles:
        errors.append(f"{doubles} byte er skrevet to gange")
    return mem, errors


def check_image(mem):
    """Fejlliste for et image, der ikke kan installeres rigtigt af BTL 1.0."""
    if not mem:
        return ["hex'en har ingen data"]
    errors = []
    outside = sorted(a for a in mem if not APP_FLASH_START <= a < APP_FLASH_END)
    if outside:
        errors.append(f"{len(outside)} byte uden for app-flashen "
                      f"{APP_FLASH_START:08X}–{APP_FLASH_END - 1:08X} (første på {outside[0]:08X})")
    lowest = min(mem)
    if lowest != APP_FLASH_START:
        errors.append(f"laveste adresse er {lowest:08X}, ikke {APP_FLASH_START:08X} "
                      f"— bin'en ville blive skrevet forskudt")
    jump = [mem.get(JUMP_WORD_ADDR + i) for i in range(JUMP_WORD_SIZE)]
    if None in jump:
        errors.append(f"hop-ordet på {JUMP_WORD_ADDR:08X} mangler — er app_mz.ld aktiv?")
    elif all(b == ERASED_BYTE for b in jump):
        errors.append(f"hop-ordet på {JUMP_WORD_ADDR:08X} er FFFFFFFF — BTL 1.0 starter ikke appen")
    return errors


def image_bytes(mem):
    """Rå bin fra APP_FLASH_START til højeste adresse. Kald kun efter en grøn check_image."""
    image = bytearray([GAP_FILL]) * (max(mem) - APP_FLASH_START + 1)
    for addr, value in mem.items():
        image[addr - APP_FLASH_START] = value
    return bytes(image)


def read_define(text, name):
    """Returnerer (streng, None) for præcis én '#define <name> "<streng>"', ellers (None, fejl)."""
    found = re.findall(r'^[ \t]*#[ \t]*define[ \t]+' + re.escape(name) + r'[ \t]+"([^"]*)"',
                       text, flags=re.MULTILINE)
    if not found:
        return None, f'#define {name} "…" ikke fundet'
    if len(found) > 1:
        return None, f"#define {name} findes {len(found)} gange"
    return found[0], None


def bin_name(version_header, btl_source):
    """Returnerer (filnavn, []) eller (None, fejlliste)."""
    errors = []
    prefix = version = btl_prefix = None
    if not version_header.is_file():
        errors.append(f"versionsheader ikke fundet: {version_header}")
    else:
        text = version_header.read_text(encoding="utf-8")
        prefix, err = read_define(text, "binFileName")
        if err:
            errors.append(f"{version_header.name}: {err}")
        version, err = read_define(text, "firmwareVersion")
        if err:
            errors.append(f"{version_header.name}: {err}")
    if not btl_source.is_file():
        errors.append(f"BTL-kilden med filnavnsreglen ikke fundet: {btl_source}")
    else:
        # BTL 1.0's kilde er ikke UTF-8. latin-1 læser alle bytes, og definen er ren ASCII.
        btl_prefix, err = read_define(btl_source.read_text(encoding="latin-1"), "FW_PREFIX")
        if err:
            errors.append(f"{btl_source.name}: {err}")

    if version is not None and not _VERSION.fullmatch(version):
        errors.append(f'firmwareVersion "{version}" har ikke formen <maj>.<min> med tal '
                      f"— BTL 1.0 overser filen tavst")
    if prefix is not None and btl_prefix is not None and prefix.lower() != btl_prefix.lower():
        errors.append(f'binFileName "{prefix}" er ikke BTL 1.0\'s FW_PREFIX "{btl_prefix}" '
                      f"— BTL 1.0 overser filen tavst")
    if errors:
        return None, errors
    return f"{prefix}{version}.bin", []


def run(dist_dir, base, version_header=VERSION_HEADER, btl_source=BTL_FILENAME_SOURCE):
    """Rydder, tjekker og skriver bin'en. Returnerer exit-kode (0 = OK)."""
    dist_dir = Path(dist_dir)
    if base.lower().endswith(DEBUG_SUFFIX):
        print("postbuild_app: debug-byg, ingen bin")
        return 0
    if not dist_dir.is_dir():
        print(f"[FEJL] dist-mappen findes ikke: {dist_dir}")
        return 1
    for pattern in STALE_PATTERNS:
        for stale in dist_dir.glob(pattern):
            stale.unlink()

    errors = []
    name, name_errors = bin_name(Path(version_header), Path(btl_source))
    errors += name_errors

    mem = {}
    app_hex = dist_dir / f"{base}.hex"
    if not app_hex.is_file():
        errors.append(f"hex ikke fundet: {app_hex}")
    else:
        mem, hex_errors = parse_hex(app_hex.read_text(encoding="ascii", errors="replace"))
        errors += [f"{app_hex.name}: {e}" for e in hex_errors]
        errors += [f"{app_hex.name}: {e}" for e in check_image(mem)]

    if errors:
        for e in errors:
            print(f"[FEJL] {e}")
        print(f"postbuild_app: {len(errors)} fejl, ingen bin skrevet")
        return 1

    image = image_bytes(mem)
    out = dist_dir / name
    tmp = dist_dir / f"{name}.tmp"
    tmp.write_bytes(image)
    tmp.replace(out)
    print(f"postbuild_app: {out.name} ({len(image)} B, {len(mem)} B data)")
    print(f"postbuild_app: samlet hex med BTL 1.0 laves ikke endnu (#{FULL_HEX_ISSUE})")
    return 0


def main(argv):
    if len(argv) != 3:
        print("brug: postbuild_app.py <dist-mappe> <basenavn>")
        return 1
    return run(argv[1], argv[2])


if __name__ == "__main__":
    sys.exit(main(sys.argv))
