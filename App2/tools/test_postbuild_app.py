#!/usr/bin/env python3
"""
test_postbuild_app.py — selvtest af postbuild_app.py og prebuild_app.py (#16, FR-1101, FR-1202). Hver test bygger en
syntetisk hex og dist-mappe i en temp-mappe, så den hverken afhænger af eller rører et byg.
Kontrakt-testene til sidst læser repoets egne filer (cfg_version.h og BTL 1.0's filenameCheck.c).

Brug:  python3 tools/test_postbuild_app.py      (ctest: postbuild_app_selftest)
"""
import contextlib
import hashlib
import io
import os
import re
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import postbuild_app as pb  # noqa: E402
import prebuild_app as pre  # noqa: E402

BASE = "SW58403.X.production"
EOF = ":00000001FF"


def record(rtype, offset, data=b""):
    body = bytes([len(data), (offset >> 8) & 0xFF, offset & 0xFF, rtype]) + bytes(data)
    return ":" + (body + bytes([(-sum(body)) & 0xFF])).hex().upper()


def make_hex(segments, eof=True):
    """segments: [(adresse, bytes)]. Én ELA-record og én data-record pr. segment (højst 255 B)."""
    lines = []
    for addr, data in segments:
        lines.append(record(pb.REC_ELA, 0, bytes([(addr >> 24) & 0xFF, (addr >> 16) & 0xFF])))
        lines.append(record(pb.REC_DATA, addr & 0xFFFF, data))
    if eof:
        lines.append(EOF)
    return "\n".join(lines) + "\n"


# Et gyldigt image: data fra app-start, et hul, og et hop-ord på 0x1D000200.
GOOD_SEGMENTS = [(0x1D000000, b"\x11\x22\x33\x44"), (0x1D000200, b"\xA0\xB1\xC2\xD3\xE4")]
GOOD_HEX = make_hex(GOOD_SEGMENTS)

VERSION_H = '#pragma once\n#define binFileName     "FW58403_Ver_"\n#define firmwareVersion "2.0"\n'
BTL_C = '#define FW_PREFIX   "FW58403_Ver_"               // \xe9t sted\n'

COMMIT = "0123456789abcdef0123456789abcdef01234567"
TEST_STATE = pb.GitState(commit=COMMIT, clean=True, tags=(), count=431)
RELEASE_STATE = TEST_STATE._replace(tags=("v2.0",))
TEST_FILES = ["FW58403_Ver_0.431.bin", "FW58403_Ver_0.431.txt"]
TEST_TEXT = "2.0 (test 0.431 0123456)"
TEXT_ADDR = 0x1D000300  # her ligger versionsteksten i det syntetiske image
AUTO = object()

# En syntetisk frossen bootloader: kode i boot flash og et config-ord (PRD §9.61).
BTL_SEGMENTS = [(0x1FC00000, b"\xB0\xB1\xB2\xB3"), (0x1FC0FFC8, b"\xB9\xFE\x74\x5F")]
BTL_HEX = make_hex(BTL_SEGMENTS)
BTL_NAME = "btl_Helios_v1.0_271ed26.hex"
FULL_TEST = "Helios_full_FW0.431_BTL1.0.hex"
FULL_RELEASE = "Helios_full_FW2.0_BTL1.0.hex"


def quiet(func, *args):
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        rc = func(*args)
    return rc, out.getvalue()


