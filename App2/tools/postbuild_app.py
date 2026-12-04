#!/usr/bin/env python3
"""
postbuild_app.py — App2's postbuild: hex-vagt og versioneret app-image (#16, FR-1101, PRD §9.61).

Hvorfor: BTL 1.0 skriver bin-filen fra 0x9D000000 uden hegn og overser tavst en fil med et
forkert navn. 1.0's postbuild.cmd lavede bin'en uden at se på hex'en, så et forkert placeret
image blev forskudt eller for stort uden en fejl. Her afvises det, før der skrives en fil.

Danner app-bin'en i dist-mappen ud fra App2/src/cfg/cfg_version.h og git-tilstanden.

Navnepolitik (Michael, 2026-12-04): releasenavnet er reserveret til en release.
  - Release: <binFileName><firmwareVersion>.bin, fx FW58403_Ver_2.0.bin. Dannes kun, når HEAD har
    tagget v<firmwareVersion>, og arbejdskopien er ren (sporede filer).
  - Testbyg (alt andet): <binFileName>0.<n>.bin, fx FW58403_Ver_0.431.bin. Major 0 er reserveret
    til test, og <n> er antal commits på HEAD. BTL 1.0 installerer filen direkte, men den taber
    altid til en release på samme stick, og det nyeste testbyg vinder blandt flere. I en shallow
    klon er <n> ikke det rigtige antal.
  - Kan git ikke læses, bliver navnet <binFileName>0.0.bin. Aldrig releasenavnet.
  - Ved siden af bin'en skrives en .txt med commit, tilstand og den version, bygget sigter mod.
Firmwaren følger samme regel (FR-1202): prebuild_app.py skriver versionsteksten til [BOOT]-linjen i
den genererede cfg/cfg_build_gen.h, "2.0" i en release og "2.0 (test 0.431 0123abc+)" i et testbyg
('+' = ændringer i arbejdskopien). $8:00; og servicestickens kvittering siger altid firmwareVersion.

Tjek (alle skal holde, ellers skrives ingen fil, og exit er 1):
  - firmwareVersion har formen <maj>.<min> med tal (BTL/src/filenameCheck.c, parse_fw_longname),
    og major er ikke 0.
  - Et rent HEAD med et andet releasetag (v<maj>.<min>) end firmwareVersion er en fejl: enten
    mangler versionen at blive talt op, eller tagget sidder forkert.
  - binFileName er BTL 1.0's FW_PREFIX (samme fil). Mangler BTL-kilden, er det en fejl.
  - Hex'en er gyldig: checksummer, kendte recordtyper, præcis én EOF sidst, ingen byte skrevet to
    gange.
  - Alle bytes ligger i app-flashen 0x1D000000–0x1D1FFFFF, og den laveste adresse er 0x1D000000.
    Ellers begynder bin'en et forkert sted, og BTL 1.0 skriver den forskudt.
  - Hop-ordet på 0x1D000200 findes og er ikke 0xFFFFFFFF (BTL 1.0 starter ellers ikke appen).
  - Bin'en og filnavnet er enige: den genererede header har netop den versionstekst, navnet svarer
    til, et testbyg indeholder teksten, og en release indeholder intet testmærke. Ellers er
    headeren forældet (git-tilstanden er ændret under bygget, eller pre-steppet har ikke kørt).

Gamle bin- og tekstfiler slettes først, så et rødt byg aldrig efterlader en fil, der ligner en release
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
import subprocess
import sys
import time
from pathlib import Path
from typing import NamedTuple

ROOT = Path(__file__).resolve().parents[2]
VERSION_HEADER = ROOT / "App2" / "src" / "cfg" / "cfg_version.h"
BTL_FILENAME_SOURCE = ROOT / "BTL" / "src" / "filenameCheck.c"
BUILD_HEADER = ROOT / "App2" / "src" / "cfg" / "cfg_build_gen.h"  # skrives af prebuild_app.py
BUILD_TEXT_DEFINE = "CFG_BUILD_VERSION_TEXT"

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
STALE_PATTERNS = ("FW*_Ver_*.bin", "FW*_Ver_*.bin.tmp", "FW*_Ver_*.txt")

# Navnepolitikken: major 0 er testbyg, og releasetagget er v<maj>.<min>.
TEST_MAJOR = 0
UNKNOWN_COUNT = 0
KIND_RELEASE, KIND_TEST = "release", "test"
_RELEASE_TAG = re.compile(r"v[0-9]+\.[0-9]+")
TEST_MARK = " (test "       # findes kun i et testbygs versionstekst
SHORT_COMMIT_LEN = 7
DIRTY_MARK = "+"
UNKNOWN_COMMIT = "ukendt"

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


class GitState(NamedTuple):
    commit: str
    clean: bool   # ingen ændringer i sporede filer
    tags: tuple   # tags på HEAD
    count: int    # antal commits på HEAD


def read_git_state(root):
    """Git-tilstanden for repoet, eller None hvis den ikke kan læses (ingen git, intet repo)."""
    def git(*args):
        return subprocess.run(["git", "-C", str(root), *args],
                              capture_output=True, text=True, check=True).stdout
    try:
        return GitState(commit=git("rev-parse", "HEAD").strip(),
                        clean=not git("status", "--porcelain", "--untracked-files=no").strip(),
                        tags=tuple(git("tag", "--points-at", "HEAD").split()),
                        count=int(git("rev-list", "--count", "HEAD").strip()))
    except (OSError, subprocess.CalledProcessError, ValueError):
        return None


class Identity(NamedTuple):
    kind: str          # KIND_RELEASE eller KIND_TEST
    reason: str
    file_version: str  # tallet i filnavnet: firmwareVersion i en release, 0.<n> i et testbyg
    text: str          # versionsteksten i [BOOT]-linjen


def build_identity(version, state):
    """Navnepolitikken for filnavn og [BOOT]-tekst. Returnerer (Identity, []) eller (None, fejlliste)."""
    release_tag = f"v{version}"

    def test(reason):
        if state is None:
            number, commit = f"{TEST_MAJOR}.{UNKNOWN_COUNT}", UNKNOWN_COMMIT
        else:
            number = f"{TEST_MAJOR}.{state.count}"
            commit = state.commit[:SHORT_COMMIT_LEN] + ("" if state.clean else DIRTY_MARK)
        return Identity(KIND_TEST, reason, number, f"{version}{TEST_MARK}{number} {commit})"), []

    if state is None:
        return test("git-tilstanden kunne ikke læses")
    if not state.clean:
        return test("arbejdskopien har ændringer")
    if release_tag in state.tags:
        return Identity(KIND_RELEASE, f"rent HEAD med tagget {release_tag}", version, version), []
    other = sorted(t for t in state.tags if _RELEASE_TAG.fullmatch(t))
    if other:
        return None, [f'HEAD har releasetagget {", ".join(other)}, men firmwareVersion '
                      f'er "{version}" — tal versionen op, eller flyt tagget']
    return test(f"HEAD har ikke tagget {release_tag}")


def choose_name(prefix, version, state):
    """Returnerer (filnavn, art, begrundelse, fejlliste)."""
    ident, errors = build_identity(version, state)
    if errors:
        return None, None, None, errors
    return f"{prefix}{ident.file_version}.bin", ident.kind, ident.reason, []


def check_build_text(ident, build_header, image):
    """Fejlliste, hvis den genererede header eller bin'en ikke passer til identiteten."""
    stale = "kør pre-steppet igen (et rent byg)"
    if not build_header.is_file():
        return [f"den genererede header mangler: {build_header} — {stale}"]
    text, err = read_define(build_header.read_text(encoding="utf-8"), BUILD_TEXT_DEFINE)
    if err:
        return [f"{build_header.name}: {err}"]
    if text != ident.text:
        return [f'{build_header.name} siger "{text}", men bygget er "{ident.text}" — {stale}']
    if ident.kind == KIND_TEST and ident.text.encode("ascii") + b"\x00" not in image:
        return [f'bin\'en indeholder ikke versionsteksten "{ident.text}" — {stale}']
    if ident.kind == KIND_RELEASE and TEST_MARK.encode("ascii") in image:
        return [f"bin'en indeholder et testmærke, men navnet er en release — {stale}"]
    return []


