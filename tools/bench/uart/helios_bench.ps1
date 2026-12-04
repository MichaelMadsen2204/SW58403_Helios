#requires -Version 7
<#
helios_bench.ps1 — bænktest af Helios 2.0 (#18 skridt 6, #51 fund 3): BNK-01, BNK-02 og race-testen.

Ét script ejer begge porte i hele kørslen (HIL-002): helios_rig på Mega2560 (IR, 12V-link,
race-måling) og Helios' UART1 via FTDI (oraklet, HIL-003). Kommando og svar tidsstemples mod ét ur.

Fremdriften vises i browseren på http://localhost:<WebPort>/ (scriptet serverer siden selv), og
kørslen kan startes og stoppes fra siden eller fra terminalen (Enter = start, q = stop).

Tests (hver starter og slutter i deep sleep med linket inaktivt, så de kan vælges enkeltvis):
  SYNC     udgangstilstand: riggen svarer, link inaktivt, IR 124 → [STBY] deep sleep (køres altid)
  BNK-01a  IR 123 tænder, IR 124 slukker
  BNK-01b  IR 12 tænder og slukker
  BNK-01c  12V-linket tænder og slukker
  BNK-01d  fremmed RC5-system vækker, men tænder ikke
  BNK-02a  deep sleep: stille, og vækningen er et deep sleep-reset (reset-linjen)
  BNK-02b  IDLE: manuel sluk med aktivt link, IR vækker uden reset, linket slippes → deep sleep
  RACE     #51 fund 3: Z-forsøg i IDLE, vækketid målt af riggen på RX1 → race.csv

Kriterier (Helios' UART er sandheden):
  - Hvert trin venter på én bestemt linje inden for en timeout. En hændelseslinje ([BOOT], [STBY],
    #0:0x;, [WDT]), der ikke er bestilt, er FEJL.
  - En tabt IR-frame gentages én gang med samme toggle-bit ('r') og tælles som IR-tab (HIL-004).
  - Fra deep sleep vækker den første frame kun (reset), så 'r' sendes altid efter [BOOT] som den
    holdte tast. Det tælles ikke som tab.
  - Ved første FEJL stopper scriptet og rører ikke apparatet, så tilstanden kan undersøges.

Ingen livsprøve i denne skive: AppUartcmd kommer med #19, så $8:00; får intet svar. Stilhed kan
derfor ikke skelnes fra en død FTDI (HIL-005). SYNC-trinnet beviser RX-vejen ved start.

Knappen automatiseres ikke (besluttet 2026-12-04).

Udgangstilstand: Helios har strøm, irSource = front, front-LED'en peger mod frontmodtageren,
link-ledningen fra Mega pin 7 sidder i 12V-indgangen, og Mega RX1 lytter på Helios' TX.

Output: <OutRoot>\helios_bench_<dato_tid>\
  run.log  dut.log  rig.log  results.csv  race.csv  status.json  report.html

Eksempler:
  .\helios_bench.ps1 -Simulate                         # falsk Helios og rig, se siden uden hardware
  .\helios_bench.ps1 -DutPort COM7 -RigPort COM5
  .\helios_bench.ps1 -DutPort COM7 -RigPort COM5 -Tests RACE -RaceTrials 1000
#>
[CmdletBinding()]
param(
    [string]$DutPort,
    [string]$RigPort,
    [int]$DutBaud = 115200,
    [int]$RigBaud = 115200,
    [ValidateSet('BNK-01a', 'BNK-01b', 'BNK-01c', 'BNK-01d', 'BNK-02a', 'BNK-02b', 'RACE')]
    [string[]]$Tests = @('BNK-01a', 'BNK-01b', 'BNK-01c', 'BNK-01d', 'BNK-02a', 'BNK-02b', 'RACE'),
    [int]$RaceTrials = 200,
    [int]$Seed = -1,
    [int]$WebPort = 8765,
    [switch]$NoBrowser,
    [switch]$Simulate,
    [double]$SimSpeed = 0.25,
    [int]$SimIrLossPct = 5,
    [int]$SimRaceFailPct = 0,
    [string]$OutRoot = (Join-Path $PSScriptRoot '..\runs')
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# ---------------------------------------------------------------- konstanter
$T_BOOT_MS        = 3000     # stimulus → [BOOT] (opvågning fra deep sleep er et reset)
$T_RESET_MS       = 1000     # [BOOT] → "[BOOT] reset RCON=…"
$T_ONDONE_MS      = 40000    # [BOOT] eller vaagen → #0:01; (ON7, ca. 25 s)
$T_OFF_MS         = 3000     # sluk → #0:00; (OFF2 = 700 ms)
$T_STBY_MS        = 2000     # #0:00; → [STBY] (OFF3 + OFF4 = 100 ms)
$T_GUARD_MS       = 2000     # vækning uden årsag → tilbage i standby (guard 500 ms)
$T_WAKE_MS        = 2000     # IR eller link i IDLE → [STBY] vaagen
$T_SYNC_MS        = 6000     # SYNC: IR 124 → [STBY] deep sleep, uanset udgangstilstand
$T_RIG_ACK_MS     = 1000     # riggen kvitterer hver kommando med en linje
$T_RIG_Z_MS       = 2500     # Z: ventetid ≤ 20 ms + frame + riggens timeout på 1 s
$RIG_RESET_MS     = 2500     # Mega resettes af DTR, når porten åbnes (HIL-010)
$IR_AFTER_BOOT_MS = 100      # pause efter reset-linjen, før gentagelsen sendes (IR-ISR'en er klar)
$POLL_MS          = 15

$DWELL_ON_MS      = 3000     # tændt, før der slukkes (skaleres i simulering)
$DWELL_STBY_MS    = 3000     # stille i standby efter hver test
$QUIET_DEEP_MS    = 10000    # BNK-02a: ingen falsk opvågning i deep sleep
$QUIET_IDLE_MS    = 10000    # BNK-02b: det blokerede link må ikke tænde

$ON_NOMINAL_MS    = 25000    # [BOOT] → #0:01; (DAYLOG #18 skridt 6). Afvigelse er en advarsel
$ON_TOL_MS        = 5000
$OFF_NOMINAL_MS   = 700      # stimulus → #0:00; (OFF2)
$OFF_TOL_MS       = 500

$DUT_PRODUCT      = 'Helios'
$RCON_DEEP_CAUSE  = 'deep sleep'

$ViewHtml = Join-Path $PSScriptRoot 'helios_bench_view.html'

# ---------------------------------------------------------------- testkatalog
$CATALOG = [ordered]@{
    'SYNC'    = @{
        Title = 'Udgangstilstand: deep sleep, link inaktivt'
        Req   = 'HIL-002, HIL-010'
        Steps = @('Riggen svarer (#READY og link inaktivt)', 'IR 124 → [STBY] deep sleep', 'Stille i standby')
    }
    'BNK-01a' = @{
        Title = 'IR 123 tænder, IR 124 slukker'
        Req   = 'FR-100, FR-105, §5'
        Steps = @('IR 123 vækker fra deep sleep → [BOOT]', 'IR 123 gentaget → #0:01;', 'Tændt uden uventede linjer',
                  'IR 124 → #0:00;', '[STBY] deep sleep', 'Stille i standby')
    }
    'BNK-01b' = @{
        Title = 'IR 12 tænder og slukker'
        Req   = 'FR-100, FR-105, §5'
        Steps = @('IR 12 vækker fra deep sleep → [BOOT]', 'IR 12 gentaget → #0:01;', 'Tændt uden uventede linjer',
                  'IR 12 (ny toggle) → #0:00;', '[STBY] deep sleep', 'Stille i standby')
    }
    'BNK-01c' = @{
        Title = '12V-linket tænder og slukker'
        Req   = 'FR-100, FR-105, §5'
        Steps = @('Link aktivt → [BOOT]', '#0:01;', 'Tændt uden uventede linjer', 'Link inaktivt → #0:00;',
                  '[STBY] deep sleep', 'Stille i standby')
    }
    'BNK-01d' = @{
        Title = 'Fremmed RC5-system tænder ikke'
        Req   = 'FR-700'
        Steps = @('System 0x05 vækker fra deep sleep → [BOOT]', 'Gentaget → [STBY] deep sleep uden tænding',
                  'Stille i standby')
    }
    'BNK-02a' = @{
        Title = 'Deep sleep: stille, og vækningen er et deep sleep-reset'
        Req   = 'FR-120, FR-121, §4.1, §4.12'
        Steps = @('Stille i deep sleep', 'IR 123 → [BOOT] reset … (deep sleep)', 'IR 123 gentaget → #0:01;',
                  'IR 124 → #0:00;', '[STBY] deep sleep', 'Stille i standby')
    }
    'BNK-02b' = @{
        Title = 'IDLE: manuel sluk med aktivt link'
        Req   = 'FR-120, FR-121, #51'
        Steps = @('Link aktivt → [BOOT] og #0:01;', 'IR 124 med aktivt link → #0:00;', '[STBY] idle (link blokeret)',
                  'Stille: det blokerede link tænder ikke', 'IR 123 → [STBY] vaagen uden reset',
                  '#0:01; efter IDLE', 'IR 124 → #0:00; → [STBY] idle', 'Link inaktivt → [STBY] vaagen',
                  '[STBY] deep sleep', 'Stille i standby')
    }
    'RACE'    = @{
        Title = 'Race før wait (#51 fund 3)'
        Req   = '#51, PWR-001'
        Steps = @('Link aktivt → [BOOT] og #0:01;', 'IR 124 → [STBY] idle (link blokeret)', 'Race-forsøg (Z)',
                  'Link inaktivt → [STBY] vaagen → [STBY] deep sleep')
    }
}

# ---------------------------------------------------------------- validering
if (-not $Simulate -and (-not $DutPort -or -not $RigPort)) {
    $names = [System.IO.Ports.SerialPort]::GetPortNames() -join ', '
    Write-Host "Angiv -DutPort (Helios' FTDI) og -RigPort (Mega2560), eller brug -Simulate." -ForegroundColor Yellow
    Write-Host "Porte på denne pc: $names"
    exit 2
}
if (-not (Test-Path $ViewHtml)) { throw "Mangler $ViewHtml" }
if ($RaceTrials -lt 1) { throw 'RaceTrials skal være mindst 1' }
if ($SimSpeed -le 0) { throw 'SimSpeed skal være større end 0' }

if ($Seed -lt 0) { $Seed = Get-Random -Minimum 1 -Maximum ([int]::MaxValue) }
$rng = [Random]::new($Seed)

# ---------------------------------------------------------------- tilstand
$sw = [Diagnostics.Stopwatch]::StartNew()
$script:ev            = [System.Collections.Generic.List[object]]::new()
$script:evIdx         = 0
$script:dutRx         = ''
$script:rigRx         = ''
$script:rigCount      = 0
$script:rigLast       = ''
$script:rigReady      = $false
$script:rigZ          = [System.Collections.Generic.Queue[object]]::new()
$script:cur           = $null
$script:startRequested = $false
$script:stopRequested = $false
$script:http          = $null
$script:httpTask      = $null
$dut = $null
$rig = $null

$runId  = 'helios_bench_' + (Get-Date -Format 'yyyyMMdd_HHmmss')
$OutRoot = [IO.Path]::GetFullPath($OutRoot)
$runDir = Join-Path $OutRoot $runId

$S = [ordered]@{
    run      = [ordered]@{
        id        = $runId
        mode      = $(if ($Simulate) { 'simulering' } else { 'hardware' })
        started   = (Get-Date -Format 'yyyy-MM-dd HH:mm:ss')
        elapsedMs = 0
        seed      = $Seed
        rigSeed   = $null
        dutPort   = $(if ($Simulate) { 'sim' } else { "$DutPort @ $DutBaud" })
        rigPort   = $(if ($Simulate) { 'sim' } else { "$RigPort @ $RigBaud" })
        status    = 'venter på start'
        message   = ''
        outDir    = $runDir
        final     = $false
    }
    current  = [ordered]@{ test = ''; step = ''; what = ''; timeoutMs = 0; sinceMs = 0; waitedMs = 0 }
    tests    = [System.Collections.Generic.List[object]]::new()
    counters = [ordered]@{ irLoss = 0; warnings = 0; dutLines = 0; rigLines = 0 }
    race     = [ordered]@{ planned = $RaceTrials; done = 0; timeouts = 0; minUs = $null; medianUs = $null; maxUs = $null; points = [System.Collections.Generic.List[object]]::new() }
    lines    = [System.Collections.Generic.List[object]]::new()
    warnings = [System.Collections.Generic.List[object]]::new()
}

$selected = @('SYNC') + @($CATALOG.Keys | Where-Object { $_ -ne 'SYNC' -and $Tests -contains $_ })
foreach ($id in $selected) {
    $c = $CATALOG[$id]
    $steps = [System.Collections.Generic.List[object]]::new()
    foreach ($label in $c.Steps) {
        $steps.Add([ordered]@{ label = $label; status = 'venter'; detail = ''; ms = $null; startMs = 0 })
    }
    $S.tests.Add([ordered]@{
        id = $id; title = $c.Title; req = $c.Req; status = 'venter'; detail = ''; durationMs = $null
        startMs = 0; stepIdx = 0; steps = $steps
    })
}

function Now { $sw.ElapsedMilliseconds }
function Ts  { Get-Date -Format 'HH:mm:ss.fff' }
function Scale([long]$ms) { if ($Simulate) { return [long]($ms * $SimSpeed) } return $ms }

function Add-Line([string]$src, [string]$text, [string]$kind = '') {
    $S.lines.Add([ordered]@{ t = (Ts); src = $src; text = $text; kind = $kind })
    while ($S.lines.Count -gt 120) { $S.lines.RemoveAt(0) }
}

function Log([string]$msg, [string]$color = 'Gray') {
    $line = '{0}  {1}' -f (Ts), $msg
    Write-Host $line -ForegroundColor $color
    Add-Content -Path $runLog -Value $line -Encoding utf8
    Add-Line 'PC' $msg $color
}

function Warn([string]$msg) {
    $S.counters.warnings++
    $where = if ($null -ne $script:cur) { $script:cur.id } else { '' }
    $S.warnings.Add([ordered]@{ t = (Ts); test = $where; text = $msg })
    Log "ADVARSEL: $msg" 'Yellow'
}

function Fail([string]$msg) { throw "FEJL|$msg" }

# ---------------------------------------------------------------- web
function Start-Web {
    try {
        $script:http = [System.Net.HttpListener]::new()
        $script:http.Prefixes.Add("http://localhost:$WebPort/")
        $script:http.Start()
        $script:httpTask = $script:http.GetContextAsync()
    }
    catch {
        $script:http = $null
        Warn "Webvisningen kunne ikke starte på port ${WebPort}: $($_.Exception.Message). Prøv -WebPort."
    }
}

function Get-StatusJson {
    $S.run.elapsedMs = Now
    if ($S.current.what) { $S.current.waitedMs = (Now) - $S.current.sinceMs }
    return ($S | ConvertTo-Json -Depth 8 -Compress)
}

function Send-HttpBytes($res, [byte[]]$bytes, [string]$type, [int]$code = 200) {
    $res.StatusCode = $code
    $res.ContentType = $type
    $res.Headers['Cache-Control'] = 'no-store'
    $res.ContentLength64 = $bytes.Length
    $res.OutputStream.Write($bytes, 0, $bytes.Length)
}

function Handle-Http($ctx) {
    $req = $ctx.Request
    $res = $ctx.Response
    try {
        $utf8 = [Text.Encoding]::UTF8
        switch ($req.Url.AbsolutePath) {
            '/'            { Send-HttpBytes $res ([IO.File]::ReadAllBytes($ViewHtml)) 'text/html; charset=utf-8' }
            '/status.json' { Send-HttpBytes $res ($utf8.GetBytes((Get-StatusJson))) 'application/json; charset=utf-8' }
            '/start'       {
                if ($req.HttpMethod -eq 'POST') { $script:startRequested = $true }
                Send-HttpBytes $res ($utf8.GetBytes('ok')) 'text/plain'
            }
            '/stop'        {
                if ($req.HttpMethod -eq 'POST') { $script:stopRequested = $true }
                Send-HttpBytes $res ($utf8.GetBytes('ok')) 'text/plain'
            }
            default        { Send-HttpBytes $res ($utf8.GetBytes('ikke fundet')) 'text/plain' 404 }
        }
    }
    catch { }
    finally { try { $res.Close() } catch { } }
}

function Serve-Web {
    if ($null -eq $script:http) { return }
    while ($script:httpTask.IsCompleted) {
        $ctx = $null
        try { $ctx = $script:httpTask.Result } catch { }
        $script:httpTask = $script:http.GetContextAsync()
        if ($null -ne $ctx) { Handle-Http $ctx }
    }
}

function Stop-Web {
    if ($null -ne $script:http) {
        try { $script:http.Stop(); $script:http.Close() } catch { }
        $script:http = $null
    }
}

# ---------------------------------------------------------------- simulering
# En falsk Helios og en falsk helios_rig med samme linjer og omtrent samme tider som firmwaren
# (app.c, svc_power.h) og skitsen. Kun til at afprøve scriptet og siden uden hardware.
$script:simQ = [System.Collections.Generic.List[object]]::new()
$script:sim  = @{
    State = 'on'; Link = $false; Blocked = $false; AcceptedT = $null; Gen = 0
    RigT = $false; LastSys = 0x10; LastCmd = 12
}

function Sim-At([long]$delayMs, [string]$src, [string]$text, [scriptblock]$act = $null, $arg = $null) {
    $script:simQ.Add(@{ T = (Now) + $delayMs; Src = $src; Text = $text; Act = $act; Arg = $arg })
}

function Sim-Advance {
    $now = Now
    $due = @($script:simQ | Where-Object { $_.T -le $now } | Sort-Object { $_.T })
    foreach ($q in $due) {
        [void]$script:simQ.Remove($q)
        if ($null -ne $q.Act) { & $q.Act $q.Arg }
        elseif ($q.Src -eq 'DUT') { $script:dutRx += $q.Text + "`r`n" }
        else { $script:rigRx += $q.Text + "`r`n" }
    }
}

function Sim-Boot {
    $script:sim.State = 'boot'
    $script:sim.AcceptedT = $null
    $script:sim.Gen++
    $g = $script:sim.Gen
    Sim-At 3 'DUT' "[BOOT] $DUT_PRODUCT 2.0  build Dec  4 2026 10:00:00"
    Sim-At 4 'DUT' '[BOOT] reset RCON=0x00000400 (deep sleep)'
    Sim-At 560 'FN' '' { param($g) if ($script:sim.State -eq 'boot' -and $script:sim.Gen -eq $g) { Sim-Standby } } $g
}

function Sim-Standby {
    if ($script:sim.Link -and $script:sim.Blocked) {
        $script:sim.State = 'idle'
        Sim-At 0 'DUT' '[STBY] idle (link blokeret)'
    }
    else {
        $script:sim.State = 'deep'
        $script:sim.Blocked = $false
        Sim-At 0 'DUT' '[STBY] deep sleep'
    }
}

function Sim-StartOn {
    $script:sim.State = 'starting'
    $script:sim.Gen++
    $g = $script:sim.Gen
    Sim-At ([long](25000 * $SimSpeed)) 'FN' '' {
        param($g)
        if ($script:sim.Gen -eq $g) { $script:sim.State = 'on'; $script:dutRx += "#0:01;`r`n" }
    } $g
}

function Sim-StartOff([bool]$manual) {
    $script:sim.State = 'stopping'
    $script:sim.Blocked = $manual -and $script:sim.Link
    $script:sim.Gen++
    Sim-At 700 'DUT' '#0:00;'
    Sim-At 800 'FN' '' { Sim-Standby }
}

function Sim-Ir([int]$sys, [int]$cmd, [bool]$t, [bool]$noLoss = $false) {
    if (-not $noLoss -and $rng.Next(0, 100) -lt $SimIrLossPct) { return }   # tabt frame: intet sker
    $ok      = ($sys -eq 0x10)
    $powerOn = $ok -and ($cmd -eq 12 -or $cmd -eq 123)
    switch ($script:sim.State) {
        'deep' { Sim-Boot }                                          # første frame vækker kun
        'boot' { if ($powerOn) { $script:sim.State = 'starting'; Sim-StartOn } }
        'idle' {
            $script:sim.State = 'search'
            $script:sim.Gen++
            $g = $script:sim.Gen
            Sim-At ($rng.Next(1, 9)) 'DUT' '[STBY] vaagen'
            if ($powerOn) { Sim-At 20 'FN' '' { Sim-StartOn } }
            else { Sim-At 520 'FN' '' { param($g) if ($script:sim.State -eq 'search' -and $script:sim.Gen -eq $g) { Sim-Standby } } $g }
        }
        'search' { if ($powerOn) { Sim-StartOn } }
        'on' {
            $off = $ok -and ($cmd -eq 124 -or $cmd -eq 12) -and ($t -ne $script:sim.AcceptedT)
            if ($off) { Sim-StartOff $true }
            elseif ($ok -and $t -eq $script:sim.AcceptedT) { return }       # gentagelse: husk intet nyt
        }
        default { }                                                  # starting/stopping: afvist
    }
    if ($ok -and $script:sim.State -ne 'boot' -or $powerOn) { $script:sim.AcceptedT = $t }   # sidst afkodede frame
}

function Sim-Link([bool]$active) {
    $was = $script:sim.Link
    $script:sim.Link = $active
    if ($active -and -not $was) {
        switch ($script:sim.State) {
            'deep' { Sim-Boot; Sim-At 70 'FN' '' { if ($script:sim.State -eq 'boot') { Sim-StartOn } } }
            'boot' { Sim-StartOn }
            default { }
        }
    }
    elseif (-not $active -and $was) {
        $script:sim.Blocked = $false
        switch ($script:sim.State) {
            'on'       { Sim-StartOff $false }
            'starting' { Sim-StartOff $false }
            'idle'     {
                $script:sim.State = 'search'
                Sim-At 2 'DUT' '[STBY] vaagen'
                Sim-At 520 'FN' '' { if ($script:sim.State -eq 'search') { Sim-Standby } }
            }
            default { }
        }
    }
}

function Sim-RigFrame([int]$sys, [int]$cmd, [bool]$newPress, [long]$delayMs = 0) {
    if ($newPress) { $script:sim.RigT = -not $script:sim.RigT }
    $script:sim.LastSys = $sys
    $script:sim.LastCmd = $cmd
    $t = $script:sim.RigT
    $txt = '#TX sys={0:X} cmd={1} T={2} led=F t={3}' -f $sys, $cmd, [int]$t, (Now)
    Sim-At ($delayMs + 27) 'RIG' $txt
    Sim-At ($delayMs + 27) 'FN' '' { param($a) Sim-Ir $a.Sys $a.Cmd $a.T } @{ Sys = $sys; Cmd = $cmd; T = $t }
}

function Sim-RigChar([string]$c) {
    switch -CaseSensitive ($c) {
        '1' { Sim-RigFrame 0x10 12 $true }
        '3' { Sim-RigFrame 0x10 123 $true }
        '4' { Sim-RigFrame 0x10 124 $true }
        'm' { Sim-RigFrame 0x10 21 $true }
        'x' { Sim-RigFrame 0x05 12 $true }
        'r' { Sim-RigFrame $script:sim.LastSys $script:sim.LastCmd $false }
        'L' { Sim-At 1 'RIG' ('#LINK 1 t={0}' -f (Now)); Sim-At 1 'FN' '' { Sim-Link $true } }
        'l' { Sim-At 1 'RIG' ('#LINK 0 t={0}' -f (Now)); Sim-At 1 'FN' '' { Sim-Link $false } }
        'F' { Sim-At 1 'RIG' '#LED F' }
        'B' { Sim-At 1 'RIG' '#LED B' }
        '?' { Sim-At 1 'RIG' 'helios_rig: 1=kmd12 3=kmd123 4=kmd124 m=kmd21 r=gentag ...' }
        'Z' {
            $delayUs = $rng.Next(0, 20000)
            $dMs = [long][math]::Floor($delayUs / 1000)
            $fail = ($rng.Next(0, 100) -lt $SimRaceFailPct)
            $script:sim.RigT = -not $script:sim.RigT
            $t = $script:sim.RigT
            Sim-At ($dMs + 27) 'RIG' ('#TX sys=10 cmd=21 T={0} led=F t={1}' -f [int]$t, (Now))
            if ($fail) {
                Sim-At ($dMs + 1030) 'RIG' "#Z $delayUs TIMEOUT"
            }
            else {
                $latUs = $rng.Next(600, 11000)
                Sim-At ($dMs + 27) 'FN' '' { param($t) Sim-Ir 0x10 21 $t $true } $t   # CN vækker altid
                Sim-At ($dMs + 40) 'RIG' "#Z $delayUs $latUs"
            }
        }
        default { Sim-At 1 'RIG' "#ERR $c" }
    }
}

function Sim-Open {
    $script:sim.State = 'on'                                         # SYNC skal kunne slukke
    Sim-At 300 'RIG' ("#ER??#READY helios_rig seed={0}" -f $rng.Next(1, 999999))
}

# ---------------------------------------------------------------- serielt
function Read-Port($port, [string]$name) {
    try { return $port.ReadExisting() }
    catch { Fail "PORTFEJL ${name}: $($_.Exception.Message) — tag adapteren ud og i igen" }
}

function Classify-Dut([string]$line) {
    if ($line -match '\[BOOT\] reset RCON=0x([0-9A-Fa-f]{8}) \(([^)]*)\)') { return 'RESET' }
    if ($line.Contains("[BOOT] $DUT_PRODUCT "))        { return 'BOOT' }
    if ($line.Contains('[WDT]'))                       { return 'WDT' }
    if ($line.Contains('#0:01;'))                      { return 'ONDONE' }
    if ($line.Contains('#0:00;'))                      { return 'OFF' }
    if ($line.Contains('[STBY] deep sleep'))           { return 'STBY_DEEP' }
    if ($line.Contains('[STBY] idle (link blokeret)')) { return 'STBY_IDLE' }
    if ($line.Contains('[STBY] ingen sleep'))          { return 'STBY_AWAKE' }
    if ($line.Contains('[STBY] vaagen'))               { return 'STBY_WAKE' }
    return 'NOTE'
}

function Pump {
    Serve-Web
    if ($Simulate) { Sim-Advance }
    else {
        $s = Read-Port $dut $DutPort
        if ($s) { $script:dutRx += $s }
        $a = Read-Port $rig $RigPort
        if ($a) { $script:rigRx += $a }
    }

    while (($i = $script:dutRx.IndexOf("`n")) -ge 0) {
        $line = ($script:dutRx.Substring(0, $i).TrimEnd("`r")) -replace '[^\x20-\x7E]', '.'
        $script:dutRx = $script:dutRx.Substring($i + 1)
        if ($line.Trim().Length -eq 0) { continue }
        $wall = Ts
        Add-Content -Path $dutLog -Value ('{0}  {1}' -f $wall, $line) -Encoding utf8
        $kind = Classify-Dut $line
        $S.counters.dutLines++
        Add-Line 'DUT' $line $kind
        $e = [ordered]@{ T = (Now); Kind = $kind; Line = $line; Wall = $wall; Rcon = $null; Cause = $null }
        if ($kind -eq 'RESET' -and $line -match 'RCON=0x([0-9A-Fa-f]{8}) \(([^)]*)\)') {
            $e.Rcon  = '0x' + $Matches[1].ToUpper()
            $e.Cause = $Matches[2]
        }
        if ($kind -eq 'NOTE' -and $line -match '^\s*\[(BOOT|UART|I2C)') { Warn "Helios: $line" }
        $script:ev.Add($e)
    }

    while (($i = $script:rigRx.IndexOf("`n")) -ge 0) {
        $line = ($script:rigRx.Substring(0, $i).TrimEnd("`r")) -replace '[^\x20-\x7E]', '.'
        $script:rigRx = $script:rigRx.Substring($i + 1)
        if ($line.Trim().Length -eq 0) { continue }
        Add-Content -Path $rigLog -Value ('{0}  <- {1}' -f (Ts), $line) -Encoding utf8
        $S.counters.rigLines++
        Add-Line 'RIG' $line
        $script:rigCount++
        $script:rigLast = $line
        if ($line -match '#READY helios_rig seed=(\d+)') {             # uforankret (HIL-010)
            $script:rigReady = $true
            $S.run.rigSeed = [long]$Matches[1]
        }
        elseif ($line -match '#Z (\d+) (\d+|TIMEOUT)') {
            $script:rigZ.Enqueue(@{ DelayUs = [long]$Matches[1]; Lat = $Matches[2]; T = (Now) })
        }
        elseif ($line -match '#ERR') { Warn "Riggen: $line" }
    }

    Check-Key
}

function Check-Key {
    try {
        while ([Console]::KeyAvailable) {
            $k = [Console]::ReadKey($true)
            if ($k.KeyChar -eq 'q') { throw 'STOP|q trykket' }
            if ($k.Key -eq 'Enter') { $script:startRequested = $true }
        }
    }
    catch [System.InvalidOperationException] { }   # input omdirigeret: ingen tastatur-styring
    if ($script:stopRequested) { throw 'STOP|stoppet fra siden' }
}

function Take-Event {
    if ($script:evIdx -lt $script:ev.Count) {
        $e = $script:ev[$script:evIdx]
        $script:evIdx++
        return $e
    }
    return $null
}

function Set-Wait([string]$what, [long]$timeoutMs) {
    $S.current.what = $what
    $S.current.timeoutMs = $timeoutMs
    $S.current.sinceMs = Now
    $S.current.waitedMs = 0
}

function Clear-Wait { $S.current.what = ''; $S.current.timeoutMs = 0; $S.current.waitedMs = 0 }

# Venter på en af hændelserne i $Want. NOTE og $Allow springes over, alt andet er FEJL. $null ved timeout.
function Expect([string[]]$Want, [long]$TimeoutMs, [string]$What, [string[]]$Allow = @()) {
    Set-Wait $What $TimeoutMs
    $end = (Now) + $TimeoutMs
    while ($true) {
        Pump
        while ($null -ne ($e = Take-Event)) {
            if ($Want -contains $e.Kind) { Clear-Wait; return $e }
            if ($e.Kind -eq 'NOTE' -or $Allow -contains $e.Kind) { continue }
            Fail ("uventet linje, mens der ventes på {0}: '{1}' kl. {2}" -f $What, $e.Line, $e.Wall)
        }
        if ((Now) -ge $end) { Clear-Wait; return $null }
        Start-Sleep -Milliseconds $POLL_MS
    }
}

function Must($e, [string]$msg) {
    if ($null -eq $e) { Fail $msg }
    return $e
}

# Ingen hændelseslinjer i $Ms. NOTE-linjer er tilladt (de bliver advarsler).
function Expect-Quiet([long]$Ms, [string]$What) {
    $e = Expect @('__ingen__') $Ms "stilhed ($What)"
    if ($null -ne $e) { Fail "uventet linje under $What" }
}

function Send-Rig([string]$c) {
    $before = $script:rigCount
    if ($Simulate) { Sim-RigChar $c }
    else {
        try { $rig.Write($c) }
        catch { Fail "PORTFEJL ${RigPort}: $($_.Exception.Message)" }
    }
    Add-Content -Path $rigLog -Value ('{0}  -> {1}' -f (Ts), $c) -Encoding utf8
    Add-Line 'PC' "-> riggen: $c" 'cmd'
    $end = (Now) + $T_RIG_ACK_MS
    while ($script:rigCount -le $before) {
        if ((Now) -ge $end) { Fail "Riggen kvitterede ikke for '$c' (port $RigPort)" }
        Pump
        Start-Sleep -Milliseconds 5
    }
    return $script:rigLast
}

function Wait-RigZ([long]$timeoutMs) {
    $end = (Now) + $timeoutMs
    while ($script:rigZ.Count -eq 0) {
        if ((Now) -ge $end) { return $null }
        Pump
        Start-Sleep -Milliseconds 5
    }
    return $script:rigZ.Dequeue()
}

# ---------------------------------------------------------------- trin
function Done([string]$detail = '') {
    $t = $script:cur
    if ($t.stepIdx -ge $t.steps.Count) { throw "scriptfejl: flere Done end trin i $($t.id)" }
    $st = $t.steps[$t.stepIdx]
    $st.status = 'OK'
    $st.detail = $detail
    $st.ms = (Now) - $st.startMs
    $suffix = if ($detail) { "  ($detail)" } else { '' }
    Log ('  OK  {0}{1}' -f $st.label, $suffix) 'Green'
    $t.stepIdx++
    if ($t.stepIdx -lt $t.steps.Count) {
        $n = $t.steps[$t.stepIdx]
        $n.status = 'kører'
        $n.startMs = Now
        $S.current.step = $n.label
    }
}

function Set-StepDetail([string]$detail) { $script:cur.steps[$script:cur.stepIdx].detail = $detail }

function Count-IrLoss([string]$what) {
    $S.counters.irLoss++
    Log "IR-tab: $what — gentager med samme toggle-bit" 'Yellow'
}

function Check-Window([string]$what, [long]$ms, [long]$nominal, [long]$tol) {
    if ([math]::Abs($ms - $nominal) -gt $tol -and -not $Simulate) {
        Warn ("{0} tog {1} ms, forventet {2} ± {3} ms" -f $what, $ms, $nominal, $tol)
    }
}

# Vækker fra deep sleep med et rig-tegn ('1', '3', '4', 'x' eller 'L'). Returnerer BOOT- og RESET-hændelsen.
function Wake-FromDeep([string]$c, [string]$label) {
    [void](Send-Rig $c)
    $b = Expect @('BOOT') $T_BOOT_MS "[BOOT] efter $label"
    if ($null -eq $b -and $c -ne 'L') {
        Count-IrLoss "ingen [BOOT] efter $label"
        [void](Send-Rig 'r')
        $b = Expect @('BOOT') $T_BOOT_MS "[BOOT] efter gentaget $label"
    }
    if ($null -eq $b) {
        Fail "ingen [BOOT] $T_BOOT_MS ms efter $label — vågnede Helios? Tjek IR-LED, link-ledning og FTDI (ingen livsprøve i #18)"
    }
    $r = Must (Expect @('RESET') $T_RESET_MS 'reset-linjen') "[BOOT] uden reset-linjen inden for $T_RESET_MS ms"
    return @{ Boot = $b; Reset = $r }
}

# Efter [BOOT] fra deep sleep: send gentagelsen (holdt tast) og vent på #0:01;. Returnerer ms fra [BOOT].
function Power-OnAfterWake([string]$c, $wake, [string]$label) {
    $bootT = $wake.Boot.T
    if ($c -ne 'L') {
        $pause = (Now) + $IR_AFTER_BOOT_MS
        while ((Now) -lt $pause) { Pump; Start-Sleep -Milliseconds 5 }
        [void](Send-Rig 'r')
    }
    $e = Expect @('ONDONE', 'STBY_DEEP') $T_ONDONE_MS "#0:01; efter $label"
    if ($null -ne $e -and $e.Kind -eq 'STBY_DEEP' -and $c -ne 'L') {
        Count-IrLoss "$label blev ikke afkodet inden for guard'en — Helios gik tilbage i deep sleep"
        $wake = Wake-FromDeep 'r' "gentaget $label"
        $bootT = $wake.Boot.T
        $pause = (Now) + $IR_AFTER_BOOT_MS
        while ((Now) -lt $pause) { Pump; Start-Sleep -Milliseconds 5 }
        [void](Send-Rig 'r')
        $e = Expect @('ONDONE', 'STBY_DEEP') $T_ONDONE_MS "#0:01; efter gentaget $label"
    }
    if ($null -eq $e) { Fail "ingen #0:01; $T_ONDONE_MS ms efter [BOOT] ($label)" }
    if ($e.Kind -eq 'STBY_DEEP') { Fail "$label vækkede Helios, men den tændte ikke ([STBY] deep sleep)" }
    $ms = $e.T - $bootT
    Check-Window "[BOOT] → #0:01; ($label)" $ms $ON_NOMINAL_MS $ON_TOL_MS
    return $ms
}

# Sluk med et rig-tegn. Returnerer ms fra stimulus til #0:00;.
function Power-Off([string]$c, [string]$label) {
    $t0 = Now
    [void](Send-Rig $c)
    $e = Expect @('OFF') $T_OFF_MS "#0:00; efter $label"
    if ($null -eq $e -and $c -ne 'l') {
        Count-IrLoss "ingen #0:00; efter $label"
        $t0 = Now
        [void](Send-Rig 'r')
        $e = Expect @('OFF') $T_OFF_MS "#0:00; efter gentaget $label"
    }
    if ($null -eq $e) { Fail "ingen #0:00; $T_OFF_MS ms efter $label" }
    $ms = $e.T - $t0
    Check-Window "$label → #0:00;" $ms $OFF_NOMINAL_MS $OFF_TOL_MS
    return $ms
}

function Expect-Standby([string]$kind, [string]$label) {
    $e = Must (Expect @($kind) $T_STBY_MS $label) "forventede $label inden for $T_STBY_MS ms"
    return $e
}

function Dwell-Quiet([long]$ms, [string]$what) {
    Expect-Quiet (Scale $ms) $what
    Done ('{0:N1} s' -f ((Scale $ms) / 1000))
}

# ---------------------------------------------------------------- tests
function Test-SYNC {
    $script:evIdx = $script:ev.Count                                 # glem linjer fra før start
    $end = (Now) + $RIG_RESET_MS
    while (-not $script:rigReady -and (Now) -lt $end) { Pump; Start-Sleep -Milliseconds $POLL_MS }
    if (-not $script:rigReady) { Warn 'Riggen sendte ikke #READY (porten var måske allerede åben). Prøver livsprøven.' }
    $ok = $false
    for ($i = 1; $i -le 3 -and -not $ok; $i++) {                     # HIL-010: op til tre forsøg
        try { $ack = Send-Rig 'l'; $ok = $ack.Contains('#LINK 0') }
        catch { if (-not ([string]$_.Exception.Message).StartsWith('FEJL|Riggen kvitterede')) { throw } }
    }
    if (-not $ok) { Fail "Riggen svarer ikke på 'l' (port $RigPort). Tjek port, skitse og baudrate." }
    Done ("seed={0}" -f $S.run.rigSeed)

    # Uanset tilstand ender IR 124 i deep sleep: tændt → sluk, deep sleep → vækning uden årsag.
    $any = @('BOOT', 'RESET', 'OFF', 'ONDONE', 'STBY_WAKE', 'STBY_IDLE', 'STBY_AWAKE')
    [void](Send-Rig '4')
    $e = Expect @('STBY_DEEP') $T_SYNC_MS '[STBY] deep sleep (synk)' $any
    if ($null -eq $e) {
        Log 'Intet [STBY] deep sleep efter IR 124. Sender igen med ny toggle-bit.' 'Yellow'
        [void](Send-Rig '4')
        $e = Expect @('STBY_DEEP') $T_SYNC_MS '[STBY] deep sleep (synk, 2. forsøg)' $any
    }
    if ($null -eq $e) {
        Fail ("intet [STBY] deep sleep efter IR 124 to gange ({0} linjer fra Helios i alt). Tjek strøm, FTDI-RX på {1} og at front-LED'en peger mod frontmodtageren" -f $S.counters.dutLines, $DutPort)
    }
    Done ''
    Dwell-Quiet 2000 'standby efter synk'
}

function Test-IrOnOff([string]$onC, [string]$offC, [string]$name) {
    $w = Wake-FromDeep $onC $name
    Done ('{0} ({1})' -f $w.Reset.Cause, $w.Reset.Rcon)
    $ms = Power-OnAfterWake $onC $w $name
    Done ('#0:01; {0:N1} s efter [BOOT]' -f ($ms / 1000))
    Dwell-Quiet $DWELL_ON_MS 'tændt'
    $off = Power-Off $offC "IR $name"
    Done ("$off ms")
    [void](Expect-Standby 'STBY_DEEP' '[STBY] deep sleep')
    Done ''
    Dwell-Quiet $DWELL_STBY_MS 'standby'
}

function Test-BNK01a { Test-IrOnOff '3' '4' 'IR 123' }
function Test-BNK01b { Test-IrOnOff '1' '1' 'IR 12' }

function Test-BNK01c {
    $w = Wake-FromDeep 'L' 'link aktivt'
    Done ('{0} ({1})' -f $w.Reset.Cause, $w.Reset.Rcon)
    $ms = Power-OnAfterWake 'L' $w 'link'
    Done ('{0:N1} s efter [BOOT]' -f ($ms / 1000))
    Dwell-Quiet $DWELL_ON_MS 'tændt'
    $off = Power-Off 'l' 'link inaktivt'
    Done ("$off ms")
    [void](Expect-Standby 'STBY_DEEP' '[STBY] deep sleep')
    Done ''
    Dwell-Quiet $DWELL_STBY_MS 'standby'
}

function Test-BNK01d {
    $w = Wake-FromDeep 'x' 'fremmed system'
    Done ('{0} ({1})' -f $w.Reset.Cause, $w.Reset.Rcon)
    $pause = (Now) + $IR_AFTER_BOOT_MS
    while ((Now) -lt $pause) { Pump; Start-Sleep -Milliseconds 5 }
    [void](Send-Rig 'r')
    $e = Must (Expect @('STBY_DEEP') $T_GUARD_MS '[STBY] deep sleep efter fremmed system') `
        "Helios gik ikke tilbage i deep sleep inden for $T_GUARD_MS ms efter fremmed system"
    Done ('{0} ms efter [BOOT]' -f ($e.T - $w.Boot.T))
    Dwell-Quiet $DWELL_STBY_MS 'standby'
}

function Test-BNK02a {
    Dwell-Quiet $QUIET_DEEP_MS 'deep sleep'
    $w = Wake-FromDeep '3' 'IR 123'
    if ($w.Reset.Cause -ne $RCON_DEEP_CAUSE) {
        Fail ("reset-årsagen er '{0}' ({1}), forventet '{2}' — tolkningen i svc_system skal tjekkes på BNK-04" -f `
              $w.Reset.Cause, $w.Reset.Rcon, $RCON_DEEP_CAUSE)
    }
    Done ('{0} ({1})' -f $w.Reset.Cause, $w.Reset.Rcon)
    $ms = Power-OnAfterWake '3' $w 'IR 123'
    Done ('{0:N1} s efter [BOOT]' -f ($ms / 1000))
    $off = Power-Off '4' 'IR 124'
    Done ("$off ms")
    [void](Expect-Standby 'STBY_DEEP' '[STBY] deep sleep')
    Done ''
    Dwell-Quiet $DWELL_STBY_MS 'standby'
}

# Link aktivt fra deep sleep, tændt, og manuel sluk med IR 124 → IDLE. Bruges af BNK-02b og RACE.
function Enter-IdleBlocked {
    $w = Wake-FromDeep 'L' 'link aktivt'
    $ms = Power-OnAfterWake 'L' $w 'link'
    Done ('#0:01; {0:N1} s efter [BOOT]' -f ($ms / 1000))
    $off = Power-Off '4' 'IR 124 med aktivt link'
    [void](Expect-Standby 'STBY_IDLE' '[STBY] idle (link blokeret)')
    return $off
}

function Leave-IdleByLink {
    [void](Send-Rig 'l')
    $e = Must (Expect @('STBY_WAKE') $T_WAKE_MS '[STBY] vaagen efter link inaktivt') `
        'linket blev sluppet, men Helios vågnede ikke fra IDLE (INT0 på stigende flanke, AND-gaten?)'
    $d = Must (Expect @('STBY_DEEP') $T_GUARD_MS '[STBY] deep sleep efter link slippes') `
        'Helios gik ikke i deep sleep, efter at linket blev sluppet'
    return ($d.T - $e.T)
}

function Test-BNK02b {
    $off = Enter-IdleBlocked
    Done ("#0:00; $off ms")
    Done ''
    Dwell-Quiet $QUIET_IDLE_MS 'IDLE med blokeret link'

    [void](Send-Rig '3')
    $e = Expect @('STBY_WAKE') $T_WAKE_MS '[STBY] vaagen efter IR 123'
    if ($null -eq $e) {
        Count-IrLoss 'ingen [STBY] vaagen efter IR 123'
        [void](Send-Rig 'r')
        $e = Must (Expect @('STBY_WAKE') $T_WAKE_MS '[STBY] vaagen efter gentaget IR 123') 'IR 123 vækker ikke fra IDLE'
    }
    Done ''
    $on = Expect @('ONDONE', 'STBY_IDLE') $T_ONDONE_MS '#0:01; efter IDLE'
    if ($null -ne $on -and $on.Kind -eq 'STBY_IDLE') {
        Count-IrLoss 'IR 123 vækkede, men blev ikke afkodet'
        [void](Send-Rig 'r')
        [void](Must (Expect @('STBY_WAKE') $T_WAKE_MS '[STBY] vaagen (gentaget)') 'IR 123 vækker ikke fra IDLE')
        $on = Expect @('ONDONE', 'STBY_IDLE') $T_ONDONE_MS '#0:01; efter IDLE (gentaget)'
    }
    if ($null -eq $on) { Fail "ingen #0:01; $T_ONDONE_MS ms efter vækning fra IDLE" }
    if ($on.Kind -eq 'STBY_IDLE') { Fail 'IR 123 vækkede fra IDLE, men Helios tændte ikke' }
    Done ('{0:N1} s efter vaagen' -f (($on.T - $e.T) / 1000))

    $off = Power-Off '4' 'IR 124 med aktivt link'
    [void](Expect-Standby 'STBY_IDLE' '[STBY] idle (link blokeret)')
    Done ("#0:00; $off ms")
    $ms = Leave-IdleByLink
    Done ''
    Done ("$ms ms efter vaagen")
    Dwell-Quiet $DWELL_STBY_MS 'standby'
}

function Update-RaceStats {
    $lats = @($S.race.points | Where-Object { $null -ne $_.latUs } | ForEach-Object { [long]$_.latUs } | Sort-Object)
    if ($lats.Count -gt 0) {
        $S.race.minUs = $lats[0]
        $S.race.maxUs = $lats[-1]
        $S.race.medianUs = $lats[[int][math]::Floor(($lats.Count - 1) / 2)]
    }
}

function Test-RACE {
    [void](Enter-IdleBlocked)
    Done ''
    for ($n = 1; $n -le $RaceTrials; $n++) {
        Set-StepDetail ("{0}/{1}" -f ($n - 1), $RaceTrials)
        [void](Send-Rig 'Z')
        $w = Expect @('STBY_WAKE') $T_RIG_Z_MS "[STBY] vaagen (forsøg $n)"
        $z = Wait-RigZ $T_RIG_Z_MS
        $delay = if ($null -ne $z) { $z.DelayUs } else { $null }
        $lat   = if ($null -ne $z -and $z.Lat -ne 'TIMEOUT') { [long]$z.Lat } else { $null }
        $res   = if ($null -ne $w -and $null -ne $lat) { 'OK' } else { 'FEJL' }
        $S.race.points.Add([ordered]@{ n = $n; delayUs = $delay; latUs = $lat; result = $res })
        $S.race.done = $n
        Add-Content -Path $raceCsv -Value ('{0};{1};{2};{3};{4}' -f $n, (Ts), $delay, $(if ($null -ne $lat) { $lat } else { 'TIMEOUT' }), $res) -Encoding utf8
        Update-RaceStats
        if ($res -ne 'OK') {
            $S.race.timeouts++
            $why = if ($null -eq $z) { 'riggen svarede ikke med #Z' }
                   elseif ($null -eq $lat) { "riggen så ingen [STBY] vaagen inden for 1 s (ventetid $delay µs)" }
                   else { 'scriptet så ingen [STBY] vaagen' }
            Fail "race-forsøg $n tabte vækningen: $why — apparatet efterlades i IDLE"
        }
        [void](Must (Expect @('STBY_IDLE') $T_GUARD_MS "[STBY] idle efter forsøg $n") `
            "Helios gik ikke tilbage i IDLE efter race-forsøg $n")
    }
    Done ("{0} forsøg, latens {1}–{2} µs, median {3} µs" -f $RaceTrials, $S.race.minUs, $S.race.maxUs, $S.race.medianUs)
    [void](Leave-IdleByLink)
    Done ''
}

$TEST_FN = @{
    'SYNC' = 'Test-SYNC'; 'BNK-01a' = 'Test-BNK01a'; 'BNK-01b' = 'Test-BNK01b'; 'BNK-01c' = 'Test-BNK01c'
    'BNK-01d' = 'Test-BNK01d'; 'BNK-02a' = 'Test-BNK02a'; 'BNK-02b' = 'Test-BNK02b'; 'RACE' = 'Test-RACE'
}

function Run-Test($t) {
    $script:cur = $t
    $t.status = 'kører'
    $t.startMs = Now
    $t.stepIdx = 0
    $t.steps[0].status = 'kører'
    $t.steps[0].startMs = Now
    $S.current.test = '{0}  {1}' -f $t.id, $t.title
    $S.current.step = $t.steps[0].label
    Log ("=== {0}  {1} ===" -f $t.id, $t.title) 'Cyan'
    $irBefore = $S.counters.irLoss
    & $TEST_FN[$t.id]
    $t.durationMs = (Now) - $t.startMs
    $t.status = 'OK'
    $lost = $S.counters.irLoss - $irBefore
    $t.detail = if ($lost -gt 0) { "$lost IR-tab (gentaget)" } else { '' }
    Write-Result $t
    $script:cur = $null
}

function Write-Result($t) {
    $dur = if ($null -ne $t.durationMs) { [math]::Round($t.durationMs / 1000, 1) } else { '' }
    $vals = @($t.id, $t.title, $t.status, $dur, $t.detail) | ForEach-Object { ([string]$_) -replace ';', ',' }
    Add-Content -Path $resCsv -Value ($vals -join ';') -Encoding utf8
}

function Write-Report {
    try {
        $json = Get-StatusJson
        [IO.File]::WriteAllText((Join-Path $runDir 'status.json'), $json, [Text.UTF8Encoding]::new($false))
        $html = [IO.File]::ReadAllText($ViewHtml)
        $inject = "<script>window.BENCH_SNAPSHOT = $($json -replace '</', '<\/');</script>"
        $html = $html.Replace('<!--SNAPSHOT-->', $inject)
        [IO.File]::WriteAllText((Join-Path $runDir 'report.html'), $html, [Text.UTF8Encoding]::new($false))
    }
    catch { Write-Host "Rapporten kunne ikke skrives: $($_.Exception.Message)" -ForegroundColor Red }
}

# ---------------------------------------------------------------- start
New-Item -ItemType Directory -Path $runDir -Force | Out-Null
$runLog  = Join-Path $runDir 'run.log'
$dutLog  = Join-Path $runDir 'dut.log'
$rigLog  = Join-Path $runDir 'rig.log'
$resCsv  = Join-Path $runDir 'results.csv'
$raceCsv = Join-Path $runDir 'race.csv'
Add-Content -Path $resCsv  -Value 'test;titel;resultat;varighed_s;note' -Encoding utf8
Add-Content -Path $raceCsv -Value 'nr;tid;ventetid_us;latens_us;resultat' -Encoding utf8

Add-Type -Namespace HeliosBench -Name Power -MemberDefinition `
    '[System.Runtime.InteropServices.DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint esFlags);'
$ES_CONTINUOUS      = [uint32]'0x80000000'
$ES_SYSTEM_REQUIRED = [uint32]'0x00000001'

$url = "http://localhost:$WebPort/"
Start-Web
Log ("helios_bench  {0}  seed={1}  tests: {2}  race-forsøg: {3}" -f $S.run.mode, $Seed, ($selected -join ' '), $RaceTrials) 'White'
if ($null -ne $script:http) {
    Log "Fremdrift i browseren: $url" 'White'
    if (-not $NoBrowser) { try { Start-Process $url } catch { } }
}
Log "Logge: $runDir"
Warn 'Ingen livsprøve i denne skive ($8:00; kommer med #19): stilhed kan ikke skelnes fra en død FTDI (HIL-005).'

try {
    [void][HeliosBench.Power]::SetThreadExecutionState($ES_CONTINUOUS -bor $ES_SYSTEM_REQUIRED)

    if ($Simulate) { Sim-Open }
    else {
        $dut = [System.IO.Ports.SerialPort]::new($DutPort, $DutBaud)
        $dut.Open()
        $rig = [System.IO.Ports.SerialPort]::new($RigPort, $RigBaud)
        $rig.DtrEnable = $true
        $rig.Open()
        Log "Porte åbne (Helios $DutPort @ $DutBaud, rig $RigPort @ $RigBaud). Mega'en resetter."
    }

    Write-Host ''
    Write-Host 'Tjek før start:' -ForegroundColor Yellow
    Write-Host '  - Helios har strøm, irSource = front'
    Write-Host "  - front-LED'en peger mod frontmodtageren, bag-LED'en er skærmet"
    Write-Host '  - link-ledningen fra Mega pin 7 sidder i 12V-indgangen'
    Write-Host "  - Mega RX1 (pin 19) og GND sidder på Helios' TX, TX1 er fri"
    Write-Host '  - ingen anden proces har portene åbne'
    Write-Host "Enter (eller Start på siden) starter, 'q' stopper når som helst." -ForegroundColor Yellow
    $S.run.status = 'venter på start'
    while (-not $script:startRequested) { Pump; Start-Sleep -Milliseconds 50 }

    $S.run.status = 'kører'
    foreach ($t in $S.tests) { Run-Test $t }
    $S.run.status = 'BESTÅET'
    $S.run.message = 'Alle valgte tests bestod.'
}
catch {
    $msg = [string]$_.Exception.Message
    if ($msg.StartsWith('FEJL|')) {
        $S.run.status = 'FEJL'
        $text = $msg.Substring(5)
        $S.run.message = $text
        Log "*** FEJL: $text" 'Red'
        Log '*** Apparatet er efterladt urørt. Undersøg det nu.' 'Red'
        try { for ($i = 0; $i -lt 3; $i++) { [Console]::Beep(1200, 250); Start-Sleep -Milliseconds 120 } } catch { }
    }
    elseif ($msg.StartsWith('STOP|')) {
        $S.run.status = 'STOPPET'
        $S.run.message = $msg.Substring(5)
        Log "Stoppet: $($msg.Substring(5))" 'Yellow'
    }
    else {
        $S.run.status = 'SCRIPTFEJL'
        $S.run.message = $msg
        Log "Scriptfejl: $msg  ($($_.InvocationInfo.PositionMessage))" 'Red'
    }
    if ($null -ne $script:cur) {
        $t = $script:cur
        $t.status = if ($S.run.status -eq 'STOPPET') { 'stoppet' } else { 'FEJL' }
        $t.detail = $S.run.message
        $t.durationMs = (Now) - $t.startMs
        if ($t.stepIdx -lt $t.steps.Count) {
            $t.steps[$t.stepIdx].status = $t.status
            $t.steps[$t.stepIdx].detail = $S.run.message
        }
        Write-Result $t
    }
}
finally {
    if ($null -ne $rig -and $rig.IsOpen) { $rig.Close() }    # lukning rører ikke pin 7
    if ($null -ne $dut -and $dut.IsOpen) { $dut.Close() }
    [void][HeliosBench.Power]::SetThreadExecutionState($ES_CONTINUOUS)
    foreach ($t in $S.tests) {
        if ($t.status -eq 'venter') { $t.status = 'ikke kørt' }
        foreach ($st in $t.steps) { if ($st.status -eq 'venter' -or $st.status -eq 'kører') { $st.status = 'ikke kørt' } }
    }
    Clear-Wait
    $S.current.test = ''
    $S.current.step = ''
    $S.run.final = $true

    $ok = @($S.tests | Where-Object { $_.status -eq 'OK' }).Count
    Log ('Resultat: {0}   tests OK: {1}/{2}   IR-tab (gentaget): {3}   advarsler: {4}   seed: {5}' -f `
         $S.run.status, $ok, $S.tests.Count, $S.counters.irLoss, $S.counters.warnings, $Seed) 'White'
    if ($S.race.done -gt 0) {
        Log ('Race: {0} forsøg, {1} tabt, latens min {2} / median {3} / max {4} µs' -f `
             $S.race.done, $S.race.timeouts, $S.race.minUs, $S.race.medianUs, $S.race.maxUs) 'White'
    }
    Write-Report
    Log "Rapport: $(Join-Path $runDir 'report.html')" 'White'

    if ($null -ne $script:http) {
        Write-Host 'Siden viser slutresultatet. Tryk Enter for at lukke den.' -ForegroundColor Yellow
        $script:startRequested = $false
        $script:stopRequested = $false
        try {
            while (-not $script:startRequested -and -not $script:stopRequested) {
                Serve-Web
                try {
                    while ([Console]::KeyAvailable) {
                        $k = [Console]::ReadKey($true)
                        if ($k.Key -eq 'Enter' -or $k.KeyChar -eq 'q') { $script:startRequested = $true }
                    }
                }
                catch [System.InvalidOperationException] { $script:startRequested = $true }
                Start-Sleep -Milliseconds 50
            }
        }
        finally { Stop-Web }
    }
}

switch ($S.run.status) {
    'BESTÅET' { exit 0 }
    'FEJL'    { exit 1 }
    default   { exit 3 }
}
