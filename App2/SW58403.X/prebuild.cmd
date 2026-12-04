@echo off
rem prebuild.cmd - App2's pre-step (FR-1202, FR-1101). Kun ASCII og CRLF (PS-004).
rem Skriver src\cfg\cfg_build_gen.h med versionsteksten til [BOOT]-linjen ud fra
rem git-tilstanden. Alt arbejdet ligger i App2\tools\prebuild_app.py, som har host-tests.
setlocal enableextensions

where python >nul 2>&1 || (
  echo [FEJL] python ikke fundet paa PATH - pre-steppet kan ikke skrive cfg_build_gen.h
  exit /b 1
)
python -X utf8 "%~dp0..\tools\prebuild_app.py" || exit /b 1
exit /b 0