class Sandbox:
    """Temp-mappe med dist, versionsheader, BTL-kilde, genereret header og frossen BTL-hex.

    Som i et rigtigt byg kører pre-steppet først (prebuild=True), og image'et indeholder den
    versionstekst, pre-steppet skrev (image_text=AUTO). run() returnerer (exit-kode, udskrift)."""

    def __init__(self, tmp, hex_text=AUTO, version_h=VERSION_H, btl_c=BTL_C, state=TEST_STATE,
                 prebuild=True, image_text=AUTO, btl_hex=BTL_HEX, btl_sha=AUTO, btl_name=BTL_NAME):
        self.state = state
        self.release = Path(tmp) / "release"
        self.release.mkdir()
        if btl_hex is not None:
            (self.release / btl_name).write_bytes(btl_hex.encode("ascii"))
        if btl_sha is AUTO:
            btl_sha = hashlib.sha256((btl_hex or "").encode("ascii")).hexdigest()
        self.btl_sha = btl_sha
        self.dist = Path(tmp) / "dist"
        self.dist.mkdir()
        self.header = Path(tmp) / "cfg_version.h"
        self.btl = Path(tmp) / "filenameCheck.c"
        self.build_header = Path(tmp) / "cfg_build_gen.h"
        if version_h is not None:
            self.header.write_text(version_h, encoding="utf-8")
        if btl_c is not None:
            self.btl.write_bytes(btl_c.encode("latin-1"))
        written = None
        if prebuild and self.prebuild()[0] == 0:
            written, _ = pb.read_define(self.build_header.read_text(encoding="utf-8"),
                                        pb.BUILD_TEXT_DEFINE)
        if image_text is AUTO:
            image_text = written
        if hex_text is AUTO:
            text = [(TEXT_ADDR, image_text.encode("ascii") + b"\x00")] if image_text else []
            hex_text = make_hex(GOOD_SEGMENTS + text)
        if hex_text is not None:
            (self.dist / f"{BASE}.hex").write_text(hex_text, encoding="ascii")

    def prebuild(self):
        return quiet(pre.run, self.header, self.btl, lambda root: self.state, self.build_header)

    def run(self, base=BASE):
        return quiet(pb.run, self.dist, base, self.header, self.btl, lambda root: self.state,
                     self.build_header, self.release, self.btl_sha)

    def bins(self):
        return sorted(p.name for p in self.dist.iterdir() if not p.name.endswith(".hex"))

    def fulls(self):
        """Alle hex-filer i dist ud over bygget egen app-hex."""
        return sorted(p.name for p in self.dist.glob("*.hex") if p.name != f"{BASE}.hex")


class ParseHex(unittest.TestCase):

    def test_gyldig_hex_giver_fysiske_adresser(self):
        mem, errors = pb.parse_hex(GOOD_HEX)
        self.assertEqual([], errors)
        self.assertEqual(9, len(mem))
        self.assertEqual(0x11, mem[0x1D000000])
        self.assertEqual(0xE4, mem[0x1D000204])

    def test_kseg0_adresse_bliver_fysisk(self):
        mem, errors = pb.parse_hex(make_hex([(0x9D000000, b"\x55")]))
        self.assertEqual([], errors)
        self.assertEqual({0x1D000000: 0x55}, mem)

    def test_forkert_checksum_er_fejl(self):
        bad = GOOD_HEX.replace(record(pb.REC_DATA, 0, b"\x11\x22\x33\x44"),
                               record(pb.REC_DATA, 0, b"\x11\x22\x33\x44")[:-2] + "00")
        _, errors = pb.parse_hex(bad)
        self.assertTrue(any("checksum" in e for e in errors), errors)

    def test_manglende_eof_er_fejl(self):
        _, errors = pb.parse_hex(make_hex(GOOD_SEGMENTS, eof=False))
        self.assertTrue(any("EOF" in e for e in errors), errors)

    def test_record_efter_eof_er_fejl(self):
        _, errors = pb.parse_hex(GOOD_HEX + record(pb.REC_DATA, 0x300, b"\x01") + "\n")
        self.assertTrue(any("efter EOF" in e for e in errors), errors)

    def test_ukendt_recordtype_er_fejl(self):
        _, errors = pb.parse_hex(record(0x02, 0, b"\x10\x00") + "\n" + GOOD_HEX)
        self.assertTrue(any("recordtype" in e for e in errors), errors)

    def test_byte_skrevet_to_gange_er_fejl(self):
        _, errors = pb.parse_hex(make_hex(GOOD_SEGMENTS + [(0x1D000002, b"\x99")]))
        self.assertTrue(any("to gange" in e for e in errors), errors)

    def test_afkortet_linje_er_fejl(self):
        _, errors = pb.parse_hex(":0400000011\n" + EOF + "\n")
        self.assertTrue(any("længde" in e for e in errors), errors)


