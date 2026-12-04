#!/usr/bin/env python3
"""
prebuild_app.py — App2's pre-step: skriver versionsteksten til [BOOT]-linjen (FR-1202, FR-1101).

Hvorfor: releasenavnet og release-teksten er reserveret til en release. Firmwaren skal selv melde,
om den er et testbyg, og den regel skal være den samme som filnavnets. Reglen ligger derfor ét
sted (postbuild_app.build_identity), og dette script skriver resultatet til en header, som app.c
inkluderer:

  App2/src/cfg/cfg_build_gen.h      (genereret, ignoreret i git, rettes aldrig i hånden)
    #define CFG_BUILD_VERSION_TEXT "2.0"                          i en release
    #define CFG_BUILD_VERSION_TEXT "2.0 (test 0.431 0123abc+)"    i et testbyg

Headeren skrives kun, når indholdet er ændret, så et uændret byg ikke kompilerer app.c igen.
postbuild_app.py tjekker bagefter, at headeren og bin'en passer til filnavnet.

Brug (fra prebuild.cmd):
  python App2/tools/prebuild_app.py
Exit 0 = OK, 1 = fejl (listet på stdout).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import postbuild_app as pb  # noqa: E402

# app.c's linjebuffer er dimensioneret til denne længde (APP_BOOT_VERSION_TEXT_MAX).
MAX_TEXT_LEN = 40


def header_text(text):
    return ("/* GENERERET af tools/prebuild_app.py ved hvert byg. Ret ikke i hånden, og commit ikke.\n"
            " * Versionsteksten til [BOOT]-linjen (FR-1202): firmwareVersion i en release, ellers med\n"
            " * testmærke, testnummer og commit. Reglen står i tools/postbuild_app.py. */\n"
            "#pragma once\n"
            "\n"
            f'#define {pb.BUILD_TEXT_DEFINE} "{text}"\n')


def run(version_header=pb.VERSION_HEADER, btl_source=pb.BTL_FILENAME_SOURCE,
        git_state=pb.read_git_state, build_header=pb.BUILD_HEADER):
    """Skriver headeren. Returnerer exit-kode (0 = OK). Ved fejl slettes en gammel header."""
    build_header = Path(build_header)
    _, version, errors = pb.read_naming(Path(version_header), Path(btl_source))
    ident = None
    if not errors:
        ident, errors = pb.build_identity(version, git_state(pb.ROOT))
    if not errors and len(ident.text) > MAX_TEXT_LEN:
        errors = [f'versionsteksten "{ident.text}" er længere end {MAX_TEXT_LEN} tegn']
    if errors:
        build_header.unlink(missing_ok=True)
        for e in errors:
            print(f"[FEJL] {e}")
        print(f"prebuild_app: {len(errors)} fejl, {build_header.name} ikke skrevet")
        return 1

    content = header_text(ident.text)
    if not build_header.is_file() or build_header.read_text(encoding="utf-8") != content:
        build_header.write_text(content, encoding="utf-8", newline="\n")
    print(f'prebuild_app: {ident.kind} — "{ident.text}" ({ident.reason})')
    return 0


if __name__ == "__main__":
    sys.exit(run())
