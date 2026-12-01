#!/usr/bin/env python3
"""
test_check_markers.py — selvtest af check_markers.py (#6, CONVENTIONS §6).

D333 havde ingen selvtest af markør-vagten. Helios' #6 kræver, at vagten beviseligt fejler på et
konstrueret brud, så hver test her bygger et syntetisk src-træ i en temp-mappe og kører vagten
mod det — én mutation pr. test.

Brug:  python3 tools/test_check_markers.py      (ctest: check_markers_selftest)
"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

GUARD = Path(__file__).resolve().parent / "check_markers.py"

CLEAN_C = """\
#include "svc_x.h"
/* best-effort: fejlen logges kun; næste tick prøver igen. */
/* gæld: retry-politikken mangler, #12 */
void SvcX_Tick(void) { }
"""


def run_guard(files):
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "src"
        src.mkdir()
        for rel, text in files.items():
            p = src / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8")
        proc = subprocess.run(
            [sys.executable, "-I", "-X", "utf8", str(GUARD), str(src)],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
        )
    return proc.returncode, proc.stdout + proc.stderr


class CheckMarkersSelfTest(unittest.TestCase):

    def test_tomt_trae_er_groent(self):
        rc, out = run_guard({})
        self.assertEqual(0, rc, out)

    def test_sanktionerede_markoerer_er_groenne(self):
        rc, out = run_guard({"svc/svc_x.c": CLEAN_C})
        self.assertEqual(0, rc, out)

    def test_gaeld_uden_issue_er_fejl(self):
        rc, out = run_guard({"svc/svc_x.c": "/* gæld: mangler ejer */\nint x;\n"})
        self.assertEqual(1, rc, out)
        self.assertIn("issue-reference", out)

    def test_flerlinjet_gaeld_med_issue_paa_anden_linje_er_groen(self):
        rc, out = run_guard({"svc/svc_x.c": "/* gæld: retry mangler,\n   se #42 */\nint x;\n"})
        self.assertEqual(0, rc, out)

    def test_usanktioneret_variant_er_fejl(self):
        rc, out = run_guard({"app/app_x.c": "/* gældspost: noget */\nint x;\n"})
        self.assertEqual(1, rc, out)
        self.assertIn("ikke sanktioneret", out)

    def test_noegleord_uden_kolon_er_fejl(self):
        rc, out = run_guard({"app/app_x.c": "/* best-effort fordi bussen kan være optaget */\n"})
        self.assertEqual(1, rc, out)
        self.assertIn("uden kolon", out)

    def test_forbudt_formulering_er_fejl(self):
        rc, out = run_guard({"drv/drv_x.c": "/* BEVIDST UMARKERET */\nint x;\n"})
        self.assertEqual(1, rc, out)
        self.assertIn("forbudt formulering", out)

    def test_intern_retry_som_begrundelse_er_fejl(self):
        rc, out = run_guard({"svc/svc_x.c": "/* best-effort: driveren retry'er internt */\n"})
        self.assertEqual(1, rc, out)

    def test_config_er_undtaget(self):
        rc, out = run_guard({"config/default/gen.c": "/* gæld: genereret */\nint x;\n"})
        self.assertEqual(0, rc, out)

    def test_prosa_midt_i_saetning_er_groen(self):
        rc, out = run_guard({"app/app_x.c": "/* Dette er bevidst best-effort i prosa. */\n"})
        self.assertEqual(0, rc, out)

    # --- Review af #6: //-kommentarer scannes også ---

    def test_linjekommentar_gaeld_uden_issue_er_fejl(self):
        rc, out = run_guard({"svc/svc_x.c": "// gæld: mangler ejer\nint x;\n"})
        self.assertEqual(1, rc, out)
        self.assertIn("issue-reference", out)
        self.assertIn("svc_x.c:1:", out)

    def test_efterstillet_linjekommentar_gaeld_uden_issue_er_fejl(self):
        rc, out = run_guard({"svc/svc_x.c": "int x;\nint y; // gæld: mangler ejer\n"})
        self.assertEqual(1, rc, out)
        self.assertIn("svc_x.c:2:", out)

    def test_flerlinjet_linjekommentar_gaeld_med_issue_paa_anden_linje_er_groen(self):
        rc, out = run_guard({"svc/svc_x.c": "// gæld: retry mangler,\n// se #42\nint x;\n"})
        self.assertEqual(0, rc, out)

    def test_linjekommentar_noegleord_uden_kolon_er_fejl(self):
        rc, out = run_guard({"app/app_x.c": "// best-effort fordi bussen kan være optaget\n"})
        self.assertEqual(1, rc, out)
        self.assertIn("uden kolon", out)

    def test_linjekommentar_forbudt_formulering_er_fejl(self):
        rc, out = run_guard({"drv/drv_x.c": "// BEVIDST UMARKERET\nint x;\n"})
        self.assertEqual(1, rc, out)
        self.assertIn("forbudt formulering", out)

    def test_dobbelt_skraastreg_i_streng_og_blokkommentar_er_groen(self):
        # Negativ kontrol: // i en streng eller inde i /* */ er ikke en linjekommentar.
        rc, out = run_guard({"app/app_x.c":
            'const char *s = "// gæld: ikke en kommentar";\n'
            "/* se http://example.invalid/x */\nint x;\n"})
        self.assertEqual(0, rc, out)

    def test_manglende_rod_giver_2(self):
        proc = subprocess.run([sys.executable, "-I", "-X", "utf8", str(GUARD), "findes_ikke_xyz"],
                              capture_output=True, text=True, encoding="utf-8", errors="replace")
        self.assertEqual(2, proc.returncode)


if __name__ == "__main__":
    unittest.main()