class CheckImage(unittest.TestCase):

    def check(self, segments):
        mem, errors = pb.parse_hex(make_hex(segments))
        self.assertEqual([], errors)
        return pb.check_image(mem)

    def test_gyldigt_image_er_groent(self):
        self.assertEqual([], self.check(GOOD_SEGMENTS))

    def test_tom_hex_er_fejl(self):
        self.assertTrue(any("ingen data" in e for e in pb.check_image({})))

    def test_config_ord_i_boot_flash_er_fejl(self):
        errors = self.check(GOOD_SEGMENTS + [(0x1FC0FFC0, b"\xFF\xFF\xFF\xFF")])
        self.assertTrue(any("uden for app-flashen" in e and "1FC0FFC0" in e for e in errors), errors)

    def test_byte_under_app_flashen_er_fejl(self):
        errors = self.check(GOOD_SEGMENTS + [(0x1CFFFFFF, b"\x00")])
        self.assertTrue(any("uden for app-flashen" in e for e in errors), errors)
        self.assertTrue(any("laveste adresse" in e for e in errors), errors)

    def test_sidste_byte_i_app_flashen_er_groen(self):
        self.assertEqual([], self.check(GOOD_SEGMENTS + [(0x1D1FFFFF, b"\x00")]))

    def test_foerste_byte_efter_app_flashen_er_fejl(self):
        errors = self.check(GOOD_SEGMENTS + [(0x1D200000, b"\x00")])
        self.assertTrue(any("uden for app-flashen" in e and "1D200000" in e for e in errors), errors)

    def test_image_der_ikke_begynder_paa_app_start_er_fejl(self):
        errors = self.check([(0x1D000200, b"\xA0\xB1\xC2\xD3")])
        self.assertTrue(any("laveste adresse er 1D000200" in e for e in errors), errors)

    def test_manglende_hop_ord_er_fejl(self):
        errors = self.check([(0x1D000000, b"\x11\x22\x33\x44")])
        self.assertTrue(any("hop-ordet" in e and "mangler" in e for e in errors), errors)

    def test_slettet_hop_ord_er_fejl(self):
        errors = self.check([(0x1D000000, b"\x11"), (0x1D000200, b"\xFF\xFF\xFF\xFF")])
        self.assertTrue(any("FFFFFFFF" in e for e in errors), errors)


