#requires -Version 7
<#
helios_natlog.ps1 — passiv natlog af Helios 1.0's UART1 (#59 del 1: natslukning under langtidstest).

Scriptet sender intet til apparatet. Det læser UART1 via FTDI, sætter pc-tid på hver linje og
skriver en hændelsesliste, så et sluk i løbet af natten kan henføres til én af de fem slukveje.

Apparatet skal køre et debug-byg af 1.0 (ENABLE_DEBUG_PRINTS = 1 i App/src/app.h). Uden debug-
linjerne ses kun #0:00; (slukket) og #0:01; (tændt), og årsagen kan ikke skelnes.

Sådan læses resultatet (events.csv og oversigten ved stop):
  SLUK  knap / IR / 12V-link   årsagslinjen kom lige før #0:00;
  SLUK  efter reset            boot-linjer lige før #0:00; (et reset under drift ender i standby)
  SLUK  ingen årsagslinje      venstre forsyning ved udelukkelse (checkForLeftPSFallOut skriver
                               intet), medmindre testbygget har fået sin egen linje (-LeftPsPattern)
  BOOT                         MCU'en er startet forfra (reset eller opvågning fra deep sleep)

Forbehold:
  - Stilhed kan ikke skelnes fra en død FTDI (HIL-005). Scriptet skriver et hjerteslag i run.log,
    så det kan ses, at pc'en var vågen, og advarer, hvis apparatet aldrig har sendt noget.
  - Pc'en holdes vågen, mens scriptet kører. Lukkes låget, eller genstarter Windows Update pc'en,
    stopper loggen. Hjerteslaget viser hvornår.
  - Debug-bygget ændrer timingen i hovedløkken en smule. Nævn det sammen med resultatet.

Output: <OutRoot>\helios_natlog_<dato_tid>\
  dut.log     hver linje fra apparatet med pc-tid
  events.csv  tid;type;årsag;linje
  run.log     scriptets egne linjer: start, hjerteslag, portfejl, stop

Eksempler:
  .\helios_natlog.ps1                      # viser portene på pc'en
  .\helios_natlog.ps1 -Port COM7
  .\helios_natlog.ps1 -Port COM7 -LeftPsPattern 'LEFT PS'
  .\helios_natlog.ps1 -Replay .\raa.txt    # afprøv tolkningen mod en gemt rå log, uden hardware

Stop med q eller Ctrl+C.
#>
[CmdletBinding()]
param(
    [string]$Port,
    [int]$Baud = 115200,                       # U1BRG = 162 med BRGH = 1 (plib_uart1.c:100)
    [string]$LeftPsPattern = '',               # egen linje i testbygget for venstre forsyning (regex)
    [int]$HeartbeatMin = 10,
    [string]$Replay = '',                      # afspil en rå tekstfil i stedet for porten (afprøvning)
    [string]$OutRoot = (Join-Path $PSScriptRoot '..\runs')
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch { }

# ---------------------------------------------------------------- konstanter
$POLL_MS          = 20
$PARTIAL_FLUSH_MS = 500      # en linje uden linjeskift skrives alligevel efter denne pause
$CAUSE_WINDOW_MS  = 5000     # årsagslinje → #0:00; (OFF-sekvensen blokerer ca. 0,8 s)
$REOPEN_MS        = 2000     # pause mellem forsøg, når porten er faldet ud

# Linjer fra 1.0's debug-byg. Rækkefølgen betyder noget: første match vinder.
$CAUSES = @(
    @{ Name = 'knap';     Rx = 'Power off by button' }                 # On_Off_Control.c:296
    @{ Name = 'IR';       Rx = 'IR: POWER OFF|key = On Off' }          # IR_control.c:126, :136
    @{ Name = '12V-link'; Rx = '12V falling' }                         # On_Off_Control.c:219
    @{ Name = 'reset';    Rx = 'app intialized|FIRST APP_Tasks tick|WAKEUP SOURCE' }
)
$RX_OFF     = '#0:00;'
$RX_ON      = '#0:01;'
$RX_BOOT    = 'app intialized'                                         # app.c:148 (stavet sådan i 1.0)
$RX_NOTABLE = 'AC Check found left missing|leftPowerMissingScreen|wrongAcVoltageScreen|noise timeout|IR poll timeout|UTIDIG INDBLANDING'

# ---------------------------------------------------------------- validering
if (-not $Port -and -not $Replay) {
    $names = [System.IO.Ports.SerialPort]::GetPortNames() -join ', '
    Write-Host "Angiv -Port (Helios' FTDI på UART1)." -ForegroundColor Yellow
    Write-Host "Porte på denne pc: $names"
    exit 2
}

# ---------------------------------------------------------------- filer
$OutRoot = [IO.Path]::GetFullPath($OutRoot)          # .NET bruger procesens cwd (PS-005)
$runDir  = Join-Path $OutRoot ('helios_natlog_{0:yyyy-MM-dd_HHmmss}' -f (Get-Date))
New-Item -ItemType Directory -Force -Path $runDir | Out-Null
$dutLog  = Join-Path $runDir 'dut.log'
$evtCsv  = Join-Path $runDir 'events.csv'
$runLog  = Join-Path $runDir 'run.log'
Set-Content -Path $evtCsv -Value 'tid;type;aarsag;linje' -Encoding utf8

function Ts { (Get-Date).ToString('yyyy-MM-dd HH:mm:ss.fff') }

function Log([string]$msg, [string]$color = 'Gray') {
    $line = '{0}  {1}' -f (Ts), $msg
    Write-Host $line -ForegroundColor $color
    Add-Content -Path $runLog -Value $line -Encoding utf8
}

$events = [System.Collections.Generic.List[object]]::new()
function Add-Event([string]$type, [string]$cause, [string]$line) {
    $t = Ts
    $events.Add([pscustomobject]@{ Tid = $t; Type = $type; Aarsag = $cause; Linje = $line })
    Add-Content -Path $evtCsv -Value ('{0};{1};{2};{3}' -f $t, $type, $cause, ($line -replace ';', ',')) -Encoding utf8
    $color = if ($type -eq 'SLUK') { 'Red' } elseif ($type -eq 'BOOT') { 'Yellow' } else { 'Cyan' }
    Log ("{0,-5} {1}  | {2}" -f $type, $cause, $line) $color
}

# ---------------------------------------------------------------- hold pc'en vågen
$keepAwake = $false
try {
    Add-Type -Namespace Natlog -Name Power -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("kernel32.dll")]
public static extern uint SetThreadExecutionState(uint esFlags);
'@
    # ES_CONTINUOUS | ES_SYSTEM_REQUIRED: ingen automatisk dvale, skærmen må gerne slukke
    [void][Natlog.Power]::SetThreadExecutionState([uint32]2147483649L)
    $keepAwake = $true
}
catch {
    Write-Host "ADVARSEL: kunne ikke forhindre dvale ($($_.Exception.Message)). Slå dvale fra i Windows i nat." -ForegroundColor Yellow
}