def info_text(name, kind, reason, version, state):
    """Indholdet af tekstfilen ved siden af bin'en."""
    lines = [f"fil:      {name}",
             f"art:      {kind} ({reason})",
             f"version:  {version} (firmwareVersion, det firmwaren selv melder)"]
    if state is None:
        lines.append("commit:   ukendt")
    else:
        lines.append(f"commit:   {state.commit}{'' if state.clean else ' + ændringer i arbejdskopien'}")
        lines.append(f"tags:     {', '.join(state.tags) if state.tags else 'ingen'}")
    lines.append(f"bygget:   {time.strftime('%Y-%m-%d %H:%M:%S')}")
    return "\n".join(lines) + "\n"


def read_naming(version_header, btl_source):
    """Returnerer (binFileName, firmwareVersion, []) eller (None, None, fejlliste)."""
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
    elif version is not None and int(version.split(".")[0]) == TEST_MAJOR:
        errors.append(f'firmwareVersion "{version}" har major {TEST_MAJOR}, som er reserveret til testbyg')
    if prefix is not None and btl_prefix is not None and prefix.lower() != btl_prefix.lower():
        errors.append(f'binFileName "{prefix}" er ikke BTL 1.0\'s FW_PREFIX "{btl_prefix}" '
                      f"— BTL 1.0 overser filen tavst")
    if errors:
        return None, None, errors
    return prefix, version, []