class Run(unittest.TestCase):

    def test_groent_byg_skriver_kun_bin_og_tekstfil(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp)
            rc, out = box.run()
            self.assertEqual(0, rc, out)
            self.assertEqual(TEST_FILES, box.bins())
            data = (box.dist / TEST_FILES[0]).read_bytes()
        self.assertEqual(0x300 + len(TEST_TEXT) + 1, len(data))
        self.assertEqual(b"\x11\x22\x33\x44", data[:4])
        self.assertEqual(bytes(0x1FC), data[4:0x200])  # hullet er fyldt med 0x00 som objcopy
        self.assertEqual(b"\xA0\xB1\xC2\xD3\xE4", data[0x200:0x205])
        self.assertEqual(TEST_TEXT.encode("ascii") + b"\x00", data[0x300:])

    def test_gammel_bin_slettes_ved_groent_byg(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp)
            (box.dist / "FW58403_Ver_1.9.bin").write_bytes(b"gammel")
            (box.dist / "FW58403_Ver_0.7.txt").write_bytes(b"gammel")
            rc, out = box.run()
            self.assertEqual(0, rc, out)
            self.assertEqual(TEST_FILES, box.bins())

    def test_roedt_byg_efterlader_ingen_bin(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, hex_text=make_hex([(0x1D000200, b"\xA0\xB1\xC2\xD3")]))
            (box.dist / "FW58403_Ver_2.0.bin").write_bytes(b"gammel")
            (box.dist / "FW58403_Ver_2.0.txt").write_bytes(b"gammel")
            rc, out = box.run()
            self.assertEqual(1, rc, out)
            self.assertIn("[FEJL]", out)
            self.assertEqual([], box.bins())

    def test_manglende_hex_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, hex_text=None)
            rc, out = box.run()
            self.assertEqual(1, rc, out)
            self.assertEqual([], box.bins())

    def test_manglende_dist_mappe_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp)
            box.dist = box.dist / "findes_ikke"
            rc, out = box.run()
        self.assertEqual(1, rc, out)

    def test_debug_byg_laver_ingen_bin_og_er_groent(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, hex_text=None)
            rc, out = box.run(base="SW58403.X.debug")
            self.assertEqual(0, rc, out)
            self.assertEqual([], box.bins())

    def test_versioner_som_btl_overser_er_fejl(self):
        for version in ("2.0.1", "2.0b", "v2.0", "2.", ".0", "2", "", "2,0", " 2.0"):
            with self.subTest(version=version), tempfile.TemporaryDirectory() as tmp:
                box = Sandbox(tmp, version_h=VERSION_H.replace('"2.0"', f'"{version}"'))
                rc, out = box.run()
                self.assertEqual(1, rc, out)
                self.assertIn("firmwareVersion", out)
                self.assertEqual([], box.bins())

    def test_flercifret_version_er_groen(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, version_h=VERSION_H.replace('"2.0"', '"12.34"'),
                          state=TEST_STATE._replace(tags=("v12.34",)))
            rc, out = box.run()
            self.assertEqual(0, rc, out)
            self.assertEqual(["FW58403_Ver_12.34.bin", "FW58403_Ver_12.34.txt"], box.bins())

    def test_manglende_define_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, version_h='#define binFileName "FW58403_Ver_"\n')
            rc, out = box.run()
            self.assertEqual(1, rc, out)
            self.assertIn("firmwareVersion", out)
            self.assertEqual([], box.bins())

    def test_dobbelt_define_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, version_h=VERSION_H + '#define firmwareVersion "2.1"\n')
            rc, out = box.run()
            self.assertEqual(1, rc, out)
            self.assertIn("2 gange", out)

    def test_udkommenteret_define_taeller_ikke(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, version_h=VERSION_H + '// #define firmwareVersion "9.9"\n')
            rc, out = box.run()
            self.assertEqual(0, rc, out)
            self.assertEqual(TEST_FILES, box.bins())

    def test_manglende_versionsheader_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, version_h=None)
            rc, out = box.run()
            self.assertEqual(1, rc, out)
            self.assertEqual([], box.bins())

    def test_prefix_der_afviger_fra_btl_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, version_h=VERSION_H.replace("FW58403_Ver_", "FW58403_V_"))
            rc, out = box.run()
            self.assertEqual(1, rc, out)
            self.assertIn("FW_PREFIX", out)
            self.assertEqual([], box.bins())

    def test_prefix_sammenlignes_uden_forskel_paa_store_og_smaa(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, version_h=VERSION_H.replace("FW58403_Ver_", "fw58403_ver_"))
            rc, out = box.run()
            self.assertEqual(0, rc, out)
            self.assertEqual(["fw58403_ver_0.431.bin", "fw58403_ver_0.431.txt"], box.bins())

    def test_manglende_btl_kilde_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, btl_c=None)
            rc, out = box.run()
            self.assertEqual(1, rc, out)
            self.assertIn("BTL-kilden", out)
            self.assertEqual([], box.bins())


