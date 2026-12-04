# Prøvebyg af BTL med XC32 v6.00 til forstudiet for BTL 2.0 (#2, #53).
#
# Repoets BTL/ røres ikke. Scriptet kopierer BTL/ til -WorkDir, retter kopiens makefiler og
# bygger der. BTL 1.0 bygges fortsat kun med XC32 4.60 i MPLAB X.
#
# Forudsætning: BTL/SW58403BL.X/nbproject/Makefile-default.mk og Makefile-local-default.mk
# findes. De er ikke i git og dannes af MPLAB X (åbn projektet, eller byg det én gang).
#
#   -Variant A : alt i microMIPS (kompilering og link med -mmicromips). Vektorer og ISR'er bliver
#                microMIPS, så varianten kræver ISAONEXC = 1 og passer ikke til BOOTISA = MIPS32.
#   -Variant B : blandet tilstand. Der linkes uden -mmicromips, så crt0, vektorer og C-bibliotek
#                er MIPS32. interrupts.c, exceptions.c og xc32_monitor.c kompileres som MIPS32,
#                resten som microMIPS. xc32_monitor.c skal med, fordi bibliotekets __fwrite_min
#                hopper direkte til write(), og linkeren afviser hop mellem ISA'er.
#
#   -Werror    : behold -Wall -Werror (#54). Undtagelserne rammer kun genereret kode: stierne under
#                src/config/default gives som -isystem, og fem genererede .c-filer faar et -Wno-flag.
#                Uden switchen fjernes -Werror, og advarslerne staar i build.log.
#
# Eksempel:
#   .\tools\btl2\proevebyg.ps1 -Variant B -WorkDir $env:TEMP\btl2
#   python tools\btl2\hexmap.py <ny hex> <BTL 1.0-hex>
param(
    [Parameter(Mandatory)][ValidateSet('A', 'B')][string]$Variant,
    [Parameter(Mandatory)][string]$WorkDir,
    [switch]$Werror,
    [string]$Opt = '-Os',
    [string]$Xc32 = 'v6.00',
    [string]$Make = 'C:\Program Files\Microchip\MPLABX\v6.25\gnuBins\GnuWin32\bin\make.exe'
)
$ErrorActionPreference = 'Stop'

$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$src = Join-Path $repo 'BTL'
$work = [System.IO.Path]::GetFullPath($WorkDir)
if ($work.StartsWith($repo, [System.StringComparison]::OrdinalIgnoreCase)) {
    throw "WorkDir skal ligge uden for repoet: $work"
}
if (-not (Test-Path "$src\SW58403BL.X\nbproject\Makefile-default.mk")) {
    throw 'Makefile-default.mk mangler. Aabn BTL-projektet i MPLAB X foerst.'
}
if (-not (Test-Path "C:\Program Files\Microchip\xc32\$Xc32\bin\xc32-gcc.exe")) {
    throw "XC32 $Xc32 er ikke installeret."
}

$dst = Join-Path $work "BTL_$Variant"
if (Test-Path $dst) { Remove-Item $dst -Recurse -Force }
New-Item -ItemType Directory -Force $work | Out-Null
Copy-Item $src $dst -Recurse
$x = Join-Path $dst 'SW58403BL.X'
Remove-Item "$x\build", "$x\dist" -Recurse -Force -ErrorAction SilentlyContinue

$loc = "$x\nbproject\Makefile-local-default.mk"
(Get-Content $loc -Raw).Replace('xc32\v4.60', "xc32\$Xc32") | Set-Content $loc -NoNewline

$mk = "$x\nbproject\Makefile-default.mk"
$out = foreach ($l in (Get-Content $mk)) {
    if ($l -match '^\t\$\{MP_CC\}.* -x c -c ') {
        if ($Werror) {
            # #54: -Werror beholdes. Undtagelserne rammer kun genereret kode (src/config):
            # - headerne under src/config laeses som systemheadere, saa 'coherent' paa struct-felter
            #   (ff.h, sys_fs_local.h) ikke melder -Wattributes i hver fil, der inkluderer dem.
            # - tre genererede .c-filer faar -Wno-array-bounds (SFR-adresseregning som &IEC0 + n).
            $l = $l.Replace(' -I"../src/config/default', ' -isystem "../src/config/default')
            if ($l -match '/(plib_evic|drv_usbhs|drv_usbhs_host)\.c ') {
                $l = $l.Replace(' -Werror ', ' -Werror -Wno-array-bounds ')
            }
            # - ff.c og ffunicode.c henter ff.h fra deres egen mappe, saa den ikke bliver systemheader.
            if ($l -match '/(ff|ffunicode)\.c ') {
                $l = $l.Replace(' -Werror ', ' -Werror -Wno-attributes ')
            }
        }
        else {
            # -Werror fjernes, fordi BTL ikke bygger med den under v6.00 uden undtagelser (#54).
            $l = $l.Replace(' -Werror ', ' ')
        }
        $mips32 = ($Variant -eq 'B') -and ($l -match '/(interrupts|exceptions|xc32_monitor)\.c ')
        if ($mips32) { $l = $l.Replace(' -O2 ', " $Opt -minterlink-compressed ") }
        else { $l = $l.Replace(' -O2 ', " $Opt -mmicromips -minterlink-compressed ") }
    }
    elseif (($Variant -eq 'A') -and ($l -match '^\t\$\{MP_CC\} \$\(MP_EXTRA_LD_PRE\)')) {
        $l = $l.Replace('${MP_CC} $(MP_EXTRA_LD_PRE)', '${MP_CC} $(MP_EXTRA_LD_PRE) -mmicromips')
    }
    $l
}
$out | Set-Content $mk

Push-Location $x
try {
    & $Make -f nbproject/Makefile-default.mk SUBPROJECTS= .build-conf -j8 *> "$dst\build.log"
    $rc = $LASTEXITCODE
}
finally { Pop-Location }

"make exit: $rc (log: $dst\build.log)"
"advarsler: $((Select-String -Path "$dst\build.log" -Pattern 'warning:').Count)"
Select-String -Path "$dst\build.log" -Pattern ' error|undefined reference|ISA modes' |
    Select-Object -First 15 |
    ForEach-Object { $_.Line.Substring(0, [Math]::Min(300, $_.Line.Length)) }
Get-ChildItem "$x\dist" -Recurse -Filter *.hex -ErrorAction SilentlyContinue |
    ForEach-Object { "hex: $($_.FullName) ($($_.Length) byte)" }
exit $rc
