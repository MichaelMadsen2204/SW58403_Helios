#Requires -Version 7
<#
.SYNOPSIS
    Konfigurerer, bygger og kører Helios 2.0's host-tests (App2/) med CMake, ninja og MinGW gcc.

.DESCRIPTION
    Kører Unity-testene og vagterne (check_layering, check_markers, check_utf8 + selvtests) som
    ctest-mål. Exit-koden er ctest's (eller det første trin, der fejler): 0 = alt grønt.

    Værktøjer findes på PATH først. Mangler cmake eller ninja dér, bruges STM32CubeIDE 2.0.0's
    medfølgende kopier. gcc (MinGW) og Python 3 skal ligge på PATH.

    Host-tests er ikke target-verifikation: grønt her siger intet om hardware.

.PARAMETER Clean
    Slet byggemappen før konfiguration (fx efter skift af generator eller compiler).

.PARAMETER ProveRed
    Rød-beviset: bygger i en separat mappe med HELIOS_SMOKE_FORCE_RED=ON, så test_smoke har en
    bevidst fejlende test, og kører kun test_smoke. Scriptet dømmer selv beviset og returnerer 0,
    når konfigurér og byg er grønne, ctest fejler, og loggen viser netop
    test_Smoke_ForcedRedFails:FAIL (og test_Smoke_PipelineIsGreen:PASS). Alt andet giver exit != 0,
    også en fejl i konfigurér eller byg.

.EXAMPLE
    pwsh App2/tests/run_tests.ps1
.EXAMPLE
    pwsh App2/tests/run_tests.ps1 -ProveRed; $LASTEXITCODE   # forventet: 0 (beviset holder)
#>
[CmdletBinding()]
param(
    [switch]$Clean,
    [switch]$ProveRed
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# Fulde stier overalt (PS-005): .NET og native værktøjer bruger procesens cwd, ikke PowerShells.
$App2Dir  = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$BuildDir = Join-Path $PSScriptRoot ($ProveRed ? 'build/red' : 'build/default')

# Strenge, ikke Join-Path: Join-Path fejler på Linux (CI), hvor drevet C: ikke findes.
$CubeIdePlugins = 'C:\ST\STM32CubeIDE_2.0.0\STM32CubeIDE\plugins'
$FallbackCmake  = "$CubeIdePlugins\com.st.stm32cube.ide.mcu.externaltools.cmake.win32_1.1.101.202603101401\tools\bin\cmake.exe"
$FallbackNinja  = "$CubeIdePlugins\com.st.stm32cube.ide.mcu.externaltools.ninja.win32_1.1.100.202601091506\tools\bin\ninja.exe"

function Find-Tool {
    param([string]$Name, [string]$Fallback)
    $cmd = Get-Command $Name -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cmd) { return $cmd.Source }
    if ($Fallback -and (Test-Path -LiteralPath $Fallback)) { return $Fallback }
    throw "Finder ikke '$Name' på PATH$(if ($Fallback) { " eller i $Fallback" })."
}

# Kør en native kommando og stop med dens exit-kode, hvis den fejler. Ingen pipeline (PS-003):
# outputtet går direkte til konsollen, og $LASTEXITCODE læses bagefter.
function Invoke-Step {
    param([string]$Title, [string]$Exe, [string[]]$Arguments)
    Write-Host "==> $Title" -ForegroundColor Cyan
    & $Exe @Arguments
    $rc = $LASTEXITCODE
    if ($rc -ne 0) {
        Write-Host "FEJL: '$Title' gav exit $rc." -ForegroundColor Red
        exit $rc
    }
}

try {
    $cmake = Find-Tool 'cmake' $FallbackCmake
    $ninja = Find-Tool 'ninja' $FallbackNinja
    $gcc   = Find-Tool 'gcc'   $null
    # ctest ligger altid ved siden af den cmake, vi bruger — så versionerne passer sammen.
    $ctest = Join-Path (Split-Path -Parent $cmake) 'ctest.exe'
    if (-not (Test-Path -LiteralPath $ctest)) { $ctest = Find-Tool 'ctest' $null }
}
catch {
    Write-Host "FEJL: $($_.Exception.Message)" -ForegroundColor Red
    exit 2
}

Write-Host "cmake: $cmake"
Write-Host "ninja: $ninja"
Write-Host "gcc:   $gcc"
Write-Host "build: $BuildDir$(if ($ProveRed) { '   (RØD-BEVIS: test_smoke skal fejle)' })"

if ($Clean -and (Test-Path -LiteralPath $BuildDir)) {
    Remove-Item -LiteralPath $BuildDir -Recurse -Force -Confirm:$false
}

$forceRed = $ProveRed ? 'ON' : 'OFF'
Invoke-Step 'Konfigurér' $cmake @(
    '-S', $App2Dir, '-B', $BuildDir, '-G', 'Ninja',
    "-DCMAKE_MAKE_PROGRAM=$ninja",
    "-DCMAKE_C_COMPILER=$gcc",
    "-DHELIOS_SMOKE_FORCE_RED=$forceRed"
)
Invoke-Step 'Byg' $cmake @('--build', $BuildDir)

if (-not $ProveRed) {
    # --no-tests=error: et byg uden testmål (fx en CMake-fejl, der tømmer listen) er rødt, ikke grønt.
    Invoke-Step 'Kør tests (ctest)' $ctest @('--test-dir', $BuildDir, '--output-on-failure', '--no-tests=error')
    Write-Host 'Alle host-tests og vagter er grønne.' -ForegroundColor Green
    exit 0
}

# Rød-beviset dømmes her, ikke på exit != 0 alene: konfigurér og byg er grønne (ellers er vi
# allerede stoppet ovenfor), test_smoke SKAL fejle, og fejlen SKAL være netop den tvungne test.
# Outputtet læses fra en logfil, ikke gennem en pipeline (PS-003).
$RedLog = Join-Path $BuildDir 'red_proof.log'
Write-Host '==> Kør rød-bevis (ctest -R test_smoke)' -ForegroundColor Cyan
& $ctest --test-dir $BuildDir -R '^test_smoke$' --output-on-failure --no-tests=error --output-log $RedLog
$rc = $LASTEXITCODE
$log = (Test-Path -LiteralPath $RedLog) ? (Get-Content -LiteralPath $RedLog -Raw) : ''

$failures = @()
if ($rc -eq 0) { $failures += 'ctest gav exit 0 — den tvungne røde test slog ikke igennem.' }
if ($log -notmatch 'test_Smoke_ForcedRedFails:FAIL') { $failures += "loggen viser ikke 'test_Smoke_ForcedRedFails:FAIL'." }
if ($log -notmatch 'test_Smoke_PipelineIsGreen:PASS') { $failures += "loggen viser ikke 'test_Smoke_PipelineIsGreen:PASS'." }

if ($failures.Count -gt 0) {
    foreach ($f in $failures) { Write-Host "RØD-BEVIS FEJLET: $f" -ForegroundColor Red }
    exit 1
}
Write-Host "Rød-beviset holder: test_Smoke_ForcedRedFails fejlede som forventet (ctest exit $rc)." -ForegroundColor Green
exit 0