# ---------------------------------------------------------------- serielt
function Open-Dut {
    $p = [System.IO.Ports.SerialPort]::new($Port, $Baud, 'None', 8, 'One')
    $p.Encoding    = [Text.Encoding]::Latin1          # 1.0's tekster er ikke UTF-8
    $p.ReadTimeout = 100
    $p.DtrEnable   = $false
    $p.RtsEnable   = $false
    $p.Open()
    return $p
}

# ---------------------------------------------------------------- tolkning
$lastCause     = ''
$lastCauseAt   = [datetime]::MinValue
$lastCauseLine = ''
$dutLines      = 0
$isOn          = $null        # ukendt, indtil første #0:0x;

function Handle-Line([string]$raw) {
    $line = ($raw.TrimEnd("`r")) -replace '[^\x20-\x7E\xA0-\xFF]', '.'
    if ($line.Trim().Length -eq 0) { return }
    Add-Content -Path $dutLog -Value ('{0}  {1}' -f (Ts), $line) -Encoding utf8
    $script:dutLines++

    if ($LeftPsPattern -and $line -match $LeftPsPattern) {
        $script:lastCause = 'venstre forsyning'; $script:lastCauseAt = Get-Date; $script:lastCauseLine = $line
    }
    else {
        foreach ($c in $CAUSES) {
            if ($line -match $c.Rx) {
                # En tidligere, mere specifik årsag må ikke overskrives af boot-linjer i samme vindue.
                $fresh = ((Get-Date) - $script:lastCauseAt).TotalMilliseconds -le $CAUSE_WINDOW_MS
                $keep  = ($c.Name -eq 'reset') -and $fresh -and $script:lastCause -and ($script:lastCause -ne 'reset')
                if (-not $keep) {
                    $script:lastCause = $c.Name; $script:lastCauseAt = Get-Date; $script:lastCauseLine = $line
                }
                break
            }
        }
    }

    if ($line -match $RX_BOOT) {
        $state = if ($script:isOn -eq $true) { 'mens apparatet var tændt' } else { 'fra standby' }
        Add-Event 'BOOT' $state $line
    }
    elseif ($line -match $RX_OFF) {
        $age = ((Get-Date) - $script:lastCauseAt).TotalMilliseconds
        if ($script:lastCause -and $age -le $CAUSE_WINDOW_MS) {
            $cause = if ($script:lastCause -eq 'reset') { 'efter reset' } else { $script:lastCause }
            $detail = $script:lastCauseLine
        }
        else {
            $cause  = if ($LeftPsPattern) { 'ingen årsagslinje' } else { 'ingen årsagslinje (venstre forsyning ved udelukkelse)' }
            $detail = $line
        }
        # Et sluk fra standby er den normale vej tilbage i sleep efter en vækning uden årsag.
        if ($script:isOn -eq $false) { Add-Event 'STBY' 'tilbage i standby uden at have været tændt' $line }
        else                         { Add-Event 'SLUK' $cause $detail }
        $script:isOn = $false
        $script:lastCause = ''
    }
    elseif ($line -match $RX_ON) {
        Add-Event 'TÆNDT' '' $line
        $script:isOn = $true
    }
    elseif ($line -match $RX_NOTABLE) {
        Add-Event 'INFO' '' $line
    }
}

