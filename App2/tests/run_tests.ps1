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
    bevidst fejlende test. Scriptet SKAL da returnere exit != 0.

.EXAMPLE
    pwsh App2/tests/run_tests.ps1
.EXAMPLE
    pwsh App2/tests/run_tests.ps1 -ProveRed; $LASTEXITCODE   # forventet: != 0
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
Write-Host "build: $BuildDir$(if ($ProveRed) { '   (RØD-BEVIS: forventet exit != 0)' })"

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
Invoke-Step 'Kør tests (ctest)' $ctest @('--test-dir', $BuildDir, '--output-on-failure')

Write-Host 'Alle host-tests og vagter er grønne.' -ForegroundColor Green
exit 0
