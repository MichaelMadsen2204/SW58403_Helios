#!/usr/bin/env python3
"""
test_postbuild_app.py — selvtest af postbuild_app.py (#16, FR-1101). Hver test bygger en
syntetisk hex og dist-mappe i en temp-mappe, så den hverken afhænger af eller rører et byg.
Kontrakt-testene til sidst læser repoets egne filer (cfg_version.h og BTL 1.0's filenameCheck.c).

Brug:  python3 tools/test_postbuild_app.py      (ctest: postbuild_app_selftest)
"""
import contextlib
import io
import re
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import postbuild_app as pb  # noqa: E402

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


class Sandbox:
    """Temp-mappe med dist, versionsheader og BTL-kilde. run() returnerer (exit-kode, udskrift)."""

    def __init__(self, tmp, hex_text=GOOD_HEX, version_h=VERSION_H, btl_c=BTL_C, state=TEST_STATE):
        self.state = state
        self.dist = Path(tmp) / "dist"
        self.dist.mkdir()
        self.header = Path(tmp) / "cfg_version.h"
        self.btl = Path(tmp) / "filenameCheck.c"
        if hex_text is not None:
            (self.dist / f"{BASE}.hex").write_text(hex_text, encoding="ascii")
        if version_h is not None:
            self.header.write_text(version_h, encoding="utf-8")
        if btl_c is not None:
            self.btl.write_bytes(btl_c.encode("latin-1"))

    def run(self, base=BASE):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = pb.run(self.dist, base, self.header, self.btl, lambda root: self.state)
        return rc, out.getvalue()

    def bins(self):
        return sorted(p.name for p in self.dist.iterdir() if not p.name.endswith(".hex"))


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
        self.assertEqual(0x205, len(data))
        self.assertEqual(b"\x11\x22\x33\x44", data[:4])
        self.assertEqual(bytes(0x1FC), data[4:0x200])  # hullet er fyldt med 0x00 som objcopy
        self.assertEqual(b"\xA0\xB1\xC2\xD3\xE4", data[0x200:])

    def test_groent_byg_siger_at_den_samlede_hex_mangler(self):
        with tempfile.TemporaryDirectory() as tmp:
            rc, out = Sandbox(tmp).run()
        self.assertEqual(0, rc, out)
        self.assertIn(f"#{pb.FULL_HEX_ISSUE}", out)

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


class RepoContract(unittest.TestCase):
    """Repoets egne filer: postbuild kan læse dem, og de er enige."""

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
