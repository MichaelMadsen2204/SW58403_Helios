#!/usr/bin/env python3
"""
test_check_layering.py — selvtest af check_layering.py (#279).

HVORFOR DEN FINDES. Guarden er den eneste maskinelle spærre for §1-lagdelingen (hul D), og
krav 1 i "Eksklusiv driver-ejerskab" (0.27) er det ene krav der kan rådne tavst. Indtil #279 var
guardens egen korrekthed kun mutationstestet i hånden (21 moder, noteret i DAYLOG) — og netop den
mutation der afslørede hullet (en UMARKERET anden forbruger) var ikke blandt dem. En guard uden
regressionstest rådner på samme måde som en regel uden guard.

Hver test bygger et lille syntetisk `src`-træ i en temp-mappe og kører guarden mod det
(`check_layering.py <src-dir>`), så testen hverken afhænger af eller rører den rigtige kodebase.

Moderne (hver test = én mutation af baseline):
  * baseline           — ejer med eksklusiv-markør + peer-wiring, ingen fejl, UNDTAGET navngivet
  * umarkeret 2. App-forbruger af eksklusiv driver  -> FEJL (hullet fra #279 pkt 1)
  * markeret 2. App-forbruger                        -> FEJL (den oprindelige mutation fra #264)
  * 2. forbruger i svc/                              -> FEJL (krav 1: "præcis én forbruger")
  * peer-wiring fra to App-moduler                   -> OK   (0.26 har intet enkelt-forbruger-krav, #279 pkt 2)
  * markør uden kendt undtagelsestype                -> FEJL (kan ikke få sine krav tjekket)
  * umarkeret lag-spring til IKKE-undtaget driver    -> FEJL (#335: advarsels-tieren er afskaffet;
                                                        fejlteksten nævner begge lovlige veje)
  * opadgående kald drv->App                         -> FEJL (hul D-regressionen)
  * markør på opadgående kald                        -> FEJL (markøren må aldrig dæmpe opad)
  * main.c i src-roden med Drv-kald                  -> FEJL (#321: main.c er i scope som rodfil; #335: samme tier som app.c)
  * main.c med App-kald                              -> OK, ingen advarsel (den lovlige vej)

Brug:  python3 tools/test_check_layering.py      (ctest: check_layering_selftest)

HELIOS-PORT (#6): kopieret fra D333 @ fe1787d. Tilføjet: tomt src-træ er grønt (App2/src er
næsten tomt ved start, og guarden skal køre rent på det).

Tilføjet efter review af #6:
  * flad include af højere lag fra drv/ ("app_owner.h", "app.h", "cfg_product.h") -> FEJL
  * kald fra drv/ til Cfg-laget                                                   -> FEJL
  * bar kryds-lags-include nedad ("drv_x.h" fra svc/)                              -> FEJL (§7)
  * præfikset include nedad og definitions.h                                      -> OK
  * bar include af nabofil i src-roden (app.c -> "app.h")                         -> OK
"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

GUARD = Path(__file__).resolve().parent / "check_layering.py"

# --- Baseline-træ: ejeren app_owner ejer drv_x eksklusivt og wirer drv_x ind i drv_bus. ---

DRV_X_C = """\
#include "drv_x.h"
void DrvX_Init(void) { }
void DrvX_Suspend(bool s) { (void)s; }
bool DrvX_Get(void) { return false; }
"""

DRV_BUS_C = """\
#include "drv_bus.h"
static DrvBus_GuardFn_t s_guard;
void DrvBus_SetGuard(DrvBus_GuardFn_t fn) { s_guard = fn; }
void DrvBus_Poll(void) { }
"""

APP_OWNER_C = """\
#include "app_owner.h"
#include "drv/drv_x.h"
#include "drv/drv_bus.h"
void AppOwner_Init(void)
{
    // CONVENTION-EXCEPTION: eksklusiv driver-ejerskab i App-laget (§1, 0.27 — #264).
    // app_owner er drv_x's eneste forbruger (krav 1).
    DrvX_Init();

    // CONVENTION-EXCEPTION: peer-driver-wiring via App-laget (§1, 0.26 — #264). drv_bus må ikke
    // kende drv_x og omvendt. Verificeret: tests/test_app_owner.c
    DrvBus_SetGuard(DrvX_Suspend);
}
"""

APP_OTHER_C = """\
#include "app_other.h"
void AppOther_Tick(void) { }
"""

SVC_Y_C = """\
#include "svc_y.h"
void SvcY_Tick(void) { }
"""

BASELINE = {
    "drv/drv_x.c": DRV_X_C,
    "drv/drv_bus.c": DRV_BUS_C,
    "app/app_owner.c": APP_OWNER_C,
    "app/app_other.c": APP_OTHER_C,
    "svc/svc_y.c": SVC_Y_C,
}


def run_guard(files):
    """Skriv `files` ({relativ sti: indhold}) som src i en temp-mappe og kør guarden."""
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "src"
        src.mkdir(parents=True)          # også et tomt træ skal kunne scannes (Helios, #6)
        for rel, text in files.items():
            p = src / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8")
        # -I ignorerer PYTHON*-miljøvariabler, så udgangens tegnsæt låses med -X utf8 i stedet.
        proc = subprocess.run(
            [sys.executable, "-I", "-X", "utf8", str(GUARD), str(src)],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
        )
    return proc.returncode, proc.stdout, proc.stderr


def mutated(**changes):
    """Baseline med nogle filer erstattet: mutated(app_other_c=...) -> 'app/app_other.c'."""
    key_for = {Path(p).name.replace(".", "_"): p for p in BASELINE}
    files = dict(BASELINE)
    for k, v in changes.items():
        files[key_for[k]] = v
    return files


class CheckLayeringSelfTest(unittest.TestCase):

    def test_baseline_er_groen_og_navngiver_undtagelserne(self):
        rc, out, err = run_guard(BASELINE)
        self.assertEqual(0, rc, err)
        self.assertIn("UNDTAGET  2 lag-spring", out)
        self.assertIn("app/app_owner.c:8 DrvX_Init()", out)
        self.assertIn("app/app_owner.c:12 DrvBus_SetGuard()", out)
        self.assertNotIn("ADVARSEL", out)

    def test_umarkeret_anden_app_forbruger_af_eksklusiv_driver_er_fejl(self):
        # #279 pkt 1: før rettelsen gav dette kun en ADVARSEL med rc=0.
        files = mutated(app_other_c=APP_OTHER_C + "void AppOther_Poll(void) { (void)DrvX_Get(); }\n")
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn("DrvX_*", err)
        self.assertIn("app/app_other.c", err)
        self.assertIn("app/app_owner.c", err)

    def test_markeret_anden_app_forbruger_er_fejl(self):
        files = mutated(app_other_c=APP_OTHER_C + (
            "void AppOther_Poll(void)\n{\n"
            "    // CONVENTION-EXCEPTION: eksklusiv driver-ejerskab i App-laget (§1, 0.27 — #000).\n"
            "    (void)DrvX_Get();\n}\n"))
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn("DrvX_*", err)
        self.assertIn("2 forbrugere", err)

    def test_anden_forbruger_i_svc_er_fejl(self):
        # Krav 1 siger "præcis én forbruger" — et servicelag der også kalder driveren er den
        # arbitrering undtagelsen hviler på ikke findes.
        files = mutated(svc_y_c=SVC_Y_C + "void SvcY_Poll(void) { (void)DrvX_Get(); }\n")
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn("DrvX_*", err)
        self.assertIn("svc/svc_y.c", err)

    def test_peer_wiring_fra_to_app_moduler_taelles_ikke_under_krav_1(self):
        # #279 pkt 2: 0.26 har intet enkelt-forbruger-krav, så en anden legitim wiring må ikke
        # fejle med 0.27's begrundelse.
        files = mutated(app_other_c=APP_OTHER_C + (
            "void AppOther_Init(void)\n{\n"
            "    // CONVENTION-EXCEPTION: peer-driver-wiring via App-laget (§1, 0.26 — #000).\n"
            "    DrvBus_SetGuard(AppOther_Tick);\n}\n"))
        rc, out, err = run_guard(files)
        self.assertEqual(0, rc, err)
        self.assertIn("UNDTAGET  3 lag-spring", out)
        self.assertNotIn("DrvBus_*", err)

    def test_markoer_uden_kendt_type_er_fejl(self):
        files = mutated(app_other_c=APP_OTHER_C + (
            "void AppOther_Init(void)\n{\n"
            "    // CONVENTION-EXCEPTION: fordi det er praktisk (#000).\n"
            "    DrvBus_Poll();\n}\n"))
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn("app/app_other.c:6  DrvBus_Poll()", err)
        self.assertIn("ukendt", err.lower())

    def test_umarkeret_lagspring_til_ikke_undtaget_driver_er_fejl(self):
        # #335: fra 0.25 til #335 var dette en ADVARSEL med rc=0 (arvede tilfælde). Tieren er tom
        # siden #265 og eskaleret til FEJL; fejlteksten skal nævne BEGGE lovlige veje, så den
        # ikke presser mod flere markører frem for mod servicelag.
        files = mutated(app_other_c=APP_OTHER_C + "void AppOther_Poll(void) { DrvBus_Poll(); }\n")
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn("FEJL      app/app_other.c:3  DrvBus_Poll()", err)
        self.assertIn("servicelag", err)
        self.assertIn("CONVENTION-EXCEPTION", err)
        self.assertNotIn("ADVARSEL", out + err)

    def test_opadgaaende_kald_fra_driver_er_fejl(self):
        files = mutated(drv_x_c=DRV_X_C + "void DrvX_Tick(void) { AppOwner_Init(); }\n")
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn("drv/drv_x.c:5  AppOwner_Init()", err)
        self.assertIn("OPAD", err)

    def test_markoer_daemper_aldrig_et_opadgaaende_kald(self):
        files = mutated(drv_x_c=DRV_X_C + (
            "void DrvX_Tick(void)\n{\n"
            "    // CONVENTION-EXCEPTION: eksklusiv driver-ejerskab i App-laget (§1, 0.27 — #000).\n"
            "    AppOwner_Init();\n}\n"))
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn("OPAD", err)

    def test_main_c_i_roden_scannes_drv_kald_er_lagspring(self):
        # #321: main.c kalder ind i lagene før SYS_Initialize og skal være i guardens scope —
        # ellers er et Drv-kald derfra usynligt. Samme tier som app.c (lag-spring = FEJL, #335).
        files = dict(BASELINE)
        files["main.c"] = 'int main(void) { DrvBus_Poll(); return 0; }\n'
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn("FEJL      main.c:1  DrvBus_Poll()", err)

    def test_main_c_med_app_kald_er_ok(self):
        files = dict(BASELINE)
        files["main.c"] = 'int main(void) { AppOwner_Init(); return 0; }\n'
        rc, out, err = run_guard(files)
        self.assertEqual(0, rc, err)
        self.assertNotIn("main.c", out)
        self.assertNotIn("main.c", err)

    def test_tomt_src_trae_er_groent(self):
        # Helios #6: App2/src starter (næsten) tomt. Guarden skal køre rent på det, ellers er
        # ctest rød fra dag ét, og en guard der altid er rød bliver ignoreret.
        rc, out, err = run_guard({})
        self.assertEqual(0, rc, err)
        self.assertIn("0 håndskrevne kilder", out)

    def test_header_i_drv_alene_er_groent(self):
        # Helios #6: det minimale træ (kun drv/drv_time.h) må ikke give fund.
        rc, out, err = run_guard({"drv/drv_time.h": "uint32_t DrvTime_NowMs(void);\n"})
        self.assertEqual(0, rc, err)

    def test_include_af_hoejere_lag_fra_driver_er_fejl(self):
        files = mutated(drv_x_c='#include "app/app_owner.h"\n' + DRV_X_C)
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn('#include "app/app_owner.h"', err)

    # --- Helios #6 review: flade includes og Cfg fra drv/ ---
    # Alle lagmapper ligger på host-bygets include-sti (App2/CMakeLists.txt), så "app_owner.h"
    # oversætter lige så rent som "app/app_owner.h". Laget læses da af filnavnets præfiks.

    def test_flad_include_af_hoejere_lag_fra_driver_er_fejl(self):
        files = mutated(drv_x_c='#include "app_owner.h"\n' + DRV_X_C)
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn('drv/drv_x.c:1  #include "app_owner.h"', err)

    def test_flad_include_af_app_h_fra_driver_er_fejl(self):
        # app.h er kompositionsrodens header og hører til Application Layer.
        files = mutated(drv_x_c='#include "app.h"\n' + DRV_X_C)
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn('#include "app.h"', err)

    def test_flad_include_af_cfg_fra_driver_er_fejl(self):
        files = mutated(drv_x_c='#include "cfg_product.h"\n' + DRV_X_C)
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn('#include "cfg_product.h"', err)

    def test_kald_fra_driver_til_cfg_er_fejl(self):
        # §1: Hardware Layer kender ingen af de øvrige lag — heller ikke Configuration Layer.
        files = mutated(drv_x_c=DRV_X_C + "int DrvX_Max(void) { return CfgProduct_MaxVol(); }\n")
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn("drv/drv_x.c:5  CfgProduct_MaxVol()", err)
        self.assertIn("OPAD", err)

    def test_bar_kryds_lags_include_nedad_er_fejl(self):
        # §7: target-buildets include-sti er kun ../src (+ config/default), så "drv_x.h" fra svc/
        # findes ikke på target, selv om retningen er lovlig. Lagmappen skal med.
        files = mutated(svc_y_c='#include "drv_x.h"\n' + SVC_Y_C)
        rc, out, err = run_guard(files)
        self.assertEqual(1, rc, out)
        self.assertIn('svc/svc_y.c:1  #include "drv_x.h"', err)
        self.assertIn("§7", err)

    def test_praefiks_nedad_og_definitions_h_er_groent(self):
        # Negativ kontrol: præfikset include af et lavere lag og Harmonys definitions.h (intet
        # lag-præfiks) giver ikke fund. Det transitive app.h via definitions.h er hul D og fanges
        # på kaldene, ikke her.
        files = mutated(
            drv_x_c='#include "definitions.h"\n' + DRV_X_C,
            svc_y_c='#include "drv/drv_x.h"\n#include "drv/drv_time.h"\n' + SVC_Y_C,
        )
        rc, out, err = run_guard(files)
        self.assertEqual(0, rc, err)

    def test_bar_include_af_nabofil_i_roden_er_groen(self):
        # Negativ kontrol: app.c i src-roden inkluderer "app.h" og "app_usb_cmd.h", der ligger i
        # samme mappe. Quote-include finder dem på target, så det er ikke et §7-brud.
        files = dict(BASELINE)
        files["app.h"] = "void APP_Tasks(void);\n"
        files["app_usb_cmd.h"] = "void AppUsbCmd_Tick(void);\n"
        files["app.c"] = '#include "app.h"\n#include "app_usb_cmd.h"\nvoid APP_Tasks(void) { }\n'
        rc, out, err = run_guard(files)
        self.assertEqual(0, rc, err)


if __name__ == "__main__":
    unittest.main()