# ---------------------------------------------------------------- hovedløkke
if ($Replay) {
    # Afprøvning af tolkningen uden hardware. Tiderne er afspilningens, ikke apparatets.
    Log "Afspiller $Replay (ingen port), output i $runDir" 'Green'
    foreach ($l in (Get-Content -LiteralPath $Replay -Encoding Latin1)) { Handle-Line $l }
    $offs = @($events | Where-Object { $_.Type -eq 'SLUK' })
    Log ("Afspilning slut: {0} linjer, {1} sluk fra tændt tilstand." -f $dutLines, $offs.Count)
    exit 0
}

Log "Natlog startet: $Port @ $Baud, output i $runDir" 'Green'
Log ("Dvale forhindret: {0}. Stop med q eller Ctrl+C." -f $(if ($keepAwake) { 'ja' } else { 'NEJ' }))
if (-not $LeftPsPattern) {
    Log 'Venstre forsyning har ingen egen linje i 1.0. Et sluk uden årsagslinje henføres dertil ved udelukkelse.'
}

$dut        = $null
$rx         = ''
$lastRxAt   = Get-Date
$nextBeat   = (Get-Date).AddMinutes($HeartbeatMin)
$portWasBad = $false
$canReadKey = $true
$stop       = $false

try {
    while (-not $stop) {
        if (-not $dut) {
            try {
                $dut = Open-Dut
                Log "Port $Port åbnet" 'Green'
                $portWasBad = $false
            }
            catch {
                if (-not $portWasBad) { Log "PORTFEJL ${Port}: $($_.Exception.Message) — prøver igen hvert $($REOPEN_MS / 1000). sekund" 'Red' }
                $portWasBad = $true
                Start-Sleep -Milliseconds $REOPEN_MS
            }
        }

        if ($dut) {
            try {
                $chunk = $dut.ReadExisting()
                if ($chunk.Length -gt 0) { $rx += $chunk; $lastRxAt = Get-Date }
            }
            catch {
                Log "PORTFEJL ${Port}: $($_.Exception.Message) — der kan mangle linjer herfra" 'Red'
                try { $dut.Dispose() } catch { }
                $dut = $null
                $portWasBad = $true
            }
        }

        while (($i = $rx.IndexOf("`n")) -ge 0) {
            $one = $rx.Substring(0, $i)
            $rx  = $rx.Substring($i + 1)
            Handle-Line $one
        }
        if ($rx.Length -gt 0 -and ((Get-Date) - $lastRxAt).TotalMilliseconds -ge $PARTIAL_FLUSH_MS) {
            Handle-Line $rx
            $rx = ''
        }

        if ((Get-Date) -ge $nextBeat) {
            $state = if ($null -eq $isOn) { 'ukendt' } elseif ($isOn) { 'tændt' } else { 'slukket' }
            $note  = if ($dutLines -eq 0) { ' — INTET modtaget endnu: tjek FTDI, baud og at det er debug-bygget' } else { '' }
            Log ("hjerteslag: {0} linjer fra apparatet, tilstand {1}, {2} hændelser{3}" -f $dutLines, $state, $events.Count, $note)
            $nextBeat = (Get-Date).AddMinutes($HeartbeatMin)
        }

        if ($canReadKey) {
            try {
                while ([Console]::KeyAvailable) {
                    if ([Console]::ReadKey($true).KeyChar -eq 'q') { $stop = $true }
                }
            }
            catch { $canReadKey = $false }      # ingen konsol (omdirigeret input): kun Ctrl+C
        }

        Start-Sleep -Milliseconds $POLL_MS
    }
}
finally {
    if ($rx.Length -gt 0) { Handle-Line $rx }
    if ($dut) { try { $dut.Dispose() } catch { } }
    if ($keepAwake) { [void][Natlog.Power]::SetThreadExecutionState([uint32]2147483648L) }   # ES_CONTINUOUS

    Log "Natlog stoppet. $dutLines linjer fra apparatet." 'Green'
    $offs = @($events | Where-Object { $_.Type -eq 'SLUK' })
    $boots = @($events | Where-Object { $_.Type -eq 'BOOT' })
    Log ("Oversigt: {0} sluk fra tændt tilstand, {1} boot." -f $offs.Count, $boots.Count)
    foreach ($e in $offs)  { Log ("  SLUK {0}  {1}" -f $e.Tid, $e.Aarsag) }
    foreach ($e in $boots) { Log ("  BOOT {0}  {1}" -f $e.Tid, $e.Aarsag) }
    if ($dutLines -eq 0) {
        Log 'ADVARSEL: intet modtaget fra apparatet. Kørslen beviser ingenting (HIL-005).' 'Yellow'
    }
    Log "Filer: $runDir"
}