class NamePolicy(unittest.TestCase):
    """Releasenavnet er reserveret til et rent HEAD med tagget v<firmwareVersion>."""

    def files(self, state, version_h=VERSION_H):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, version_h=version_h, state=state)
            rc, out = box.run()
            return rc, out, box.bins()

    def test_rent_tagget_head_giver_releasenavnet(self):
        rc, out, files = self.files(RELEASE_STATE)
        self.assertEqual(0, rc, out)
        self.assertEqual(["FW58403_Ver_2.0.bin", "FW58403_Ver_2.0.txt"], files)
        self.assertIn("release", out)

    def test_utagget_head_giver_testnavn(self):
        rc, out, files = self.files(TEST_STATE)
        self.assertEqual(0, rc, out)
        self.assertEqual(TEST_FILES, files)

    def test_tagget_head_med_aendringer_giver_testnavn(self):
        rc, out, files = self.files(RELEASE_STATE._replace(clean=False))
        self.assertEqual(0, rc, out)
        self.assertEqual(TEST_FILES, files)

    def test_ukendt_git_tilstand_giver_testnavn_0_0(self):
        rc, out, files = self.files(None)
        self.assertEqual(0, rc, out)
        self.assertEqual(["FW58403_Ver_0.0.bin", "FW58403_Ver_0.0.txt"], files)

    def test_andre_tags_end_releasetags_er_ligegyldige(self):
        rc, out, files = self.files(TEST_STATE._replace(tags=("baenk-2026-12-04", "v2.0-rc1")))
        self.assertEqual(0, rc, out)
        self.assertEqual(TEST_FILES, files)

    def test_rent_head_med_et_andet_releasetag_er_fejl(self):
        rc, out, files = self.files(TEST_STATE._replace(tags=("v2.1",)))
        self.assertEqual(1, rc, out)
        self.assertIn("v2.1", out)
        self.assertEqual([], files)

    def test_et_andet_releasetag_med_aendringer_giver_testnavn(self):
        rc, out, files = self.files(TEST_STATE._replace(tags=("v2.1",), clean=False))
        self.assertEqual(0, rc, out)
        self.assertEqual(TEST_FILES, files)

    def test_to_releasetags_hvor_det_ene_passer_er_release(self):
        rc, out, files = self.files(TEST_STATE._replace(tags=("v2.0", "v2.1")))
        self.assertEqual(0, rc, out)
        self.assertEqual(["FW58403_Ver_2.0.bin", "FW58403_Ver_2.0.txt"], files)

    def test_major_0_i_firmwareversion_er_fejl(self):
        for state in (TEST_STATE, TEST_STATE._replace(tags=("v0.5",))):
            with self.subTest(tags=state.tags):
                rc, out, files = self.files(state, VERSION_H.replace('"2.0"', '"0.5"'))
                self.assertEqual(1, rc, out)
                self.assertIn("reserveret", out)
                self.assertEqual([], files)

    def test_testnavnet_taber_til_enhver_release_hos_btl(self):
        name, kind, _, errors = pb.choose_name("FW58403_Ver_", "2.0", TEST_STATE._replace(count=99999))
        self.assertEqual([], errors)
        self.assertEqual(pb.KIND_TEST, kind)
        self.assertRegex(name, r"^FW58403_Ver_0\.[0-9]+\.bin$")  # major 0 < laveste release-major 1

    def test_tekstfilen_naevner_commit_art_og_version(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, state=RELEASE_STATE._replace(clean=False))
            rc, out = box.run()
            self.assertEqual(0, rc, out)
            text = (box.dist / TEST_FILES[1]).read_text(encoding="utf-8")
        self.assertIn(COMMIT, text)
        self.assertIn("ændringer", text)
        self.assertIn("test", text)
        self.assertIn("2.0", text)
        self.assertIn("v2.0", text)


