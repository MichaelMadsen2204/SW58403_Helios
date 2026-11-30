#!/usr/bin/env python3
"""
test_check_utf8.py — selvtest af check_utf8.py (#6). Hver test bygger et syntetisk træ i en
temp-mappe, så den hverken afhænger af eller rører App2/src.

Brug:  python3 tools/test_check_utf8.py      (ctest: check_utf8_selftest)
"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

GUARD = Path(__file__).resolve().parent / "check_utf8.py"


def run_guard(files):
    """files: {relativ sti: bytes}. Kør guarden mod en temp-rod."""
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp) / "src"
        root.mkdir()
        for rel, data in files.items():
            p = root / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(data)
        proc = subprocess.run(
            [sys.executable, "-I", "-X", "utf8", str(GUARD), str(root)],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
        )
    return proc.returncode, proc.stdout + proc.stderr


class CheckUtf8SelfTest(unittest.TestCase):

    def test_tomt_trae_er_groent(self):
        rc, out = run_guard({})
        self.assertEqual(0, rc, out)

    def test_utf8_med_danske_tegn_er_groent(self):
        rc, out = run_guard({"drv/drv_x.c": "/* æøå ÆØÅ — § */\n".encode("utf-8")})
        self.assertEqual(0, rc, out)

    def test_windows_1252_er_fejl(self):
        rc, out = run_guard({"app/app_x.c": "int a;\n/* tænd */\n".encode("cp1252")})
        self.assertEqual(1, rc, out)
        self.assertIn("app/app_x.c:2", out)

    def test_config_er_undtaget(self):
        rc, out = run_guard({"config/default/gen.c": "/* tænd */\n".encode("cp1252")})
        self.assertEqual(0, rc, out)

    def test_andre_filtyper_ignoreres(self):
        rc, out = run_guard({"noter.txt": "tænd".encode("cp1252")})
        self.assertEqual(0, rc, out)

    def test_manglende_rod_giver_2(self):
        proc = subprocess.run([sys.executable, "-I", "-X", "utf8", str(GUARD), "findes_ikke_xyz"],
                              capture_output=True, text=True, encoding="utf-8", errors="replace")
        self.assertEqual(2, proc.returncode)


if __name__ == "__main__":
    unittest.main()
