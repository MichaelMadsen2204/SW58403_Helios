# CMakeLists.txt — host-test-byg (PC) for Helios 2.0 (App2/), #6
#
# Bygger og kører Unity-unit-tests på PC med MinGW gcc — IKKE XC32. Produktionskoden bygges til
# target i MPLAB X; dette er udelukkende testvognen. Skabelon: D333 SW_U3_REBUILD/CMakeLists.txt
# @ fe1787d. Se CONVENTIONS.md §11 og tests/README.md.
#
# Brug (anbefalet):  pwsh App2/tests/run_tests.ps1
# Manuelt:           cmake -S App2 -B App2/tests/build -G Ninja -DCMAKE_C_COMPILER=gcc
#                    cmake --build App2/tests/build
#                    ctest --test-dir App2/tests/build --output-on-failure
#
# Host-buildet afhænger ikke af MCC-genereret kode: src/config/ og Harmony er ikke på
# include-stien, så en #include "definitions.h" i et host-testet modul fejler i compileren.
# Platform-afhængige includes guardes med #ifndef UNIT_TEST (CONVENTIONS §11).

cmake_minimum_required(VERSION 3.15)
project(helios_app2_tests LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

enable_testing()

# UNIT_TEST aktiverer #ifndef UNIT_TEST-guards om Harmony-afhængige includes.
add_compile_definitions(UNIT_TEST)

# Rød-beviset (#6): ON tilføjer en bevidst fejlende test i test_smoke (run_tests.ps1 -ProveRed).
option(HELIOS_SMOKE_FORCE_RED "Tilføj en bevidst rød test i test_smoke (rød-beviset)" OFF)

# --- Unity-framework (vendoret i tests/unity/, v2.6.1, MIT — kopieret fra D333) ---
add_library(unity STATIC tests/unity/unity.c)
target_include_directories(unity PUBLIC tests/unity)

# --- Produktionskildekode og mocks ---
set(SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(MOCK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/tests/mocks)

# add_unity_test(<navn> <kildefiler...>)
#   Én test-executabel pr. testfil (isoleret pr. modul) + ét ctest-mål.
#   Hver testfil har sin egen main() med UNITY_BEGIN()/RUN_TEST()/UNITY_END().
#   Kildefiler: testfilen, modulet under test (${SRC_DIR}/...) og de mocks, det skal bruge.
function(add_unity_test name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE unity)
  # Samme include-sti som target (CONVENTIONS §7): kun src-roden, ingen lagmapper. Så afviser
  # host-compileren en bar kryds-lags-include ("drv_x.h" fra svc/), som target heller ikke finder.
  # Testfiler inkluderer derfor også med lagmappe: #include "svc/svc_power.h". (Review af #6.)
  target_include_directories(${name} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/tests
    ${MOCK_DIR}
    ${SRC_DIR})
  target_compile_options(${name} PRIVATE -Wall -Wextra -Werror)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

# =====================================================================
# --- Aktive testmål ---

# Rygtest af selve testvognen (#6). Må aldrig fjernes.
add_unity_test(test_smoke tests/test_smoke.c)
if(HELIOS_SMOKE_FORCE_RED)
  target_compile_definitions(test_smoke PRIVATE SMOKE_FORCE_RED)
endif()

# Tids-mocken (NFR-014) og eksemplet på en driver-seam (#6).
add_unity_test(test_mock_drv_time tests/test_mock_drv_time.c ${MOCK_DIR}/mock_drv_time.c)

# Produktparametrene (#27). Kun data, men testen oversætter headerens _Static_assert'er.
add_unity_test(test_cfg_product tests/test_cfg_product.c)
# Tastaturets tegnsæt: én tabel for qwerty-tastaturet og navnevalideringen (#10, GUI-002).
add_unity_test(test_cfg_name_keyboard tests/test_cfg_name_keyboard.c ${SRC_DIR}/cfg/cfg_name_keyboard.c)

# TST-10: power-tilstandsmaskinen (#7).
add_unity_test(test_svc_power tests/test_svc_power.c ${SRC_DIR}/svc/svc_power.c
               ${MOCK_DIR}/mock_drv_time.c ${MOCK_DIR}/mock_drv_sysio.c)
# IR (TST-08, #8): dekoderens kerne, kommando → handling, toggle/hold og wake-guard.
add_unity_test(test_drv_ir_rc5 tests/test_drv_ir_rc5.c ${SRC_DIR}/drv/drv_ir_rc5.c)
add_unity_test(test_mock_drv_ir_rc5 tests/test_mock_drv_ir_rc5.c ${MOCK_DIR}/mock_drv_ir_rc5.c)
add_unity_test(test_app_ircmd tests/test_app_ircmd.c ${SRC_DIR}/app/app_ircmd.c)
add_unity_test(test_app_ir tests/test_app_ir.c ${SRC_DIR}/app/app_ir.c ${SRC_DIR}/app/app_ircmd.c
               ${SRC_DIR}/svc/svc_power.c ${MOCK_DIR}/mock_drv_time.c ${MOCK_DIR}/mock_drv_sysio.c
               ${MOCK_DIR}/mock_drv_ir_rc5.c ${MOCK_DIR}/mock_drv_i2c2.c ${MOCK_DIR}/mock_drv_i2c3.c)

# Generisk tick-debouncer (#8; genbruges af TST-57).
add_unity_test(test_svc_debounce tests/test_svc_debounce.c ${SRC_DIR}/svc/svc_debounce.c)

# Volumen, level match og make-before-break (#9, TST-02, FR-301).
add_unity_test(test_svc_volume tests/test_svc_volume.c ${SRC_DIR}/svc/svc_volume.c
               ${SRC_DIR}/cfg/cfg_volume.c ${MOCK_DIR}/mock_drv_volctl.c ${MOCK_DIR}/mock_drv_time.c)

# Volumen-expanderne mod mock_drv_i2c3: registre, AI-bit og init-rækkefølge (#19, FR-300, §9.62).
add_unity_test(test_drv_volctl tests/test_drv_volctl.c ${SRC_DIR}/drv/drv_volctl.c
               ${MOCK_DIR}/mock_drv_i2c3.c)

# EEPROM-driverens læsevej mod mock_drv_i2c2: bundet gentagelse pr. chunk (#19).
add_unity_test(test_drv_eeprom tests/test_drv_eeprom.c ${SRC_DIR}/drv/drv_eeprom.c
               ${MOCK_DIR}/mock_drv_i2c2.c)

# Tryk-hold-gentagelse for volumen (#9, TST-02, FR-304).
add_unity_test(test_app_volrepeat tests/test_app_volrepeat.c ${SRC_DIR}/app/app_volrepeat.c
               ${MOCK_DIR}/mock_drv_time.c)

# Persistens og Auto Standby (#10, TST-06): EEPROM bag drv_eeprom-seamen, mocket i RAM.
add_unity_test(test_svc_settings tests/test_svc_settings.c ${SRC_DIR}/svc/svc_settings.c ${SRC_DIR}/cfg/cfg_name_keyboard.c
               ${SRC_DIR}/cfg/cfg_settings.c ${MOCK_DIR}/mock_drv_eeprom.c)
add_unity_test(test_app_standby tests/test_app_standby.c ${SRC_DIR}/app/app_standby.c
               ${SRC_DIR}/svc/svc_settings.c ${SRC_DIR}/cfg/cfg_name_keyboard.c ${SRC_DIR}/cfg/cfg_settings.c
               ${MOCK_DIR}/mock_drv_eeprom.c ${MOCK_DIR}/mock_drv_time.c)

# SYSTEM ERROR: latch, undertrykkelse, højst 5 koder, kvittering og navigation (#14, TST-50, FR-830).
add_unity_test(test_app_health tests/test_app_health.c ${SRC_DIR}/app/app_health.c)
# USB-servicestick (#16, TST-56): transporten mod drv_usbmsd-mocken.
add_unity_test(test_svc_usb tests/test_svc_usb.c ${SRC_DIR}/svc/svc_usb.c
               ${MOCK_DIR}/mock_drv_usbmsd.c ${MOCK_DIR}/mock_drv_dbglog.c ${MOCK_DIR}/mock_drv_time.c)
# Kommandofil, kvittering og boot-tæller mod den rigtige svc_settings og svc_usb (#16, TST-56).
add_unity_test(test_app_usbcmd tests/test_app_usbcmd.c ${SRC_DIR}/app/app_usbcmd.c
               ${SRC_DIR}/app/app_core.c ${SRC_DIR}/svc/svc_system.c ${SRC_DIR}/svc/svc_power.c
               ${SRC_DIR}/svc/svc_debounce.c
               ${SRC_DIR}/svc/svc_usb.c ${SRC_DIR}/svc/svc_settings.c ${SRC_DIR}/cfg/cfg_name_keyboard.c ${SRC_DIR}/cfg/cfg_settings.c
               ${MOCK_DIR}/mock_drv_eeprom.c ${MOCK_DIR}/mock_drv_usbmsd.c ${MOCK_DIR}/mock_drv_sysio.c
               ${MOCK_DIR}/mock_drv_i2c2.c ${MOCK_DIR}/mock_drv_i2c3.c ${MOCK_DIR}/mock_drv_uart1.c ${MOCK_DIR}/mock_drv_dbglog.c
               ${MOCK_DIR}/mock_drv_time.c)

# System-indgange, AC-majoritet og systemhandlinger (#13, TST-53).
add_unity_test(test_svc_system tests/test_svc_system.c ${SRC_DIR}/svc/svc_system.c
               ${MOCK_DIR}/mock_drv_sysio.c
               ${MOCK_DIR}/mock_drv_i2c2.c ${MOCK_DIR}/mock_drv_i2c3.c ${MOCK_DIR}/mock_drv_uart1.c)

# AC-kontrol med begge fejlskærme og bootloader-pinnen (#13, TST-53, TST-57).
add_unity_test(test_app_core tests/test_app_core.c ${SRC_DIR}/app/app_core.c
               ${SRC_DIR}/svc/svc_system.c ${SRC_DIR}/svc/svc_power.c ${SRC_DIR}/svc/svc_debounce.c
               ${SRC_DIR}/svc/svc_settings.c ${SRC_DIR}/cfg/cfg_name_keyboard.c ${SRC_DIR}/cfg/cfg_settings.c
               ${MOCK_DIR}/mock_drv_time.c ${MOCK_DIR}/mock_drv_sysio.c
               ${MOCK_DIR}/mock_drv_i2c2.c ${MOCK_DIR}/mock_drv_i2c3.c ${MOCK_DIR}/mock_drv_uart1.c ${MOCK_DIR}/mock_drv_eeprom.c)

# 12V-linket: tænd, faldende flanke og blokering efter en manuel sluk (#13, TST-52).
add_unity_test(test_app_link12v tests/test_app_link12v.c ${SRC_DIR}/app/app_link12v.c
               ${SRC_DIR}/svc/svc_system.c ${SRC_DIR}/svc/svc_power.c ${SRC_DIR}/svc/svc_debounce.c
               ${MOCK_DIR}/mock_drv_time.c ${MOCK_DIR}/mock_drv_sysio.c
               ${MOCK_DIR}/mock_drv_i2c2.c ${MOCK_DIR}/mock_drv_i2c3.c ${MOCK_DIR}/mock_drv_uart1.c)

# Boot-beslutningen efter opvågning med noise-guarden på 500 ms (#13, TST-51).
add_unity_test(test_app_boot tests/test_app_boot.c ${SRC_DIR}/app/app_boot.c
               ${SRC_DIR}/app/app_link12v.c ${SRC_DIR}/svc/svc_system.c ${SRC_DIR}/svc/svc_power.c
               ${SRC_DIR}/svc/svc_debounce.c ${MOCK_DIR}/mock_drv_time.c ${MOCK_DIR}/mock_drv_sysio.c
               ${MOCK_DIR}/mock_drv_i2c2.c ${MOCK_DIR}/mock_drv_i2c3.c ${MOCK_DIR}/mock_drv_uart1.c
               ${SRC_DIR}/app/app_ir.c ${SRC_DIR}/app/app_ircmd.c ${MOCK_DIR}/mock_drv_ir_rc5.c)

# UART-testinterfacet (#11, TST-07): drivere mod mock_drv_uart1, App-modulerne mod
# mock_drv_uart_test og mock_drv_dbglog.
add_unity_test(test_drv_uart_test tests/test_drv_uart_test.c ${SRC_DIR}/drv/drv_uart_test.c
               ${MOCK_DIR}/mock_drv_uart1.c)
add_unity_test(test_drv_dbglog tests/test_drv_dbglog.c ${SRC_DIR}/drv/drv_dbglog.c
               ${MOCK_DIR}/mock_drv_uart1.c)
add_unity_test(test_app_uartfmt tests/test_app_uartfmt.c ${SRC_DIR}/app/app_uartfmt.c
               ${SRC_DIR}/drv/drv_dbglog.c ${MOCK_DIR}/mock_drv_uart1.c)
add_unity_test(test_app_testcmd tests/test_app_testcmd.c ${SRC_DIR}/app/app_testcmd.c
               ${SRC_DIR}/app/app_uartfmt.c ${MOCK_DIR}/mock_drv_uart_test.c
               ${MOCK_DIR}/mock_drv_dbglog.c)
add_unity_test(test_app_uartcmd tests/test_app_uartcmd.c ${SRC_DIR}/app/app_uartcmd.c
               ${SRC_DIR}/app/app_testcmd.c ${SRC_DIR}/app/app_uartfmt.c
               ${MOCK_DIR}/mock_drv_uart_test.c ${MOCK_DIR}/mock_drv_dbglog.c)

# Inputskift: relæbits, −6 dB og maxInp ud fra modulerne (#12, TST-03, FR-200–204).
add_unity_test(test_svc_input tests/test_svc_input.c ${SRC_DIR}/svc/svc_input.c
               ${MOCK_DIR}/mock_drv_mbexp.c ${MOCK_DIR}/mock_drv_time.c)

# Mute-tilstandsmaskinen: rækkefølge, transition og hold, DAC-gate, failsafe og lås (#12, TST-01).
add_unity_test(test_svc_mute tests/test_svc_mute.c ${SRC_DIR}/svc/svc_mute.c
               ${MOCK_DIR}/mock_drv_time.c)

# Audio-politikken mod de rigtige services; svc_dac og svc_iostatus er mocks her og testes for sig
# (#12, #15, TST-01/03/04).
add_unity_test(test_app_audio_ctrl tests/test_app_audio_ctrl.c ${SRC_DIR}/app/app_audio_ctrl.c
               ${SRC_DIR}/svc/svc_mute.c ${SRC_DIR}/svc/svc_volume.c ${SRC_DIR}/svc/svc_input.c
               ${SRC_DIR}/cfg/cfg_volume.c ${MOCK_DIR}/mock_drv_volctl.c ${MOCK_DIR}/mock_drv_mbexp.c
               ${MOCK_DIR}/mock_svc_dac.c ${MOCK_DIR}/mock_svc_iostatus.c ${MOCK_DIR}/mock_drv_time.c)

# GUI-modeller uden Legato (#17, TST-58): broen bag UNIT_TEST-seamen.
add_unity_test(test_gui_bridge tests/test_gui_bridge.c ${SRC_DIR}/gui/gui_bridge.c)
# Baglys: display-modes, T_DIM, menu- og overlay-hold, T_SCREENSWAP og fade fra tick (FR-811, FR-880–882).
add_unity_test(test_app_display tests/test_app_display.c ${SRC_DIR}/app/app_display.c
               ${SRC_DIR}/cfg/cfg_settings.c)
# Navigation: T_ACTIONVIEW (FR-810) og Auto Standby-advarslen (FR-816, §9.36).
add_unity_test(test_gui_action_timeout tests/test_gui_action_timeout.c ${SRC_DIR}/gui/gui_action_timeout.c)
add_unity_test(test_gui_autostby_overlay tests/test_gui_autostby_overlay.c
               ${SRC_DIR}/gui/gui_autostby_overlay.c)
# Tekster, vælgerknapper og navneredigering (§9.28, §9.39, NFR-021, GUI-001, GUI-002).
add_unity_test(test_gui_text tests/test_gui_text.c ${SRC_DIR}/gui/gui_text.c)
add_unity_test(test_gui_selector tests/test_gui_selector.c ${SRC_DIR}/gui/gui_selector.c)
add_unity_test(test_gui_name_edit tests/test_gui_name_edit.c ${SRC_DIR}/gui/gui_name_edit.c ${SRC_DIR}/cfg/cfg_name_keyboard.c
               ${SRC_DIR}/gui/gui_text.c)
# DAC-modulets drivere mod mock_drv_i2c2: registersekvenserne og AI-bitten (#15, TST-55, §9.62).
add_unity_test(test_drv_es9039 tests/test_drv_es9039.c ${SRC_DIR}/drv/drv_es9039.c
               ${MOCK_DIR}/mock_drv_i2c2.c)
add_unity_test(test_drv_ak4118 tests/test_drv_ak4118.c ${SRC_DIR}/drv/drv_ak4118.c
               ${MOCK_DIR}/mock_drv_i2c2.c)
add_unity_test(test_drv_dacexp tests/test_drv_dacexp.c ${SRC_DIR}/drv/drv_dacexp.c
               ${MOCK_DIR}/mock_drv_i2c2.c)

# DAC-modulet: init, FR-203 som tilstandsmaskine, status, retry og E31, gaten og S/PDIF-Fs
# (#15, TST-55, TST-04).
add_unity_test(test_svc_dac tests/test_svc_dac.c ${SRC_DIR}/svc/svc_dac.c
               ${MOCK_DIR}/mock_drv_es9039.c ${MOCK_DIR}/mock_drv_ak4118.c
               ${MOCK_DIR}/mock_drv_dacexp.c ${MOCK_DIR}/mock_dac_log.c ${MOCK_DIR}/mock_drv_time.c)

# I/O-status: poll ved INT og hjerteslag, moduldetektion, DAC-prøven og E13 (#15, TST-55, FR-403).
add_unity_test(test_svc_iostatus tests/test_svc_iostatus.c ${SRC_DIR}/svc/svc_iostatus.c
               ${MOCK_DIR}/mock_drv_mbexp.c ${MOCK_DIR}/mock_drv_dacexp.c ${MOCK_DIR}/mock_dac_log.c
               ${MOCK_DIR}/mock_drv_sysio.c ${MOCK_DIR}/mock_drv_time.c)

# Green bias på U26 (#15, TST-54, FR-410).
add_unity_test(test_svc_greenbias tests/test_svc_greenbias.c ${SRC_DIR}/svc/svc_greenbias.c
               ${MOCK_DIR}/mock_drv_mbexp.c ${MOCK_DIR}/mock_drv_time.c)

# Fs-visningen for de digitale inputs (#15, TST-55, FR-406).
add_unity_test(test_app_dacview tests/test_app_dacview.c ${SRC_DIR}/app/app_dacview.c
               ${MOCK_DIR}/mock_svc_dac.c ${MOCK_DIR}/mock_drv_time.c)

# Nye moduler: én linje pr. testfil, fx
#   add_unity_test(test_svc_mute tests/test_svc_mute.c ${SRC_DIR}/svc/svc_mute.c
#                  ${MOCK_DIR}/mock_drv_time.c)

# =====================================================================
# --- Vagter (Python) som ctest-mål ---
# Python er et krav, ikke valgfrit: en vagt, der stille springes over, er ingen vagt.
find_package(Python3 COMPONENTS Interpreter)
if(NOT Python3_Interpreter_FOUND)
  message(FATAL_ERROR "Python 3 ikke fundet — vagterne (check_layering, check_markers, check_utf8) "
                      "kan ikke køre. Installér Python 3 og konfigurér igen.")
endif()
# -X utf8: vagternes udgang er dansk; låser tegnsættet uanset konsollens kodeside.
set(PY ${Python3_EXECUTABLE} -X utf8)
set(TOOLS ${CMAKE_CURRENT_SOURCE_DIR}/tools)

# CONVENTIONS §1 / NFR-001, NFR-002: lagdeling (opadgående kald, lag-spring, undtagelsesmarkører).
add_test(NAME check_layering          COMMAND ${PY} ${TOOLS}/check_layering.py ${SRC_DIR})
add_test(NAME check_layering_selftest COMMAND ${PY} ${TOOLS}/test_check_layering.py)

# CONVENTIONS §6 / NFR-011: markør-vokabularet.
add_test(NAME check_markers           COMMAND ${PY} ${TOOLS}/check_markers.py ${SRC_DIR})
add_test(NAME check_markers_selftest  COMMAND ${PY} ${TOOLS}/test_check_markers.py)

# NFR-017: kildefiler er UTF-8 — kode, scripts og docs (review af #6).
add_test(NAME check_utf8              COMMAND ${PY} ${TOOLS}/check_utf8.py
                                              ${SRC_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/tests ${TOOLS}
                                              ${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt)
add_test(NAME check_utf8_selftest     COMMAND ${PY} ${TOOLS}/test_check_utf8.py)

# FR-1101, FR-1202 / PRD §9.61: postbuild'ens hex-vagt og navnepolitik og pre-steppets
# versionstekst (#16). Selve stepsene kører kun i target-bygget (SW58403.X/prebuild.cmd og
# postbuild.cmd); her bevises reglerne på host.
add_test(NAME postbuild_app_selftest  COMMAND ${PY} ${TOOLS}/test_postbuild_app.py)

# FR-1101 / PRD §4.13 (#22): drv_sysio's bootloader-trigger er en kopi af BTL'ens mønster, adresse
# og længde. Vagten læser BTL/src og fejler, hvis en fil mangler. Selvtesten muterer kopier af
# begge sider og kræver rødt.
add_test(NAME check_btl_contract          COMMAND ${PY} ${TOOLS}/check_btl_contract.py)
add_test(NAME check_btl_contract_selftest COMMAND ${PY} ${TOOLS}/test_check_btl_contract.py)