class BuildText(unittest.TestCase):
    """FR-1202: [BOOT]-teksten følger samme regel som filnavnet, og postbuild tjekker, at de passer."""

    def header_define(self, state):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, state=state, prebuild=False)
            rc, out = box.prebuild()
            self.assertEqual(0, rc, out)
            return pb.read_define(box.build_header.read_text(encoding="utf-8"), pb.BUILD_TEXT_DEFINE)[0]

    def test_release_har_kun_firmwareversion(self):
        self.assertEqual("2.0", self.header_define(RELEASE_STATE))

    def test_testbyg_har_testnummer_og_commit(self):
        self.assertEqual(TEST_TEXT, self.header_define(TEST_STATE))

    def test_aendringer_i_arbejdskopien_giver_plus(self):
        self.assertEqual("2.0 (test 0.431 0123456+)", self.header_define(RELEASE_STATE._replace(clean=False)))

    def test_ukendt_git_tilstand_giver_ukendt_commit(self):
        self.assertEqual("2.0 (test 0.0 ukendt)", self.header_define(None))

    def test_prebuild_fejl_sletter_en_gammel_header(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp)
            self.assertTrue(box.build_header.is_file())
            box.state = TEST_STATE._replace(tags=("v2.1",))
            rc, out = box.prebuild()
            self.assertEqual(1, rc, out)
            self.assertFalse(box.build_header.exists())

    def test_prebuild_roerer_ikke_en_uaendret_header(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp)
            before = box.build_header.stat().st_mtime_ns
            os.utime(box.build_header, ns=(before - 10**10, before - 10**10))
            before = box.build_header.stat().st_mtime_ns
            rc, out = box.prebuild()
            self.assertEqual(0, rc, out)
            self.assertEqual(before, box.build_header.stat().st_mtime_ns)

    def test_for_lang_versionstekst_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, state=TEST_STATE._replace(count=10**30), prebuild=False)
            rc, out = box.prebuild()
            self.assertEqual(1, rc, out)
            self.assertFalse(box.build_header.exists())

    def test_laengste_normale_tekst_er_inden_for_graensen(self):
        ident, errors = pb.build_identity("12.34", TEST_STATE._replace(count=999999, clean=False))
        self.assertEqual([], errors)
        self.assertLessEqual(len(ident.text), pre.MAX_TEXT_LEN)

    def test_postbuild_uden_genereret_header_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, prebuild=False, image_text=TEST_TEXT)
            rc, out = box.run()
            self.assertEqual(1, rc, out)
            self.assertIn("mangler", out)
            self.assertEqual([], box.bins())

    def test_foraeldet_header_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp)
            box.state = RELEASE_STATE  # tagget er sat efter pre-steppet
            rc, out = box.run()
            self.assertEqual(1, rc, out)
            self.assertIn("cfg_build_gen.h", out)
            self.assertEqual([], box.bins())

    def test_testbyg_uden_teksten_i_bin_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, image_text=None)
            rc, out = box.run()
            self.assertEqual(1, rc, out)
            self.assertIn("indeholder ikke", out)
            self.assertEqual([], box.bins())

    def test_release_med_testmaerke_i_bin_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, state=RELEASE_STATE, image_text=TEST_TEXT)
            rc, out = box.run()
            self.assertEqual(1, rc, out)
            self.assertIn("testmærke", out)
            self.assertEqual([], box.bins())


