#!/usr/bin/env python3
"""
test_check_btl_contract.py — selvtest af check_btl_contract.py (#22). Hver test muterer en kopi
af repoets egne filer i en temp-mappe og kræver, at vagten bliver rød. Den umuterede kopi skal
være grøn. Repoets filer røres ikke.

Brug:  python3 tools/test_check_btl_contract.py      (ctest: check_btl_contract_selftest)
"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
GUARD = TOOLS / "check_btl_contract.py"
REPO = TOOLS.parent.parent
SOURCES = {
    "drv": REPO / "App2" / "src" / "drv" / "drv_sysio.c",
    "header": REPO / "BTL" / "src" / "config" / "default" / "bootloader" / "bootloader_common.h",
    "app": REPO / "BTL" / "src" / "app.c",
}


def run_guard(mutations=(), drop=None, extra_src=None):
    """mutations: (nøgle, gammel, ny) på kopierne. drop: nøgle på en fil, der udelades.
    extra_src: {relativ sti: tekst} lagt i den kopierede kilderod."""
    texts = {k: p.read_text(encoding="utf-8", errors="replace") for k, p in SOURCES.items()}
    for key, old, new in mutations:
        if texts[key].count(old) != 1:
            raise AssertionError(f"mutationens anker findes {texts[key].count(old)} gange i "
                                 f"{SOURCES[key].name}: {old!r}")
        texts[key] = texts[key].replace(old, new)

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        src = root / "src"
        (src / "drv").mkdir(parents=True)
        paths = {"drv": src / "drv" / "drv_sysio.c",
                 "header": root / "bootloader_common.h",
                 "app": root / "app.c"}
        for key, path in paths.items():
            if key != drop:
                path.write_text(texts[key], encoding="utf-8")
        for rel, body in (extra_src or {}).items():
            p = src / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(body, encoding="utf-8")
        proc = subprocess.run(
            [sys.executable, "-I", "-X", "utf8", str(GUARD),
             "--drv", str(paths["drv"]), "--btl-header", str(paths["header"]),
             "--btl-app", str(paths["app"]), "--src-root", str(src)],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
        )
    return proc.returncode, proc.stdout + proc.stderr


class CheckBtlContractSelfTest(unittest.TestCase):

    def assert_red(self, expect, **kwargs):
        rc, out = run_guard(**kwargs)
        self.assertEqual(1, rc, out)
        self.assertIn(expect, out)

    def test_umuteret_kopi_er_groen(self):
        rc, out = run_guard()
        self.assertEqual(0, rc, out)
        self.assertIn("0x5048434D", out)
        self.assertIn("0x80000000", out)

    def test_repoets_egne_filer_er_groenne(self):
        proc = subprocess.run([sys.executable, "-I", "-X", "utf8", str(GUARD)],
                              capture_output=True, text=True, encoding="utf-8", errors="replace")
        self.assertEqual(0, proc.returncode, proc.stdout + proc.stderr)

    # --- App-siden driver ---

    def test_drv_moenster_aendret(self):
        self.assert_red("mønster: drv_sysio=0x5048434E", mutations=[
            ("drv", "DRVSYSIO_BTL_PATTERN      0x5048434DUL", "DRVSYSIO_BTL_PATTERN      0x5048434EUL")])

    def test_drv_adresse_aendret(self):
        self.assert_red("RAM-adresse: drv_sysio=0x80000010", mutations=[
            ("drv", "KVA0_TO_KVA1(0x80000000UL)", "KVA0_TO_KVA1(0x80000010UL)")])

    def test_drv_adresse_uden_kseg1_alias(self):
        # Et cachet alias (kseg0) ville efterlade mønstret i cachen ved resettet.
        self.assert_red("DRVSYSIO_BTL_RAM_START", mutations=[
            ("drv", "KVA0_TO_KVA1(0x80000000UL)", "(0x80000000UL)")])

    def test_drv_laengde_aendret(self):
        self.assert_red("længde: drv_sysio=12 B", mutations=[
            ("drv", "DRVSYSIO_BTL_WORDS        4u", "DRVSYSIO_BTL_WORDS        3u")])

    def test_drv_konstant_omdoebt(self):
        self.assert_red("DRVSYSIO_BTL_PATTERN", mutations=[
            ("drv", "#define DRVSYSIO_BTL_PATTERN ", "#define DRVSYSIO_BTL_MOENSTER ")])

    # --- BTL-siden driver (fx efter en regenerering) ---

    def test_btl_moenster_aendret(self):
        self.assert_red("BTL app.c=0x12345678", mutations=[
            ("app", "#define BTL_TRIGGER_PATTERN (0x5048434DUL)",
             "#define BTL_TRIGGER_PATTERN (0x12345678UL)")])

    def test_btl_dokumenteret_moenster_aendret(self):
        self.assert_red("bootloader_common.h dokumenterer 0x5048434E", mutations=[
            ("header", "sram[2] = 0x5048434D;", "sram[2] = 0x5048434E;")])

    def test_btl_adresse_aendret(self):
        self.assert_red("BTL=0x80000020", mutations=[
            ("header", "KVA0_TO_KVA1(0x80000000)", "KVA0_TO_KVA1(0x80000020)")])

    def test_btl_laengde_aendret(self):
        self.assert_red("BTL_TRIGGER_LEN=32 B", mutations=[
            ("header", "BTL_TRIGGER_LEN                         16",
             "BTL_TRIGGER_LEN                         32")])

    def test_btl_sammenligner_faerre_ord(self):
        self.assert_red("BTL sammenligner ramStart[0, 1, 2]", mutations=[
            ("app", " && BTL_TRIGGER_PATTERN == ramStart[3])", ")")])

    def test_btl_trigger_fjernet(self):
        self.assert_red("BTL_TRIGGER_LEN", mutations=[
            ("header", "#define BTL_TRIGGER_LEN ", "#define BTL_TRIGGER_LAENGDE ")])

    # --- Manglende filer må ikke give grønt (PRD §8) ---

    def test_manglende_fil_giver_2(self):
        for key in SOURCES:
            with self.subTest(fil=key):
                rc, out = run_guard(drop=key)
                self.assertEqual(2, rc, out)

    # --- Persistent RAM er ikke porteret endnu ---

    def test_persist_slot_i_app2_er_fejl(self):
        self.assert_red("drv/drv_reboot.c:1", extra_src={
            "drv/drv_reboot.c":
                'static uint32_t s_slot[4] __attribute__((section(".persist"), aligned(16)));\n'})

    def test_persistent_attribut_i_app2_er_fejl(self):
        self.assert_red("svc/svc_x.c:2", extra_src={
            "svc/svc_x.c": "#include <stdint.h>\nstatic uint32_t s_n __attribute__((persistent));\n"})

    def test_persist_i_kommentar_og_config_er_groent(self):
        rc, out = run_guard(extra_src={
            "drv/drv_x.c": "/* .persist ligger først i kseg0_data_mem (PRD §9.60) */\n",
            "config/default/gen.c": 'int g __attribute__((section(".persist")));\n'})
        self.assertEqual(0, rc, out)


if __name__ == "__main__":
    unittest.main()