def run(dist_dir, base, version_header=VERSION_HEADER, btl_source=BTL_FILENAME_SOURCE,
        git_state=read_git_state, build_header=BUILD_HEADER):
    """Rydder, tjekker og skriver bin'en. Returnerer exit-kode (0 = OK).

    git_state(rod) -> GitState eller None; udskiftes af en attrap i testen."""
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
    ident = state = None
    prefix, version, name_errors = read_naming(Path(version_header), Path(btl_source))
    errors += name_errors
    if not name_errors:
        state = git_state(ROOT)
        ident, policy_errors = build_identity(version, state)
        errors += policy_errors

    mem = {}
    app_hex = dist_dir / f"{base}.hex"
    if not app_hex.is_file():
        errors.append(f"hex ikke fundet: {app_hex}")
    else:
        mem, hex_errors = parse_hex(app_hex.read_text(encoding="ascii", errors="replace"))
        errors += [f"{app_hex.name}: {e}" for e in hex_errors]
        errors += [f"{app_hex.name}: {e}" for e in check_image(mem)]

    image = b""
    if not errors:
        image = image_bytes(mem)
        errors += check_build_text(ident, Path(build_header), image)

    if errors:
        for e in errors:
            print(f"[FEJL] {e}")
        print(f"postbuild_app: {len(errors)} fejl, ingen bin skrevet")
        return 1

    name, kind, reason = f"{prefix}{ident.file_version}.bin", ident.kind, ident.reason
    out = dist_dir / name
    tmp = dist_dir / f"{name}.tmp"
    tmp.write_bytes(image)
    tmp.replace(out)
    out.with_suffix(".txt").write_text(info_text(name, kind, reason, version, state), encoding="utf-8")
    print(f"postbuild_app: {out.name} ({len(image)} B, {len(mem)} B data)")
    print(f"postbuild_app: {kind} — {reason}")
    print(f"postbuild_app: samlet hex med BTL 1.0 laves ikke endnu (#{FULL_HEX_ISSUE})")
    return 0


def main(argv):
    if len(argv) != 3:
        print("brug: postbuild_app.py <dist-mappe> <basenavn>")
        return 1
    return run(argv[1], argv[2])


if __name__ == "__main__":
    sys.exit(main(sys.argv))
