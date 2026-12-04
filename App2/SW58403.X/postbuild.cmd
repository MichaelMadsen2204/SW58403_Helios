@echo off
rem postbuild.cmd - App2's post-step (#16, FR-1101, PRD 9.61). Kun ASCII og CRLF (PS-004).
rem   %1 = ${DISTDIR}
rem   %2 = ${PROJECTNAME}.${IMAGE_TYPE}
rem Alt arbejdet ligger i App2\tools\postbuild_app.py, som har host-tests: hex-vagt,
rem versionstjek og <binFileName><firmwareVersion>.bin ud fra src\cfg\cfg_version.h.
setlocal enableextensions
set "DISTDIR=%~1"
rem PS-007: make giver stien med '/', og cmd laeser '/' som en switch.
set "DISTDIR=%DISTDIR:/=\%"
set "BASE=%~2"

where python >nul 2>&1 || (
  echo [FEJL] python ikke fundet paa PATH - postbuild kan ikke lave app-bin'en
  exit /b 1
)
python -X utf8 "%~dp0..\tools\postbuild_app.py" "%DISTDIR%" "%BASE%" || exit /b 1

echo Post-build OK
exit /b 0