class FullHex(unittest.TestCase):
    """Den samlede hex: den frosne BTL 1.0-hex og app-hex'en i én fil (#22, PRD §9.61, BTL-013)."""

    def test_groent_byg_skriver_den_samlede_hex(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp)
            rc, out = box.run()
            self.assertEqual(0, rc, out)
            self.assertEqual([FULL_TEST], box.fulls())
            full = (box.dist / FULL_TEST).read_bytes().decode("ascii")
            app_mem, _ = pb.parse_hex((box.dist / f"{BASE}.hex").read_text(encoding="ascii"))
        mem, errors = pb.parse_hex(full)
        self.assertEqual([], errors)
        btl_mem, _ = pb.parse_hex(BTL_HEX)
        self.assertEqual({**btl_mem, **app_mem}, mem)
        self.assertEqual(1, full.upper().count(EOF))
        self.assertIn(FULL_TEST, out)

    def test_den_samlede_hex_har_crlf_som_mplabs_egen(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp)
            box.run()
            raw = (box.dist / FULL_TEST).read_bytes()
        self.assertEqual(raw.count(b"\n"), raw.count(b"\r\n"))
        self.assertTrue(raw.endswith(b"\r\n"))

    def test_release_faar_releaseversionen_i_navnet(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, state=RELEASE_STATE)
            rc, out = box.run()
            self.assertEqual(0, rc, out)
            self.assertEqual([FULL_RELEASE], box.fulls())

    def test_tekstfilen_naevner_den_samlede_hex_og_den_frosne_btl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp)
            box.run()
            text = (box.dist / TEST_FILES[1]).read_text(encoding="utf-8")
        self.assertIn(FULL_TEST, text)
        self.assertIn(BTL_NAME, text)

    def assert_red(self, box, needle):
        (box.dist / FULL_RELEASE).write_bytes(b"gammel")
        rc, out = box.run()
        self.assertEqual(1, rc, out)
        self.assertIn(needle, out)
        self.assertEqual([], box.bins())
        self.assertEqual([], box.fulls())

    def test_manglende_frossen_hex_er_fejl_og_efterlader_intet(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assert_red(Sandbox(tmp, btl_hex=None), "ingen frossen")

    def test_to_frosne_hex_filer_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp)
            (box.release / "btl_Helios_v1.1_0123abc.hex").write_bytes(BTL_HEX.encode("ascii"))
            self.assert_red(box, "præcis én")

    def test_frossen_hex_med_forkert_navn_taeller_ikke(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assert_red(Sandbox(tmp, btl_name="btl_Helios_1.0.hex"), "ingen frossen")

    def test_frossen_hex_med_forkert_sha_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assert_red(Sandbox(tmp, btl_sha="0" * 64), "SHA-256")

    def test_frossen_hex_med_andre_linjeskift_er_fejl(self):
        # .gitattributes holder *.hex binær. Uden den ville en checkout ændre filen.
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp)
            path = box.release / BTL_NAME
            path.write_bytes(path.read_bytes().replace(b"\n", b"\r\n"))
            self.assert_red(box, "SHA-256")

    def test_frossen_hex_med_data_uden_for_boot_flash_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            bad = make_hex(BTL_SEGMENTS + [(0x1D100000, b"\x01")])
            self.assert_red(Sandbox(tmp, btl_hex=bad), "uden for boot flash")

    def test_ugyldig_frossen_hex_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assert_red(Sandbox(tmp, btl_hex=make_hex(BTL_SEGMENTS, eof=False)), "bootloader")

    def test_tom_frossen_hex_er_fejl(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assert_red(Sandbox(tmp, btl_hex=EOF + "\n"), "ingen data")

    def test_roedt_app_byg_efterlader_ingen_samlet_hex(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, hex_text=make_hex([(0x1D000200, b"\xA0\xB1\xC2\xD3")]))
            self.assert_red(box, "laveste adresse")

    def test_debug_byg_laver_ingen_samlet_hex(self):
        with tempfile.TemporaryDirectory() as tmp:
            box = Sandbox(tmp, hex_text=None)
            rc, out = box.run(base="SW58403.X.debug")
            self.assertEqual(0, rc, out)
            self.assertEqual([], box.fulls())

    def test_overlap_mellem_delene_er_fejl(self):
        merged, errors = pb.merge_full_hex(BTL_HEX, make_hex([(0x1FC00002, b"\x77")]))
        self.assertIsNone(merged)
        self.assertTrue(any("overlap" in e for e in errors), errors)

    def test_app_del_uden_indledende_ela_er_fejl(self):
        # En ren tekstfletning: uden ELA først ville appens data arve bootloaderens sidste base.
        app = "\n".join(GOOD_HEX.splitlines()[1:]) + "\n"
        merged, errors = pb.merge_full_hex(BTL_HEX, app)
        self.assertIsNone(merged)
        self.assertTrue(any("ELA" in e for e in errors), errors)

    def test_eof_med_smaa_bogstaver_fjernes_ogsaa(self):
        merged, errors = pb.merge_full_hex(BTL_HEX.replace(EOF, EOF.lower()), GOOD_HEX)
        self.assertEqual([], errors)
        self.assertEqual(1, merged.upper().count(EOF))


class RepoContract(unittest.TestCase):
    """Repoets egne filer: postbuild kan læse dem, og de er enige."""

    def test_repoets_frosne_btl_hex_er_den_laaste(self):
        path, btl_version, text, errors = pb.find_frozen_btl(pb.FROZEN_BTL_DIR, pb.FROZEN_BTL_SHA256)
        self.assertEqual([], errors)
        self.assertEqual("1.0", btl_version)
        merged, errors = pb.merge_full_hex(text, GOOD_HEX)
        self.assertEqual([], errors)
        mem, _ = pb.parse_hex(merged)
        # DEVCFG1 i BTL 1.0 (PRD §4.13: FWDTEN=OFF, FNOSC=SPLL, POSCMOD=HS), lille endian.
        self.assertEqual(bytes.fromhex("B9FE745F"), bytes(mem[0x1FC0FFC8 + i] for i in range(4)))

    def test_repoets_header_og_btl_kilde_kan_laeses(self):
        prefix, version, errors = pb.read_naming(pb.VERSION_HEADER, pb.BTL_FILENAME_SOURCE)
        self.assertEqual([], errors)
        self.assertEqual("FW58403_Ver_", prefix)
        self.assertRegex(version, r"^[1-9][0-9]*\.[0-9]+$")

    def test_repoets_git_tilstand_kan_laeses(self):
        state = pb.read_git_state(pb.ROOT)
        self.assertIsNotNone(state)
        self.assertRegex(state.commit, r"^[0-9a-f]{40}$")
        self.assertGreaterEqual(state.count, 1)

    def test_app_c_har_plads_til_den_laengste_tekst(self):
        app_c = (pb.ROOT / "App2" / "src" / "app.c").read_text(encoding="utf-8")
        m = re.search(r"#define\s+APP_BOOT_VERSION_TEXT_MAX\s+([0-9]+)u", app_c)
        self.assertIsNotNone(m, "APP_BOOT_VERSION_TEXT_MAX ikke fundet i app.c")
        self.assertEqual(pre.MAX_TEXT_LEN, int(m.group(1)))
        self.assertIn(pb.BUILD_TEXT_DEFINE, app_c)

    def test_den_genererede_header_er_ignoreret_i_git(self):
        ignore = (pb.ROOT / ".gitignore").read_text(encoding="utf-8")
        self.assertIn("/" + pb.BUILD_HEADER.relative_to(pb.ROOT).as_posix(), ignore.splitlines())

    def test_mappe_uden_repo_giver_ingen_tilstand(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertIsNone(pb.read_git_state(Path(tmp) / "findes_ikke"))

    def test_bindingerne_er_btl_1_0s(self):
        header = (pb.ROOT / "BTL" / "src" / "config" / "default" / "bootloader"
                  / "bootloader_common.h").read_text(encoding="latin-1")

        def value(name):
            m = re.search(r"#define\s+" + name + r"\s+.*?(0x[0-9A-Fa-f]+)", header)
            self.assertIsNotNone(m, f"{name} ikke fundet i bootloader_common.h")
            return int(m.group(1), 16) & pb.PHYSICAL_MASK

        self.assertEqual(pb.APP_FLASH_START, value("FLASH_START"))
        self.assertEqual(pb.APP_FLASH_SIZE, value("FLASH_LENGTH"))
        self.assertEqual(pb.APP_FLASH_START, value("APP_START_ADDRESS"))
        self.assertEqual(pb.JUMP_WORD_ADDR, value("APP_JUMP_ADDRESS"))


if __name__ == "__main__":
    unittest.main()
