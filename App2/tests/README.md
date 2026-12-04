# App2/tests/ — testvogn (Unity, host-gcc)

Host-test-infrastrukturen for Helios 2.0 (#6). Al Service- og Application Layer-logik testes på
PC med [Unity](https://github.com/ThrowTheSwitch/Unity) og MinGW gcc — **ikke** med XC32.
Drivere og tiden mockes (PRD §7, NFR-014). Skabelon: D333 `SW_U3_REBUILD/tests/` @ `fe1787d`.
Reglerne står i `CONVENTIONS.md` §11 (repo-roden).

Host-tests er ikke target-verifikation. Grønt her siger intet om hardware.

## Kør

```powershell
cd D:\mplab\SW58403_Helios
pwsh App2/tests/run_tests.ps1            # konfigurér, byg, kør ctest; exit 0 = alt grønt
pwsh App2/tests/run_tests.ps1 -Clean     # slet byggemappen først
pwsh App2/tests/run_tests.ps1 -ProveRed  # rød-beviset: exit 0, når netop test_Smoke_ForcedRedFails fejler
```

Scriptet finder `cmake` og `ninja` på PATH og ellers i STM32CubeIDE 2.0.0's plugins. `gcc`
(MinGW) og Python 3 skal ligge på PATH. Byggeoutput lander i `App2/tests/build/` (ignoreret af
git): `build/default/` til den normale kørsel, `build/red/` til rød-beviset.

## Layout

```
App2/
  CMakeLists.txt        host-byg: Unity, add_unity_test(), vagterne som ctest-mål
  src/                  produktionskode, ét lag pr. mappe: drv/ cfg/ svc/ app/ gui/
    drv/drv_time.h      tidskildens interface (seam, NFR-014)
  tests/
    run_tests.ps1       PowerShell 7: konfigurér + byg + ctest, korrekt exit-kode
    unity/              Unity v2.6.1, vendoret (MIT, se unity/LICENSE.txt)
    mocks/              én mock pr. driver: mock_<driver>.c/.h
    test_<modul>.c      én testfil pr. testet modul
  tools/                vagterne (Python) og deres selvtests
```

`src/config/` (MCC-genereret) er hverken på include-stien eller i vagternes scope. Host-buildet
afhænger derfor ikke af MCC.

## ctest-mål

| Mål | Hvad | Krav |
|---|---|---|
| `test_smoke` | Rygtest af kæden. Må aldrig fjernes | #6 |
| `test_mock_drv_time` | Tids-mocken og eksemplet på en driver-seam | NFR-014 |
| `test_cfg_product` | Produktparametrene og headerens `_Static_assert`'er | #27, FR-200, FR-111 |
| `test_cfg_name_keyboard` | Tastaturtabellen giver præcis det besluttede tegnsæt, backspace i 1.0's celler og glyffer i navnefontene | #10, GUI-002 |
| `test_svc_power` | ON/OFF-tilstandsmaskinen: ON1–8, OFF1–4, sluk-årsager og tider | #7, TST-10, FR-106 |
| `test_drv_ir_rc5` | RC5/RC5X-dekoderens kerne, S1-kontrakten og sample-skemaets grænsetider | TST-08, FR-700, §9.20 |
| `test_mock_drv_ir_rc5` | Mocken af dekoderens API (frame i kø, Init-tæller) | #8, CONVENTIONS §11 |
| `test_app_ircmd` | IR-kommando → handling, gating, overlays, slukket/dæmpet display | TST-08, FR-701–707 |
| `test_app_ir` | Toggle og hold, power-undtagelser, wake-guard, accept-tidsstempel | TST-08, FR-702, FR-707 |
| `test_svc_debounce` | Generisk tick-debouncer, begge flanker og starttilstand | #8, TST-57 |
| `test_svc_volume` | Relæ-indeks pr. kanal, start/max, make-before-break, latest wins og failsafe | TST-02, FR-301, NFR-004, NFR-005 |
| `test_app_volrepeat` | Tryk-hold-gentagelse for volumen | TST-02, FR-304 |
| `test_svc_settings` | EEPROM-persistens mod `mock_drv_eeprom` (1.0-layout, defaults, guards, rollback, boot-tæller og spændingssetting) | TST-06, #10, §9.40, #16 |
| `test_app_standby` | Auto Standby: nedtælling, advarsel og udløb med tids-mock | FR-107, FR-816, #10 |
| `test_app_health` | SYSTEM ERROR: latch, undertrykkelse, højst 5 koder, kvittering, navigation og `$C`'s bitmaske. Låser tidskriterierne i `cfg_health.h` | TST-50, FR-830, §6 |
| `test_svc_system` | AC-majoriteten på `AC_RESULT` og `AC_RESET`, SP_RELAY, indgange og systemhandlinger | TST-53, FR-108, §9.4 |
| `test_app_core` | AC-checket med seeding på 0x86, korrupt setting som HIGH, læsefejl som fejlskærm med gentjek og ny læsning, begge fejlskærme, blink og gentjek, bootloader-pinnens debounce i alle vågne tilstande, boot-tællerens optælling | TST-53, TST-57, FR-108, FR-1100, §9.5, §9.59, §9.40 |
| `test_app_link12v` | 12V-linket: debounce, ønske om tænding, faldende flanke slukker, blokering efter manuel sluk | TST-52, FR-121, FR-106c, FR-107 |
| `test_app_boot` | Boot-beslutningen efter reset og IDLE: link ved boot, søgning uanset vækkekilde (#13.3), årsager og noise-guarden på 500 ms | TST-51, FR-120, §9.6 |
| `test_drv_uart_test` | UART1-testinterfacets RX-poll og TX mod `mock_drv_uart1` | §9.46, §9.49 |
| `test_drv_dbglog` | Fritekst-kontakten og tal-formattererne mod `mock_drv_uart1` | §9.44 |
| `test_app_uartfmt` | Linjeformaterne (kvitteringer, `#0:..;`, `[BOOT]`, 1.0's tekster) | FR-1200–1202, §10.5 |
| `test_app_testcmd` | Rammeparseren: ugyldige rammer, vinduet og RX-fejl | TST-07, §9.45, §9.51 |
| `test_app_uartcmd` | Alle kommandoer og grænser. `$C` viser app_health's fejlbyte | TST-07, FR-1200, §6 |
| `test_svc_input` | Relæbits, −6 dB, maxInp og tilgængelighed ud fra modulerne, validering ved tænding | TST-03, FR-200–204, §9.14 |
| `test_svc_mute` | Mute-rækkefølgen, transition og hold (analog og digital), generationstæller, user-mute på tværs af digitale skift, DAC-gaten, failsafe, mute-lås og Abort | TST-01, FR-202, FR-310, FR-404, §9.11, §9.13, §9.32, NFR-005 |
| `test_app_audio_ctrl` | Audio-politikken mod de rigtige services: inputskift med relæbits, −6 dB, hold og maxInp, volumen- og mute-regler, menu, USB-lock-gaten, failsafe og mute-låsen. Modulerne og DAC-status kommer fra `svc_iostatus` (`mock_svc_iostatus`), og `svc_dac` er `mock_svc_dac`. Status fra pollen går videre til `svc_dac` | TST-01, TST-03, TST-04, FR-200–207, FR-305, FR-310, FR-314, FR-404 |
| `test_svc_usb` | Servicestickens transport: én behandling pr. mount, gate, ekko, gammel kvittering fjernes først, behandlingstid | TST-56, FR-1300, FR-1302, #16 |
| `test_app_usbcmd` | Kommandofilen (parse alt først, afviste linjer), kvitteringen byte for byte med 1.0's tekster, gaten med AC-fault fra app_core | TST-56, FR-1301–1303, §9.40, §9.53–9.58, #16 |
| `test_gui_bridge` | GUI-broen uden Legato: kun current screen, aldrig under skift, dirty-kilder, `ShowScreenThen` | TST-58, NFR-020, #17 |
| `test_app_display` | Baglys: display-modes og PWM, `T_DIM` = 8 s, menu- og overlay-hold, `T_SCREENSWAP` og fade fra tick | TST-58, FR-811, FR-812, FR-816, FR-880–882 |
| `test_gui_action_timeout` | `T_ACTIONVIEW`: action → simple view efter 6 s, gentagelse efter BUSY | TST-58, FR-810 |
| `test_gui_autostby_overlay` | Auto Standby-advarslen: vis, annullér, menu-exit ved annullering i menuen, ingen ved udløb | TST-58, FR-816, §9.36 |
| `test_gui_text` | `%` i et inputnavn er data, kapacitet afledt af bufferen, mode- og Auto Standby-tekster, fontdækning | TST-58, §9.28, NFR-021, GUI-002 |
| `test_gui_selector` | Vælgerknapper tegnes ud fra modellen, AV 3/4 som bits og None | TST-58, GUI-001, §9.39, FR-855 |
| `test_gui_name_edit` | Navneredigering i 1.0's tastaturlayout, `%`, 8 tegn, 11 input, tomt navn gemmes ikke | TST-58, §9.28, GUI-002 |
| `test_drv_es9039` | DAC-chippens registre: init-sekvensen byte for byte med ventetiderne efter volume-rate, filtertabellen, S/PDIF-valg og BCK-invert mod `mock_drv_i2c2` | TST-55, FR-203, FR-400, FR-401 |
| `test_drv_ak4118` | DIR'ens init, reset, RX-valg og Fs-kode mod `mock_drv_i2c2` | TST-55, FR-203, §9.15 |
| `test_drv_dacexp` | DAC-modulets expander: init, statusordet og udgangene. AI-bitten ved multi-byte-adgang | TST-55, FR-400, FR-403, §9.62 |
| `test_svc_dac` | DAC-modulet: init med ventetider, FR-203 som tilstandsmaskine (kanalen efterlades mutet), receiver og filtre ved statusændring, retry med eskalering til E31, helbreds-gaten og S/PDIF-Fs-tilstandsmaskinen. Mod `mock_drv_es9039`, `mock_drv_ak4118` og `mock_drv_dacexp` med fælles log (`mock_dac_log`) | TST-55, TST-04, FR-203, FR-400–405, §9.13, §9.15, §9.19 |
| `test_svc_iostatus` | I/O-status: hjerteslag hver TIM-80, poll ved INT (TIM-10/13), moduldetektion med LED'er, DAC-prøven med læseudfaldet og E13 | TST-55, FR-403, FR-407, FR-830, §9.63 |
| `test_svc_greenbias` | Green bias: tærsklerne i begge tabeller, 1.0's mønstre på bit 4–6, AV på indeks 66, skrivning kun ved ændring | TST-54, FR-410, §9.18 |
| `test_app_dacview` | Fs-visningen: USB- og DIR-tabellen, "NA", "USB UNPLUGGED", "NO SIGNAL" uden lock og under retry, holdet på 350 ms på USB | TST-55, FR-406, §9.16, §9.19 |
| `check_layering` (+ `_selftest`) | §1: opadgående kald, lag-spring, `CONVENTION-EXCEPTION`-typer | NFR-001, NFR-002 |
| `check_markers` (+ `_selftest`) | §6: markør-vokabularet (`best-effort:`, `accepteret-tab:`, `gæld: #NNN`, `ingen-fejlsti:`) | NFR-011 |
| `check_utf8` (+ `_selftest`) | Kildefiler i `src/` og `tests/` er UTF-8 | NFR-017 |

Selvtestene kører hver vagt mod syntetiske træer med ét konstrueret brud pr. test, så det er
bevist, at vagten fejler, når den skal.

## Nyt modul + testfil

1. Kode i `App2/src/<lag>/<lag>_<modul>.c/.h`, test i `App2/tests/test_<lag>_<modul>.c` med egen
   `main()` (`UNITY_BEGIN`/`RUN_TEST`/`UNITY_END`). Rød først (TDD, CONVENTIONS §11).
2. Én linje i `App2/CMakeLists.txt` under "Aktive testmål":
   `add_unity_test(test_svc_mute tests/test_svc_mute.c ${SRC_DIR}/svc/svc_mute.c ${MOCK_DIR}/mock_drv_time.c)`
3. En ny driver får samtidig `tests/mocks/mock_<driver>.c/.h` (se `mocks/README.md`). Harmony-
   includes i modulet guardes med `#ifndef UNIT_TEST`.

## Konventioner (uddrag af CONVENTIONS.md §11)

- Testfil: `test_<modulnavn>.c`. Testfunktion: `test_<HvadTestes>_<ForventetResultat>()`.
- Enhver driver **skal** have en mock i `mocks/`.
- Commit-type `test` for rene tests; test og implementering i samme `feat`/`fix`-commit.
