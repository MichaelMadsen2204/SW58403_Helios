# PRD — Helios SW58403 firmware 2.0

> Version 1.0 — klar til implementering (#1)
> Mål: en ny firmware med **funktionel paritet** med Helios FW 1.0 (tag `v1.0`, `271ed26`)
> på **uændret hardware**, med **Auto Standby** som eneste nye funktion.
>
> Normative referencer:
> - **[LEGACY]** `App/src/` på tag `v1.0` — adfærdsreference og orakel
> - **[D333]** `PRD_D333_REBUILD.md` i D333-repoet, læst på `origin/main` @ `fe1787d` — skabelon
>   for arkitektur og krav (stien til checkout'et er forskellig på de to maskiner)
> - **[CONV]** Firmware Conventions — Gryphon Audio Embedded Projects (som i D333)
> - **[KNOW]** `claude-setup/knowledge/` — fælles erfaringer (ID'er som `MCC-006`)
>
> Nøgleord: **SKAL** = ufravigeligt krav. **BØR** = krav medmindre afvigelse begrundes.
> **KAN** = valgfrit. Krav er nummererede (`FR-xxx`, `NFR-xxx`, `TIM-xx`), og det samme er
> tests (`TST-xx`) og bænktests (`BNK-xx`). Hvor et område
> svarer til D333, genbruges D333's nummer, så de to PRD'er kan krydsrefereres.
>
> Evidens for legacy-adfærd: **kode læst** `fil:linje` mod `v1.0`, medmindre andet står.
> Intet i dette dokument er set på hardware, før det er markeret **bænkbevist**.

---

## 1. Formål og scope

Helios er en forforstærker med touchdisplay (480×272), IR-fjernbetjening, analog
relæ-volumenkontrol med level match, et valgfrit phono-modul og et valgfrit DAC-modul.

FW 1.0 er i marken og virker. Men hardware-adgang, policy og UI er vævet sammen i moduler som
`On_Off_Control.c` og `screen_Action.c`. Der udføres arbejde i interrupt-kontekst (§3.2), og
der ventes blokerende i power-, input- og DAC-forløbene (§5). `appData.state` skrives fra en ISR
og 26 andre steder (§9.59), og genereret kode er rettet i hånden (MCC-001). Dette PRD beskriver
en genopbygning:

- **Samme hardware, samme funktionalitet, samme brugeroplevelse.** Afvigelser fra 1.0 er
  bevidste og står i §9. Adfærd, der bevares, selv om den kan ligne en fejl, står i §10.
- **Ny arkitektur** efter [CONV] §1 med lag, services, state machines, fejlpropagering og
  host-tests (§3, §7).
- Hardware-parametre fra 1.0 (registerværdier, relætabeller, tider) overtages 1:1, medmindre
  §9 siger andet.

Beslutningerne i #1 (2026-11-26 og 2026-11-27):

- 2.0 er en ny arkitektur, der bevarer 1.0's adfærd. 1.0 er spec og orakel.
- **Auto Standby** er den eneste nye funktion og følger [D333] FR-107, FR-815 og FR-816 1:1.
- 2.0 ligger i mappen `App2/` ved siden af `App/` med eget MPLAB-projekt og `tests/`. `App/`
  (1.0) forbliver byggbar (beslutning 2026-11-27, §11.1).
- **Genbrug af D333 (beslutning 2026-11-27):** Helios og D333 kan sammenlignes på mange
  områder. Findes der en løsning i D333, som er implementeret og testet, bruger Helios 2.0
  den. Kilden er D333's rebuild af U3 (`D:/MPLAB/d333/SW_U3_REBUILD`, samme MCU). Gennemgangen
  af 1.0 skal derfor især finde de Helios-specifikke forskelle i hardware og adfærd.
  - **Kildens version (beslutning 2026-11-27):** D333 læses fra `origin/main` efter
    `git fetch` (`git show origin/main:<fil>`), ikke fra det lokale checkout, som kan være
    bagud. Område 1–5 er læst fra et checkout af 2026-10-28, som var 312 commits bagud for
    `origin/main` (2026-11-17). Deres D333-referencer (FR-, TIM- og §9-numre samt bænkstatus)
    er tjekket mod `origin/main` (`fe1787d`) 2026-11-27. Ingen numre er flyttet. NACK-reglen i
    §9.19 og bænkstatus i §8 er rettet.
  - **Ved konflikt** genbruges D333's kode og mekanisme, mens parametre, som brugeren kan
    mærke (tider, niveauer, tekster, skærmforløb), følger Helios 1.0. Eksempel: D333 dæmper
    efter 10 s, men Helios beholder 8 s (TIM-17).
  - En afvigelse, der ikke kan klares med en parameter, lægges frem for Michael og noteres
    i §9 eller §10.
  - Kun en løsning, der er bænkbevist eller i drift på D333, tæller som testet. Hvad der
    genbruges fra D333, og med hvilken status, står i §8.
- **Uden for scope:** bootloaderen (BTL 1.0 genbruges uændret, se §4.13; BTL 2.0 er #2),
  hardwareændringer og ny funktionalitet ud over paritet og Auto Standby.

---

## 2. Hardware-platform (fastlagt, må ikke ændres)

Kilde: MCC-tilstanden i `App/SW58403.X` og den genererede kode i `App/src/config/default` på
`v1.0` (kode læst), medmindre andet står. Intet er tjekket i diagrammet, medmindre Michael har
bekræftet det.

| Element | Beskrivelse |
|---|---|
| Produkt | Forforstærker. [D333] er en integreret forstærker (Michael 2026-11-27). |
| MCU | PIC32MZ2064DAR176, MPLAB Harmony 3, Legato GUI 480×272 (PDA TM4301B). CPU 150 MHz, PBCLK2–5 75 MHz (`definitions.h`, `core.yml`) |
| Toolchain | XC32 4.60, MPLAB X v6.25, DFP `PIC32MZ-DA_DFP` 1.5.231 |
| Display | Parallel RGB via GLCD (`GLCD_DEN` RJ7). Backlight-PWM på OC9 (`BACKLIGHT` RD0) med TMR2 som tidsbase: 1:1 af 75 MHz, `PR2` = 7499, dvs. 10 kHz (`plib_tmr2.c:77`, `plib_ocmp9.c:61-64`). `GLCD_DISP_ON_STBY` RH10 |
| **I²C1 — touch** | 50 kHz (`i2c1.yml`). Touch-controller på `0x41` (`drv_touch_controller.c:46`), interrupt på `DRV_TOUCH_PIN_INT` RC3, reset på `DRV_TOUCH_PIN_RESET` RH6 |
| **I²C2 — kontrolbus** | 100 kHz (`i2c2.yml`). U26 PCAL6524 på `0x23` (§4.6), EEPROM 24LC04B på `0x50`/`0x51` (§4.11). DAC-modulet: expander PCAL6524 på `0x20`, AK4118 (DIR) på `0x10`, ES9039 på `0x48` (`app.h:162-164`) |
| **I²C3 — volumenbus** | 400 kHz (`i2c3.yml`). U16 på `0x22` (venstre) og U20 på `0x23` (højre) (§4.3) |
| UART1 | 115200 8N1 (`U1BRG` = 162 med BRGH af 75 MHz, `plib_uart1.c:94-100`). Testinterface og debug (§4.12) |
| USB | USBHS host, MSD (§4.14). VBUS er altid tændt og går gennem en MICROSMD050F (Michael 2026-11-27) |
| `USB_VBUS_ANA` RE4 | Den halve VBUS-spænding efter PTC'en (FR-1304). I 1.0 er pinnen **digital** (`ANSELECLR = 0x112U`, `plib_gpio.c:91`), og projektet har ingen ADC. 2.0 SKAL tilføje ADCHS i MCC og sætte RE4 analog |
| `IO_EXP_INT` RC2 | Aktiv lav, intern pull-up. Polles i `APP_STATE_IDLE` og udløser `checkStatus()` (`app.c:273`, §4.6). Drives af U26's INT-udgang (Michael 2026-11-30). U26's interruptmaske slår kun P1_2 til (`INTMASK1` = 0xFB, `MB_IOexp_U26_Control.c:163`), så linjen går kun lav på DAC-modulets interrupt (`!DAC_MUTE/LOCK/MQA_INT`). Ændringer i modul-detektionen (P1_0, P1_1) giver ingen INT |
| `ACTIVATE_BOOTLOADER` RA5 | Papirclips-knap, aktiv lav, intern pull-up (`CNPUASET = 0x20U`, `plib_gpio.c:70`). CN-interrupt (§4.13) |
| Interrupts | INT0 (on/off, se nedenfor), CN på port A (RA5), C, H (RH3 IR) og J (RJ15 knap), CORE_TIMER, TMR2, I2C1–3, USB, USB_DMA og GLCD. Alle har prioritet 1, subprioritet 0 (`plib_evic.c:60-75`). Callbacks registreres i `On_Off_Control.c:559-583` |
| Ubrugte pins i 1.0 | `SN_CHANGE` RB5 (kun en udkommenteret linje, `On_Off_Control.c:548`), `WAKE_UP` RH14 og `BSP_MAXTOUCH_CHG` RE1 er konfigureret i MCC, men bruges ikke af appen. Ifølge Michael (2026-11-30) udgår `SN_CHANGE` og bruges ikke i 2.0. `WAKE_UP` sidder på samme net som INT0, dvs. AND-gatens udgang, så 2.0 kan læse vækkesignalets niveau på pinnen, fx for at se, om 12V-linket holder linjen lav. `BSP_MAXTOUCH_CHG` er ikke forbundet |
| Forsyning i standby | MCU'en er forsynet i standby og ligger i deep sleep eller IDLE (§4.1). Forskel fra [D333], hvor U3 mister forsyningen. |
| INT0 | Udgang af en AND-gate med indgange fra on/off-knap, IR og 12V-link (bekræftet af Michael 2026-11-27). Vækker fra deep sleep på faldende flanke (`INT0EP` = 0, `plib_evic.c:57`). Når 12V-linket er aktivt, holdes udgangen lav, og der kommer ingen flanke (`On_Off_Control.c:1153`). Indgangenes polaritet er udledt af koden og ikke tjekket i diagrammet. |
| GPIO ind (power) | `ON_OFF_BUTTON` RJ15 (CN, høj = trykket), `LINK_12V` RB4 (aktiv lav), `IR_RC5` RH3 (CN; kommentaren i `On_Off_Control.c:1162` siger fejlagtigt RH11), `AC_RESULT` RE8 (1 = `VoltageLow`, 0 = `VoltageHigh`), `AC_RESET` RC4 (høj = venstre forsyning til stede), `ACTIVATE_BOOTLOADER` (CN) (`plib_gpio.h`, `ac_check.h:39-49`) |
| GPIO ud (IR) | `IR_SOURCE` RH11 vælger IR-modtager: 1 = front, 0 = bag (`plib_gpio.h:190-197`, `app.h:154-155`) |
| GPIO ud (power) | `DPS_RELAY_ON_OFF` RG8, `SOFT_START_ON_OFF` RG7, `SP_RELAY` RB2 (sat = `VoltageLow`), `ONSTBY_LED`, `GAD_LOGO`, `GLCD_DISP_ON_STBY`, `DRV_TOUCH_PIN_RESET` (`plib_gpio.h`, `ac_check.c:84-87`) |

---

## 3. Arkitekturkrav

### 3.1 Lagdeling (jf. [CONV] §1)

**Kilde (beslutning 2026-11-27):** Modulerne i [D333] `SW_U3_REBUILD/firmware/src` på
`origin/main` (`fe1787d`, læst 2026-11-27). [D333]'s egen §3.1-tabel bruges ikke, for den er bagud
for koden. Modulopdelingen er vejledende. Forskelle fra [D333] står i klammer.

| Lag | Indhold i Helios 2.0 (vejledende modulopdeling) |
|---|---|
| **GUI** | Én fil pr. skærm (`gui_<skærm>.c`, skærmkataloget i §4.10) og `gui_bridge.c`. Laget læser tilstand fra Application Layer og kalder aldrig services eller drivere. `touch_bridge.c` er appens `SYS_INP`-lytter (NFR-015) |
| **Application** | `app_core` (runtime-flow, AC-check, watchdog, bootloader-aktivering FR-1100), `app_audio_ctrl` (policy for mute, volumen og input, lock-gate), `app_health` (fejlfiltrering og SYSTEM ERROR, FR-830), `app_display` (backlight-politik), `app_standby` (Auto Standby, FR-815, FR-816), `app_settings` (indstillinger fra GUI'en), `app_ir` og `app_commands` (IR-dispatch og kommando-mapping), `app_testcmd` og `app_uartcmd` (UART-testinterface, §4.12), `app_usbcmd` (USB-servicestick, §4.14) |
| **Configuration** | `cfg_product` (Helios' konstanter, tabeller og FW-streng) [ingen produktvarianter som D333/G40], `cfg_settings` (RAM-kopi af brugerindstillingerne) |
| **Service** | `svc_power` (on/off-sekvenser), `svc_volume` (relæ-volumen med make-before-break), `svc_input`, `svc_mute`, `svc_dac` (DAC-modulet), `svc_iostatus` [D333 `svc_ampstatus` uden effekttrinnets fejlbit FR-500/501: poll af `drv_mbexp` på `IO_EXP_INT`, hjerteslag (E13) samt DAC-status og modul-detektion via `drv_dacexp`], `svc_system` (AC-variant), `svc_backlight`, `svc_settings` (EEPROM-layout), `svc_usb` [også VBUS-overvågning, FR-1304] |
| **Hardware** | `drv_i2c2`, `drv_i2c3`, `drv_mbexp` [mainboardets PCAL6524 på 0x23, U26 i Helios' diagram; rollen hedder `drv_u21` i D333], `drv_dacexp` [DAC-modulets PCAL6524 på 0x20; `drv_u26` i D333], `drv_es9039`, `drv_ak4118`, `drv_volctl` [to expandere, U16 og U20], `drv_eeprom`, `drv_ir_rc5`, `drv_backlight`, `drv_uart1`, `drv_uart_test`, `drv_dbglog`, `drv_usbmsd`, `drv_ddr` (DDR2-genkalibrering efter start af USB-PHY'en, USBH-010), `drv_ddr_memtest` (§9.50), `drv_btlversion`, `drv_sysio` (system-GPIO'er og reset-årsag), `drv_time` (`NowMs()`, NFR-014), [ny: `drv_adc` til `USB_VBUS_ANA` RE4, FR-1304] |

- **Udgår** [Helios har dem ikke]: `app_fan`, `svc_fan` og `drv_u13` (blæser), effekttrinnets fejlbit
  i `svc_ampstatus` og `drv_u21` (erstattes af `drv_mbexp`).
- **`app_error` udgår** (beslutning 2026-12-02, #14.1). [D333]'s version handler kun om
  effekttrinnet. Helios har ingen temperatur- eller DC/HF-skærm, og I²C-fejl vises som koder på
  SYSTEM ERROR-skærmen (FR-830), som i [D333].
- **Navne (§11.5, beslutning 2026-11-27):** Expanderdriverne hedder efter funktion, så navnene ikke
  kan forveksles på tværs af produkter. Hver fil nævner komponentnummeret i diagrammet i sin
  kommentar.

- **NFR-001:** Lagreglerne i [CONV] §1 SKAL overholdes. Harmony-typer bruges ikke over Hardware
  Layer, og Legato kaldes ikke uden for GUI Layer.
- **NFR-002:** Services kender ikke hinanden. Al sekvensering på tværs (fx mute → skift → unmute)
  ligger i Application Layer (`app_audio_ctrl`), som [D333] NFR-002.
- **NFR-003:** Hver I²C-bus har præcis én skriver-kontekst. På I2C2 og I2C3 er det main-loopet. ISR'er
  rører aldrig I²C. [I2C1 ejes af Harmonys touch-driver og bruges ikke af appen.]
- **NFR-004:** "Latest wins": En ny request om input eller volumen erstatter en ventende. Der bygges
  ikke en kø af forældede requests op.
- **NFR-005:** Failsafe: Kan en audio-sekvens ikke fuldføres (I²C-fejl eller timeout), SKAL systemet
  ende muted og rapportere fejlen opad. Det må aldrig ende unmuted i en udefineret tilstand.

### 3.2 Eksekveringsmodel

**Legacy (kode læst):**

- Bare-metal superloop: `main()` kalder `SYS_Initialize`, derefter `initAmp()` og så
  `SYS_Tasks()` i en uendelig løkke (`main.c:42-54`).
- `SYS_Tasks()` i den genererede `tasks.c` er rettet i hånden (MCC-001):
  - `DRV_GLCD_Update()` køres kun, når `powerOnFlg || startupFlg || acErrorFlg` (`tasks.c:82-83`).
  - USB-host, USBHS-driver og `APP_USB_CMD_Tasks()` køres kun, når `!powerOnFlg`, dvs. i
    standby (`tasks.c:93-104`).
  - Rækkefølgen er `SYS_FS` → GLCD → touch → Legato → (USB) → `SYS_INP` → `APP_Tasks`.
- `APP_Tasks()` (`app.c:155-288`) kører hvert tik først en fast række services:
  `ServiceIr` → `onOffSekvens` → `showAcError`. Er `wakeUpFlg` sat, returneres der her
  (`app.c:166-167`). Ellers følger `PollPowerInputs_12V_ForOff` → `checkForLeftPSFallOut` →
  `screenSwap` → `saveDisp` → `irToggleMute` → `InputMute_Service` → `handleUIRequests`.
- Derefter en `switch` på `appData.state`, hvor tilstanden i praksis er "hvilken skærm er
  aktiv" (`APP_ACTION_SCREEN_TASKS`, `APP_SIMPLEVIEW_SCREEN_TASKS`, …; `app.h:241-256`).
  Tilstanden sættes 22 steder i 10 filer, og `APP_STATE_IDLE` bruges også som menu-tilstand
  (`app.c:116`).
- UART-kommandoer (`uartCtrl`) behandles kun i `APP_STATE_IDLE` og på action- og
  simple-view-skærmen efter opstart (`app.c:192`, `:214`, `:280`).
- Amp-status (U26-INT) polles i `APP_STATE_IDLE` uden for opstart (`app.c:273-278`) og via
  `checkStatus()` i seks skærmtilstande (`app.c:191`, `:211`, `:223`, `:230`, `:237`, `:244`).
  Detaljer i §4.6.
- UI-skift sker delvist via en request-mekanisme (`appData.reqUiAction`, `handleUIRequests`,
  `app.c:73-142`), men ikke konsekvent (se interrupt-kontekst nedenfor).

**Legacy: arbejde i interrupt-kontekst (kode læst).** Alle ISR'er kører på IPL1
(`interrupts.c:93-168`). `SYS_TIME`-callbacks kaldes fra core-timer-ISR'en
(`sys_time.c:474`, via `SYS_TIME_PLIBCallback`). Følgende kører derfor i ISR:

| Handler | Hvad den gør | Kilde |
|---|---|---|
| INT0 `onOffButtonEventHandler` | Kalder `wakeUp()`, som kan polle IR i op til 500 ms (`IR_POLL_WINDOW_MS`) og vente 2×20 ms med `CORETIMER_DelayMs` | `On_Off_Control.c:303-315`, `:696-784` |
| CN `APP_PIN_Handler` (on/off-knap) | `CORETIMER_DelayMs(20)` som debounce, kalder `wakeUp()` eller starter OFF-sekvensen | `On_Off_Control.c:257-301` |
| CN `activateBootloaderEventHandler` | Skriver `appData.state = APP_ACTIVATE_BOOTLOADER` direkte | `On_Off_Control.c:235-239` |
| `actionViewTimeOut_Callback` | Kalder `legato_showScreen()` | `screen_Action.c:326-334` |
| `autoDispTimeOut_Callback` | Sætter backlight og kalder Legato-widgets | `screen_Action.c:336-` |
| `remoteViewDispDelay_Callback` | Kalder `SYS_TIME_TimerDestroy` | `IR_control.c:99-113` |
| `VolRepeat_Callback`, `VolInitialDelay_Callback` | Ændrer `curLvl` og registrerer nye timere; selve I²C-skrivningen sker i main-loopet, i skærmens opdateringsfunktion (`updateActionScreen`, `screen_Action.c:1394-1404`, og `updateSimpleViewScreen`, `Screen_SimpleView.c:22-26`), når `curLvl` er ændret | `screen_Action.c:197-273` |

Øvrige callbacks sætter kun flag (`IR_control.c:66-77`, `ac_check.c:42-50`,
`On_Off_Control.c:1261-1265`, `Level_Control.c:15-18`, `eeProm_Functions.c:71-81`).

**Krav til 2.0:**

- **NFR-010:** Bare-metal superloop som legacy. Al applikationslogik kører som tick-baserede
  state machines fra main-loopet. ISR'er og `SYS_TIME`-callbacks sætter kun flag eller
  tidsstempler ([CONV] §3–4). De kalder aldrig Legato, I²C, backlight, `printf`, delays eller
  `SYS_TIME`-API'er, og de skriver aldrig til en tilstandsvariabel, som main-loopet også
  skriver. Undtagelse: IR-ISR'en sampler en hel RC5-frame (§9.20). Den skriver kun
  driverens egen kode-buffer.
- **NFR-011:** Ingen blokerende delays i normal drift. Ventetider er state-machine-tilstande
  med sammenligning af tidsstempler. Undtagelser markeres `// CONVENTION-EXCEPTION:` og står
  her. Område 2: sleep-kaldet og UART-drænet før sleep (§4.1) samt AC-målingen (≈800 µs,
  FR-108, §9.4; beslutning 2026-12-02, #13.2). Område 4: DAC-init i ON5
  (FR-400). Område 5: IR-bit-sampling i CN-ISR'en (§9.20), som [D333].
- **NFR-012:** Alle I²C-transaktioner har eksplicit timeout og returnerer en statuskode
  (I2C-001/005; legacy: #3).
- **NFR-013:** Watchdog er DMT, tændt fra software med BTL 1.0's config
  (`FDMTEN=OFF`, `DMTCNT=DMT31`, `DMTINTV=WIN_127_128`; WDT-001/002). Detaljer følger
  [D333] NFR-013. Følgerne af sleep i standby står i §4.1. Legacy: WDT og DMT er slået fra
  (`initialization.c:87,90`).
- **NFR-014:** Én fælles tidskilde `NowMs()` baseret på `SYS_TIME_Counter64Get()` eller
  tællerdifferencer (MCC-006). Legacy har flere `millis()`-varianter, der wrapper (#3).
- **NFR-015:** Ingen egen logik i genereret kode (MCC-001). Det, legacy har lagt i `tasks.c`
  (GLCD- og USB-gating efter power-tilstand), flyttes til Application Layer.
  - **Touch-hooks:** `le_gen_harmony.c` er urørt. Touch-hændelser til appen (fx volumen-repeat)
    går via en egen `SYS_INP`-lytter, som [D333] `touch_bridge.c` registrerer med
    `SYS_INP_AddListener` fra `APP_Initialize()`. `SYS_INP_MAX_LISTENERS` er 2, og Legato
    bruger den ene, så en tredje lytter kræver, at konstanten hæves via MCC.
  - **Eneste undtagelse:** Touch-genopretningen i `drv_touch_controller.c`
    `DRV_TOUCH_STATE_ERROR` som [D333] #60 og #103. Den skal genindsættes efter hver
    regenerering, der rører touch-driveren, efter en fast procedure ([D333]
    `README_REBUILD.md`). Diffen tjekkes efter hver regenerering (MCC-001). Se §9.29.
- **NFR-016:** Applikationstilstand og aktiv skærm er adskilte begreber. Power-tilstand,
  menu/normal drift og aktiv skærm modelleres hver for sig, og kun GUI Layer kender
  skærm-ID'er.
- **NFR-017:** Kildefiler er UTF-8. Legacy-filerne er Windows-1252 (fx `app.c`), så æ, ø og
  å i kommentarer bliver ødelagt ved kopiering.

### 3.3 Legato widget-sikkerhed

- **NFR-020:** [CONV] §10 (Legato) er ufravigelig: intet widget tilgås, medmindre dets skærm
  er current, og kun fra main-loopet. Legacy-guarden i `app.c:187`
  (`if (!legato_getCurrentScreen() == screenID_actionScreen)`) er død kode: `!x` giver 0
  eller 1, og `screenID_actionScreen` er 2 (`le_gen_init.h:42`), så betingelsen er aldrig sand.
  - **Skærmtjekket ligger i GUI-funktionen selv**, ikke hos kalderen, og et widget skrives kun,
    når værdien ændres.
  - **Legacy (område 6):** `updateSimpleViewScreen` skriver mute-krydset i hvert tik uden eget
    skærmtjek (`Screen_SimpleView.c:28-31`). Det er sikkert, fordi kalderen gater
    (`app.c:205`), men kontrakten er skrøbelig.
- **NFR-021:** Den kapacitet, der gives til `leFixedString_Constructor`, afledes altid af
  bufferen (`sizeof(buf) / sizeof(buf[0])`) og skrives aldrig som et tal.
  - **Legacy:** Kapaciteten er 16, men bufferne har kun 9 elementer
    (`Screen_Input_Level_Match.c:13-18`, `:203-233`) og 8 elementer
    (`Screen_Volume_Settings.c:23-24`, `:146`, `:162`).
  - Der sker intet overløb i praksis, for den længste tekst er "+8 dB". Men den grænse,
    som Legato håndhæver, er forkert.
  - **Område 6:** Samme fejl i `Screen_SimpleView.c` med 8 elementer (`:10`/`:91`) og 9
    elementer (`:12`/`:160`), i `Screen_Qwerty_Keypad.c` med 9 elementer (`:29-30`/`:272-273`) og
    i `legatoCharBuffer` med 8 elementer (`ui_globals.c:24`, brugt i `screen_Action.c:758` og
    `Screen_SimpleView.c:101`). Kapaciteten er 16 alle steder.
    - `setFromCStr` klipper længden til kapaciteten og skriver ingen terminator
      (`legato_fixedstring.c:193-205`). Et inputnavn er højst 8 tegn (`inpNames[12][9]`), og
      display-modeteksterne er højst 8 tegn ("AUTO OFF", `ui_globals.c:54-59`), så der sker
      intet overløb. Det eneste overløb kommer via
      format-fejlen i §9.28.
    - Inputnavne, Fs og FW (16 mod 16) og SN (8 mod 6) er i orden.
- **GUI-002 (fonte til dynamisk tekst):** En font, der bruges til en dynamisk tekst, har et
  tegninterval i Composer, som dækker alt, hvad kilden kan give. Kildens tegnsæt og fontens
  intervaller står ved siden af hinanden i koden eller i testen.
  - **Legacy (kode læst):** Fontindekset er læst fra `stringTable_data`
    (`le_gen_stringtable.c`) og tegnområderne fra `le_gen_fonts.c`. Tastaturet er
    Windows-1252 (Å = 0xC5, Æ = 0xC6, Ø = 0xD8) med ASCII-symboler
    (`Screen_Qwerty_Keypad.c:31-36`).

    | Tekst | Font | Tegnområder |
    |---|---|---|
    | Inputnavne: action (`Inp1–11Name`), level match, tastaturets redigeringsfelt | `Avenir18` | 0x20–0x7E, 0xC5–0xD8 |
    | Inputnavn på simple view | `Avenir64` | 0x20–0x7E, 0xC5–0xD8 |
    | Display-mode, start- og maksniveau, PCM-filter | `avenir48` | 0x20, 0x23–0x5A |

  - Alle kilder er dækket. `avenir48` mangler Æ, Ø, Å og `! ' ^ _ ~`, men viser kun store
    bogstaver, cifre og `%`.
  - **Inputnavnenes tegnsæt er tastaturets** (beslutning 2026-12-02, #10): A–Z, 0–9, mellemrum,
    `. + ! ' # % & / ( ) = ? ~ < > $ ; : , - _ ^` samt Å, Æ og Ø (`Screen_Qwerty_Keypad.c:32-37`).
    - Tegnsættet står i én tabel i `cfg/`, som både tastaturet og valideringen bruger. `svc`
      afhænger ikke af `gui`.
    - Et navn valideres ved load mod tabellen. Et ugyldigt navn bliver til defaultnavnet.
      Valideringen fanger korrupt EEPROM (0xFF, afbrudt skrivning), ikke tastaturet. Fyldbyten
      efter et kort navn accepteres stadig.
    - Fontene til inputnavne skal have alle tastaturets tegn (#21).
- **GUI-001 (vedvarende valg-indikation, beslutning 2026-11-27):** Alle vælgerknapper bruger
  én teknik, som [D333]. Knappen er ikke toggleable. Valget vises ved at skifte released-image
  (valgt eller ikke valgt) ud fra modellens værdi, og det valgte valg i en eksklusiv vælger er
  disabled. Visningen kalder aldrig `setPressed`, så synkronisering ved `OnShow` eller ved
  ændring udefra kører ingen handler (§9.39).
  - Det gælder også AV 3/4, som kan vælges samtidig. Handleren vender bittet i modellen, og
    knappen tegnes ud fra modellen.
  - **Legacy (kode læst):** GUI-001-fejlen findes ikke i 1.0, men der er to teknikker:
    - **A, toggleable med `setPressed`, og den valgte knap er disabled:** IR-kilde, green bias,
      pickup, DSD LP-filter, digital gain og simple view. Handleren rører ikke sin egen knap
      (fx `Screen_IR_Source_Setup.c:13-28`, `Screen_Pickup_Selection.c:33-48`). Legato sætter
      TOGGLED ved touch-up (`legato_widget_button.c:573-587`), og disable forhindrer, at knappen
      trykkes op igen. Men `setPressed(TRUE)` kalder `pressedEvent`, og `setPressed(FALSE)` kalder
      `releasedEvent` (`legato_widget_button.c:197-228`). Derfor kører `OnShow` handlerne.
      Digital og AV har en vagt (`Screen_Digital_Setup.c:103`, `Screen_AV_Setup.c:88`), mens IR,
      green bias og pickup ikke har. IR kalder fx `IR_SOURCE_Set()` ved hver visning
      (`Screen_IR_Source_Setup.c:37-50`).
    - **B, released-image skiftes, og den valgte knap er disabled:** display-mode
      (`Screen_Display_Setup.c:161-204`), level match og inputvalg på action
      (`screen_Action.c:387-471`). Action-knapperne er dog toggleable i Composer med
      `smallSelected2` som pressed-image (`le_gen_screen_actionScreen.c:205-208`).
    - AV 3/4 er toggleable med `OnReleased`-handlere (`Screen_AV_Setup.c:20-63`).
  - Om en disabled knap tegnes anderledes end en enabled, er ikke undersøgt.

---

## 4. Funktionelle krav

Rækkefølgen for gennemgangen af legacy-koden. Alle områder er gennemgået.

| Område | Afsnit | Legacy-filer | Status |
|---|---|---|---|
| 1 | §3.2 Eksekveringsmodel | `main.c`, `app.c`, `app.h`, `tasks.c` | Gennemgået 2026-11-27 |
| 2 | §4.1 Power | `On_Off_Control.c`, `ac_check.c`, `voltageSetting.c`, `ui_voltage_Error.c` | Gennemgået 2026-11-27 |
| 3 | §4.2–4.3 Input, level, level match | `Level_Control.c`, `Screen_Input_Level_Match.c`, `Screen_Volume_Settings.c` | Gennemgået 2026-11-27 |
| 4 | §4.6 DAC og U26 | `Dac_Control.c`, `MB_IOexp_U26_Control.c`, `Screen_Digital_Setup.c` | Gennemgået 2026-11-27 |
| 5 | §4.9 IR | `IR_control.c`, `Screen_IR_Source_Setup.c` | Gennemgået 2026-11-27 |
| 6 | §4.10 GUI | `screen_Action.c` og øvrige `Screen_*.c` | Gennemgået 2026-11-27 |
| 7 | §4.11 Persistens | `eeProm_Functions.c` | Gennemgået 2026-11-27 |
| 8 | §4.12 UART-testinterface | `uart_control.c` | Gennemgået 2026-11-27 |
| 9 | §4.14 Servicestick | `app_usb_cmd.c` | Gennemgået 2026-11-27 |
| – | §4.13 Bootloader-kontrakt | `On_Off_Control.c`, `user.h`, `app_mz.ld`, `postbuild.cmd`, `BTL/src` | Gennemgået 2026-11-27 |

### 4.1 Power-styring

_Område 2._ Auto Standby (FR-107) beskrives her, jf. #1.

**Legacy: standby-model (kode læst).** Hovedforskellen fra [D333]: MCU'en har forsyning i
standby.

- **Normal sluk:** MCU'en går i deep sleep og vækkes af INT0 (`On_Off_Control.c:1172-1182`).
- **Manuel sluk (knap eller IR), mens 12V-linket er aktivt:** MCU'en går i IDLE med CN-wake
  på knap og IR, fordi INT0 ikke giver en flanke (`:1152-1171`). IDLE beholder RAM, så
  blokeringen af 12V-linket (`pwrPolicy.link_blocked`) overlever. Efter opvågning fortsætter
  koden efter `POWER_LowPowerModeEnter` (`:1184-1189`).
- **Opvågning fra deep sleep er et reset.** Hele boot-stien køres, og `initAmp()` afgør,
  hvad der skal ske (`:588-630`):
  1. 12V-linket er aktivt (to samples med 50 ms imellem): ON.
  2. Vækkekilden er ikke `DSINT0` (fx første nettilslutning), og tilstanden er ikke
     `APP_LEFT_AC_ERROR`: OFF-sekvensen og sleep (`:600-607`). `wakeUp()` kaldes dog én gang før (`:630`), så det er et øjebliksbillede:
     knappen og 12V-linket tjekkes med 20 ms debounce, og IR polles kun, hvis IR-linjen er lav
     i netop det øjeblik. Noise-guarden når ikke at virke.
  3. Ellers kaldes `wakeUp()`, som leder efter en gyldig årsag: IR-kode `KeyOnOff`
     (poll i 500 ms), knap (20 ms debounce) eller 12V-link (20 ms debounce, kun hvis det
     ikke er blokeret). En noise-guard sender enheden tilbage i sleep, hvis der ikke er
     fundet en årsag inden for 500 ms (`:696-784`).
- **Følger for genbrug af [D333]:**
  - D333 har ingen sleep-kode, så standby-mekanismen er Helios-specifik.
  - D333's reboot-loft (NFR-013) passer, fordi den persistente RAM heller ikke overlever
    deep sleep. Hver tænding går gennem boot-stien, som på D333.
  - Reset-årsagen ved en normal tænding er deep-sleep-opvågning og ikke POR.
  - DMT tæller ikke i IDLE og deep sleep, fordi der ikke hentes instruktioner.

**Legacy: ON-sekvens (kode læst).** Tilstandsmaskine `onOffSekvens` (`:1194-1253`), hvor
ventetiderne er one-shot `SYS_TIME`-callbacks (`:848-855`):

| Trin | Handling | Venter derefter | Kilde |
|---|---|---|---|
| AC-check | Logo tændt. Forventet spænding fra EEPROM; HIGH, hvis feltet ikke er sat. Ved match sættes `SP_RELAY`, ON/STBY-LED tændes, og sekvensen fortsætter. Ved mismatch, se AC-kontrol nedenfor. | — | `:1198-1241`, `ac_check.c:72-124` |
| ON1 | Green bias fra, `DPS_RELAY_ON_OFF` til, backlight-PWM, touch ud af reset, display til, `startupFlg = 1`, logo blinker hvert 250 ms | 500 ms | `:857-906` |
| ON2 | `Legato_Initialize()` | 500 ms | `:908-915` |
| ON3 | Backlight fades ind, `SOFT_START_ON_OFF` til | 1500 ms | `:917-926` |
| ON4 | EEPROM-værdier (defaults, hvis `curInp > 11`), inputnavne, `curLvl = startLvl`, IR-interrupt til, `powerOnFlg = 1`, init af U20/U16/U26, green bias efter niveau, USB-tændingstæller, boot-tæller i EEPROM | 3000 ms | `:928-970` |
| ON5 | `errorCheckFlg = 1`, amp-status, moduldetektion via U26, DAC-konfiguration, inputvalidering | 18 000 ms, eller 23 000 ms med phono-modul og `curInp == 6` | `:972-1055` |
| ON6 | Backlight fades ud til 0 | 1000 ms | `:1057-1066` |
| ON7 | Simple view (med dim-timer) eller action-skærm, logoet stopper med at blinke og lyser fast, `startupFlg = 0`, `outputMuteOff()`, `setInput()`, `#0:01;` på UART | 500 ms | `:1068-1095` |
| ON8 | `setDisplayIntensity()` | — | `:1096-1100` |

Fra AC-check til ON7 tager det ca. 25 s, og 30 s med phono. `powerOnFlg` sættes allerede i
ON4, mens `startupFlg` stadig er sat.

**Legacy: OFF-sekvens (kode læst).** OFF kører i ét blokerende kald, `handleOffSekvens1`
(`:1101-1190`):

1. Alle timere lukkes. Mute og output-mute til. Aktuelt input og digital setup gemmes.
   `errorCheckFlg = 0`, backlight 0.
2. 5 ms, derefter `SOFT_START_ON_OFF` af og `DPS_RELAY_ON_OFF` af. Touch i reset, display
   af, ON/STBY-LED og logo slukkes.
3. 700 ms, derefter ryddes `menuFlg`, `powerOnFlg` og `startupFlg`. `#0:00;` sendes på UART,
   og USB-kommandotilstanden ryddes.
4. 50 ms, derefter IR-interrupt fra og INT0-flaget ryddes. Deep sleep eller IDLE som
   beskrevet ovenfor, efter yderligere 50 ms.

Koden har ingen `PWR_DWN_OK`-handshake og skifter ikke mellem lineær forsyning og
switchmode-forsyning, som [D333] gør.

**Legacy: hvad der udløser sluk (kode læst).**

- **On/off-knap (CN):** kun i ON, med 20 ms debounce i ISR (`:289-299`).
- **IR `KeyOnOff`:** kun i ON (`IR_control.c:123-141`).
- **12V-linket falder:** debounced i 30 ms, i ON og under opstart, uanset hvad der tændte
  (`:113-159`, `:213-223`).
- **Venstre forsyning falder ud:** `AC_RESET` er lav i 5 polls med 10 ms imellem
  (`:1255-1309`). Pollen kører først fra ON4, hvor `wakeUpFlg` ryddes (`app.c:166-169`, `:946`).

Desuden gælder for 12V-linket: en manuel sluk, mens linket er aktivt, blokerer for at linket
tænder igen, indtil det har været inaktivt (`:170-195`, `:225-231`).

**Legacy: AC-kontrol (kode læst).**

- `AC_ReadActualFromPins()` giver `leftMissing`, hvis `AC_RESET` er lav, og ellers
  `AC_RESULT` (`ac_check.h:43-49`).
- **Ved mismatch:**
  - Displayet tændes direkte, uden tænd-sekvensen.
  - Skærmen er `leftPowerMissingScreen`, hvis venstre forsyning mangler, og ellers
    `wrongAcVoltageScreen` (`ac_check.c:131-146`, `app.c:51-65`).
  - ON/STBY-LED'en skifter tilstand hvert 1000 ms, dvs. 2 s periode ([D333] FR-108 skriver
    1 Hz).
  - Spændingen tjekkes igen hvert 200 ms. Når den matcher, laves et software-reset
    (`ac_check.c:126-174`).
  - Bootloader-aktivering virker fortsat (`ac_check.c:152-154`).
  - `UI_ShowVoltageError()` er en stub, der kun tænder display og logo og skriver en
    debug-linje (`ui_voltage_Error.c:5-18`).
- **Spændingssettingen** ligger i EEPROM (`voltageSetting.c`) og kan omprogrammeres via
  USB-kommandofilen (`app_usb_cmd.c:157`, `:345`). Er feltet ikke sat, bruges HIGH, og der
  skrives intet til EEPROM (`On_Off_Control.c:1207-1209`, `voltageSetting.h:26-28`).

**Krav til 2.0.** Mekanismen er [D333]'s `svc_power` (§8): en tick-baseret state machine med
tidsstempler, ikke `SYS_TIME`-callbacks. Trin, rækkefølge og tider er Helios' egne.

- **FR-100 (ON-sekvens):** Trinene AC-check og ON1–ON8 udføres i samme rækkefølge og med
  samme ventetider som i legacy-tabellen ovenfor (§5). Rækkefølgen af relæer og forsyninger
  er hardwarebeskyttelse og ændres ikke. `#0:01;` sendes i ON7.
- **FR-101 (stabilisering):** ON5 venter 18 s, eller 23 s, når phono-modulet er monteret og
  det validerede input er 6. [D333]'s 21/31 s bruges ikke.
- IR under opstart: kun sluk (12/124) fra ON4 (§9.22). Under opstart skrives der ikke til
  EEPROM (FR-1002, §4.11).
- **FR-105 (OFF-sekvens):** Trinene og deres rækkefølge er som i legacy (§4.1), men tick-
  baseret.
  - Der gemmes efter §9.8.
  - `#0:00;` sendes, og UART'en drænes, før MCU'en går i sleep.
  - Bagefter følger standby efter FR-120.
- **FR-106 (hvad der udløser sluk):**
  - (a) On/off-knap i ON, 20 ms debounce.
  - (b) IR `KeyOnOff` i ON.
  - (c) Faldende flanke på 12V-linket i ON og under opstart, 30 ms debounce, uanset hvad der
    tændte.
  - (d) Udfald af venstre forsyning: `AC_RESET` lav i 5 × 10 ms, i ON og under opstart, én
    gang pr. ON-periode (§9.7).
  - (e) Auto Standby (FR-107).

  Der er ingen fejl-triggere fra DAC-modulet eller U26 (§4.6).
- **FR-107 (Auto Standby):** 1:1 som [D333] FR-107. Nedtællingen løber kun i RUNNING, dvs.
  fra ON7 er nået og til en OFF-sekvens starter. **Udløber den, mens 12V-linket er aktivt,
  behandles det som en manuel sluk** (FR-121; beslutning 2026-11-27). [D333] har ikke det
  tilfælde, for dér ejer U12 12V-linket.
- **FR-108 (AC-kontrol):** Kører ved hver tænding før ON1 og afgøres ved majoritet af
  `AC_RESULT` og `AC_RESET` (§9.4).
  - **Venstre forsyning mangler:** `leftPowerMissingScreen`.
  - **Spændingen afviger fra settingen:** `wrongAcVoltageScreen`.
  - **Settingen kan ikke læses** (EEPROM-fejl): `wrongAcVoltageScreen`, `SP_RELAY` sættes ikke,
    og der tændes ikke (beslutning 2026-12-02, #13.4). Hverken [D333]'s DEGRADED eller legacys
    HIGH.
    - Gentjekket læser settingen igen hver gang. Der laves reset, når den kan læses og matcher
      eller er uprogrammeret (`0xFF`).
    - Kommer venstre forsyning, mens settingen stadig ikke kan læses, skiftes der fra
      `leftPowerMissingScreen` til fejlen for ulæselig setting. Er settingen læsbar, men matcher
      den ikke, bliver det en almindelig mismatch, og EEPROM læses ikke mere.
  - **I alle fejltilfælde:**
    - Displayet tændes direkte, uden tænd-sekvensen, så de analoge trin aldrig tændes.
    - ON/STBY-LED'en skifter hvert 1000 ms.
    - Der gentjekkes hvert 200 ms, og der laves et software-reset ved match.
    - Bootloader-aktivering virker fortsat.
  - **Ved match:** `SP_RELAY` sættes efter settingen.
- **FR-111 (spændingssetting):** Ligger i EEPROM, seedes ved første boot (§9.5) og kan
  omprogrammeres via USB-stick (område 9). Adressen er Helios' eksisterende, `0x86`
  (§4.11).
- **FR-120 (standby, Helios-specifik):**
  - **Efter OFF:** deep sleep, vækkes af INT0.
  - **Efter en manuel sluk med aktivt 12V-link:** IDLE, vækkes af CN på knap og IR.
  - **Efter opvågning fra deep sleep** træffes boot-beslutningen:
    - 12V-linket er aktivt: ON.
    - Ellers søges der en gyldig årsag (IR `KeyOnOff`, knap eller 12V-link) inden for
      noise-guarden på 500 ms, som evalueres i hvert tick (§9.6). Det gælder uanset vækkekilden,
      også uden `DSINT0` (beslutning 2026-12-02, #13.3). Legacy tager uden `DSINT0` kun et
      øjebliksbillede (§4.1).
  - **Opvågning fra IDLE** behandles i main-loopet. ISR'en sætter kun et flag (NFR-010).
- **FR-121 (politik for 12V-linket):**
  - Et aktivt link (debounced) tænder, hvis det ikke er blokeret.
  - En faldende flanke slukker (FR-106c).
  - En manuel sluk (knap, IR eller Auto Standby) med aktivt link blokerer linket, indtil det
    har været inaktivt. Blokeringen ligger i RAM og overlever IDLE.

Undtagelser fra NFR-011 i område 2: kun selve sleep-kaldet (`POWER_LowPowerModeEnter`) og
drænet af UART'en før sleep. Al anden venten i ON og OFF er tilstande.

Følger for NFR-013:
- DMT tæller ikke i IDLE og deep sleep.
- Efter IDLE fortsætter main-loopet og clearer DMT som normalt.
- Efter deep sleep starter boot-stien forfra.
- Boot-linjen (HIL-003) skal skelne deep-sleep-opvågning fra POR og DMT-reset.

### 4.2 Input-styring

_Område 3._ [D333]-løsningen er `svc_input`, `svc_mute` og `app_audio_ctrl` (§8). Forskelle
fra [D333] står i klammer.

**Legacy: inputs (kode læst).**

- **11 inputs:**
  - 1–5 er analoge line-inputs.
  - 6 er phono og findes kun med phono-modul.
  - 7 er USB, og 8–11 er digitale. De findes kun med DAC-modul.
  - `maxInp` er 5, 6 med phono og 11 med DAC (`screen_Action.c:473-484`).
  - Uden phono, men med DAC, springes input 6 over ved op/ned (`IR_control.c:189-206`).

  [D333: 10 inputs.]
- **Relæer på U26, byte 0:** Et analogt input n sætter bit n−1. Alle digitale inputs deler
  bit 6 (`0x40`). Bit 7 er output-mute og bevares (`MB_IOexp_U26_Control.c:405-433`).
- **−6 dB-relæet** er til på input 4 og 5 (`:477`). [D333: input 3 og 4.]
- **Valg:** sker via touch (`screen_Action.c:610-628`), IR (direkte og op/ned,
  `IR_control.c:143-213`) og UART (`uart_control.c:348`, område 8). Op/ned wrapper ikke.
  IR-kode 0 vælger input 10, men kun med DAC (`IR_control.c:151-154`).
- **Validering ved tænding:** Mangler det modul, som det gemte input kræver, vælges input 1
  (`On_Off_Control.c:1020-1021`, `MB_IOexp_U26_Control.c:504-505`, `:530-531`).

**Legacy: inputskift (kode læst).** `setInput()` (`MB_IOexp_U26_Control.c:456-484`):

1. Er inputtet uændret, sker der intet.
2. Er det gamle eller det nye input analogt:
   - `muteOn()` åbner alle input-relæer, og DAC-kanalen mutes, hvis det gamle input var
     digitalt (`:259-271`).
   - Derefter venter koden 20 ms (blokerende).

   Ved digital → digital springes dette trin over.
3. Er det nye input digitalt, kaldes `setDigitalInput()` (område 4).
4. −6 dB-relæet sættes efter inputtet.
5. Et mute-vindue starter altid, også ved digital → digital. Det varer 2000 ms, hvis niveauet
   er over 0 eller inputtet er AV, og ellers 200 ms (`:479-481`).

**Legacy: når mute-vinduet udløber (kode læst).** `InputMute_Service()` kaldes i hvert loop
(`app.c:173`, `MB_IOexp_U26_Control.c:535-559`):

- Er niveauet over 0 eller inputtet AV, og er der ingen user-mute, så lukkes input-relæet, og
  AV-niveauet eller `UpdateVolume()` skrives.
- Ellers forbliver relæerne åbne.
- Så længe vinduet er åbent, ignoreres volumentrin fra touch og IR
  (`screen_Action.c:198`, `IR_control.c:169`, `:178`).

**Legacy: AV (kode læst).**

- Input 3 og/eller 4 kan udpeges som AV via masken `avInp` (`ScreenAV_Setup.h:7-16`).
  [D333: input 2 og/eller 3.]
- På et AV-input sættes begge kanaler til det faste relæ-indeks 66 (`avLevInp`, `app.h:152`).
  Balance, level match og digital gain bruges ikke (`Level_Control.c:202-233`).
  [D333: indeks 38.]
- Niveauvisningen og volumenknapperne skjules, og IR-volumen ignoreres
  (`screen_Action.c:808-815`, `:1376-1391`, `IR_control.c:169`, `:178`).
- Mute virker også på et AV-input (`screen_Action.c:529`).

**Krav til 2.0.** Mekanismen er [D333]'s `svc_input`, `svc_mute` og `app_audio_ctrl` (§8).
Inputs, relæbits og tider er Helios' egne.

- **FR-200 (inputs):** Der er 11 inputs som i legacy.
  - Input 6 kræver phono-modul, og input 7–11 kræver DAC-modul.
  - Mangler det modul, som det gemte input kræver, vælges input 1 ved tænding.
- **FR-201 (input-relæer):** Et analogt input n sætter bit n−1 i U26 byte 0. De digitale
  inputs deler bit 6. Bit 7 (output-mute) røres ikke.
- **FR-202 (inputskift):** Et skift er altid en transition-mute i `svc_mute` og blokerer
  aldrig (NFR-011).
  - Er det gamle eller det nye input analogt, kører sekvensen herunder (§9.11). Det nye relæ
    lukkes **før** holdet, så indgangsservoen arbejder, mens niveauet er 0:
    1. Niveauet sættes til indeks 0.
    2. Alle input-relæer åbnes, og DAC-kanalen mutes på et digitalt input. Derefter ventes
       20 ms (legacy's blokerende ventetid som en tilstand), så det gamle og det nye relæ
       ikke overlapper.
    3. −6 dB sættes, det nye input-relæ lukkes, DAC'en vælges ved et digitalt input (FR-203),
       og volumen-konteksten for det nye input gemmes.
    4. Holdet løber med relæet lukket.
    5. Når holdet udløber, skrives niveauet for det nye input (`curLvl` eller AV).
  - Ved digital → digital springes trin 1 og 2 over, og relæet bliver stående. Holdet gælder
    stadig.
  - Holdet varer 2000 ms, hvis niveauet er over 0 eller inputtet er AV, og ellers 200 ms
    (TIM-08).
  - Under holdet ignoreres volumentrin.
  - Når holdet udløber, skrives niveauet kun, hvis niveauet er over 0 eller inputtet er AV,
    og der ikke er user-mute. Under user-mute lukkes relæet stadig i trin 3, så servoen er
    faldet til ro, når der unmutes.
  - Kan relæet eller −6 dB ikke skrives i trin 3, skrives niveauet ikke (NFR-005).
- **FR-203 (DAC-sekvens ved digitalt skift):** står i §4.6.
- **FR-204 (−6 dB):** Relæet er til på input 4 og 5.
- **FR-206 (persistens):** Input gemmes efter §9.8 på adressen `0x00` (§4.11).
- **FR-207 (valg):**
  - Input vælges via touch, IR og UART (område 8). Alle tre går gennem samme vej. Et input,
    der ikke findes, afvises, og genvalg af det aktuelle input gør intet (§9.23).
  - Op/ned wrapper ikke og springer input 6 over, hvis phono-modulet mangler.
  - IR-kode 0 vælger input 10, men kun med DAC-modul.
- **FR-355 (AV):**
  - Input 3 og/eller 4 kan udpeges som AV.
  - På et AV-input får begge kanaler det faste relæ-indeks 66, uden balance, level match og
    digital gain.
  - Volumentrin ignoreres fra alle kilder, men mute er tilladt.

### 4.3 Volumen og level match

_Område 3._ [D333]-løsningen er `drv_volctl` og `svc_volume` (§8).

**Legacy: attenuator (kode læst).**

- **To I/O-expandere på I2C3:** U16 (`0x22`) styrer venstre kanal og U20 (`0x23`) højre
  (`Level_Control.c:10-11`).
  - Et relæ-indeks fra 0 til 84 slås op i tre tabeller med 85 indgange hver
    (`ui_globals.c:134-150`). Indeks 0 er det laveste niveau.
  - Tabelværdien skrives til register `0x84` (output 0 med autoincrement).

  [D333: én expander til begge kanaler og indeks 0–44.]
- **Make-before-break** (`Level_Control.c:125-165`) kører i tre faser. Faserne skiftes mellem
  L og R, og efter hver skrivning venter koden 2 ms (blokerende):
  1. Byte 1 = `(ny & 0xFC) | gammel`. Byte 2 og 3 = `ny | gammel`.
  2. Alle tre bytes = `ny | gammel`.
  3. Alle tre bytes = `ny`.

  IR-interruptet er slået fra under hele sekvensen (§9.12). [D333: to faser, 1 ms pr. fase.]
- **Relæ-indeks pr. kanal** (`Level_Control.c:45-73`), hvor `bal` er `leftBal` eller
  `rightBal` (`ui_globals.c:131-132`):
  - **Analogt input:** `curLvl + bal + inpSens[curInp]`, med loft ved 84.
  - **Digitalt input med digital gain:** `curLvl + 6 + bal`, med loft ved 84.
  - **Digitalt input uden digital gain:** `curLvl + bal`, uden loft (§9.10).
- **Green bias** følger `curLvl` (`MB_IOexp_U26_Control.c:365-389`) og hører til område 4.

**Legacy: niveau og grænser (kode læst).**

- **Niveau:** `curLvl` ligger mellem 0 og `maxLvl`. Ved tænding er `curLvl = startLvl`
  (`On_Off_Control.c:942`).
- **Grænser** (`Screen_Volume_Settings.c:57-98`):
  - Startniveauet ligger mellem 0 og 66, og maxniveauet mellem 20 og 84.
  - Startniveauet følger maxniveauet ned, og maxniveauet følger startniveauet op.
  - Ved indlæsning klemmes værdierne ind i grænserne (`eeProm_Functions.c:48-53`).
  - Defaults er start 0 og max 84 (`:400-401`).
  - Værdierne gemmes, når skærmen forlades (`Screen_Volume_Settings.c:178-183`).

  [D333: start 0–25, max 10–42.]
- **Touch:**
  - Ét trin ved tryk og derefter repeat efter 400 ms, med ét trin hver 120 ms.
  - Repeat stopper ved 0 eller max, efter 84 gentagelser, eller når touch har været uden
    opdatering i 250 ms eller er uden for knappen (`screen_Action.c:32-35`, `:197-293`).
  - Repeat kører i en `SYS_TIME`-callback (§9.1).
- **IR:** ét trin pr. kode (`IR_control.c:163-184`).
- **UART:** sætter niveauet, hvis værdien højst er max (`uart_control.c:341-344`, område 8).
- **Auto-mute ved niveau 0** (`Level_Control.c:75-95`): Er niveauet 0, og er inputtet ikke
  AV, så kaldes `muteOn()`. User-mute nulstilles, og mute-knappen deaktiveres.
- **Unmute ved volumentrin:** Vol-op fra 0 eller fra user-mute lukker relæet igen. Vol-ned
  gør det aldrig (`screen_Action.c:204-217`, `IR_control.c:166-182`,
  `Level_Control.c:96-123`).
- **User-mute:**
  - Touch og IR slår mute til og fra, men kun når niveauet er over 0 eller inputtet er AV
    (`screen_Action.c:525-544`, `IR_control.c:215-224`, `MB_IOexp_U26_Control.c:304-326`).
  - Mute åbner input-relæerne. Ved digital → digital bruges DAC-kanal-mute i stedet
    (`:259-271`).
  - Output-mute-bitten bruges kun i power-sekvenserne. [D333: niveau til 0, derefter
    relæ-mute.] 2.0 muter med niveau 0 og lader input-relæet stå (§9.11).
- **Menu:**
  - Når menuen åbnes, mutes der (`app.c:107-116`).
  - Når menuen lukkes, skrives niveauet igen, og der unmutes, hvis niveauet er over 0 eller
    inputtet er AV, og der ikke er user-mute (`app.c:117-128`).

**Legacy: balance (kode læst).**

- Balance har 13 trin med midten i trin 6 (`Screen_Volume_Settings.c:9-21`, `:109-126`).
- Balance hæver den ene kanal med op til 6 relæ-trin. Den dæmper ikke den anden kanal
  (`ui_globals.c:131-132`).
- Balance gemmes sammen med start- og maxniveauet (`eeProm_Functions.c:316-317`).
- Adfærden bevares (§10.1).

[D333 har ingen balance (FR-300).]

**Legacy: level match (kode læst).**

- Hvert analogt input fra 1 til 6 har en offset på 0–8 relæ-trin, som vises som "+N dB"
  (`Screen_Input_Level_Match.c:171-182`, `:205`). Input 6 vises kun med phono-modul.
- Offsetten gemmes, når skærmen forlades (`:242-246`).
- Den lægges kun på analoge inputs, der ikke er AV (`Level_Control.c:67`, `:202-233`).
- Menuen er muted, så en ændring kan først høres, når menuen lukkes.

[D333: offset = `inpSens/2` i trin på 2 dB.]

**Krav til 2.0.** Mekanismen er [D333]'s `drv_volctl` og `svc_volume` (§8). Tabeller,
grænser og tider er Helios' egne.

- **FR-300 (attenuator):**
  - To expandere på I2C3: U16 (`0x22`) til venstre kanal og U20 (`0x23`) til højre.
  - Relæ-indeks 0–84.
  - Tabellerne overføres 1:1 fra legacy (`ui_globals.c:134-150`), og de skrives til
    register `0x84`.
- **FR-301 (make-before-break):**
  - Tre faser som i legacy, skiftevis L og R, med 2 ms efter hver skrivning.
  - Ventetiden er en tilstand og ikke en busy-wait (NFR-011).
  - Volumensekvensen slår ikke IR fra. En bus-guard udsætter i stedet IR-dekodningen under
    I²C (§9.12).
- **FR-302 (relæ-indeks):** Indekset beregnes pr. kanal i `SvcVolume_SetContext`:
  - **Analogt input:** `niveau + balance + level match`.
  - **Digitalt input med digital gain:** `niveau + 6 + balance`.
  - **Digitalt input uden digital gain:** `niveau + balance`.
  - **AV:** fast 66.

  Alle veje har loft ved 84 (§9.10).
- **FR-303 (start- og maxniveau):**
  - Startniveauet ligger mellem 0 og 66, og maxniveauet mellem 20 og 84.
  - Ved indlæsning klemmes start til 0–66 og max til 20–84, og er max derefter under start, hæves den til start (§9.41).
  - Defaults er start 0 og max 84.
  - +/− på `volSettingsScreen` giver tryk-hold-gentagelse som FR-304 (§9.34).
  - Værdierne gemmes, når skærmen forlades.
  - Ved tænding er niveauet lig startniveauet.
- **FR-304 (repeat):**
  - Touch giver ét trin ved tryk og derefter et trin hver 120 ms efter 400 ms.
  - Repeat stopper ved 0 eller max, efter 84 gentagelser, eller når touch har været uden
    opdatering i 250 ms eller er uden for knappen.
  - Repeat er tick-baseret i main-loopet (§9.1).
  - IR giver ét trin pr. kode.
- **FR-305 (mute og volumentrin):**
  - Vol-op fra 0 eller fra user-mute unmuter. Vol-ned unmuter aldrig.
  - Niveau 0 på et input, der ikke er AV, giver auto-mute. Det er ikke en user-mute, og
    mute-knappen deaktiveres. Om input-relæerne åbnes ved auto-mute, er ikke afgjort (§11.8).
- **FR-310 (user-mute):** Mute kan kun slås til og fra, når niveauet er over 0 eller
  inputtet er AV. Mute sætter niveauet til 0 uden at røre input-relæerne, og unmute
  gendanner niveauet (§9.11).
- **FR-314 (menu):**
  - Når menuen åbnes, mutes der.
  - Når menuen lukkes, skrives niveauet igen, og der unmutes, hvis niveauet er over 0 eller
    inputtet er AV, og der ikke er user-mute.
- **FR-320 (balance, Helios-specifik):** 13 trin med midten i trin 6. Tabellerne `leftBal`
  og `rightBal` overføres 1:1, og adfærden bevares (§10.1). Balance gemmes sammen med
  start- og maxniveauet.
- **FR-860 (level match):**
  - Hvert analogt input fra 1 til 6 har en offset på 0–8 relæ-trin, som vises som "+N dB"
    (§11.4).
  - Input 6 vises kun med phono-modul.
  - Offsetten lægges kun på analoge inputs, der ikke er AV, og gemmes, når skærmen forlades.

### 4.6 DAC-modul og U26

_Område 4._ [D333]-løsningen er `drv_es9039`, `drv_ak4118`, `drv_u26`, `svc_dac` og
`app_audio_ctrl` (§8). Den er bænkbevist med Audio Precision (D333 #53, M9 DAC-paritet).
Forskelle fra [D333] står i klammer.

**Navne.** I Helios-koden er U26 mainboardets expander på 0x23. I [D333] hedder den
tilsvarende expander U21, og `drv_u26` er DAC-modulets expander på 0x20. I 2.0 hedder driverne
`drv_mbexp` (mainboard) og `drv_dacexp` (DAC-modul) (§3.1, §11.5).

**Legacy: hardware (kode læst).**

- **DAC-modulet** sidder på I2C2:
  - DAC'en på 0x48.
  - DIR'en på 0x10, som kun bruges til at læse Fs.
  - DAC-modulets expander på 0x20 (`app.h:162-164`).

  Helios-koden navngiver ikke chippene. [D333]'s handoff kalder dem ES9039MSPRO og AK4118A,
  og registrene er de samme.
- **DAC-modulets expander:**
  - **Udgange** (register 0x06): bit 0 er I2S-mux (1 = DIR, 0 = USB), bit 1 er async/sync, og
    bit 2 er DSD-lavpas (`Dac_Control.c:96-115`, `:965-986`).
  - **Indgange** (16 bit fra register 0x00): USB-Fs i bit 0–3, lock i bit 8, DIR-int i bit 10,
    USB-opladning i bit 11, DSD i bit 12, USB tilsluttet i bit 13 og DAC-mute i bit 14
    (`Dac_Control.c:9-29`).
- **U26** (0x23, 3 bytes; `MB_IOexp_U26_Control.c:12-42`, `:152-167`):
  - **Byte 0:** input-relæer og output-mute (§4.2). Output-mute er aktiv lav (`:328-329`).
  - **Byte 1:** inputs. Bit 0 er phono-modul, og bit 1 er DAC-modul (`app.h:128-130`). Kun
    bit 2 har pull-up og interrupt (`:160-166`). Ifølge diagrammet er P1_1 `DAC_REGI`, og P1_2 er
    `!DAC_MUTE/LOCK/MQA_INT`, interruptet fra DAC-modulet (Michael, 2026-11-27).
  - **Byte 2:** bit 0 er MM/MC, bit 1 er −6 dB, bit 2 og 3 er LED for phono- og DAC-modul
    (aktiv lav), og bit 4–6 er green bias GB0–GB2.
- **Registerskrivninger med flere bytes:** Begge expandere er PCAL6524 (Michael, 2026-11-27),
  hvor bit 7 i kommandobytten er AI-bitten (autoincrement). U26-koden sætter den (fx 0x84,
  0x8C). Koden til DAC-modulets expander gør ikke. Den læser 2 bytes fra 0x00 og skriver 2–4
  bytes til 0x54 og 0x60 uden bitten (`Dac_Control.c:56-76`, `:990-1019`). Det rettes i 2.0
  (§9.62). [D333 har kopieret init-tabellen 1:1.]

**Legacy: detektion og init (kode læst).**

- **Detektion:** Modulerne genkendes ved ON5 ud fra U26 byte 1, og modul-LED'erne sættes
  (`On_Off_Control.c:976-977`, `MB_IOexp_U26_Control.c:184-202`).
  - `getAmpStatus()` opdaterer flagene ved hvert senere interrupt, men initialiseringen
    køres ikke igen. Moduler kan altså ikke skiftes, mens enheden er tændt.
- **Init med DAC-modul** (`handleDacConfiguration`, `MB_IOexp_U26_Control.c:509-524`):
  1. `maxInp = 11`, modul-LED'en tændes, og DAC-modulets expander initialiseres.
  2. Async sættes, og koden venter 500 ms.
  3. `dacSetup()` (`Dac_Control.c:205-230`): GPIO, systemtilstand, TDM, volume-rate
     op og ned, PCM-filter, receiver (S/PDIF, derefter I2S), S/PDIF-valg og format (I2S-PCM).
     Derefter automute fra, mute-rampe fra, DAC tændt, master/slave-kick, I2S-mux til DIR,
     1 ms og automute til.
  4. `dirSetup()`: DIR register 1 = 0x5A.

  Hele sekvensen blokerer i ca. 800 ms, heraf 2 × 150 ms efter volume-rate
  (`Dac_Control.c:898`, `:907`). [D333: samme sekvens med watchdog-strobe under ventetiden.]
- **Phono-konfiguration:** `handlePhonoConfiguration()` (`MB_IOexp_U26_Control.c:486-507`)
  kaldes ikke, for kaldet er udkommenteret (`On_Off_Control.c:1045`). ON5 sætter
  `maxInp = 5` (`:978`), og kun DAC-grenen hæver den. Med phono-modul og uden DAC-modul er
  `maxInp` derfor 5, når inputtet valideres (`:1020`), så et gemt input 6 bliver til input 1.
  Det betyder også, at phono-tiden på 23 s i ON5 (`:1031`) aldrig bruges uden DAC-modul.
  `maxInp` sættes korrekt senere, når action-skærmen vises (`screen_Action.c:473-484`). Det er
  kode læst og ikke set på bænken.

**Legacy: valg af digitalt input (kode læst).** `setDigitalInput()` (`Dac_Control.c:926-962`)
blokerer:

1. DAC-kanalen mutes (register 86 = 0xFF), og koden venter 75 ms og derefter 100 ms.
2. **USB (input 7):** receiver = I2S, S/PDIF-valg = 0x04 og format = I2S-PCM. Der unmutes
   ikke her. Det gør lock-gaten.
3. **S/PDIF (input 8–11):** receiver = S/PDIF, register 89 = `(inp − 2) · 16 + 4`, format =
   S/PDIF, DIR register 3 = `0x48 + inp − 8`, register 89 igen og BCK-invert-toggle
   (2 × 5 ms). Derefter venter koden 30 ms og unmuter (75 ms). I alt ca. 290 ms.

   Unmute sker uden at se på `muteFlg`. Ved user-mute på et digitalt input mutes kun
   DAC-kanalen, og relæerne bliver lukket (`MB_IOexp_U26_Control.c:259-268`). Ved digital →
   digital springes det analoge mute over (§4.2). Skiftes der under user-mute til et
   S/PDIF-input, spiller det derfor, selvom mute vises (kode læst, ikke set på bænken).

[D333: samme registersekvens, ikke-blokerende og med retry (D333 §9.28).]

Ved et digitalt input lukker `setInputRelay()` desuden DAC-kanalen og åbner den igen, hver
gang holdet udløber, og ved volumenændringer fra niveau 0 (`MB_IOexp_U26_Control.c:412-433`,
`Level_Control.c:102`). Det koster 150 ms blokering hver gang. Her unmutes USB, når kablet
er tilsluttet, uden at se på lock.

**Legacy: status og lock-gate (kode læst).**

- **Poll:** `checkStatus()` kører, når `IO_EXP_INT` er lav eller `ampStatusChangeFlg` er
  sat (`MB_IOexp_U26_Control.c:203-212`):
  1. U26 byte 1 læses.
  2. Er der DAC-modul, og er inputtet digitalt, læses DAC-modulets expander.
  3. `handleDacStatusChange()` kaldes.
- **`handleDacStatusChange()`** (`Dac_Control.c:134-181`):
  - **USB-input:** Er kablet ikke tilsluttet, sættes receiveren til S/PDIF, og ellers til
    I2S. Ved DSD sættes DSD-lavpas efter settingen. Ved PCM slås lavpas fra, og PCM-filtret
    skrives. Der unmutes kun, når kablet er tilsluttet, der er lock, og der ikke er
    user-mute.
  - **S/PDIF-input:** Kun PCM-filtret skrives. Der er ingen lock-gate, og DAC'ens automute
    klarer stilheden.

  [D333: samme adfærd (D333 FR-404, FR-405 og §10).]

**Legacy: settings (kode læst).**

- **PCM-filter 1–7:** register 88 = 0xB8, 0xB9, 0xBA, 0xBC, 0xBD, 0xBE eller 0xBF. Er værdien
  ugyldig, bruges filter 4 (`Dac_Control.c:339-382`). Navnene er (`:507-536`):
  1. Minimum phase.
  2. Linear phase, apodizing.
  3. Linear phase, fast roll-off.
  4. Linear phase, slow roll-off.
  5. Minimum phase, fast roll-off.
  6. Minimum phase, slow roll-off.
  7. Minimum phase, slow roll-off, low dispersion.

  Filtret kan ikke vælges ved USB-DSD.
- **DSD-lavpas:** bit 2 på DAC-modulets expander. Det vises og kan vælges kun ved USB-DSD
  (`IR_control.c:382`, `Dac_Control.c:641-676`).
- **Digital gain:** Er det sat til "0 dB" (`digiGain = 1`), lægges 6 relæ-trin til. Er det
  sat til "−6 dB" (`digiGain = 0`), lægges intet til (`Level_Control.c:45-62`). Der skrives
  ikke til noget DAC-register. [D333: +3 trin ved 2 dB pr. trin, dvs. også 6 dB. Det bekræfter
  1 dB pr. trin på Helios (§11.4).]
- **Betjening:**
  - Settings ændres på skærmen Digital Setup og via IR.
  - Med IR går filtret rundt fra 7 til 1 (`IR_control.c:366-369`). På touch stopper det ved
    1 og 7 (`Screen_Digital_Setup.c:66-75`).
  - Settings gemmes, når skærmen forlades, og ved OFF (`:78`, `On_Off_Control.c:1107`) på
    EEPROM-adresse 0x07–0x0A (`eeProm_Functions.c:349-362`).
- **`dsdFilter`** (0x08) gemmes, men bruges ikke. `dacSetDSDFilter()` og begge knapper er
  tomme (`Dac_Control.c:686-689`, `Screen_Digital_Setup.c:63-64`).

**Legacy: Fs-visning (kode læst).**

- **USB:** Fs-indekset fra bit 0–3 på DAC-modulets expander slås op i `usbFsTabel`
  (32–384 kHz og DSD64–512). Er kablet ikke tilsluttet, vises "USB UNPLUGGED". Visningen
  holdes 350 ms efter en ændring (`screen_Action.c:1023-1056`, `ui_globals.c:78-93`).
- **S/PDIF:** Fs læses i DIR register 7, bit 4–7, af `DIR_FS_AcqTask`
  (`screen_Action.c:1142-1301`):
  - Ved lock-flanken resettes og initialiseres DIR'en igen.
  - Den første læsning sker efter 30 ms, og en ugyldig læsning prøves igen efter 20 ms, op
    til 10 gange.
  - Efter 3 fejlede runder initialiseres DIR'en igen, højst 3 gange pr. lock og med 600 ms
    imellem.
  - Under lock overvåges Fs hvert 200 ms.
  - Uden lock vises "NO SIGNAL".
- **Kun på action-skærmen:** Opgaven kører kun på action-skærmen, og højst hvert 200 ms
  (`screen_Action.c:1363-1367`). Re-init af DIR'en ved lock-flanken sker derfor ikke, hvis
  lock kommer, mens en anden skærm vises.
- **Tabellen er for kort:** `dirGetFs()` giver 0–15, men `dacFsTabel` har kun 15 indgange
  (`ui_globals.c:61-76`). Værdien 15 læser uden for tabellen.
- **Død kode:** `lockedButNoFs_Callback` (`screen_Action.c:320-324`) registreres ingen
  steder, så grenen i `updateActionScreen` (`:1415-1423`) kan ikke nås.

**Legacy: green bias (kode læst).** `U26_UpdateGreenBiasFromLevel()`
(`MB_IOexp_U26_Control.c:365-389`):

- Den kaldes ved hver `UpdateVolume()` (`Level_Control.c:40`) og ved ON4
  (`On_Off_Control.c:954`). ON1 sætter OFF-mønstret (`:886`).
- Den bruger `curLvl` og ikke det effektive relæ-indeks.
- Hvilken tærskeltabel der bruges, vælges på skærmen Green Bias (`Screen_GB_SETUP.c`):

  | Setting | LOW | MID | HIGH |
  |---|---|---|---|
  | 0 (`GB1`) | ≤ 26 | 27–46 | 47–84 |
  | 1 (`GB2`) | ≤ 38 | 39–58 | 59–84 |

- **Mønstre på GB2..GB0:** OFF = 001, MID = 010, LOW = 100 og HIGH = 000. Kommentarerne
  passer ikke til koden: HIGH kaldes "GB1+GB2" (`app.h:215`), failsafe-mønstret 001 kaldes
  "alt slukket" (`:359`), og filens hoved er i tvivl om polariteten (`:5-6`). Kommentarerne
  tager fejl: Mønstrene i koden virker i 1.0 og er kravet. De tre bit sætter en spænding, der
  styrer bias på en effektforstærker (Michael, 2026-11-27).

**Legacy: fejl-triggere (kode læst).** Der er ingen:

- U26 læses kun for moduldetektion. Fejlbits var tænkt i den gamle `getAmpStatus`, men de
  er udkommenteret (`MB_IOexp_U26_Control.c:678-679`).
- `errorCheckFlg` sættes og ryddes, men læses ingen steder (`On_Off_Control.c:974`,
  `:1110`).
- `saveErrorStatus()` og `getErrorStatus()` (`eeProm_Functions.c:371-386`) kaldes ingen
  steder.
- FR-106 har derfor ingen fejl-triggere fra legacy.

**Krav til 2.0.** Mekanismen er [D333]'s `drv_es9039`, `drv_ak4118`, `drv_u26`, `svc_dac` og
`app_audio_ctrl` (§8). Registersekvenserne er [D333]'s, som næsten er legacy's. Hvor de to er
uenige, gælder listen under FR-400. Inputs, tabeller og tider er Helios' egne.

- **FR-203 (DAC-sekvens ved digitalt skift):** Sekvensen er en del af transition-mute'en
  (FR-202) og blokerer aldrig (NFR-011).
  1. DAC-kanalen mutes (register 86 = 0xFF), og ventetiden på 75 + 100 ms er tilstande.
  2. **USB (input 7):** receiver = I2S, S/PDIF-valg = 0x04, format = I2S-PCM og BCK normal
     (register 58 = 0x01), så et afbrudt S/PDIF-skift ikke efterlader BCK inverteret.
  3. **S/PDIF (input 8–11):** receiver = S/PDIF, register 89 = `(inp − 2) · 16 + 4`,
     format = S/PDIF, DIR register 3 = `0x48 + inp − 8` og BCK-invert-toggle (2 × 5 ms) og
     30 ms. Register 89 skrives én gang, som [D333]. Legacy skriver det igen.
  4. Kanalen efterlades mutet. Den unmutes kun i `svc_mute` (§9.13, FR-404).

  En fejlet skrivning prøves igen efter §9.19.
- **FR-400 (init):** Kun når DAC-modulet er detekteret i ON5 (FR-407), i samme rækkefølge som
  legacy (§4.6):
  1. DAC-modulets expander initialiseres, og async sættes.
  2. Der ventes 500 ms.
  3. `dacSetup()`-sekvensen, med automute fra under init og til til sidst.
  4. `dirSetup()`: DIR register 1 = 0x5A.

  Init blokerer i ca. 800 ms med watchdog-strobe under ventetiden, som [D333]. Det er en
  undtagelse fra NFR-011.

  **Hvor [D333] og legacy er uenige** (beslutning 2026-12-02, #15):
  - **Register 83 (volume-down-rate) = 0x01** som legacy (`Dac_Control.c:212`). [D333] skriver
    0xFF, og forskellen i mute-rampen kan høres.
  - **Edge-registeret 0x60 på DAC-modulets expander skrives ikke**, som [D333]. Legacy sætter
    any-change på alle porte (`Dac_Control.c:1011-1016`).
  - **Register 89 skrives én gang** ved S/PDIF-skift (FR-203), som [D333].
  - **Init sætter kun I2S**, som [D333]. Legacy's `dacSetup()` sætter både S/PDIF og I2S
    (`:214-216`).
  - **Ny i 2.0:** Init skriver også register 58 = 0x01 (BCK normal). Det gør hverken [D333] eller
    legacy (review af PR #43).
- **FR-401 (PCM-filter):**
  - Filter 1–7 skrives til register 88 efter tabellen i §4.6. En ugyldig værdi giver
    filter 4.
  - Filtret gælder USB-PCM og S/PDIF og kan ikke vælges ved USB-DSD.
  - Det vælges på skærmen Digital Setup og via IR (§10.2).
  - Det gemmes, når skærmen forlades, på adressen `0x07` (§4.11).
- **FR-402 (DSD-lavpas og digital gain):**
  - DSD-lavpas er bit 2 i DAC-modulets expander. Det vises og kan vælges kun ved USB-DSD.
  - Digital gain er FR-302 (+6 relæ-trin). Der skrives ikke til noget DAC-register.
  - Begge vælges på skærmen og via IR og gemmes som FR-401.
- **FR-403 (status):**
  - Statusordet (16 bit fra register 0x00 i DAC-modulets expander) har bittene fra §4.6.
  - Det læses i samme poll som `drv_mbexp` i `svc_iostatus` (§3.1), som [D333] FR-403 og #165.
    Ved en hændelse (`IO_EXP_INT` lav) polles der hver TIM-10, til der er gået TIM-13 efter
    sidste INT. Uden hændelse er der et hjerteslag med én enkelt læsning hver TIM-80, ikke et
    burst.
  - DAC-modulets expander læses kun, når der er DAC-modul, og et digitalt input er valgt, som i
    legacy (§4.6).
  - 1.0 læser kun ved INT. Hjerteslaget kommer fra [D333] (bænkbekræftet i #165, ca. 1,08
    poll/s i hvile).
  - Læsningen sker med AI-bitten (§9.62).
- **FR-404 (USB-lock-gate, ufravigelig):** På USB-inputtet unmutes DAC-kanalen kun, når kablet
  er tilsluttet, der er lock, holdet er udløbet, og der ikke er user-mute (§9.13). Gaten
  evalueres ved hver statusændring. S/PDIF gates ikke på lock. Det klarer DAC'ens automute
  (§4.6).
- **FR-405 (USB tilsluttes eller fjernes):** På USB-inputtet skiftes receiveren automatisk
  mellem I2S og S/PDIF. DSD-lavpas eller PCM-filter skrives igen efter den aktuelle tilstand.
- **FR-406 (Fs-visning):**
  - **USB:** Fs-indekset fra bit 0–3 slås op i USB-tabellen (32–384 kHz og DSD64–512). Er
    kablet ikke tilsluttet, vises "USB UNPLUGGED".
  - **S/PDIF:** Fs kommer fra Helios' tilstandsmaskine i `svc_dac` med tiderne fra legacy
    (§9.15). Uden lock vises "NO SIGNAL".
  - Visningen holdes 350 ms efter en ændring.
  - En værdi uden en indgang i tabellen vises som "NA" (§9.16).
  - Mens et skift venter på retry (§9.19), vises "NO SIGNAL".
- **FR-407 (moduldetektion):**
  - Phono- og DAC-modul genkendes i ON5 ud fra U26 byte 1, bit 0 og bit 1.
  - Modul-LED'erne (byte 2, bit 2 og 3, aktiv lav) følger detektionen.
  - Moduler kan ikke skiftes, mens enheden er tændt, som i legacy.
  - `maxInp` afledes af begge moduler (§9.14).
- **FR-410 (green bias, Helios-specifik):**
  - Trinnet skrives til U26 byte 2, bit 4–6, med mønstrene fra §4.6, som i 1.0.
  - Det beregnes ud fra `curLvl` (§10.3), og på et AV-input ud fra 66 (§9.18).
  - Tærskeltabellen vælges med settingen 0 eller 1 på skærmen Green Bias og gemmes på
    adressen `0x0C` (§4.11).
  - Trinnet opdateres ved hver volumenændring og i ON4. ON1 sætter OFF-mønstret.

### 4.9 IR-fjernbetjening

_Område 5._ [D333]-løsningen er `drv_ir_rc5`, `app_ir` og `gui_remote_view` (§8). Den er
bænkbevist (D333 #56, #162, #280 del B), men ikke i drift i marken. Forskelle fra [D333]
står i klammer.

**Legacy: hardware og dekoder (kode læst).**

- **Pins:** `IR_RC5` er RH3 med CN-interrupt (`plib_gpio.h:215-219`). Signalet er
  TSOP-demoduleret: hvile = 1, burst = 0 (`IR_control.c:14-17`). `IR_SOURCE` RH11 vælger
  modtager (se IR-kilde nedenfor).
- **Interrupt:** CN-handleren tjekker, at linjen er lav, og sætter kun et flag:
  `s_irRxPending` i ON og `s_irWakePending` i standby (`IR_control.c:66-77`). Den kører på
  alle flanker (CN i mismatch-tilstand, `plib_gpio.c:104`), også under dekodningen.
- **Dekodning i main-loopet:** `ServiceIr()` kaldes først i `APP_Tasks` (`app.c:163`,
  `IR_control.c:79-89`) og dekoder blokerende (`irDecodeRawCode`, `IR_control.c:448-492`):
  1. Den venter på lav linje i op til 40 000 × 1 µs (`RC5_TIMEOUT_US`).
  2. Den antager, at den står på den faldende flanke midt i S1, og venter 1333 µs
     (889 + 444).
  3. Den læser 13 bits (S2…C0) med to samples pr. bit med 889 µs imellem.
  4. Et ugyldigt Manchester-par giver yderligere 25 ms blokering og en kasseret frame
     (`:486`).

  Selve læsningen tager ca. 24 ms. Hvor lang tid der går fra flanken til `ServiceIr()`,
  afhænger af main-loopet. Koden kompenserer ikke for den latens (udledt, ikke målt).
  [D333: sampling i CN-ISR'en på faldende flanke med interrupts slået fra, 448 µs offset og
  910 µs halvbit (D333 TIM-23), `CONVENTION-EXCEPTION`.]
- **Frame-felter** (`irReceive`, `IR_control.c:853-874`): bit 13 = S1, bit 12 = S2 (felt),
  bit 11 = toggle, bit 10–6 = system, bit 5–0 = kommando. Felt = 0 giver kommando + 64
  (RC5X). [D333 afkoder RC5X, men kasserer kommandoer over 63.]
- **System:** Kun system 16 behandles (`:689`, `:723`).
- **IR under volumenskrivning:** CN-interruptet er slået fra under make-before-break
  (`Level_Control.c:126`, `:165`). I 2.0 udsætter en bus-guard i stedet IR-dekodningen under
  I²C (§9.12).

**Legacy: toggle og gentagelse (kode læst; `IR_control.c:682-808`).**

- **Nyt tryk:** En kommando behandles kun, når togglebitten er skiftet. Undtagelser:
  - volumen op og ned (altid),
  - `com_power_on` i standby og `com_power_off` i ON,
  - `com_on_off` i standby.
- **Hold på volumen:**
  1. Første frame giver ét trin.
  2. Næste frame med samme kommando og samme toggle blokerer main-loopet i 200 ms
     (`CORETIMER_DelayMs(200)`, `:795`) og giver intet trin.
  3. Derefter giver hver modtaget frame ét trin, indtil togglebitten skifter.

  RC5 gentager en frame hver ca. 114 ms (RC5-standarden, ikke Helios-koden). Frames, der
  ankommer under blokeringen, tabes (udledt). [D333: 200 ms fra sidste accept, ikke-blokerende
  (D333 FR-702).]
- **Død kode:** `ignoreToggleFlg` sættes aldrig til 1, og `ignoreToggleCnt` tælles aldrig op,
  så `ignoreToggleCnt <= 100` er altid sand (`:21-23`, `:685`, `:700`). `irOneStepVol`
  sættes, men læses aldrig.

**Legacy: kommandoer (kode læst; `app.h:101-113`, `IR_control.c:115-426`, `:811-839`).**

| Kode | Kommando | Betingelse og virkning |
|---|---|---|
| 0 | Input 10 | Kun med DAC-modul (`maxInp == 11`, `:151-154`) |
| 1–11 | Direkte inputvalg | `1 ≤ kode ≤ maxInp`. Kode 6 kun med phono, men `irInputChangeFlg` sættes også uden (`:146-150`) |
| 12 | `com_on_off` | ON: sluk (`RequestPowerOff_FromIR`). Standby: tænd (`KeyOnOff`) |
| 13 | Mute | Kun når `curLvl > 0` eller AV-input. Sætter `muteToggleFlg`, som `irToggleMute()` udfører i main-loopet (`MB_IOexp_U26_Control.c:304-315`) |
| 15 | Display | Se Display-kommandoen nedenfor |
| 16 / 17 | Volumen op / ned | Ét trin. Ikke under input-mute og ikke på AV. Op ved niveau 0 eller mute rydder `skipUnmuteFlg`, ned sætter det (§4.3) |
| 21 | Monitor | Defineret, men ingen handling (`default`) |
| 32 / 33 | Input op / ned | Ingen wrap. Input 6 springes over uden phono |
| 36 | Gain | Kun på digitalt input (`curInp ≥ 7`). Skifter `digiGain` og kalder `dacSetGain()` |
| 48 | DSD-LP | Kun input 7 med DSD. Skifter `dsdLpFilter` (`reqApplyDsdLp`) |
| 50 | Filter | Input 7 uden DSD eller input ≥ 8. `pcmFilter` cykler 1–7 (`reqApplyPcmFilter`) |
| 123 | Diskret tænd (RC5X) | Kun i standby |
| 124 | Diskret sluk (RC5X) | Kun i ON |

- **Remote view:** Kommandoerne 0–11, 13, 16/17 og 32/33 ignoreres, mens
  `remoteViewDelayFlg` er sat, dvs. mens et IR-overlay vises.
- **Menu:** I menuen behandles kun 12 og 124 (`:716-730`).
- **Efter en accepteret kommando** genstartes dim-timeren (T_DIM) og på action-skærmen også
  T_ACTIONVIEW, og intensiteten gendannes (`IrRefreshDisplayActivityForCurrentScreen`,
  `:513-541`). Det sker på action, simple view og de fire overlay-skærme.

**Legacy: overlays fra simple view (kode læst; `IR_control.c:292-426`).**

- **Filter, DSD-LP og Gain:** På simple view viser første tryk kun overlayet
  (`filterSimpleView`, `dsdLpSimpleView`, `dacGainSimpleView`) i 3 s og ændrer intet. Et tryk
  på et andet skærmbillede, også overlayet selv, ændrer værdien. Efter 3 s vender
  `remoteViewDelay_Callback` tilbage til simple view, hvis den er slået til (`:91-97`).
  Timeren genstartes ikke af flere tryk.
- **Eksklusivt overlay:** Står et af de tre overlays fremme, ignoreres de to andre
  overlay-kommandoer (`:655-680`, `:742-746`).
- **Display (15):** Udenfor menu:
  - På action eller simple view vises `displaySimpleView` i 3 s. Derefter vender
    `remoteViewDispDelay_Callback` tilbage til forrige skærm og sætter `saveDisplayFlg`
    (`:99-113`).
  - På `displaySimpleView` cykler `dispMode` 0–5, og 3 s-timeren genstartes. Widgetten
    skrives direkte fra main-loopet (`:343-344`).
- **UI-skift** sker via `reqUiAction` og `handleUIRequests` (`app.c:73-142`).
  Callbacken `remoteViewDispDelay_Callback` kalder `SYS_TIME_TimerDestroy` i ISR (§3.2).

**Legacy: display slukket eller dæmpet (kode læst; `IR_control.c:559-604`, `:734-788`).**

- Tilstanden afledes af `dispSleepActiveFlg` og `dispMode` (`modeDim`, `modeOff`).
  `dispSleepActiveFlg` sættes, når dim-timeren udløber (`screen_Action.c:356`).
- **Slukket display:**
  - 12 og 124 udføres uden at tænde baglyset.
  - Filter, DSD-LP og Gain på en simple-lignende skærm behandles normalt, så på simple view
    vises overlayet. Displayet tændes forsinket via skærmskiftet (`irDeferredDisplayOnFlg`,
    `app.c:79-106`).
  - Alle andre kommandoer tænder kun displayet og sluges. En wake-guard sluger derefter alle
    frames med samme toggle (hold). Først et nyt tryk udføres.
- **Dæmpet display:** Displayet tændes, og kommandoen udføres.
- **Død kode:** `isImmediateWhenDisplayOff`, `isDeferredUiWakeCommand`, `isVolumeCommand`,
  `irActionScreenDisplayTiming` og `irSimpleViewScreenDisplayTiming` kaldes ingen steder.

**Legacy: IR i standby og under opstart (kode læst).**

- **CN-interruptet** slås til i ON4 (`On_Off_Control.c:945`) og fra i OFF-sekvensen (`:1140`).
  Efter en manuel sluk med aktivt 12V-link slås det til igen før IDLE, så IR kan vække (`:1165`).
- **Opvågning:** Er IR-linjen lav, poller `wakeUp()` IR i op til 500 ms efter `KeyOnOff`
  (`PollIrForOn`, `IR_control.c:42-64`, `On_Off_Control.c:711-738`).
  - `KeyOnOff` sættes af 12 og 123.
  - Uden gyldig kode går enheden i sleep igen.
  - `wakeUp()` kaldes også fra INT0-ISR'en (§3.2).
- **Andre kommandoer i standby:** `PollIrForOn` sender hver frame gennem hele
  `handleIrCommand`. Volumen og inputvalg ændrer derfor `curLvl` og `curInp` i standby
  (udledt). ON4 sætter `curLvl = startLvl` (§4.1). ON4 genlæser `curInp` fra EEPROM, så
  et input valgt i standby overskrives (`On_Off_Control.c:932`, `:940`, kode læst).
- **Under opstart:** `wakeUpFlg` ryddes i ON4 (`On_Off_Control.c:946`), og derefter blokerer
  `handleIrCommand` kun i menuen (`:716-721`). IR-kommandoer behandles derfor i ON5–ON7
  (udledt). [D333 ignorerer IR under hele tænd-sekvensen (D333 FR-102, FR-703).]

**Legacy: IR-kilde (Helios-specifik; kode læst).**

- `IR_SOURCE` sættes høj i `initAmp`, derefter til EEPROM-værdien fra adresse 0x05 uden
  validering (`On_Off_Control.c:558`, `:625-628`, `eeProm_Functions.c:213`). Enhver værdi
  ≠ 0 giver front.
- Skærmen IR Source har to knapper, front og bag. Valget lægges straks ud på pinden, men
  gemmes først i EEPROM, når der trykkes "tilbage til menu" (`Screen_IR_Source_Setup.c:13-33`,
  `eeProm_Functions.c:333-336`).
- Restore Settings sætter pinden efter `irSource` (`Screen_Restore_Settings.c:44-47`).
  Standardværdien er front (`irSource = 1`, `eeProm_Functions.c:404`).
- [D333 FR-705 har samme skærm og samme kodning, men gemmer valget straks (§9.27).]

**Krav til 2.0.** Mekanismen er [D333]'s `drv_ir_rc5`, `app_ir` og `gui_remote_view` (§8).
Numrene følger [D333] FR-700–705. FR-706 og FR-707 er Helios-specifikke.

- **FR-700 (dekoder):**
  - RC5 samples i CN-ISR'en på faldende flanke som [D333] (§9.20), med
    `CONVENTION-EXCEPTION` (NFR-010, NFR-011).
  - En bus-guard udsætter dekodningen under I²C (§9.12).
  - Kun system 16 accepteres.
  - RC5X-feltbitten giver kommandoerne 64–127, og de sendes videre.
  - En ugyldig frame kasseres uden ventetid (§9.25).
  - Tiderne bevises på Helios' modtager (§5, §9.20).
- **FR-701 (kommandoer):**
  - Kommandotabellen i §4.9 med betingelserne fra legacy. Undtagelsen er §9.23: et
    inputvalg, der intet ændrer, gør intet.
  - Kode 21 og ukendte koder ignoreres (§9.26).
  - Mute virker kun ved `curLvl > 0` eller på AV-input.
  - PCM-filtret går fra 7 til 1 (§10.2).
- **FR-702 (toggle og hold):**
  - Et nyt tryk kræver, at togglebitten skifter.
  - Hold accepteres kun for volumen op og ned, efter [D333] FR-702 med 200 ms (§9.25).
  - **Undtagelse (Helios):** I standby accepteres 12 og 123 uanset toggle, og i ON
    accepteres 124 uanset toggle, som i legacy. 12 i ON kræver nyt tryk.
- **FR-703 (gating):**
  - **Standby:** kun 12 og 123 (§9.21).
  - **Opstart:** kun 12 og 124 fra ON4 (§9.22).
  - **Menu:** kun 12 og 124.
  - **Mens et IR-overlay vises:** inputvalg, volumen, mute og input op/ned ignoreres.
  - **Eksklusivt overlay:** Står Filter-, DSD-LP- eller Gain-overlayet fremme, ignoreres de
    to andre overlay-kommandoer.
- **FR-704 (overlays):**
  - På simple view viser første tryk på Filter, DSD-LP eller Gain kun overlayet i 3 s.
    Tryk på overlayet udfører handlingen og genstarter timeren (§9.24). Efter timeout vises
    simple view igen.
  - På action-skærmen udføres handlingen direkte.
  - **Display (15):** Fra action eller simple view vises `displaySimpleView` i 3 s med
    retur til forrige skærm. På `displaySimpleView` cykler `dispMode` 0–5, og timeren
    genstartes. `dispMode` gemmes ved retur via
    `saveDisplayFlg` (§4.11).
- **FR-705 (IR-kilde):**
  - `IR_SOURCE` RH11: 1 = front, 0 = bag, standardværdi front.
  - Sættes fra EEPROM 0x05 ved opstart og ved Restore Settings.
  - Valget på skærmen IR Source lægges straks ud på pinden og gemmes straks (§9.27).
- **FR-706 (power og opvågning, Helios-specifik):**
  - 12 slukker i ON og tænder i standby. 123 tænder i standby, og 124 slukker i ON
    (FR-106 b).
  - I standby søges tænd-koden inden for noise-guarden (FR-120). Der er intet separat
    IR-vindue (§9.25).
  - CN-interruptet på `IR_RC5` er slået til i ON og i IDLE efter en manuel sluk med aktivt
    12V-link (FR-120).
- **FR-707 (display slukket eller dæmpet, Helios-specifik):** Legacy-adfærden i §4.9
  bevares.
  - **Slukket display:**
    - 12 og 124 udføres uden at tænde baglyset.
    - Filter, DSD-LP og Gain på en simple-lignende skærm behandles, og displayet tændes
      ved skærmskiftet.
    - Alle andre kommandoer tænder kun displayet. Frames med samme toggle sluges, indtil et
      nyt tryk kommer. Undtaget er 124, der slukker uanset toggle (FR-702, §9.66).
  - **Dæmpet display:** Displayet tændes, og kommandoen udføres.
  - **Efter en accepteret kommando** genstartes T_DIM og på action-skærmen T_ACTIONVIEW.
    "Accepteret" betyder en gyldig frame, som [D333] `app_ir` har accepteret på toggle,
    uanset om handleren udfører, afviser eller intet ændrer (beslutning 2026-11-30, §9.23).
    [D333] har ingen kode til dette, for IR tæller ikke som aktivitet dér
    (`GuiActionTimeout_NoteActivity` og `AppDisplay_NoteActivity` kaldes kun fra touch i
    `gui_action_screen.c`, `fe1787d`). Kilden kan være `AppIr_GetLastAcceptMs()`, som
    `app_standby` allerede bruger.
  - **Auto Standby:** Nedtællingen nulstilles af enhver gyldig frame, også én, der kun tænder et
    slukket display, som [D333] FR-107. Frames, der sluges, fordi de har samme toggle, nulstiller
    ikke (beslutning 2026-11-27).

**UART-orakel:** Hver accepteret IR-kommando skal give en hændelseslinje på UART'en, så
bænktesten i §9.20 kan automatiseres (HIL-003). Formatet fastlægges i område 8.

### 4.10 GUI

_Område 6._ Auto Standby-overlay og menupunkt (FR-815, FR-816).

**Beslutninger (2026-11-27, Michael):**

- **`SN_SET` udgår.** Skærmen vises ingen steder i 1.0 (`legato_showScreen(screenID_SN_SET)`
  findes ikke). Serienummeret bruges kun via UART (`uart_control.c:431`, `:465`, område 8).
- **`errorDisplay` bliver SYSTEM ERROR-skærm.** Skærmen vises heller ingen steder i 1.0. Helios er
  en forforstærker uden fejlbit fra et effekttrin, så [D333] FR-515 gælder ikke. I stedet
  genbruges skærmen til [D333] FR-530 (SYSTEM ERROR med fejlkoder, `app_health` +
  `gui_system_error`, §9.41 i [D333] på `origin/main`), fx til I²C-busfejl. Kodetabellen til
  Helios står i FR-830. I 2.0 hedder skærmen `systemErrorScreen` (Legato, 2026-12-02) med
  widgets `titleLabel`, `line1Label`, `line2Label`, `codeTitleLabel`, `codesLabel` og
  `okButton` (skjult fra start).

**Legacy: pickup (kode læst).**

- **Menupunktet** vises kun med phono-modul (`Screen_Main_Menu.c:68-69`).
- **Valg:** Et tryk på MM eller MC ændrer kun valget i RAM (`Screen_Pickup_Selection.c:33-48`).
- **Exit med ændring:** I denne rækkefølge (`Screen_Pickup_Selection.c:49-68`):
  1. Begge relæbanker sættes til indeks 0 med blokerende ventetider. `curLvl` ændres ikke
     (`setLevelZero`, `Level_Control.c`).
  2. Valget gemmes på adresse `0x0B` (`eeProm_Functions.c:344-347`).
  3. U26 byte 2 bit 0 skrives, hvor 1 = MM (`MB_IOexp_U26_Control.c:392-400`).
  4. En progressbar tæller til 100 med ét trin hver 250 ms, i alt 25 s. Derefter vises
     hovedmenuen (`Screen_Pickup_Selection.c:13-32`). Trinnet tælles op i en timer-callback, og
     baren opdateres fra main-loopet (`app.c:234-239`).
- **Exit uden ændring:** Hovedmenuen vises med det samme.
- **OFF under stabiliseringen** stopper timeren (`On_Off_Control.c:330-331`). Valget er allerede
  gemt og skrevet.
- **Ved ON** skrives valget til U26 i ON5, hvis phono- eller DAC-modulet er monteret
  (`On_Off_Control.c:1041-1044`). [D333: kun med phono-modul.]
- **Default og ugyldig værdi:** En tom EEPROM giver MC (`pickupSelection = 0`,
  `eeProm_Functions.c:450`, `app.h:157-158`). Relæet og menuen tester begge `== movingMagnet`
  (`MB_IOexp_U26_Control.c:394`, `Screen_Pickup_Selection.c:79`), så enhver anden værdi giver
  MC begge steder. Helios har derfor ikke den inkonsistens, som [D333] §9.43 retter.
- **Restore** bevarer valget. `writeEEpromDefault()` nulstiller ikke `pickupSelection` (`:473`
  er udkommenteret) og skriver den aktuelle værdi tilbage (`:410`).

**Legacy: AV-skærmen (kode læst; `Screen_AV_Setup.c`).**

- Input 3 og input 4 er toggles, som sætter og rydder bit i `avInp` (`:20-63`). None rydder
  begge og er deaktiveret, når intet er valgt (`:66-79`).
- Valget gemmes på adresse `0x06` ved hver `OnHide`, også uden ændring (`:99-102`,
  `eeProm_Functions.c:328-331`).

**Legacy: level match og AV (kode læst).** Alle inputs på skærmen er aktive og viser altid
"+N dB", også et AV-input (`Screen_Input_Level_Match.c:86-91`, `:205-237`). Offsetten bruges ikke
på AV (FR-355), så et justerbart "+N dB" på input 3 eller 4 er vildledende. Det er samme
legacy-adfærd, som [D333] §9.42 retter.

**Legacy: skærmkatalog (kode læst; `le_gen_init.h:40-62`).** Der er 23 skærme:

| Gruppe | Skærme | Hvem viser den |
|---|---|---|
| Opstart | `splashScreen` | `le_gen_init.c:39`. Efter ON vises simple view eller action (`On_Off_Control.c:1072`, `:1081`) |
| Drift | `actionScreen`, `simpleViewScreen` | Skiftet sker ved timeout og touch (se nedenfor) |
| IR-overlays | `filterSimpleView`, `dsdLpSimpleView`, `dacGainSimpleView`, `displaySimpleView` | `handleUIRequests` (`app.c:75-106`), §4.9 |
| Menu | `mainMenuScreen` og 10 undermenuer: `volSettingsScreen`, `displayIntensityScreen`, `irSourceScreen`, `digitalSetupScreen`, `inpLvlMatchScreen`, `renameInputsScreen` (→ `qwertyScreen`), `avInputScreen`, `restoreSettingScreen`, `pickupSelectScreen`, `greenBiasScreen` | `Screen_Main_Menu.c:24-61`. Alle undermenuer vender tilbage til hovedmenuen |
| Fejl | `leftPowerMissingScreen`, `wrongAcVoltageScreen` | `showAcError` (`app.c:51-65`), `ac_check.c:140-143`, område 1 |
| Ubrugt | `SN_SET`, `errorDisplay` | Ingen. Se beslutningerne ovenfor |

**Legacy: drift-skærmene (kode læst).**

- **Action → simple view:** Når `T_ACTIONVIEW` (6 s) udløber, skifter skærmen, hvis simple view
  er slået til og menuen ikke er åben (`screen_Action.c:326-334`). Callbacken kalder
  `legato_showScreen` i ISR (§3.2).
- **Simple view → action:** Ved touch slukkes baglyset før skiftet (`Screen_SimpleView.c:78-86`).
- **Skærmskift og baglys:** Baglyset står, og `setDisplayIntensity()` kaldes 300 ms
  (`T_SCREENSWAP`) efter `OnShow` på action og simple view (`Display_Backlight.c:38-46`,
  `screen_Action.c:769-775`).
- **Menu ind:** Menuknappen sætter `UIREQ_GOTO_MENU` (`screen_Action.c:546-550`).
  `handleUIRequests` muter, stopper display-timerne og inputskiftets mute-timer, viser menuen og
  sætter `APP_STATE_IDLE` (`app.c:107-116`).
- **Menu ud:** Med `UIREQ_EXIT_MENU` (`Screen_Main_Menu.c:19`) vises action. Niveauet genskrives
  (AV-niveau eller `UpdateVolume`), hvis niveauet er over 0 eller AV er valgt, og der ikke er
  mutet (`app.c:117-125`).
- **I menuen:** Baglyset står på 100 %. Knapperne Digital og Pickup skjules uden modul
  (`Screen_Main_Menu.c:65-77`), mens Green bias altid er synlig.

**Legacy: display-modes (kode læst; `Screen_Display_Setup.c:14-45`, `screen_Action.c:336-369`).**

- 100/75/50/25 % giver PWM 100/60/40/15.
- Dim og off giver 100 % ved aktivitet. Når `T_DIM` (8 s) udløber, går dim til 15 % og off
  til 0. Kun off sætter `dispSleepActiveFlg` (`:345` er udkommenteret), så IR ser dim som
  dæmpet og off som slukket (§4.9).
- I begge tilfælde vises `dispOnButton` på action-skærmen.

**Legacy: omdøbning (kode læst; `Screen_Qwerty_Keypad.c`).** Navnet har 8 tegn. Tastaturet har
A–Z, ÆØÅ, cifre og symboler. Navnet gemmes ved OK.

**Legacy: fade (kode læst).** Fade ind og ud tager 40 × 50 ms og blokerer
(`Display_Backlight.c:4-24`, kaldt fra `On_Off_Control.c:919` og `:1059`).

**Krav til 2.0.** Mekanismen er [D333]'s `gui_*` og `gui_bridge` (§8).

- **FR-800 (skærmkatalog):** 2.0 får de samme skærme og betjeningsflows som 1.0 (legacy-kataloget
  ovenfor), med følgende ændringer:
  - `SN_SET` udgår.
  - `errorDisplay` bliver SYSTEM ERROR-skærmen `systemErrorScreen` ([D333] FR-530).
  - `autoStandby` kommer til som menuskærm og `autoStandbyWarning` som overlay ([D333] FR-815
    og FR-816).

  Forskelle fra [D333]:
  - Der er ingen monitor og ingen ventilator.
  - Green bias er altid synlig i menuen.
  - AV-valget er ingen, input 3 og/eller input 4 (FR-855).
  - Der er to AC-fejlskærme: `leftPowerMissingScreen` og `wrongAcVoltageScreen` (FR-108).
- **FR-810 (drift-skærme):** Følger [D333] FR-810.
  - Efter ON vises simple view, hvis det er slået til, og ellers action.
  - Action falder tilbage til simple view efter `T_ACTIONVIEW` (6 s, TIM-16) uden betjening.
  - Touch på simple view viser action.
  - Skærmskiftet sker fra GUI-tick, aldrig fra en timer-callback (§3.2).
- **FR-811 (display-modes):** Følger [D333] FR-811, men `T_DIM` er 8 s (TIM-17).
  - Auto-dim går til 15 %, og auto-off går til 0 %.
  - Kun auto-off tæller som slukket display over for IR (§4.9).
- **FR-812 (PWM):** Følger [D333] FR-812: 100/60/40/15.
- **FR-880 (skærmskift og baglys, Helios-specifik):** Ved skift til action eller simple view holdes
  baglyset uændret i `T_SCREENSWAP` (300 ms) efter `OnShow`. Først derefter sættes modens
  intensitet. Ved touch på simple view slukkes baglyset før skiftet.
- **FR-881 (fade, Helios-specifik):** Baglyset fades ind i ON3 og ud i ON6, hver gang over
  40 × 50 ms, som 1.0 (`On_Off_Control.c:919`, `:1059`; beslutning 2026-12-02, #17.1). Begge
  ligger i ON-sekvensen, og der er ingen fade ved OFF. 2.0 kører fade'en fra tick og blokerer
  ikke (§9.31).
- **FR-882 (menu):** Når menuen åbnes, stoppes display-timerne, og baglyset sættes til 100 %.
  Mute og genskrivning af niveauet følger FR-314. Når menuen forlades, vises action.
- **FR-815 (`autoStandby`-menuskærm):** Følger [D333] FR-815.
  - Valget er OFF eller 1–10 t i trin på 1 t. Default er OFF.
  - +/− giver tryk-hold-gentagelse som FR-304 (§9.34).
  - Værdien gemmes, når skærmen forlades, på adressen `0x0E` (§4.11).
  - Menupunktet er altid synligt. Det står nederst til venstre i `mainMenuScreen`, på samme række
    som Exit, og de 10 eksisterende knapper flytter sig ikke (beslutning 2026-11-27).
- **FR-816 (`autoStandbyWarning`-overlay):** Følger [D333] FR-816 med `T_AUTOSTBY_WARN` = 30 s
  (TIM-25). Overlayet tæller de resterende sekunder ned. Ud over [D333] gælder:
  - **Baglys:** Mens overlayet vises, er baglyset 100 %, og `T_DIM` står stille, som i menuen
    (FR-882). Når overlayet forlades, gælder FR-880 (§9.35).
  - **Annullering:** Enhver touch og enhver gyldig IR-frame annullerer slukningen og nulstiller
    nedtællingen (FR-107, FR-707). Derefter vises action. Var menuen åben, køres menu-exit
    (FR-882), så undermenuens værdi gemmes, og mute og niveau genskrives (§9.36).
- **FR-850 (pickup, beslutning 2026-11-27):** Følger [D333] FR-850 med Helios' relæbit og tider.
  - Menupunktet vises kun med phono-modul.
  - Valget er MM eller MC, og default er MM (§9.37). Et tryk ændrer kun valget i RAM.
  - Når skærmen forlades med en ændring, sættes relæ-indekset til 0 via `svc_volume` (som
    [D333] FR-306, uden blokerende ventetid, FR-301). Derefter gemmes valget, og U26 byte 2
    bit 0 skrives, hvor 1 = MM. Så kører stabiliseringsbaren i 25 s (TIM-19, 100 × 250 ms) fra
    tick, og bagefter vises hovedmenuen. Niveauet genskrives ved menu-exit (FR-882, FR-314).
  - Uden ændring går exit direkte til hovedmenuen.
  - OFF under stabiliseringen afbryder baren. Valget er allerede gemt og skrevet.
  - Ved ON skrives det gemte valg til U26 i ON5, når phono- eller DAC-modulet er monteret, som
    i 1.0.
  - `SvcSettings_Load` erstatter en ugyldig værdi med MM i RAM, så relæ og menu stemmer
    ([D333] §9.43). Byten rettes først ved næste gemning.
  - Restore bevarer valget (§10.4). Adressen er `0x0B` (§4.11).
- **FR-855 (AV-skærm):** Input 3 og input 4 er toggles, og None rydder begge og er deaktiveret,
  når intet er valgt. Valget gemmes, når skærmen forlades. Adressen er `0x06` (§4.11).
  Lydadfærden står i FR-355.
- **FR-861 (AV i level match, beslutning 2026-11-27):** Følger [D333] FR-861 (§9.38).
  - Et AV-input (3 eller 4) vises dæmpet med widget-alpha, uden nyt asset. Det kan ikke vælges,
    og værdifeltet viser "AV" i stedet for "+N dB".
  - App-laget afviser +/− på et AV-input.
  - Den gemte offset bevares og gælder igen, når inputtet tages ud af AV.
  - AV-tilstanden læses ved `OnShow`, fordi den ikke kan ændres, mens skærmen er åben.
  - Default-valget er input 1. Det kan aldrig være AV.
- **FR-830 (SYSTEM ERROR, beslutning 2026-11-27):** Følger [D333] FR-530 med samme tekst, niveauer,
  kvittering og navigation (`app_health`, `gui_system_error`, §9.33). Kodetabellen er tilpasset
  Helios' busser. På I2C1 sidder touch. På I2C2 sidder U26, EEPROM 0x50/0x51
  (`eeProm_Functions.c:18-21`) og DAC-modulet. På I2C3 sidder U16 og U20 (`Level_Control.c:132-138`).

  | Kode | Betydning | Niveau | Forhold til [D333] |
  |---|---|---|---|
  | E11 | I2C2: SDA holdt lav | blokerende | 1:1 |
  | E12 | I2C2: SCL holdt lav | blokerende | 1:1 |
  | E13 | U26 (0x23) svarer vedvarende ikke, selvom I2C2 er fri | blokerende | U26 har U21's rolle |
  | E21 | Volumen-expander U16 (L, 0x22) død (budget brugt) | blokerende | Som E21, pr. kanal |
  | E22 | Volumen-expander U20 (R, 0x23) død (budget brugt) | blokerende | Ny |
  | E23 | I2C3: SDA holdt lav | blokerende | Ny, som E11 |
  | E24 | I2C3: SCL holdt lav | blokerende | Ny, som E12 |
  | E31 | DAC-indgangsvalg eskaleret (§9.19) | ikke-blokerende | 1:1 |
  | E41 | Reboot-loft nået (NFR-013) | ikke-blokerende | 1:1 |
  | E42 | Denne boot skyldtes en watchdog-reset | ikke-blokerende | 1:1 |

  - **E11/E12 og E23/E24:** Kriteriet er tidsbaseret som i [D333] (`T_bus` = 2 s). I2C3-driveren
    får de samme tællere som I2C2-driveren ([D333] #391).
  - **E13:** 2.0 læser U26 byte 1 som hjerteslag, og E13 latcher efter `T_E13` = 5 s uden en
    OK-læsning. Hjerteslaget er TIM-80 (1000 ms) som [D333]'s U21-hjerteslag, så E13 latcher efter
    ca. 5 fejlede læsninger i træk. I 1.0 læses U26 kun ved moduldetektion
    og INT-poll (§4.6).
  - **E21/E22:** Et budget pr. expander i `svc_volume` (beslutning 2026-12-02, #14.2). En død
    expander eller en låst I2C3 låser output-mute på U26 resten af tænd-cyklussen (§9.32).
    - Kun volumenskrivningerne til U16 og U20 tæller. Audio-sekvensernes skrivninger
      (input-relæer, −6 dB, output-mute) går til U26 på I2C2 og dækkes af E11–E13 (#12.1).
    - En fejlet failsafe prøves igen hvert 500 ms (`CFG_HEALTH_EXPANDER_RETRY_MS`). En fejl
      tæller højst én gang pr. 500 ms, så `T_bus` < budgettet, selvom brugeren drejer hurtigt
      (`_Static_assert`).
    - Tællingen nulstilles, når kanalens sidste skrivning i en sekvens lykkes. Ved forsøg nr. 10
      er expanderen død, tidligst 4,5 s efter første fejl. Derefter stopper genforsøgene, og kun
      `Init` rydder.
    - **Afvigelser fra [D333] #235:** Forsøgene er genforsøg af failsafe under drift og ikke
      init-forsøg. En død kanal er låst til `Init`.
    - **Kendt begrænsning:** Er både U16 og U20 døde, vises kun E21, fordi sekvensen skriver U16
      først og afbrydes (accepteret, review af PR #46).
  - **Undertrykkelse:** E13 vises ikke, når E11/E12 er sat. E21/E22 vises ikke, når E23/E24 er sat.
    Begge regler kræver, at `T_bus` er mindre end det andet kriterium (`_Static_assert`, som
    [D333]).
  - **Antal koder:** Der kan højst vises 5 koder samtidig, fx `E11 E21 E22 E31 E41`. Det er én af
    E11–E13, E21+E22 eller én af E23/E24, E31 og én af E41/E42.
  - **Ved E11–E13** kan firmwaren hverken holde eller slippe mute, fordi relæer og output-mute
    sidder på U26, som i [D333].
  - **Uden for normal drift** ejer opstart, standby og AC-fejlskærmene (FR-108) skærmen.
  - **Ingen kode** for I2C1 (touch) og EEPROM'en, som i [D333]. En låst EEPROM-slave giver E11/E12.
  - **"Switch off and on":** U26, U16 og U20 mister forsyningen i standby, så en tænding er en
    POR af dem (Michael, 2026-11-27). En fejl i en expander heles derfor af en tur gennem standby.
    EEPROM'en har forsyning, så længe MCU'en har, og en låst EEPROM-slave heles ikke af standby.

### 4.11 Persistens

_Område 7 (beslutning 2026-11-27)._

**Legacy (kode læst, `eeProm_Functions.c`, uændret siden `v1.0`).**

- **Chip:** I²C2 med 0x50 og 0x51 og 16 B pages (`:17-25`). Det er en 24LC04B som i [D333]
  (Michael, 2026-11-27).
- **Indlæsning:** Page0 og level match læses i ON4, to gange (`On_Off_Control.c:932`, `:940`), og
  i standby-vejen (`:622`). Et input valgt med IR i standby bliver derfor overskrevet af det gemte.
- **Første boot:** Er `curInp > 11`, skrives defaults (`On_Off_Control.c:934`). En tom EEPROM
  giver 0xFF og rammer altid den vej.
- **Gemmetidspunkter:**
  - Hver indstilling gemmes, når dens skærm forlades.
  - Display gemmes via `saveDisplayFlg` i superloopen (`app.c:171`), og det gælder også
    IR-overlayet (`IR_control.c:112`).
  - Ved sluk gemmes input og digital (`On_Off_Control.c:1106-1107`).
  - SN gemmes ved SN-skærmen og UART.
- **Afvigelser i 2.0:** §9.40 (boot-tæller), §9.41 (ugyldig værdi), §9.42 (defaults og
  fabriksreset) og §9.43 (driver).

**FR-1000 (layout, Helios-specifik):** Layoutet fra 1.0 SKAL bevares, så enheder i marken
beholder deres indstillinger. Auto Standby er den eneste nye byte.

| Adresse (0x50) | Indhold | Default | Reference |
|---|---|---|---|
| 0x00 | `curInp` (1–11) | 1 | FR-206 |
| 0x01–0x03 | `startLvl`, `maxLvl`, `balance` | 0, 84, 6 | FR-320 |
| 0x04 | `dispMode` (bit 0–6) og simple view (bit 7) | modeDim + simple view | §4.10 |
| 0x05 | `irSource` (1 = front, 0 = bag) | 1 | FR-705 |
| 0x06 | `avInp` (bit 0 = input 3, bit 1 = input 4) | 0 | FR-855 |
| 0x07 | `pcmFilter` (1–7) | 4 | FR-401 |
| 0x08 | reserveret (`dsdFilter` i 1.0, §9.17). 2.0 læser og skriver den ikke | (3) | §9.17 |
| 0x09–0x0A | `dsdLpFilter`, `digiGain` | 0, 1 | FR-402 |
| 0x0B | pickup | MM (§9.37). Restore bevarer (§10.4) | FR-850 |
| 0x0C | green bias-tabel (0 og 1) | 0 | FR-410 |
| 0x0D | reserveret. 1.0's defaults skriver 0. 2.0 tolker den ikke | 0 | §4.11-noten |
| 0x0E | **Auto Standby**: 0 = fra og 1–10 = timer. 0xFF og over 10 = fra | 0 | FR-815 |
| 0x0F | reserveret. 1.0's defaults skriver 0 | 0 | |
| 0x10–0x15 | level match for input 1–6 (0–8) | 0 | FR-860 |
| 0x16–0x1F | reserveret. 1.0's defaults skriver 0 | 0 | |
| 0x20–0x77 | 11 inputnavne à 8 B, `0x20 + 8 × (n − 1)` | default-navne. Valideres ved load mod tastaturets tegnsæt (GUI-002) | §4.10 |
| 0x78–0x7F | ledig, aldrig skrevet af 1.0 | | |
| 0x80–0x83 | serienummer, ét ciffer pr. byte | | §4.10 |
| 0x84–0x85 | boot-tæller, 16 bit LE | | §9.40 |
| 0x86 | spændingssetting (0 = LOW, 1 = HIGH, 0xFF = ikke sat) | seedes (§9.5) | FR-111 |
| 0x87–0xFF | ledig, aldrig skrevet af 1.0 | | |
| 0x51:0x00 | fejlstatus i 1.0, aldrig kaldt. Reserveret, og 2.0 bruger den ikke | | §9.17 |

- **Auto Standby på 0x0E** (beslutning 2026-12-01, #10): Byten læses og skrives med Page0.
  I v1.0 skrives 0x0E kun af defaults (værdien 0), og den læses aldrig. En enhed fra marken har
  derfor 0 eller 0xFF, og begge betyder fra. 1.0 læser ikke byten, så en nedgradering er sikker.
  [D333] har den på 0x060 uden for Page0, fordi D333's Page0 er fuld.
- **0x0D bruges ikke:** Kommentaren i 1.0 (`eeProm_Functions.c:503`) siger, at spændingssettingen
  ligger på 0x0D, mens koden bruger 0x86 (`:32`). En firmware fra før 1.0 eller fra produktionen
  kan derfor have skrevet 1 på 0x0D, og det ville give Auto Standby efter 1 time. Repoet kan ikke
  afgøre det, så byten forbliver reserveret.

**FR-1001 og FR-1002:** Som [D333] (§9.43).

**FR-1010 (første boot):** En tom EEPROM (`curInp > 11`, som legacy) skriver defaults efter
tabellen (§9.42).

**FR-1011 (fabriksreset):** Gælder både menu og UART og følger [D333] FR-1011 (§9.42).

**FR-1012 (gemmetidspunkter):**
- Hver indstilling gemmes ved exit fra sin menuskærm, som legacy. Det gælder volumen, display,
  Auto Standby, digital, level match, pickup, AV, IR-kilde og navn.
- Ved sluk gemmes input og digital.
- Der skrives ikke under opstart (FR-1002).

### 4.12 UART-testinterface

_Område 8 (beslutning 2026-11-27)._ Interfacet er kontrakten med teststativer og skal opfylde
HIL-003: faste kvitteringer, en livsprøve, hændelseslinjer med fast præfiks og testkommandoer til
fejlvejene.

**Legacy (kode læst, `uart_control.c`, uændret siden `v1.0`).**

- **Linjen:** UART1 kører 115200 8N1 (BRG 162 med BRGH og PBCLK2 75 MHz, `plib_uart1.c:94-100`).
  RX polles, og TX venter uden timeout (§9.49).
- **Parseren** `uartCtrl()` (`:313`) venter 10 ms, læser FIFO'en og udfører én ramme. Den tjekker
  kun `$`, `:` og `;` (§9.45) og rydder aldrig OERR (§9.46).
- **Vinduet:** actionScreen og simpleView efter opstart samt `APP_STATE_IDLE` (`app.c:192`, `:214`,
  `:280`, §9.51).
- **Afvigelser i 2.0:** §9.44–9.51, §9.64 og §9.65. Fejlsvarene bevares (§10.5).

**FR-1200 (protokol):**

- **Linjen er 115200 8N1** som Helios 1.0. Teststativer afhænger af den (§1). [D333] kører 230400.
- **Rammen** er `$<c>:<vv>;`, hvor `<c>` er ét tegn og `<vv>` to decimale cifre (§9.45).
  Kvitteringen er `#<c>:<vv>;\r\n`. Et `$` starter altid en ny ramme (§9.65).
- **Vinduet:** Kommandoer udføres på actionScreen, simpleView og hovedmenuen efter opstart og i
  fejltilstand. Uden for vinduet kasseres bytes uden svar (§9.51).
- **Fejlsvar** er 1.0's tekster (§10.5).
- **Kvitteringer og svar** går ikke gennem fritekst-kontakten (§9.44). Al UART-udgang går gennem
  `drv_uart1` og er bundet (§9.49).

| Kommando | Handling | Svar | Reference |
|---|---|---|---|
| `$1:vv;` | Volumen. Over maxLvl ignoreres | `#1:<curLvl>;` | legacy |
| `$2:vv;` | Input 1–maxInp. 0 og over maxInp ignoreres | `#2:<curInp>;` | §9.47, §9.49 |
| `$3:vv;` | Mute. `01` er til, alt andet fra | `#3:00;` eller `#3:01;` | legacy |
| `$5:vv;` | IR-kilde. `00` er front og `01` bag. Over 1 ignoreres | `#5:<faktisk>;` | §9.48 |
| `$6:00;` | Fabriksreset. Andre værdier kvitteres kun | `#6:vv;` før handlingen | §9.42 |
| `$8:00;` | Livsprøve med FW og spændingssetting. Andre værdier kvitteres kun | `#8:00;` og `<FW>  -  Voltage Setting = High` eller `Low` | legacy, HIL-003 |
| `$9:00;` | Serienummer fra EEPROM. Andre værdier kvitteres kun | `#9:00;` og SN-linjen, eller `uart eeprom error` | legacy, §9.64 |
| `$T`, `$H`, `$t`, `$S:0v;` | SN-cifre. `S` danner SN, skriver det og gemmer | `#c:0v;`, over 9 tavs. `S` sender også SN-linjen eller `uart eeprom error` | legacy, §10.5, §9.64 |
| `$B:0v;` | AC-resultatets pin | `#B:00;` eller `#B:01;`, over 9 tavs | legacy, §10.5 |
| `$C:00;`, `$C:01;` | Fejlstatus som bitmaske, side 0 eller 1. Andre værdier kvitteres kun | `#C:xx;` | §6, §9.50 |
| `$D:00;`, `$D:01;` | Fritekst-kontakten fra eller til | `#D:<faktisk>;` | §9.44 |
| `$E:00;` | Slet EEPROM til 0xFF | Efter sletningen `#E:00;` og `EEPROM erased to 0xFF - power-cycle now` eller `EEPROM erase FAILED` | §9.50 |
| `$I:01;`, `$I:02;` | I²C2: bus-clear eller registerdump | `#I:vv;` og en `[I2C2]`-linje | §9.50 |
| `$M:vv;` | DDR2-memtest af 1 MB-vindue vv | `#M:vv;` og en resultatlinje | §9.50 |
| `$N:vv;` | NACK-simulering. `00` genopretter | `#N:vv;` | §9.50 |
| `$W:vv;` | Watchdog: `00` dump, `01`–`03` hæng, `04` hæng i boot-stien | `#W:vv;` | §9.50 |

- Teksten efter `#8:00;` og `#9:00;` er 1.0's (`uart_control.c:421-422`, `:432`).
- Formatet for resultatlinjerne fra `E`, `I`, `M`, `N` og `W` følger [D333].
- `uart eeprom error` er ny i 2.0 (§9.64).

**FR-1201 (statuslinjer):**
- `#0:01;` sendes, når tændsekvensen er færdig (`On_Off_Control.c:1093`).
- `#0:00;` sendes synkront ved sluk, før forsyningen tages (`:1134`, §9.49).

**FR-1202 (boot-linjer, fri tekst gennem kontakten, §9.44):**
- Først skrives `[BOOT] Helios <versionstekst>  build <__DATE__> <__TIME__>`, før noget andet,
  der kan hænge. `firmwareVersion` er den samme define, som postbuild bruger.
- **Versionsteksten** (beslutning 2026-12-04, Michael) følger samme regel som filnavnet (FR-1101):
  - Release: `<firmwareVersion>`, fx `[BOOT] Helios 2.0  build …`.
  - Testbyg: `<firmwareVersion> (test 0.<n> <commit>[+])`, fx
    `[BOOT] Helios 2.0 (test 0.431 0123abc+)  build …`. `<commit>` er de første 7 tegn af hashen,
    og `+` betyder ændringer i arbejdskopien. Uden git står der `(test 0.0 ukendt)`.
  - Teksten er højst 40 tegn og skrives af et pre-step til en genereret header, som ikke er i git.
  - `$8:00;` og servicestickens kvittering viser altid `<firmwareVersion>`, så et testbyg sender
    de samme formater som en release.
- Derefter følger `[BOOT] reset RCON=0x<8 hex-cifre> (<årsag>)` med den gemte RCON (se nedenfor).
  Årsagen er `watchdog`, `deep sleep`, `POR`, `MCLR`, `software` eller `ukendt`, i den prioritet.
  Ved DMTO eller WDTO følger linjen `[WDT] watchdog-reboot`, som [D333] NFR-013 (beslutning
  2026-12-04).
- `[WDT]`-dumpet med DMT-registrene kommer med NFR-013. Formatet på `[WDT]`-linjerne følger [D333].

**Reset-årsag (WDT-005, beslutning 2026-11-27).** Legacy bruger slet ikke RCON (App og
BTL).

- **Ved opstart:** Hele RCON læses én gang og gemmes, før noget tolkes. Derefter ryddes
  alle årsagsbits, også dem over 0x3FF:
  - bit 29 (`HVDCORE`/`HVD1V8R`),
  - `VBAT` (16) og `VBPOR` (17),
  - `BCFGFAIL` (26) og `BCFGERR` (27).
- **Bit 30–31** maskeres væk, for de bærer ingen information (WDT-004 og WDT-005, målt på
  PIC32MX).
- **Boot-linjen** viser den gemte værdi.
- **Bænkbevis:** Tolkningen bevises med en baseline af den rå RCON ved en kendt POR og en
  kendt MCLR, før den bruges. Det er ikke målt på PIC32MZ DA.
- **[D333]** rydder kun WDTO og DMTO (`drv_sysio.c:149`, `:318`). De andre årsagsbits kan
  derfor slæbe med ind i senere boot-linjer (§8).

### 4.13 Bootloader-kontrakt

_Beslutning 2026-11-27._ App 2.0 SKAL kunne installeres via BTL 1.0, som er i marken og ikke kan
ændres uden PICkit (§1). Mekanismen er [D333] FR-1100, mens kontrakten er BTL 1.0's. BTL 1.0's egne
svagheder løses ikke af appen. De hører til BTL 2.0 (#2).

**Legacy (kode læst).**

- **Indgang fra appen:** CN-ISR'en på `ACTIVATE_BOOTLOADER` (RA5, aktiv lav) sætter
  `APP_ACTIVATE_BOOTLOADER` (`On_Off_Control.c:235-239`). Triggeren udføres i `app.c:255`,
  `On_Off_Control.c:424` og `ac_check.c:152` (§9.59).
- `APP_TriggerBootloader()` skriver mønstret ×4 via kseg1 og laver straks et software-reset
  (`user.h:38-62`, §10.7).
- **Indgang uden appen:** BTL 1.0 læser RA5 ved hvert reset (`BTL app.c:131`). Holdes pinnen lav ved
  tænding, går enheden i bootloader uanset appen.
- **BTL 1.0's svagheder (til #2):**
  - Ingen versionsblok (BTL-014, §9.44).
  - Side 0 med hop-ordet skrives først (BTL-010).
  - Skrivningerne hegnes ikke (BTL-011).
  - Ingen produktblok, så en omdøbt bin til et andet produkt installeres (BTL-015).
  - Ingen nedgraderingsspærre.

**Kontrakten med BTL 1.0** (BTL-014). Den diffes før og efter enhver regenerering, ændring af
linkerscript eller skift af toolchain.

| Binding | Værdi | Kilde (kode læst) |
|---|---|---|
| Filnavn | `FW58403_Ver_<maj>.<min>.bin` i roden. Store og små bogstaver er lige, ingen patch-del og intet suffiks. Den numerisk højeste fil vinder. | `BTL/src/filenameCheck.c:11`, `:32-84`, `:141` |
| Image | Rå bin fra `0x9D000000` (fysisk `0x1D000000`), højst 2 MB | `bootloader_common.h:58`, `:70`, §9.61 |
| Hop-ord | `0x9D000200` ≠ `0xFFFFFFFF` | `bootloader_common.h:71`, `initialization.c:339-341` |
| Config-ord | BTL 1.0's: `FWDTEN=OFF`, `FDMTEN=OFF`, `DMTCNT=DMT31`, `DMTINTV=WIN_127_128`, `WDTPS=PS1048576`, `FNOSC=SPLL`, `POSCMOD=HS`. Appens kasseres. | `BTL initialization.c:77-90`, `app_mz.ld:1249`, NFR-013 |
| Trigger | `0x5048434D` ×4 på `KVA1(0x80000000)`, derefter software-reset. BTL rydder kun ord 0. | `bootloader_common.h:74-76`, `BTL app.c:117-126` |
| BTL's RAM | Fra `0x80000010`, stak i toppen | `btl.ld:276`, BTL-016 |
| Persistent RAM | `.persist` på `0x80000000`, magic ≠ mønster | §9.60 |
| Pin | RA5 aktiv lav, læses af BTL ved hvert reset. Ingen ekstern pull-up, så 2.0 SKAL slå den interne til i MCC (`CNPUA` bit 5) | `BTL user.h:64-67`, `plib_gpio.c:70` (App og BTL) |

**FR-1100 (bootloader-aktivering, §9.59, TIM-22):** Som [D333] FR-1100:
- **Debounce:** Pinnen er lav i mindst 20 ms. Den polles fra ticket i alle vågne tilstande: boot-stien
  fra AC-check til ON7, RUNNING og AC-fault-skærmene (FR-108).
- **Udførelse:** Mønstret skrives ×4 på `KVA1(0x80000000)`, og der laves et software-reset uden
  ordnet OFF (§10.7). Triggeren udløses én gang.
- **Ejerskab:** Registrene ejes af HW-laget (som [D333] `drv_sysio`). Mønster, adresse og længde er
  en kopi af BTL's, og vagten bevogter den (§9.60).

**FR-1101 (byggevagter, §9.60, §9.61):**
- **Kontraktvagten** (`check_btl_contract.py` som [D333]) tjekker:
  - mønster, adresse og længde mod `BTL/src/config/default/bootloader/bootloader_common.h`,
  - at `.persist` ligger først i `kseg0_data_mem`,
  - alignment, størrelse og magic.
- **Postbuild** afviser et image uden for app-flashen, med en laveste adresse ≠ `0x1D000000` eller
  over 2 MB, og skriver da ingen fil. Det fletter en samlet hex med den frosne BTL 1.0-hex.
- **`firmwareVersion`** SKAL have formen `<maj>.<min>` med tal. Postbuild afviser andet, for BTL 1.0
  overser filen tavst. Major 0 er reserveret til testbyg og afvises som `firmwareVersion`.
- **Releasenavnet er reserveret til en release** (beslutning 2026-12-04, Michael):
  - `FW58403_Ver_<firmwareVersion>.bin` dannes kun, når HEAD har tagget `v<firmwareVersion>`, og
    arbejdskopien er ren.
  - Alle andre byg hedder `FW58403_Ver_0.<n>.bin`, hvor `<n>` er antal commits på HEAD. BTL 1.0
    installerer filen, men den taber til enhver release på samme stick.
  - Kan git-tilstanden ikke læses, bliver navnet `FW58403_Ver_0.0.bin`.
  - Et rent HEAD med et andet releasetag end `firmwareVersion` afvises.
  - Ved siden af bin'en lægges en tekstfil med commit, tilstand og `firmwareVersion`.
  - `[BOOT]`-linjen følger samme regel (FR-1202). Postbuild afviser et byg, hvor bin'en og filnavnet
    er uenige: et testbyg uden sin versionstekst, eller en release med et testmærke.

### 4.14 USB-servicestick

_Område 9 (beslutning 2026-11-27)._ Sticken bruges til service: spændingssettingen kan rettes, og
FW og boot-tæller kan læses. Mekanismen er [D333] FR-1300–1303 (§9.38 i [D333], bænkbevist), mens
filnavne, titel og etiketter er Helios 1.0's.

**Legacy (kode læst, `app_usb_cmd.c`, uændret siden `v1.0`).**

- **Filerne:** `/mnt/myDrive1/584_CMD.TXT` læses, og `584_ACK.RTF` skrives (`:40-41`).
- **Gating:** USB kører kun ved `!powerOnFlg` (`tasks.c:93-104`, rettet i hånden). Reelt er det
  opstarten fra AC-check til ON4 og mismatch-skærmen, for i standby sover CPU'en (§9.52).
- **Kommandoer:** `VOLTAGE` eller `VOLT` med `HIGH`, `LOW`, `1` eller `0`, `FW` og `BOOT`. Ukendte
  linjer ignoreres tavst (§9.55). `SN:` er udkommenteret (§9.58).
- **Efter et VOLTAGE-skift** laves et reset, og værdien gemmes før kvitteringen (§9.53, §9.54).
- **Kvitteringen** truncates oven i den gamle, og den har ingen STATUS (§9.56, §9.57).
- Der er ingen synlig respons (§10.6).
- **Afvigelser i 2.0:** §9.52–9.58. Responsen bevares (§10.6). Boot-tælleren står i §9.40.

**FR-1300 (trigger og gating):**
- Ved hvert nyt mount af en USB-MSD-stick læses `584_CMD.TXT` (højst 1 KB).
- **Behandlingen** (ekko af linjerne til loggen, fortolkning og kvittering) sker kun i RUNNING (fra
  ON7 er nået, til en OFF-sekvens starter) og på AC-fault-skærmene (FR-108).
- Et mount under opstart, sluk eller standby venter og behandles én gang, når gaten åbner (§9.52).
- **Gaten** ligger i Application Layer og ikke i genereret kode (NFR-015).
- **VBUS** er altid tændt og kan ikke slukkes (Michael, 2026-11-27). Firmwaren kan derfor ikke
  slukke for en hængende stick. VBUS er strømbegrænset af en PTC (MICROSMD050F), og efter PTC'en
  måles den halve VBUS-spænding på `USB_VBUS_ANA` (RE4). 2.0 overvåger den (FR-1304).
- **Behandlingen** sker i ét tick som i [D333], hvor den er målt til højst ca. 0,9 s (ca. 8 % af
  DMT-perioden). Helios har samme DMT-config (NFR-013). Tallet bevises igen på Helios' bænk.

**FR-1301 (kommandosæt og validering, §9.55):**
- **Kommandoerne** er `FW`, `VOLTAGE=HIGH|LOW` (FR-111) og `BOOT`. `=` og `:` gælder begge, og der
  skelnes ikke mellem store og små bogstaver. Der er ingen `SN:` og ingen `ERROR` (§9.58).
  1.0's skabelon virker: mellemrum som skilletegn, tom `FW:`/`BOOT=` og kommentarlinjer med `#`
  eller `;`, som ignoreres uanset længde (§9.55).
- **Hele filen parses, før noget udføres.** Det, der afviser hele filen uden EEPROM-skrivning, er:
  - en ugyldig, for lang (over 64 tegn) eller ikke-printbar linje,
  - en UTF-8-BOM,
  - en modstridende VOLTAGE.
- Forudsigelige afvisninger afgøres før første skrivning, og udførelsen stopper ved første
  skrivefejl (§9.54).
- **VOLTAGE** skrives kun ved en ændring og slår igennem ved næste tænding. Firmwaren resetter
  aldrig selv, undtagen på fejlskærmen for ulæselig setting (§9.53). Der er ingen
  EEPROM-sletning eller fabriksreset via stick.

**FR-1302 (kvitteringen `584_ACK.RTF`, §9.56, §9.57):**
- **Den gamle kvittering** fjernes ved hvert behandlet mount, før kommandofilen læses. Den nye skrives
  med fjern, opret, skriv og luk, hvor en luk-fejl er en fejl.
- **Indhold i [D333]'s rækkefølge med 1.0's tekster:**
  - de tre titellinjer med `THE GRYPHON HELIOS`,
  - `FIRMWARE VERSION: <firmwareVersion>`,
  - `VOLTAGE SETTING: HIGH|LOW` (den gemte værdi),
  - `BOOT COUNTER: <n>`, når `BOOT` er bedt om,
  - `STATUS: OK|ERROR`,
  - eventuelt `ERROR: …` og `ACTION: Power-cycle required`.
- Der er ingen BOOTLOADER-linje før BTL 2.0 (#2).
- **Servicevejledningen:** Slet `584_ACK.RTF`, før sticken sættes i. Ingen kvittering betyder intet
  svar, og fejldetaljer står i `[USB]`-linjerne (§10.6).

**FR-1303 (boot-tæller):** Står i §9.40 og §4.11 (16 bit LE på `0x84–0x85`), og ellers som [D333]
FR-1303. `BOOT` læser den.

**FR-1304 (VBUS-overvågning, Helios-specifik, beslutning 2026-11-27):**
- **Hvorfor:** Harmony melder hverken detach eller overstrøm (USBH-009). Når PTC'en udløser, ligner en
  kortsluttet stick derfor en stick, der ikke virker. RE4 er den eneste måde at se forskel på.
- **Måling:** `USB_VBUS_ANA` (RE4) er den halve VBUS-spænding efter PTC'en (MICROSMD050F). Den
  samples med ADC'en fra ticket i alle vågne tilstande.
- **Hændelse:** En `[USB]`-linje på UART'en, når VBUS falder under tærsklen, og når den kommer over
  igen. Der er ingen visning og ingen fejlkode, så brugeren mærker ingen ny adfærd.
- **Tærskel, hysterese og samplingsinterval** fastlægges på bænken (BNK-18).
- ADC-kanalen skal sættes op i MCC, ikke i hånden (NFR-015). I 1.0 er RE4 digital, og projektet
  har ingen ADC (§2).

---

## 5. Timing-krav (samlet)

**Numre:** Under TIM-50 er numrene [D333]'s og bruges kun, hvor parameteren har samme rolle som
i [D333]. Værdien er Helios' egen. TIM-50 og op er Helios-specifikke og fordelt i blokke pr.
område: power 50–59, GUI 60–64, IR 65–69, input og volumen 70–74, DAC 75–79 (beslutning
2026-11-27) og I/O-status 80–84 (beslutning 2026-11-30). Helios' ON-trin får ikke [D333]'s TIM-01–05, fordi trinene gør noget andet (§4.1).
IR-poll-vinduet ved opvågning (500 ms, `IR_control.c:34`) udgår i 2.0 og har intet nummer (§9.25).

| ID | Parameter | Værdi | Reference |
|---|---|---|---|
| TIM-04 | ON-trin 5, stabilisering (D333 `T_STAB`: 21/31 s) | 18 000 ms, phono 23 000 ms | `On_Off_Control.c:1028-1029` |
| TIM-08 | Inputskift: hold kort / langt med lukket relæ (D333: 200 / 2000 ms) | 200 / 2000 ms | `MB_IOexp_U26_Control.c:479`. Måles i BNK-07 (§9.11) |
| TIM-09 | Make-before-break: venten pr. skrivning (D333: 1 ms pr. fase) | 2 ms × 6 skrivninger | `Level_Control.c:133-164` |
| TIM-10 | `T_IO_POLL`, poll af status-expanderne ved hændelse (D333 `T_AMP_POLL`: 50 ms) | 50 ms | FR-403, D333 `SVCAMP_T_POLL_MS`. 1.0 læser, når INT er lav, uden et fast interval (`MB_IOexp_U26_Control.c:203-212`) |
| TIM-13 | `T_POLL_IDLE_STOP`, stop efter sidste INT (D333: 400 ms) | 400 ms | FR-403. Findes ikke i 1.0 |
| TIM-15 | Volumen-repeat: første / gentagelse (D333: 400 / 120 ms) | 400 / 120 ms | `screen_Action.c:32-33` |
| TIM-16 | `T_ACTIONVIEW` | 6 s (D333: 6 s) | `app.h:84` |
| TIM-17 | `T_DIM` | 8 s (Helios-værdi bevares; D333: 10 s) | `app.h:85` |
| TIM-18 | IR-overlay og display-view (D333: 3 s) | 3000 ms | `IR_control.c:309`, `:361` |
| TIM-19 | Pickup-stabilisering (D333: 25 s) | 100 × 250 ms = 25 s | `Screen_Pickup_Selection.c:64-65`, FR-850 |
| TIM-20 | DAC-init: settling før `dacSetup` (D333: 500 ms) | 500 ms | `MB_IOexp_U26_Control.c:509-524`, FR-400 |
| TIM-22 | Debounce af bootloader-pin (som D333) | 20 ms | FR-1100, §9.59 (legacy: ingen debounce) |
| TIM-23 | RC5: offset fra flanke / halvbit / ventetid på burst (D333: 448 / 910 µs) | 1333 / 889 µs / 40 ms | `IR_control.c:444-467` |
| TIM-24 | `T_AUTOSTBY` | OFF eller 1–10 t, i trin på 1 t (som D333) | FR-107, FR-815 (ny i 2.0) |
| TIM-25 | `T_AUTOSTBY_WARN` | 30 s (som D333) | FR-816 (ny i 2.0) |
| TIM-50 | ON-trin 1 / 2 / 3 / 4 | 500 / 500 / 1500 / 3000 ms | `On_Off_Control.c:900`, `:910`, `:921`, `:964` |
| TIM-51 | ON-trin 6 / 7 | 1000 / 500 ms | `On_Off_Control.c:1062`, `:1092` |
| TIM-52 | Logo-blink under opstart | 250 ms | `On_Off_Control.c:898` |
| TIM-53 | OFF: mute → forsyninger af / → `#0:00;` / → sleep | 5 / 700 / 50 + 50 ms | `On_Off_Control.c:1112`, `:1121`, `:1137`, `:1168`, `:1179` |
| TIM-54 | Noise-guard ved opvågning | 500 ms | `On_Off_Control.c:16` |
| TIM-55 | Debounce on/off-knap og 12V-link | 20 ms | `On_Off_Control.c:277`, `:743`, `:760` |
| TIM-56 | Debounce af 12V-link (faldende flanke) | 30 ms | `On_Off_Control.c:116` |
| TIM-57 | Poll af venstre forsyning | 10 ms × 5 samples | `On_Off_Control.c:1255-1256` |
| TIM-58 | AC-mismatch: LED skifter / gentjek | 1000 / 200 ms | `ac_check.c:120-121` |
| TIM-60 | `T_SCREENSWAP` | 300 ms | `app.h:86` |
| TIM-61 | Baglys-fade ind/ud (legacy blokerende, 2.0 fra tick, §9.31) | 40 × 50 ms | `Display_Backlight.c:4-24` |
| TIM-62 | Volumen-repeat: stop uden touch-opdatering / maks. antal gentagelser | 250 ms / 84 | `screen_Action.c:34-35` |
| TIM-63 | Fs-visning: hold efter ændring | 350 ms | `screen_Action.c:1023-1056` |
| TIM-65 | RC5: blokering efter Manchester-fejl | 25 ms | `IR_control.c:486` |
| TIM-66 | IR-volumen: forsinkelse før gentagelse (D333 FR-702: 200 ms) | 200 ms (legacy blokerende, 2.0 fra sidste accept, §9.25) | `IR_control.c:795` |
| TIM-70 | Inputskift: venten efter analog mute | 20 ms (blokerende) | `MB_IOexp_U26_Control.c:464` |
| TIM-75 | DAC-init: venten efter volume-rate | 2 × 150 ms (blokerende, FR-400) | `Dac_Control.c:898`, `:907` |
| TIM-76 | Digitalt skift: efter kanal-mute / BCK-toggle / før unmute | 75 + 100 ms / 2 × 5 ms / 30 ms | `Dac_Control.c:926-962` |
| TIM-77 | Digitalt skift: retry-interval / maks. antal (D333 §9.28) | 500 ms / 10 | §9.19 |
| TIM-78 | S/PDIF-Fs: første læsning / retry / maks. retries | 30 ms / 20 ms / 10 | `screen_Action.c:1142-1301` |
| TIM-79 | S/PDIF-Fs: DIR re-init maks. pr. lock / afstand / overvågning under lock | 3 / 600 ms / 200 ms | `screen_Action.c:1142-1301` |
| TIM-80 | Hjerteslag for I/O-status: én læsning af `drv_mbexp` og `drv_dacexp` (D333 `APP_AMPSTATUS_SAFETY_MS`: 1000 ms, intet TIM-nummer) | 1000 ms | FR-403, E13 (§4.10). Findes ikke i 1.0 |

Alle værdier defineres som navngivne konstanter, jf. [CONV] §5.

---

## 6. Fejlkode- og statusmodel

Som [D333] §6, med Helios' fejlkilder og et nyt `$C`-format (beslutning 2026-11-27).

**Statuskoder og lag (1:1 fra [D333]):**

- Hvert modul definerer sin egen `<Modul>_Status_t`-enum ([CONV] §6), hvor `OK = 0`.
- **Hardware-laget** melder transportfejl (timeout, NACK, busy).
- **Service-laget** melder semantiske fejl (verify-mismatch, out-of-range, ikke-initialiseret).
- **Application-laget** beslutter konsekvensen (retry, mute-lås, SYSTEM ERROR, fejlskærm).
- **NFR-030:** Ingen fejl ties ihjel. En ignoreret returværdi er et brud på konventionen, medmindre
  den er castet eksplicit til `(void)` med en begrundelse.

**Fejlkilder i Helios.** Tabellen samler, hvad der allerede er besluttet. Den indfører ingen nye
krav.

| Kilde | Konsekvens | Synlig som | Krav |
|---|---|---|---|
| I2C2 låst (SDA eller SCL) | Mute og relæer kan ikke styres | E11 eller E12, blokerende | FR-830 |
| U26 svarer ikke, selvom I2C2 er fri | Som ovenfor | E13, blokerende | FR-830 |
| U16 eller U20 død (budget brugt) | Output-mute låses på U26 | E21 eller E22, blokerende | FR-830, §9.32 |
| I2C3 låst (SDA eller SCL) | Output-mute låses på U26 | E23 eller E24, blokerende | FR-830, §9.32 |
| DAC-indgangsvalget eskaleret | Retry-budgettet er brugt | E31, ikke-blokerende | FR-830, §9.19 |
| Reboot-loftet er nået | Boot-stien hang for mange gange i træk | E41, ikke-blokerende | FR-830, NFR-013 |
| Boot efter en watchdog-reset | Ingen | E42, ikke-blokerende, og `[WDT]`-linjen | FR-830, FR-1202 |
| AC: venstre forsyning mangler, eller spændingen afviger | De analoge trin tændes ikke | AC-fejlskærmene, ingen E-kode | FR-108 |
| EEPROM-fejl | Statuskode fra `svc_settings`. Der skrives ikke før første vellykkede load | Ingen kode. En låst EEPROM-slave giver E11/E12 | FR-830, §9.43 |
| Touch-fejl (I2C1) | Driveren genstarter I2C1 og slipper et hængende tryk | Ingen kode | FR-830, §9.29 |
| RX-fejl på UART1 | Fejlen ryddes, og rammen tabes | `[UART] rx-fejl <n>` | §9.46 |
| Fejl på servicesticken | Ingen kvittering | Logtekst, ingen kvittering | §9.57 |

- Helios har ingen fejlbit fra effekttrinnet og ingen gemt fejlstatus. [D333] FR-500–515 gælder
  ikke (§4.10, §9.58).

**Fejlstatus over UART (`$C`, beslutning 2026-11-27).** [D333]'s `$C` svarer med effekttrinnets
fejlbyte (`AppError_GetCurrentStatus`, `app_uartcmd.c:207`). Den byte findes ikke i Helios, og
FR-830's 10 koder kan ikke ligge i én byte. Derfor vælger `vv` en side:

| Ramme | Svar | Bit 0 | Bit 1 | Bit 2 | Bit 3 | Bit 4 | Bit 5 | Bit 6 | Bit 7 |
|---|---|---|---|---|---|---|---|---|---|
| `$C:00;` | `#C:xx;` | E11 | E12 | E13 | E21 | E22 | E23 | E24 | E31 |
| `$C:01;` | `#C:xx;` | E41 | E42 | 0 | 0 | 0 | 0 | 0 | 0 |

- `xx` er to hex-cifre med store bogstaver, som [D333] (`%02X`).
- Hver bit er kildens eget latch-flag, før undertrykkelse og kvittering. Bitmasken kan derfor vise
  E13 sammen med E11 og en kvitteret E31, som skærmen ikke viser. Visningsreglerne host-testes i
  `app_health` (FR-830).
- `$C:02;` til `$C:99;` kvitteres kun med `#C:vv;`, som `$6` og `$8`.
- Kan fejlbyten ikke hentes, svares `uart health error` (§9.50).

---

## 7. Test-krav

Som [D333] §7 og [CONV] §11, med Helios' krav (beslutning 2026-11-27). En host-test erstatter ikke
et bænkbevis. Intet er set på hardware, før det er markeret **bænkbevist**.

**Numre:** Som TIM i §5. Under TST-50 er numrene [D333]'s og bruges kun ved samme rolle. TST-05
(fejlfiltrering af effekttrinnets bit) og TST-09 (blæser) udgår, fordi Helios ikke har dem. TST-50 og
op er Helios-specifikke.

**Host-tests (Unity, med mocks for alle drivere og for tiden, NFR-014):**

| ID | Hvad | Krav |
|---|---|---|
| TST-01 | Mute-tilstandsmaskinen: politikker, fuld mute/unmute med tids-mock, transition med hver post-action, generationstælleren (et forældet hold-callback ignoreres), menu-entry og -exit, user-mute på tværs af digitale skift og mute-låsen | FR-310, FR-314, §9.11, §9.13, §9.32 |
| TST-02 | Volumenindekset pr. kanal: grænserne 0 og 84, start- og maxniveau, repeat, balance i 13 trin, level match og AV-indekset 66 | FR-300–305, FR-320, FR-860, FR-355 |
| TST-03 | Inputskift: analog ↔ digital og digital ↔ digital (uden analog sekvens), relæbits, −6 dB og `maxInp` ud fra modulerne | FR-200–207, §9.14 |
| TST-04 | USB-lock-gate: alle fire kombinationer af kabel og lock, statusskift under afspilning og skift mellem USB og S/PDIF | FR-404, FR-405 |
| TST-06 | EEPROM-service: pack og unpack, defaults ved tom EEPROM, update-semantik, persist-guards og fejl ved mock-NACK | FR-1001, FR-1002, §9.42, §9.43 |
| TST-07 | UART-parser: alle kommandoer, ugyldige rammer, grænseværdier, `$C`'s bitmaske (§6), vinduet, RX-fejl, resync på `$` og `uart eeprom error` | FR-1200, §9.45–9.51, §9.64, §9.65 |
| TST-08 | IR: dekoderens `DecodeHalfBits`, kommando → handling, toggle og hold, gating og overlays | FR-700–707, §9.20, §9.66 |
| TST-10 | Power-tilstandsmaskinen: trinenes rækkefølge, guards og tider uden ægte delays | FR-100–106 |
| TST-50 | `app_health`: latch, undertrykkelse, højst 5 koder, kvittering og navigation. Skal også dække `_Static_assert` for `T_bus` | FR-830 |
| TST-51 | Boot-beslutning efter opvågning fra deep sleep, med noise-guarden på 500 ms | FR-120, §9.6 |
| TST-52 | 12V-linket: tænd, faldende flanke og blokering efter en manuel sluk | FR-121 |
| TST-53 | AC-kontrol: majoritet af samples, begge fejlskærme og ulæselig setting med gentjek | FR-108, §9.4 |
| TST-54 | Green bias | FR-410 |
| TST-55 | DAC-modul: init, filtre, status, Fs-visning, moduldetektion og retry med eskalering til E31 | FR-400–403, FR-406, FR-407, §9.19 |
| TST-56 | Servicestick: parsing af kommandofilen, kvittering og afviste linjer | FR-1300–1303, §9.55–9.58 |
| TST-57 | Bootloader-pinnen: debounce, også under opstart | FR-1100, §9.59 |
| TST-58 | GUI-modeller: `%` i et inputnavn, vælgerknapper ud fra modellen, Auto Standby, display-modes og fade fra tick | §9.28, §9.39, FR-107, FR-811, FR-815, FR-816, FR-880–882 |

**Bænktests.** Hver bænktest automatiseres, hvor det kan lade sig gøre:

- Arduinoen er stimulus (IR, 12V-link, knap og relæ, HIL-001), og én proces ejer portene (HIL-002).
- UART'en er orakel (HIL-003). En hændelse, der ikke er bestilt, er en fejl.
- En tabt stimulus gentages og tælles for sig (HIL-004).
- Tænd- og sluk-tests køres både med og uden USB-UART-adapter, og en livsprøve tages i hver
  cyklus (HIL-005).
- Hver runde vurderes på et orakel, der er unikt for netop den stimulus (HIL-006).

| ID | Hvad | Stimulus og orakel | Krav |
|---|---|---|---|
| BNK-01 | Tænd og sluk med 1.0's trin og tider | Knap eller IR fra Arduino. `[BOOT]`, `#0:01;` og `#0:00;` | FR-100, FR-105, §5 |
| BNK-02 | Standby og opvågning: deep sleep, IDLE og 12V-linket | Link og IR fra Arduino. Boot-linjen skal skelne deep sleep fra POR og DMT-reset | FR-120, FR-121, §4.1 |
| BNK-03 | AC-kontrol: sample-antal og afstand | Manuel | FR-108, §9.4 |
| BNK-04 | RCON-baseline ved en kendt POR og en kendt MCLR | Relæ eller manuel. Boot-linjen | §4.12 |
| BNK-05 | Watchdog og reboot-loft | `$W:01;`–`$W:04;`. `[WDT]`-linjen og `$C:01;` (E41, E42) | NFR-013 |
| BNK-06 | Fejlveje: E13 og E21–E24 | `$N` og `$I`. `$C:00;` og SYSTEM ERROR-skærmen. Hvordan en låst bus fremkaldes, fastlægges i testplanen | FR-830, §6 |
| BNK-07 | Mute: ventetiden efter niveau 0, dæmpningen ved indeks 0 med lukket input-relæ og servoens indsvingningstid efter et DC-spring | Måling | §9.11, TIM-08 |
| BNK-08 | IR-spam under volumenskift | IR fra Arduino. UART | §9.12 |
| BNK-09 | User-mute holder ved skift til S/PDIF | IR fra Arduino. UART og måling af stilhed | §9.13 |
| BNK-10 | Phono gendannes uden DAC-modul | Manuel, Helios med kun phono-modul | §9.14 |
| BNK-11 | IR-tiderne på Helios' modtager | IR fra Arduino med tider på grænsen. IR-hændelseslinjen | §9.20 |
| BNK-12 | DAC-modulet mod de ægte chips og USB-lock | Audio Precision og UART | FR-400–406 |
| BNK-13 | Make-before-break uden pop | Lytte- og målingstest | FR-301 |
| BNK-14 | Servicesticken | Stick-filer. Kvitteringen og en unik UART-linje pr. runde | §4.14 |
| BNK-15 | DDR2 | `$M:vv;`. Resultatlinjen | §9.50 |
| BNK-16 | Langtidstest med tilfældige tænd/sluk og standby | Arduino og UART som BNK-01 og BNK-02, med seed i loggen | HIL-003 |
| BNK-17 | EEPROM-endurance | Som [D333] | FR-1001 |
| BNK-18 | VBUS-overvågning | En last, som Arduinoen kobler på VBUS via et relæ, så PTC'en udløser og kommer igen. `[USB]`-linjerne for fald og genkomst | FR-1304 |
| BNK-19 | Fs følger kilden uden inputskift | Fs skiftes på USB- og S/PDIF-kilden uden at skifte input, også efter en tur på et analogt input. Den viste Fs skal følge kilden inden for TIM-80. UART-oraklet for Fs fastlægges i testplanen. I 1.0 viser `IO_EXP_INT`-niveauet, om INT hænger lav | §9.63, FR-403, FR-406 |
| BNK-20 | DC ved indkobling med en rigtig kilde | Cd-afspiller og streamer som kilde. Audio Precision har en trafo i udgangen og viser ikke problemet. DC-koblet scope på udgangen ved inputskift, user-mute og unmute, vol-op fra 0, menu ind og ud og tænding. Sammenlignes med 1.0. En generator med DC-offset giver et gentageligt spring, og Arduinoen kan sende IR for mute og inputskift med UART som tidsstempel | §9.11, FR-202, FR-310 |

---

## 8. Migrerings- og genbrugskilder

D333-løsninger går forud for nyudvikling (§1). Helios-parametre kommer fra [LEGACY].

| Emne | Kilde | Genbrug | Status i D333 |
|---|---|---|---|
| Eksekveringsmodel, superloop med flag-ISR'er | [D333] NFR-010/011, `SW_U3_REBUILD` | Mekanisme 1:1 | Intet eget bænkissue. Bærer alle paritetstest på bænken (D333 #52–#56) |
| DMT-watchdog og reboot-loft | [D333] NFR-013 | 1:1, undtagen RCON-rydningen, som følger §4.12 (WDT-005) | Bænkbevist 2026-10-21 ([D333] NFR-013) |
| Auto Standby | [D333] FR-107, FR-815, FR-816 (`app_standby.c`) | 1:1 (#1) | Bænkbevist 2026-06-30 med midlertidig tidsskala (D333 #115) |
| Power-sekvenser som tick-baseret state machine | [D333] `svc_power.c` | Mekanisme; trin og tider fra Helios (§4.1) | Bænkbevist 2026-06-25, fuld on/off-paritet (D333 #52) |
| Standby i deep sleep/IDLE med opvågning via INT0/CN | Ingen i [D333] | Helios-specifik, bygges ud fra [LEGACY] | — |
| Volumen-attenuator med make-before-break | [D333] FR-300–306, `drv_volctl`, `svc_volume` | Mekanisme. Helios har to expandere (L/R), indeks 0–84, tre MBB-faser og balance (§4.3) | Bænkbevist (D333 #54, M9-paritet med Audio Precision) |
| Ikke-blokerende mute og inputskift med hold på 200/2000 ms | [D333] FR-202, FR-310–316, `svc_mute`, `svc_input`, `app_audio_ctrl` | Mekanisme. Helios' inputs, relæbits og −6 dB-inputs (§4.2) | Bænkbevist (D333 #54, #170, #174, #175) |
| AV-bypass og level match i volumenkonteksten | [D333] FR-302, FR-355, `SvcVolume_SetContext` | Mekanisme. Helios' AV-inputs 3/4 og indeks 66 | Bænkbevist (D333 #169) |
| DAC-modul: init, digitalt skift, lock-gate, filtre og status | [D333] FR-203, FR-400–406, `drv_es9039`, `drv_ak4118`, `drv_u26`, `svc_dac` | Mekanisme og registersekvenser 1:1. Helios' input-numre 7–11 og S/PDIF-Fs fra Helios' tilstandsmaskine (§9.15) | Bænkbevist (D333 #53, Audio Precision, lukket 2026-07-09) |
| Retry af fejlet digitalt skift | [D333] §9.28, `svc_dac` | 1:1 (§9.19) | Host-verificeret (D333 #234, #245, #408) |
| Green bias | Ingen i [D333] | Helios-specifik, bygges ud fra [LEGACY] (FR-410) | — |
| IR: RC5-dekoder, toggle, hold og overlays | [D333] FR-700–704, `drv_ir_rc5`, `app_ir`, `gui_remote_view` | Mekanismen 1:1 med RC5X og Helios' tider (§9.20–9.25). Power-koderne og opvågning fra standby er Helios-specifikke (FR-706) | Bænkbevist (D333 #56, #162, #280 del B) |
| IR-kilde | [D333] FR-705, `app_settings`, `gui_ir_source` | 1:1, gemmes straks (§9.27) | Bænkbevist 2026-06-30, front/bag (D333 #56) |
| SYSTEM ERROR med fejlkoder | [D333] FR-530, §9.41, `app_health`, `gui_system_error` | Mekanismen 1:1. Kodetabellen er Helios' (FR-830), med E22–E24 og hjerteslag på U26 | Host-testet (`test_app_health.c`). Skærmen er bænkbevist for E21, E11 og E42 (D333 #392) |
| Mute-lås ved død volumen-expander | [D333] §9.40, `SvcMute_LockMuted` | 1:1, men udløst af U16/U20 og I2C3 (§9.32) | Bænkbevist 2026-10-27 (D333 #366) |
| GUI: skærmkatalog, skift, display-modes og PWM | [D333] FR-800–816, `gui_*`, `gui_bridge` | Mekanisme. Helios' skærme, `T_DIM` = 8 s og overlays (§4.10) | Intet samlet GUI-paritetsissue. Skærmene er host-testet og target-bygget, og `gui_stubs` er regenereret med 0 stubs (D333 #45, #51). Delvist bænkbevist: Auto Standby (D333 #115), IR-overlays (D333 #56) og SYSTEM ERROR (D333 #392). Skærmene bruges i paritetstestene (D333 #52–#56) |
| Pickup og AV i level match | [D333] FR-850, FR-861 (§9.42–9.43 i [D333]) | 1:1. Pickup bruger Helios' relæbit og tider (§4.10) | Pickup ved opstart er bænkbevist 2026-11-03 (D333 #421), og ugyldig `pickupSel` → MM er regressionstestet på bænken (D333 #424). AV gråtonet i level match er bænkgodkendt 2026-11-03 (D333 #172). Fejlvejene i #421 er kun host-testet |
| Persistens: driver, persist-guards og fabriksreset | [D333] FR-1000–1012, `svc_settings`, `drv_eeprom` | Mekanisme. Helios' layout og adresser (§4.11) | Bænkbevist 2026-07-01: layout, blank chip, gemmetidspunkter, 0xFF-fejlstatus og fabriksreset (D333 #55). Rollback ved fejlet fabriksreset er kun host-testet (D333 #403, #411) |
| UART-testinterface med én ejer af UART1 | [D333] FR-1200, FR-1201, `drv_uart1`, `app_testcmd` | Mekanisme og resultatformater. Linjen er 115200 som i Helios 1.0 (§4.12) | Host-testet (`test_drv_uart_test.c`), bænkbevist 2026-10-23 (D333 #265) |
| USB-servicestick | [D333] FR-1300–1303, `drv_usbmsd`, `svc_usb`, `app_usbcmd` | Mekanisme. Filnavne og tekster fra Helios 1.0. Boot-tælleren er 16 bit på `0x84–0x85` (§4.14) | Host-testet, bænkbevist 2026-10-23 og 2026-11-03 ([D333] §9.38) |
| DDR2-genkalibrering efter start af USB-PHY'en | [D333] `drv_ddr`, `check_ddr_contract.py`, USBH-010 | 1:1. Er nødvendig, fordi framebufferen ligger i DDR, og USB kører i RUNNING (FR-1300) | Bænkbevist: fuld `DDR_Initialize()` efter PHY-start gav 0–5 fejl af 524288 (D333 #249, PR #262) |
| Bootloader-aktivering og persistent RAM | [D333] FR-1100, `app_core`, `drv_sysio`, `check_btl_contract.py` | Mekanisme. Kontrakten er BTL 1.0's (§4.13), og aktiveringen gælder i alle vågne tilstande (§9.59). Vagten peger på Helios' `BTL/src`. Hvis bootloaderens header mangler, fejler den, for BTL ligger i samme repo. D333's vagt springer over med exit 0 | FR-1100 er host-testet (`test_app_core.c:315`). Persistent RAM er bænkbevist 2026-10-21. Vagten er en ctest i CI og er tjekket negativt mod ændret felttype og magic |
---

## 9. Bevidste afvigelser fra legacy

De fleste punkter er afvigelser i **implementering** og ikke i adfærd. Punkter, der ændrer
adfærd, er markeret **(adfærd)**.

1. **Intet arbejde i ISR (NFR-010).** Opvågning (`wakeUp`, IR-poll, debounce), skærmskift og
   backlight ved timeout samt bootloader-aktivering flyttes fra ISR til main-loopet. Den
   synlige adfærd (tider og rækkefølge) bevares. Kilde: tabellen i §3.2.
2. **Gating i `tasks.c` flyttes til Application Layer (NFR-015).** GLCD opdateres som i 1.0
   kun ved ON, opstart eller AC-fejl. USB følger ikke længere `!powerOnFlg`, men gaten i §9.52.
3. **(adfærd) UART-RX læses i alle vågne tilstande** (beslutning 2026-11-27, præciseret af §9.51
   i område 8). Legacy læser kun RX i `APP_STATE_IDLE` og på action- og simple-view-skærmen efter
   opstart (`app.c:192`, `:214`, `:280`). Ellers bliver bytes liggende og giver overrun (§9.46).
   - **2.0:** RX tømmes i alle tilstande, hvor MCU'en er vågen, så der aldrig opstår overrun.
   - **Udførelse:** Kommandoer udføres kun i vinduet i §9.51 og FR-1200. Uden for vinduet kasseres
     bytes uden svar.
   - Den oprindelige formulering i område 2 ("altid aktiv, afvises med fejlramme, livsprøven svarer
     altid") er erstattet af §9.51.
4. **AC-kontrollen afgøres ved majoritet** (beslutning 2026-11-27). Legacy afgør spænding og
   "venstre forsyning mangler" på ét sample af `AC_RESULT` og `AC_RESET`. Den såkaldte
   50 ms-ventetid er i praksis 10 tik × 100 µs (`ac_check.c:94-98`, `:195-197`, `:107`).
   2.0 genbruger [D333] `SvcSystem_MeasureAcVariant` (`svc_system.c:68-113`: 9 samples med
   100 µs imellem, majoriteten afgør) og bruger samme majoritet på `AC_RESET`. Den synlige
   adfærd er den samme. Sample-antal og afstand skal bænktestes (D333 §11.9).
5. **(adfærd) Spændingssettingen seedes ved første boot** (beslutning 2026-11-27), som
   [D333] FR-111.
   - **Legacy:** Er feltet tomt (`0xFF`), bruges HIGH, og der skrives intet
     (`On_Off_Control.c:1207-1209`). En uprogrammeret enhed på et LOW-net viser derfor
     mismatch-skærmen.
   - **2.0:** Den målte majoritetsværdi (§9.4) skrives i feltet, og `SP_RELAY` sættes efter
     den.
   - **Ingen seeding uden venstre forsyning:** Mangler venstre forsyning (`AC_RESET` lav ved
     majoritet), seedes der ikke, og `leftPowerMissingScreen` vises som i legacy.
   - **Gemt værdi gælder:** Bagefter er EEPROM-værdien autoritativ, så et senere net med en
     anden spænding giver stadig mismatch.
   - **Omprogrammering:** sker via USB-stick som i dag.
6. **Noise-guarden udløber på et tick** (beslutning 2026-11-27).
   - **Legacy:** Udløbet tjekkes kun, når `wakeUp()` kaldes igen (`On_Off_Control.c:777`),
     og det sker kun ved en ny IR- eller INT0-hændelse eller et nyt knaptryk. Efter en
     støjopvågning uden en sådan hændelse bliver MCU'en vågen i standby (kode læst, ikke set
     på bænken).
   - **2.0:** Guarden evalueres i hvert tick i standby, så enheden altid er tilbage i sleep
     senest `NOISE_GUARD_MS` = 500 ms efter en opvågning uden en gyldig årsag.
   - **Synlig adfærd:** uændret.
7. **Udfald af venstre forsyning udløser sluk i hver ON-periode** (beslutning 2026-11-27).
   - **Legacy:** Låsen `OffSeqDoneFlg` nulstilles aldrig (`On_Off_Control.c:1270`, `:1304`).
     Deep sleep nulstiller den via reset, men IDLE-vejen gør ikke. Efter en manuel sluk med
     aktivt 12V-link ignoreres et nyt udfald derfor i næste ON-periode.
   - **2.0:** Låsen nulstilles ved starten af hver ON-sekvens.
   - **Vagten er aktiv i hele opstarten** (beslutning 2026-12-01, #7). Legacy poller først fra
     ON4, fordi `app.c:166-169` springer pollen over, så længe `wakeUpFlg` er sat, og den ryddes
     først i `initOnSekvens4()` (`On_Off_Control.c:946`). 2.0 accepterer udfaldet fra ON1, som
     for 12V-linket (FR-106c).
8. **OFF gemmer kun uden for opstart** (beslutning 2026-11-27), som [D333] FR-105.
   - **Legacy:** Input og digital setup gemmes ved hver OFF, også under opstart
     (`On_Off_Control.c:1106-1107`). EEPROM læses allerede i `initAmp()` (`:622`), men under
     opstart kan RAM afvige fra EEPROM. Fx sætter ON5 `curInp` til 1, hvis det input, der
     var valgt sidst, kræver et modul, der mangler (`:1018-1024`).
   - **2.0:** Der gemmes kun, når indstillingerne er indlæst og opstarten er afsluttet.
9. **Død power-kode videreføres ikke** (beslutning 2026-11-27). Kun den levende AC-vej
   (`ACCHK_*`, §4.1) er spec. Følgende kan ikke nås og overføres ikke:
   - `APP_LEFT_AC_ERROR`, som kun sættes i den udkommenterede
     `WaitFor_AC_RESET_High_100ms` (`On_Off_Control.c:511`, `:520`). Dermed er
     `updateLeftAcMissingScreen` (`:449`, `app.c:266-268`), grenen i OFF (`:1143-1148`) og
     betingelsen i `initAmp` (`:600`) også døde.
   - `AC_CHECK()` (`:403-447`).
   - Mismatch-grenen i `onOffSekvens` (`:1231-1238`), fordi `ACCHK_Done()` kun er sand ved
     et OK-resultat.

   Ingen adfærd ændres.
10. **(adfærd) Relæ-indekset har altid loft ved 84** (beslutning 2026-11-27).
    - **Legacy:** På et digitalt input uden digital gain er indekset `curLvl + bal`, uden
      loft (`Level_Control.c:60-61`). Ved niveau over 78 med balance til siden når det op
      til 90. Tabellerne har kun 85 indgange (`ui_globals.c:134-150`), så koden læser uden
      for tabellen og skriver tilfældige relæ-bytes (kode læst, ikke set på bænken).
    - **2.0:** Alle veje har loft ved 84, som den analoge vej og vejen med digital gain
      (`:52-55`, `:68-72`).
11. **(adfærd) Mute er niveau 0, og input-relæet står lukket, mens indgangsservoen falder til
    ro** (beslutning 2026-12-16, Michael, #60).
    - **Problemet:** En kilde kan have en lille DC på udgangen. Når et input-relæ lukker,
      skal indgangsservoen trække den på plads, og det tager tid. Skrives niveauet lige
      efter, kommer DC-springet igennem.
    - **Legacy:** Mute åbner kun input-relæerne, og ved digitalt input mutes DAC-kanalen
      også. Volumenrelæerne bliver stående (`MB_IOexp_U26_Control.c:230-271`). Ved et
      inputskift lukkes det nye relæ først, når mute-vinduet udløber, og niveauet skrives
      lige efter (`:547-555`). Det nye input møder derfor det gamle inputs relæ-indeks, og
      servoen får ingen tid.
    - **2.0:**
      - **User-mute (front og IR):** Niveauet sættes til 0. Input-relæerne røres ikke. På et
        digitalt input mutes DAC-kanalen også (§9.13). Unmute gendanner niveauet.
      - **Inputskift:** Det nye relæ lukkes før holdet, og niveauet skrives, når holdet
        udløber (FR-202).
      - **Fejl:** Kan niveau 0 ikke skrives, åbnes input-relæerne (NFR-005, §9.32).
      - Output-mute-bitten (U26 bit 7) bruges stadig kun i power-sekvenserne.
    - **Udvej, hvis indeks 0 ikke dæmper nok** (aftalt 2026-12-16, Michael). Måles i BNK-07:
      - **Mute:** Niveauet sættes til 0, og derefter åbnes input-relæerne.
      - **Unmute:** Input-relæet lukkes, og et hold som ved inputskift (TIM-08) løber med
        relæet lukket. Når holdet udløber, skrives niveauet (`curLvl` eller AV). Niveauet
        KAN rampes op i stedet for at blive skrevet i ét trin.
      - Under holdet kan kilden høres svagt, og det er accepteret. Input-relæets mekaniske
        lyd giver brugeren respons med det samme, selv om niveauet først kommer efter holdet.

      Inputskiftet (FR-202) er det samme i begge udfald.
    - **Ikke afgjort:** input-relæerne ved niveau 0 (§11.8) samt menu-mute og tænding
      (§11.9). Indtil da gælder FR-305 og FR-314, som de står.
    - **Forhold til [D333]:** `svc_mute` (FR-311) genbruges som tilstandsmaskine, men
      rækkefølgen afviger. [D333] sætter niveauet til 0 og åbner derefter relæet, fordi det
      beskytter udgangsrelæerne i en integreret forstærker. Helios er en forforstærker, og
      her vejer servoens tid tungest.
    - **Tider:** Holdet (TIM-08) er servoens tid. De 2000 ms er legacy's tal og skal
      begrundes med en måling af servoens indsvingningstid. Ventetiden efter niveau 0 er
      [D333]'s 3 ms (TIM-06). Begge måles på Helios (BNK-07).
    - **Bænktest:** BNK-07 og BNK-20. Forudsætningen for user-mute med lukket relæ er, at
      indeks 0 dæmper nok. Gør den ikke det, gælder udvejen ovenfor.
12. **Ingen IR-guard under make-before-break** (beslutning 2026-11-27), som [D333] §9.19.
    - **Legacy:** IR-interruptet er slået fra under hele volumensekvensen, ca. 12 ms
      (`Level_Control.c:126`, `:165`).
    - **2.0:** Volumensekvensen slår ikke IR fra. Beskyttelsen går den anden vej: IR-ISR'en
      sampler i ca. 24 ms (§9.20), og en bus-guard udsætter dekodningen, mens en
      I²C-transaktion kører, som [D333] §9.19 (`DrvIrRc5_SuspendDecode`). En IR-frame, der
      tabes under et volumenskift, accepteres.
    - **Evidens:** [D333] #173 er verificeret på bænken: 18 s med tung IR-spam gav 111 rene
      MBB-par og ingen korruption.
    - **Bænktest på Helios:** Testen gentages med IR-spam under volumenskift. Den kan
      automatiseres med en Arduino som IR-kilde og UART som orakel.
13. **(adfærd) User-mute holder på tværs af digitale inputskift** (beslutning 2026-11-27).
    - **Legacy:** `setDigitalInput()` unmuter DAC-kanalen på S/PDIF-grenen uden at se på
      `muteFlg` (`Dac_Control.c:957`). Ved user-mute på et digitalt input er relæerne
      lukkede, og ved digital → digital springes det analoge mute over (§4.6). Der spiller
      derfor lyd, mens mute vises (kode læst). **Set i marken** (Michael 2026-11-30, §11.3): ved
      skift mellem digitale inputs unmutes der, selv om mute stadig vises.
    - **Legacy, samme årsag:** `setInputRelay()` muter og unmuter DAC-kanalen på et digitalt
      input, hver gang holdet udløber, og når niveauet forlader 0
      (`MB_IOexp_U26_Control.c:424-429`, `Level_Control.c:102`). Det giver et mute-blip og
      150 ms blokering. USB unmutes her med kabel tilsluttet, men uden at se på lock.
    - **2.0:** DAC-kanalen unmutes kun ét sted, i `svc_mute` (§9.11). Det sker, når holdet er
      udløbet, der ikke er user-mute, og der er lock, hvis inputtet er USB (FR-404 i [D333]).
      Der er intet ekstra mute-blip, og USB unmutes aldrig uden lock.
      `svc_dac`'s valg af input efterlader kanalen mutet. [D333's `SvcDac_SelectInput`
      unmuter selv efter S/PDIF-sekvensen (`svc_dac.c:250-251`), og `svc_mute` muter ikke DAC'en
      igen. Det er harmløst på D333, hvor user-mute er udgangsrelæet (`DrvU21_SetMuteRelay`). I
      Helios muter user-mute med niveau 0 og DAC-kanal (§9.11), så unmuten fjernes fra
      `svc_dac` (tjekket mod `origin/main` `fe1787d` 2026-11-30).]
    - **Bænktest:** mute, skift til et S/PDIF-input og mål, at der er stille. Den kan
      automatiseres med en Arduino som IR-kilde og UART som orakel.
14. **(adfærd) Phono-inputtet gendannes også uden DAC-modul** (beslutning 2026-11-27).
    - **Legacy:** `handlePhonoConfiguration()` kaldes ikke (`On_Off_Control.c:1045`), så
      `maxInp` er 5, når ON5 validerer inputtet (`:978`, `:1020`). Med phono-modul og uden
      DAC-modul bliver et gemt input 6 derfor til input 1, og phono-tiden på 23 s
      (`:1031`) bruges aldrig (kode læst, ikke set på bænken).
    - **2.0:** `maxInp` afledes af begge moduler, før inputtet valideres, som [D333] FR-110.
      Phono gendannes og får phono-tiden i ON5 (FR-200).
    - **Bænktest:** Helios med kun phono-modul, input 6 valgt, sluk og tænd.
15. **S/PDIF-Fs opsamles uafhængigt af skærmen** (beslutning 2026-11-27).
    - **Legacy:** `DIR_FS_AcqTask` kaldes kun fra `updateActionScreen()`
      (`screen_Action.c:1363-1367`). Kommer lock, mens en anden skærm vises, sker der ingen
      re-init af DIR'en ved lock-flanken, og Fs læses ikke.
    - **2.0:** Helios' tilstandsmaskine kører i `svc_dac` i hvert tick, uanset skærm
      (NFR-010, NFR-015). Tiderne er som i legacy (§4.6). GUI'en læser kun resultatet.
      [D333 har sin egen Fs-læsning, `SvcDac_GetSpdifFsHz`. Michael har valgt at
      bevare Helios' tilstandsmaskine.]
    - **Synlig adfærd:** uændret på action-skærmen. Fs er korrekt fra første visning efter
      et skærmskift.
    - **Bemærk:** Lyden går gennem DAC'ens S/PDIF-dekoder, og DIR'en bruges kun til Fs
      ([D333]'s handoff). Det er ikke bekræftet på Helios.
16. **Fs-opslag tjekkes mod tabellens længde** (beslutning 2026-11-27).
    - **Legacy:** DIR'ens Fs-felt er 0–15, men `dacFsTabel` har kun 15 indgange
      (`ui_globals.c:61-76`). Værdien 15 læser ud over tabellen, sandsynligvis ind i
      `usbFsTabel`. USB-tabellen er erklæret med 16 indgange, men kun 15 er udfyldt
      (`:78-93`), så USB-Fs 15 viser en tom streng.
    - **2.0:** Værdier uden en indgang vises som "NA", som `dacFsTabel` indgang 13.
17. **Død DAC- og statuskode videreføres ikke** (beslutning 2026-11-27), som §9.9. Følgende
    kan ikke nås eller har ingen virkning, og det overføres ikke:
    - `lockedButNoFs_Callback` (`screen_Action.c:320-324`), som registreres ingen steder,
      og grenen i `updateActionScreen` (`:1415-1423`).
    - `dsdFilter`: `dacSetDSDFilter()` og begge knapper er tomme (`Dac_Control.c:686-689`,
      `Screen_Digital_Setup.c:63-64`). EEPROM-byte 0x08 bliver **reserveret**. 2.0 læser og
      skriver den ikke, og layoutet fra 1.0 bevares (§4.11).
    - Fejlstatus-skelettet: `errorCheckFlg` (`On_Off_Control.c:974`, `:1110`),
      `saveErrorStatus` og `getErrorStatus` (`eeProm_Functions.c:371-386`) og de
      udkommenterede fejlbits (`MB_IOexp_U26_Control.c:678-679`).
    - `handlePhonoConfiguration()` (`MB_IOexp_U26_Control.c:486-507`), som erstattes af
      §9.14.

    Ingen adfærd ændres.
18. **(adfærd) Green bias på AV følger det faste indeks 66** (beslutning 2026-11-27).
    - **Legacy:** Bias vælges ud fra `curLvl` (`MB_IOexp_U26_Control.c:365-389`). På AV står
      relæerne fast på 66 (§4.2), men bias følger det skjulte `curLvl`. Det kan give LOW,
      mens udgangen står højt.
    - **2.0:** På et AV-input vælges bias ud fra 66. På alle andre inputs bruges `curLvl`
      som i legacy (§10.3).
19. **(adfærd) Et fejlet digitalt skift prøves igen** (beslutning 2026-11-27), som [D333]
    §9.28.
    - **Legacy:** `setDigitalInput()` skriver DAC-registrene uden at tjekke resultatet
      (`Dac_Control.c:926-962`). Fejler en skrivning midtvejs, kan DAC'en blive mutet på det
      gamle input, mens det nye vises.
    - **2.0:** Fejler FR-203 eller lock-gaten (FR-404), husker `svc_dac` det ønskede input og
      prøver hele DAC-delen igen hver 500 ms, højst 10 gange. Budgettet gælder både transiente
      fejl og NACK, for én NACK kan være et glitch på I²C2 ([D333] #408). Kun en
      programmeringsfejl (`ERR_PARAM`) eskalerer straks. Tjekket for, om DAC'en svarer, lukker
      stadig på én NACK, men det er selvhelende og bruger ikke budgettet ([D333] #312). Et nyt
      skift starter med fuldt budget, og et skift til et analogt input annullerer ønsket.
    - **Synlig adfærd:** Mens skiftet venter eller er eskaleret, vises "NO SIGNAL" (FR-406).
      En eskalering vises som E31 på SYSTEM ERROR-skærmen (FR-830, beslutning 2026-11-27), som
      [D333] FR-530. [D333] dæmper desuden hængelås-ikonet. Det er ikke afgjort for Helios.
    - **Evidens:** host-verificeret i [D333] (`test_svc_dac.c`, #234, #245, #408).
20. **IR samples i CN-ISR'en som [D333]** (beslutning 2026-11-27).
    - **Legacy:** ISR'en sætter kun et flag, og main-loopet dekoder senere ud fra antagelsen
      om, at det står på den første faldende flanke (§4.9). Kører main-loopet længe, rammer
      samplingen forkert (udledt, ikke målt). Dekodningen blokerer main-loopet i 24–90 ms
      pr. frame.
    - **2.0:** [D333]'s mekanisme 1:1 (`drv_ir_rc5`): sampling i CN-ISR'en på faldende flanke
      med interrupts slået fra og en `CONVENTION-EXCEPTION` (NFR-010, NFR-011). Synkroniseringen
      er bundet af CORETIMER, interrupt-tilstanden gendannes ved hver udgang, og der er en
      bus-guard mod I²C (§9.12). Den rene `DecodeHalfBits` er host-testet.
    - **Helios-tilpasning:** RC5X (kommando 64–127) sendes videre, så 123 og 124 virker.
      [D333 kasserer kommandoer over 63.]
    - **Tider:** [D333]'s 448 / 910 µs er afstemt efter D333's modtager. Helios' tider
      bevises på Helios' egen modtager. Helios 1.0's 1333 / 889 µs (§5) er udgangspunktet.
    - **Bænktest (kan automatiseres, HIL-001/003):** En Arduino med IR-LED sender alle
      kommandoer som RC5 og RC5X med hold og toggle, også under volumenskift. Firmwarens
      UART-hændelseslinje er oraklet, og ingen frame må tolkes forkert.
21. **(adfærd) I standby tæller kun 12 og 123** (beslutning 2026-11-27).
    - **Legacy:** `PollIrForOn` sender hver frame gennem hele `handleIrCommand`
      (`IR_control.c:42-64`, `:709-847`). Volumen og direkte inputvalg ændrer derfor
      `curLvl` og `curInp` i standby, og display-logikken kan køre (udledt, ikke set på
      bænken).
    - **2.0:** I standby er 12 (`com_on_off`) og 123 (`com_power_on`) de eneste gyldige
      tænd-årsager fra IR. Alle andre frames kasseres uden sideeffekter.
    - **Test:** på host. Alle andre kommandoer sendes i standby, og tilstanden skal være
      uændret.
22. **(adfærd) Under opstart virker kun IR-sluk** (beslutning 2026-11-27).
    - **Legacy:** `wakeUpFlg` ryddes i ON4 (`On_Off_Control.c:946`), og derefter blokerer
      `handleIrCommand` kun i menuen (`IR_control.c:716-730`). Volumen, input, mute og
      overlays virker derfor i ON5–ON7, mens enheden er mutet (udledt).
    - **2.0:** Fra ON1 til ON7 ignoreres al IR undtagen 12 og 124. De slukker fra ON4, som
      on/off-knappen (FR-106). Gatingen er [D333]'s (D333 FR-102, FR-703, bænkbevist i
      D333 #280 del B), og sluk-muligheden er Helios'.
    - **Test:** på host. Volumen sendes i ON5, og `curLvl` skal være uændret. 124 i ON5 skal
      starte OFF-sekvensen.
23. **(adfærd) Et inputvalg, der intet ændrer, gør intet, fra alle kilder** (beslutning
    2026-11-27, udvidet til touch og UART 2026-11-30).
    - **Legacy (kode læst 2026-11-30):**
      - **IR:** Et direkte valg sætter `irInputChangeFlg`, også når `curInp` ikke ændres. Det
        gælder kode 6 uden phono-modul og valg af det aktuelle input (`IR_control.c:146-150`).
        Flaget kører `setInput()` (`screen_Action.c:1357`, `Screen_SimpleView.c:55`), men den
        returnerer straks ved `curInp == oldInp` (`MB_IOexp_U26_Control.c:458`). `oldInp`
        sættes ved tænding (`On_Off_Control.c:1091`). Lyden røres ikke. GUI'en skriver det
        samme navn og panel igen (`Screen_SimpleView.c:46-56`, `screen_Action.c:1350-1357`).
        Der vises intet overlay. `keyAccept` genstarter T_DIM og T_ACTIONVIEW (FR-707,
        `IR_control.c:513-541`). En kode over maxInp sætter hverken flaget eller `keyAccept`
        (`:146-158`).
      - **Touch:** Knappen for det valgte input er disabled (`screen_Action.c:616`), og
        `setInput()` ville alligevel returnere straks.
      - **UART:** `$2` kører altid `muteOn()`, relæ, 50 ms og `muteOff()`
        (`uart_control.c:353-357`), også ved genvalg og ved en værdi over maxInp. Det er den
        eneste vej med et lydudfald (§9.47).
    - **2.0:** Alle kilder går gennem [D333]'s `AppAudioCtrl_SetInput` (FR-207). Et input,
      der ikke findes, afvises, før der sker noget, som [D333] #91
      (`AppCommands_IsDirectInputAllowed`). Ved et genvalg sker der intet, for
      `AppAudioCtrl_SetInput` returnerer ved `from == inp`, og
      `SvcInput_NeedsAnalogMuteSequence` er `false` (`svc_input.c:27`, tjekket mod
      `origin/main` 2026-11-30). [D333] sætter heller ikke `s_dirty` ved et genvalg, så GUI'en
      røres ikke (`app_audio_ctrl.c:307-310`, `fe1787d`, tjekket 2026-11-30). For IR genstarter
      enhver gyldig frame T_DIM og T_ACTIONVIEW, også når handleren afviser eller intet ændrer
      (FR-707, beslutning 2026-11-30).
    - **Synlig adfærd:** For IR og touch ingen ændring i lyden og intet nyt på skærmen. En
      IR-kode over maxInp genstarter nu T_DIM og T_ACTIONVIEW, hvad den ikke gjorde i 1.0. Via
      UART forsvinder 1.0's mute-puls på 50 ms ved genvalg og ugyldig værdi.
    - **Test:** på host for alle tre kilder.
24. **(adfærd) Et tryk på et IR-overlay genstarter 3 s-timeren** (beslutning 2026-11-27).
    - **Legacy:** På Filter-, DSD-LP- og Gain-overlayet ændrer et tryk værdien, men timeren
      genstartes ikke (`IR_control.c:356-426`). Overlayet lukker 3 s efter første tryk. På
      Display-overlayet genstartes timeren (`:335-341`).
    - **2.0:** [D333]'s `gui_remote_view` 1:1. Et tryk på overlayet udfører handlingen,
      viser overlayet igen med den nye værdi og genstarter timeren. Det gælder for alle
      fire overlays. Bænkbevist i [D333] #56.
25. **IR blokerer ikke main-loopet** (beslutning 2026-11-27).
    - **Legacy:**
      - Ved hold blokeres i 200 ms (`IR_control.c:795`), og frames tabes imens.
      - En Manchester-fejl giver 25 ms ekstra (`:486`).
      - `PollIrForOn` blokerer i op til 500 ms ved opvågning, også fra INT0-ISR'en (§3.2).
    - **2.0:**
      - **Hold** som [D333] FR-702: Første gentagelse kommer tidligst 200 ms efter sidste
        accept, og derefter giver hver frame ét trin, indtil togglebitten skifter. De 200 ms
        er Helios'.
      - **Fejlframe:** En ugyldig frame kasseres uden ventetid.
      - **Opvågning:** Der er intet separat IR-vindue. Tænd-koden søges inden for
        noise-guarden på 500 ms (FR-120, §9.6). TIM-rækken for IR-poll-vinduet udgår.
    - **Synlig adfærd:** stort set uændret.
26. **Død IR-kode videreføres ikke** (beslutning 2026-11-27), som §9.17. Følgende har ingen
    virkning og overføres ikke:
    - `ignoreToggleFlg` og `ignoreToggleCnt` (`IR_control.c:21-23`, `:685`, `:700`).
    - `irOneStepVol` (`:24`).
    - `isImmediateWhenDisplayOff`, `isDeferredUiWakeCommand` og `isVolumeCommand`
      (`:574-592`).
    - `irActionScreenDisplayTiming` og `irSimpleViewScreenDisplayTiming` (`:606-632`).
    - Kode 21 (`com_monitor`, `KeyMonitor`, `app.h:97`, `:107`). Helios har ingen
      monitor-funktion, så 2.0 ignorerer kode 21. [D333 bruger kode 21 til monitor.]

    Ingen adfærd ændres.
27. **(adfærd) IR-kilden gemmes straks som [D333]** (beslutning 2026-11-27).
    - **Legacy:** Valget lægges straks ud på `IR_SOURCE`, men gemmes først i EEPROM 0x05, når
      der trykkes "tilbage til menu" (`Screen_IR_Source_Setup.c:13-33`). Slukkes enheden på
      skærmen, bruges den gamle modtager efter næste tænd. EEPROM-værdien valideres ikke, så
      enhver værdi ≠ 0 giver front (`On_Off_Control.c:625-628`).
    - **2.0:** [D333] FR-705 1:1 (`app_settings`, `gui_ir_source`). Valget lægges ud på
      pinden og gemmes straks. Kodningen er 1 = front og 0 = bag, og standardværdien er front.
      Begge dele er ens i Helios og [D333].
    - **Ugyldig EEPROM-værdi:** Den giver front (§9.41). [D333] tolker kun 1 som front og
      validerer ikke ved indlæsning.
28. **Inputnavne er data, aldrig format** (beslutning 2026-11-27).
    - **Legacy:** Tastaturet tillader `%` i et inputnavn (`Screen_Qwerty_Keypad.c:36`). Navnet
      bruges som format i `sprintf(cCharBuffer2, inpNames[...])` (`Screen_SimpleView.c:51`,
      `:92`, `uart_control.c:308`). Et navn som `CD%s` giver udefineret adfærd og kan skrive ud
      over `cCharBuffer2[16]` (kode læst).
    - **2.0:** Navnet kopieres som data med en funktion, der har længdegrænse, fx
      `snprintf(buf, sizeof buf, "%s", name)`. `%` er et almindeligt tegn i navnet, og
      tastaturet er uændret. Det dækkes af en host-test med `%` i navnet.

    Den synlige adfærd er den samme for alle navne uden `%`.
29. **Touch uden håndrettelser i genereret kode, med én undtagelse** (beslutning 2026-11-27),
    som [D333] rebuild (NFR-015).
    - **Legacy:** `le_gen_harmony.c:114-130` er rettet i hånden med `ActionTouch_On*`-kald til
      volumen-repeat. `drv_touch_controller.c:403-415` genstarter I2C1 og kalder
      `ActionTouch_OnError` ved touch-fejl. Begge rettelser fjernes ved en regenerering
      (kode læst).
    - **2.0:** Touch-hooks går via [D333] `touch_bridge.c`, som har sin egen `SYS_INP`-lytter.
      Touch-genopretningen er [D333]'s sanktionerede blok i `DRV_TOUCH_STATE_ERROR`
      (#60), der genindsættes efter en fast procedure. Blokken rydder en hængende tryk-tilstand
      før I²C-genstarten (#103).
    - **Synlig adfærd:** Den er uændret, bortset fra at et tryk, der hænger ved en I²C-fejl, nu
      slippes.
30. **Død GUI-kode videreføres ikke** (beslutning 2026-11-27), som §9.9, §9.17 og §9.26.
    Følgende har ingen synlig effekt i legacy (kode læst):
    - `prevStateForOverlay` tildeles aldrig, så overlayenes `OnHide` sætter tilstanden til
      `INIT` (`Screen_SimpleView.c:256-272`, `app.c:84`). Den nye skærms `OnShow` overskriver
      den straks.
    - `uiOverlayActive` sættes aldrig til 1.
    - Kun `filterSimpleView_OnShow` sætter `APP_STATE_IDLE` (`:179`), så UART behandles på det
      ene overlay og ikke på de to andre. Forskellen forsvinder med vinduet i §9.51.

    I 2.0 modelleres overlays efter NFR-016, hvor tilstand og skærm er adskilt. Ingen adfærd
    ændres.
31. **Baglys-fade blokerer ikke** (beslutning 2026-11-27, FR-881).
    - **Legacy:** Fade ind og ud tager 40 × 50 ms i ét blokerende kald (`Display_Backlight.c:4-24`,
      kaldt fra `On_Off_Control.c:919` og `:1059`). Main-loopet står stille i 2 s (kode læst).
    - **2.0:** Det samme antal trin og den samme varighed, men hvert trin tages fra tick (§3.2).
    - **Synlig adfærd:** Den er uændret.
32. **(adfærd) En død volumen-expander låser mute** (beslutning 2026-11-27), som [D333] §9.40.
    - **Legacy:** Skrivningerne til U16 og U20 tjekkes ikke (`Level_Control.c:132-138`). Står en
      expander i høj-Z, giver udgangen fuld output (Michael, 2026-11-27). I [D333] gav det
      næsten fuld volumen uden volumenstyring.
    - **2.0:** Er en expanders budget brugt (E21/E22), eller er I2C3 låst (E23/E24), låser
      `svc_mute` output-mute på U26 resten af tænd-cyklussen (`SvcMute_LockMuted`). Ingen unmute
      slipper låsen, og kun næste boot rydder den. Resten af tænd-sekvensen fuldføres uændret.
    - **Forskel fra [D333]:** Mute sidder på I2C2 og volumen på I2C3, så låsen virker også ved en
      låst I2C3.
    - **Synlig adfærd:** Forstærkeren er tavs, og SYSTEM ERROR viser koden (FR-830).
33. **(adfærd) Eskalerede fejl vises på SYSTEM ERROR-skærmen** (beslutning 2026-11-27), som
    [D333] §9.41.
    - **Legacy:** `errorDisplay` vises ingen steder (§4.10). I²C-fejl ses højst i UART-loggen.
    - **2.0:** Koderne og reglerne står i FR-830.
34. **(adfærd) Tryk-hold gentager på volSettings og autoStandby** (beslutning 2026-11-27), som
    [D333] §9.10.
    - **Legacy:** Start- og maxniveau ændres ét trin pr. tryk, og `OnReleased` er tom
      (`Screen_Volume_Settings.c:63-107`, kode læst).
    - **2.0:** +/− genbruger [D333]'s `gui_vol_repeat` med samme timing og stopregler som FR-304
      (FR-303, FR-815). Der gemmes stadig først ved exit, så hold slider ikke på EEPROM'en.
    - **Synlig adfærd:** Holdes +/− nede, gentages trinnet. Et kort tryk giver ét trin som før.
35. **(adfærd) Auto Standby-advarslen vises med fuldt baglys** (beslutning 2026-11-27, FR-816).
    - **Legacy:** Funktionen findes ikke.
    - **Forskel fra [D333]:** `gui_auto_timeout_overlay.c` sætter ikke baglyset, så advarslen
      vises på 0 % ved auto-off og på 15 % ved auto-dim (kode læst på `origin/main`).
    - **2.0:** Baglyset er 100 %, og `T_DIM` står stille, mens overlayet vises.
    - **Synlig adfærd:** Advarslen kan altid ses. Bør foreslås tilbage til [D333].
36. **(adfærd) Annulleret Auto Standby i menuen går ud via menu-exit** (beslutning 2026-11-27,
    FR-816).
    - **Legacy:** Funktionen findes ikke.
    - **Forskel fra [D333]:** Annullering viser altid `actionScreen` direkte. På Helios muter
      menuen (FR-882, FR-314), så en åben menu ville efterlade lyden mutet.
    - **2.0:** Annullering viser stadig action. Var menuen åben, køres den normale menu-exit først:
      undermenuens `OnHide` gemmer, niveauet genskrives, og mute hæves efter FR-314.
    - **Synlig adfærd:** Brugeren lander på action med lyd, som efter Exit i menuen.
37. **(adfærd) Pickup-default og ugyldig værdi giver MM** (beslutning 2026-11-27, FR-850), som
    [D333] FR-850 og §9.43.
    - **Legacy:** En tom EEPROM giver MC, og enhver værdi ud over 1 giver MC på både relæ og menu
      (§4.10, kode læst).
    - **2.0:** Default er MM. `SvcSettings_Load` erstatter en ugyldig værdi med MM i RAM.
    - **Synlig adfærd:** Nye enheder og enheder med tom eller korrupt byte starter på MM. Enheder
      med et gyldigt gemt valg mærker intet. Restore ændrer ikke valget (§10.4).
38. **(adfærd) Level match dæmper AV-inputs** (beslutning 2026-11-27, FR-861), som [D333] §9.42.
    - **Legacy:** Input 3 og 4 kan justeres og viser "+N dB", også når de er AV
      (`Screen_Input_Level_Match.c:86-91`), selvom offsetten ikke bruges (FR-355).
    - **2.0:** Et AV-input er dæmpet, kan ikke vælges og viser "AV". Den gemte offset bevares.
    - **Synlig adfærd:** Kun på skærmen. Lyden er uændret.
39. **Vælgerknapper tegnes ud fra modellen, uden toggle** (beslutning 2026-11-27, §3.3
    GUI-001), som [D333].
    - **Legacy:** To teknikker. På IR-kilde, green bias og pickup kører `OnShow` knappernes
      handlere via `setPressed` uden vagt (§3.3).
    - **2.0:** Én teknik, hvor knappen er ikke-toggleable, og released-image skiftes. Visning kalder
      ingen handler, og kun et tryk ændrer modellen.
    - **Synlig adfærd:** Ingen tilsigtet. Valget vises som i 1.0.
40. **Boot-tælleren øges én gang pr. tænding** (beslutning 2026-11-27, §4.11).
    - **Legacy:** Tælleren er 16 bit LE på `0x84–0x85` og øges to gange i ON4:
      `APP_USB_CMD_OnPowerOnIncrement` (`On_Off_Control.c:963` → `app_usb_cmd.c:196`) og
      `incBootCounterInEEProm` (`On_Off_Control.c:967`). Fra en tom EEPROM giver 0xFFFF + 1
      værdien 0 (`eeProm_Functions.c:538-546`, kode læst).
    - **2.0:** Følger [D333] FR-1303 (§9.38, #227) med Helios' adresse og bredde:
      - Tælleren øges én gang pr. godkendt tænding (AC godkendt og ingen boot-fejl), lige før
        tænd-sekvensen, og ikke ved en AC-fejl eller en boot-fejlskærm.
      - 0xFFFF læses som 0. Tom-værdien skrives aldrig, så tælleren mætter på 0xFFFE.
      - Kan tælleren ikke læses, skrives der ikke, og opstarten fortsætter.
    - **Forskel fra [D333]:** [D333] har 32 bit på `0x070–0x073`. Helios beholder 16 bit på
      `0x84–0x85` fra 1.0, for `0x86` (FR-111) ligger lige efter.
    - **Synlig adfærd:** Kun i service-rapporten (`BOOT COUNTER`, `app_usb_cmd.c:181`). En enhed fra
      marken fortsætter fra sit gemte tal, som er cirka det dobbelte af antallet af tændinger under 1.0.
41. **(adfærd) En ugyldig EEPROM-værdi giver sin default i RAM** (beslutning 2026-11-27, §4.11),
    som pickup i §9.37.
    - **Legacy:** Kun volumen valideres (`eeProm_Functions.c:45-53`). Alle andre bytes bruges, som
      de er (`:199-250`, kode læst). Under [D333]'s bitmaske ville `avInp = 0xFF` gøre input 3
      og 4 til AV med fast niveau 66 (§9.18).
    - **2.0:** Hver byte har et gyldigt område. En værdi uden for området erstattes af sin
      default i RAM, og byten rettes først ved næste gemning:

      | Byte | Gyldigt | Ugyldig giver |
      |---|---|---|
      | curInp | 1–11 (over 11 skriver defaults, som legacy) | 0 giver 1 |
      | startLvl, maxLvl | startLvl 0–66 og maxLvl 20–84. Er maxLvl derefter under startLvl, hæves den til startLvl (FR-303) | clamp |
      | balance | 0–12 | 6 (midten) |
      | dispMode (bit 0–6) | 0–5 | modeDim |
      | irSource | 0 og 1 | 1 (front) |
      | avInp | kun bit 0 og 1 | 0 (ingen AV) |
      | pcmFilter | 1–7 | 4 |
      | dsdLpFilter, digiGain, greenBias | 0 og 1 | 0, 1, 0 |
      | pickup | §9.37 | MM |
      | inpSens[1..6] | 0–8 | 0 |
      | Auto Standby (0x0E) | 0–10 | 0 (fra) |

    - **Volumengrænserne** (beslutning 2026-12-01, #9): Grænserne har én kilde, og svc_volume og
      persistensen klemmer ens. 1.0 har kun gulvet på 20 i menuen (`Screen_Volume_Settings.c:57-60`)
      og klemmer ved indlæsning kun max til start–84 (`eeProm_Functions.c:47-52`). En gemt max under
      20 kan kun komme fra en korrupt byte eller en firmware fra før 1.0, og den gav et apparat, der
      virker næsten dødt. I 2.0 bliver den 20.
    - **Forskel fra [D333]:** [D333] tolker en irSource uden for front som bag og avInp som en
      bitmaske uden validering (`app_settings.c:36`, `:73`).
    - **Synlig adfærd:** Kun ved en korrupt byte. Så starter den indstilling på sin default i
      stedet for en udefineret værdi. En max under 20 bliver 20.
42. **(adfærd) Én vej til defaults, og fabriksreset genindlæser alt** (beslutning 2026-11-27,
    §4.11), som [D333] FR-1010 og FR-1011.
    - **Legacy (kode læst):**
      - Der er to næsten ens funktioner. `writeEEpromDefaultIfEmty` (første boot) sætter pickup
        til 0. `writeEEpromDefault` (restore) bevarer pickup (`eeProm_Functions.c:438-483`).
        Ingen af dem sætter `dsdFilter` eller `curInp` i RAM.
      - **Menu:** Restore er to-trins. Navne og værdier genindlæses først, når der trykkes tilbage
        (`Screen_Restore_Settings.c:28-50`). `setInput()` kaldes ikke, så `curInp = 1` i RAM kan
        afvige fra relæerne (udledt, menu-exit er ikke tjekket).
      - **UART:** `CMD_FACTORY_RESET` skriver defaults og vælger input 1, men genindlæser hverken
        navne eller værdier (`uart_control.c:407-414`). De gamle navne vises indtil næste tænding.
    - **2.0:** Én defaults-funktion med Helios 1.0's værdier (§4.11), med pickup som eneste
      forskel: første boot giver MM (§9.37), og restore bevarer valget (§10.4). Menu og UART skriver
      defaults, genindlæser alt, nulstiller lydtilstanden (mute-tilstandsmaskinen og relæerne) og
      går til input 1, som [D333] FR-1011. Menuens to-trins forløb og retur til hovedmenuen er
      som legacy.
    - **Synlig adfærd:** Efter en UART-reset vises default-navnene straks. Efter en restore fra
      menuen spiller input 1.
43. **EEPROM-driveren er [D333]'s** (beslutning 2026-11-27, §4.11), med `drv_eeprom` og
    `svc_settings` efter [D333] FR-1001 og FR-1002.
    - **Legacy (kode læst, `eeProm_Functions.c`):**
      - Alle skrivninger er `(void)`, så en fejl ignoreres. En læsefejl beholder værdien i RAM,
        og ved opstart er den nul.
      - Der er ingen read-compare-write, så sluk skriver input og fire digital-bytes hver gang
        (`On_Off_Control.c:1106-1107`).
      - `while (I2C2_IsBusy());` venter uden timeout (`:99`, `:115`, `:125`). ACK-poll kan tage
        op til 15 ms pr. byte (`:142`), og ventetiden blokerer superloopen.
    - **2.0:**
      - Page- og bloksplit, update-semantik, ACK-poll med korrekt word-adresse, retries og
        statuskoder (FR-1001).
      - Der skrives aldrig før første vellykkede load, og aldrig under opstart (FR-1002).
      - Timeouts følger NFR-012, og ventetiden følger NFR-011.
    - **Synlig adfærd:** Ingen tilsigtet. En hængt bus låser ikke længere apparatet.
44. **(ny udviklertekst) Boot-linje og fri tekst gennem én kontakt** (beslutning 2026-11-27,
    §4.12), som [D333] §9.29.
    - **Legacy (kode læst):** `DEBUG_PRINT` er slået fra (`app.h:61`). Det eneste faste output er
      `#0:01;` og `#0:00;` (`On_Off_Control.c:1093`, `:1134`). Ellers kommer der kun fire løse
      `printf` (`On_Off_Control.c:455`, `:469`, `eeProm_Functions.c:237`, `:246`). Der er ingen
      boot-linje og ingen reset-årsag.
    - **2.0:**
      - Ved hver boot skrives en `[BOOT]`-linje med produkt, build og den gemte RCON (§4.12).
        Formatet fastlægges i §4.12.
      - Al fri udviklertekst, også de fire linjer fra 1.0, går gennem én kontakt (`drv_dbglog`
        som i [D333]).
      - `$D:00;` slukker kontakten, og `$D:01;` tænder den. Kvitteringen `#D:xx;` viser den
        faktiske tilstand. Kontakten er ikke persistent og er tændt ved boot, ellers kan
        `[BOOT]` aldrig ses (HIL-003).
      - Kvitteringer og statuslinjer (`#..;`) går ikke gennem kontakten.
      - Udgangen er bundet og kan ikke hænge opstarten.
      - [D333]'s BTL-versionslinje (§9.45) springes over. BTL 1.0 har ingen versionsblok (§4.13),
        så linjen ville altid vise det samme. Den tages op igen med BTL 2.0 (#2).
    - **Synlig adfærd:** Der kommer nye linjer uden `#` på UART'en. Et teststativ, der læser
      1.0's output, skal ignorere linjer, der ikke starter med `#`.
45. **(adfærd) Streng validering af UART-rammen** (beslutning 2026-11-27, §4.12), som [D333]
    §9.9.
    - **Legacy (kode læst):** Kun `$`, `:` og `;` på position 0, 2 og 5 tjekkes
      (`uart_control.c:330`). Værdien læses med `sscanf("$%c:%2hhu;")` (`:332`), som stopper ved
      første ikke-ciffer og alligevel melder to felter. `$1:0X;` udføres derfor som volumen 0, og
      `$1: 5;` og `$1:+5;` som volumen 5.
    - **2.0:** Begge værdi-tegn skal være `0`–`9`. Ellers er rammen ugyldig, der svares med
      fejltekst, og intet udføres.
    - **Synlig adfærd:** Gyldige rammer opfører sig som i 1.0. Kun korrupte rammer afvises.
46. **(fejl) RX-fejl ryddes, så UART'en ikke dør** (beslutning 2026-11-27, §4.12), som [D333]
    `drv_uart1`.
    - **Legacy (kode læst):** `UART1_ErrorGet()` kaldes aldrig, og OERR ryddes aldrig. På PIC32
      stopper modtagelsen, mens OERR er sat, så én overrun gør kommando-UART'en død til næste reset.
      Det er ikke målt.
    - **2.0:** Ved hver poll tjekkes RX-fejl med `UART1_ErrorGet()`, som rydder OERR, FERR og PERR
      og tømmer FIFO'en. Hver fejl tælles og skrives som `[UART] rx-fejl <n>` gennem
      fritekst-kontakten (§9.44).
    - **Synlig adfærd:** En tabt ramme giver ingen kvittering, men interfacet virker igen ved næste
      ramme.
47. **(fejl) `$2:00;` vælger ikke input 0** (beslutning 2026-11-27, §4.12).
    - **Legacy (kode læst):** `if (value <= appData.maxInp)` (`uart_control.c:348`) accepterer 0, så
      `curInp` bliver 0. En værdi over maxInp ignoreres, og kvitteringen viser det aktuelle input.
      Begge veje kører alligevel mute, relæ og 50 ms ventetid (`:353-357`).
    - **2.0:** 0 behandles som en værdi over maxInp. Input ændres ikke, og kvitteringen viser det
      aktuelle input. Et ignoreret eller uændret input giver hverken mute eller relæskift
      (§9.23).
    - **Synlig adfærd:** `$2:00;` svarer med det aktuelle input i stedet for `#2:00;`. Mute-pulsen
      på 50 ms ved genvalg og ugyldig værdi forsvinder.
48. **(fejl) `$5` sætter IR-kilden som menuen** (beslutning 2026-11-27, §4.12), som [D333]
    `app_uartcmd` (`AppSettings_SetIrSource`).
    - **Legacy (kode læst):** `$5:00;` sætter pinden til front og `$5:01;` til bag
      (`uart_control.c:399-404`). `appData.irSource` og EEPROM ændres ikke, så IR-kilde-skærmen viser
      det gamle valg, og næste tænding gendanner det (`On_Off_Control.c:626-628`). Kvitteringen
      gentager alle værdier, også `$5:07;`, som intet gør.
    - **2.0:**
      - Linjens kodning bevares: 0 = front og 1 = bag. Bemærk, at EEPROM'en har den modsatte
        kodning (1 = front, §4.11).
      - RAM, pin og EEPROM sættes sammen. Der gemmes straks, for der er ingen skærm at forlade
        (FR-1012).
      - En værdi over 1 ændrer intet, og kvitteringen viser den faktiske indstilling, som i §9.47.
    - **Synlig adfærd:** Valget overlever sluk, og menuen viser det. `$5:07;` svarer med den
      aktuelle indstilling.
49. **(implementering) UART1 har én ejer og blokerer ikke** (beslutning 2026-11-27, §4.12), som
    [D333] §9.35.
    - **Legacy (kode læst):**
      - `printf` venter på UTXBF uden timeout (`plib_uart1.c:225`), så en død TX hænger
        superloopen.
      - Parseren venter 10 ms blokerende og læser så alt i FIFO'en (`uart_control.c:320-327`).
        Står der flere rammer, udføres kun den første. En ramme, der deles af de 10 ms, går tabt.
      - `$2` venter 50 ms med mute (`:353-357`).
    - **2.0:**
      - `drv_uart1` er eneste ejer af UART1. Både kvitteringer og fri tekst går gennem dens
        bundne putc. En byte venter højst 2 ms på TX-plads og opgives derefter, og det tælles.
      - Rammer samles byte for byte i hvert tick uden ventetid, så hver ramme i FIFO'en udføres.
      - `$2` går gennem input-vejen med mute-tilstandsmaskinen (§4.2) og uden blokerende
        ventetid.
      - `#0:00;` sendes stadig synkront før forsyningen tages (FR-1201).
    - **Synlig adfærd:** Med levende TX er der ingen. Flere rammer i træk udføres alle. Med død TX
      tabes bytes i stedet for, at apparatet hænger.
50. **(nye kommandoer) Testkommandoer til fejlveje** (beslutning 2026-11-27, §4.12), som [D333]
    FR-1200. HIL-003 kræver dem. 1.0 har ingen af dem.
    - **`$C:00;`** og **`$C:01;`** svarer `#C:xx;` med FR-830's fejlflag som bitmaske i to sider
      (§6). [D333]'s `$C` svarer med effekttrinnets fejlbyte, som Helios ikke har.
      - Kan `app_health` ikke give fejlbyten, svares `uart health error` i stedet for en
        kvittering, som ellers ville ligne en gyldig maske (beslutning 2026-12-02, #11.2). Teksten
        følger 1.0's `uart …`-form som §9.64. Vejen kan kun nås ved en programmeringsfejl.
    - **`$E:00;`** sletter hele EEPROM'en til 0xFF, så første boot kan testes ([D333] §9.15). Der
      kræves en power-cycle bagefter. Som i [D333] sendes kvitteringen efter sletningen, og den
      efterfølges af én resultatlinje: `EEPROM erased to 0xFF - power-cycle now` eller
      `EEPROM erase FAILED` (beslutning 2026-12-01, #11). Kvitteringen er altid `#E:00;`, så kun
      linjen skiller fejl fra succes (SVC-005, HIL-003). [D333] kvitterer i stedet med
      statuskoden (`#E:<status>;`, `app_uartcmd.c:224`). Helios følger sin egen form, hvor
      kvitteringen gentager værdien. Resultatlinjen går uden om fritekst-kontakten som
      kvitteringen.
    - **`$W:vv;`** er watchdog-diagnostik ([D333] §9.33):
      - `00` dumper registrene,
      - `01` og `02` hænger bevidst med og uden interrupts,
      - `03` er en tom løkke uden interrupts med DMTCNT som t0,
      - `04` armerer et hæng i boot-stien.
    - **`$I:01;`** laver 9-clock bus-clear af I²C2 og skriver udfaldet som `[I2C2]`-linje.
      **`$I:02;`** dumper modulets registre uden bus-clear ([D333] §9.37).
    - **`$N:vv;`** simulerer en fraværende enhed med en ægte NACK, og `$N:00;` genopretter
      ([D333] §9.34). Hvilke enheder der kan simuleres, fastlægges ud fra Helios' I²C-enheder
      (§4.6). [D333]'s `N:02` gælder dens egen DAC-chip.
    - **`$M:vv;`** tester DDR2 i 1 MB-vindue nr. vv ([D333] §9.44, #250). Samme MCU og samme DDR2
      som [D333], hvor testen fandt fejlramte ord.
    - Alle kvitterer `#c:vv;`. Linjerne fra `W`, `I` og `N` er fri tekst gennem kontakten (§9.44).
    - **Synlig adfærd:** Kun for den, der sender kommandoerne. `W` og `E` er destruktive og er
      bænkværktøjer.
51. **(adfærd) Hvor UART-kommandoer virker** (beslutning 2026-11-27, §4.12), som [D333] FR-1200
    plus 1.0's hovedmenu.
    - **Legacy (kode læst):**
      - Kommandoer læses på actionScreen og simpleView efter opstart (`app.c:192`, `:214`) og i
        `APP_STATE_IDLE` uden opstartstjek (`app.c:280`). `APP_STATE_IDLE` er init-tilstanden og
        hovedmenuen (`Screen_SimpleView.c:179` og andre).
      - Om `APP_STATE_IDLE` også gælder i standby, er ikke afklaret.
      - I andre menuer og på fejlskærmene bliver bytes liggende i FIFO'en. De udføres senere eller
        giver overrun (§9.46). RX tømmes i ON5 (`On_Off_Control.c:975`).
    - **2.0:**
      - Kommandoer udføres på actionScreen, simpleView og hovedmenuen efter opstart og i
        fejltilstand (FR-830).
      - De udføres ikke under opstart, i andre menuer eller i standby.
      - Bytes uden for vinduet læses og kasseres uden svar, så de hverken udføres senere eller
        giver overrun.
    - **Synlig adfærd:** En kommando sendt i en undermenu bliver ikke længere udført, når menuen
      forlades. Fejlvejene kan testes, mens SYSTEM ERROR vises.
52. **(adfærd) Hvornår servicesticken behandles** (beslutning 2026-11-27, §4.14), som [D333]
    FR-1300.
    - **Legacy (kode læst):**
      - USB-host og `APP_USB_CMD_Tasks()` kører kun, når `powerOnFlg` er 0 (`tasks.c:93-104`, rettet
        i hånden i genereret kode).
      - I standby står CPU'en stille. Deep sleep er et reset, og i IDLE kører main-loopet ikke
        (FR-120).
      - Der er derfor tre vinduer, hvor sticken kan læses:
        - Boot-stien, højst ca. 0,5 s (noise-guarden), før enheden går i sleep.
        - Fra AC-check til ON4, hvor `powerOnFlg` sættes (`On_Off_Control.c:949`). Det er ca.
          2,5 s (§4.1).
        - Mismatch-skærmen, hvor `powerOnFlg` aldrig sættes. Her er tiden ubegrænset.
      - En stick melder sig efter 0,43–2,9 s (SVC-001). En langsom stick misses derfor i opstarten
        uden fejl, og state machine'n fryser midt i forløbet, når ON4 nås.
      - Et VOLTAGE-skift i opstartsvinduet giver et reset i ON1–ON3, hvor `DPS_RELAY_ON_OFF` og
        `SOFT_START_ON_OFF` kan være tændt (se fund 2 i DAYLOG, område 9).
    - **2.0:** Som [D333] FR-1300.
      - Sticken behandles kun i RUNNING (fra ON7 er nået, til en OFF-sekvens starter) og på
        AC-fault-skærmene (FR-108).
      - Et mount under opstart, sluk eller standby venter og behandles én gang, når gaten åbner.
      - Gaten ligger i Application Layer og ikke i `tasks.c` (NFR-015, §9.2).
    - **VBUS** er altid tændt og kan ikke slukkes, så forudsætningen er opfyldt (Michael,
      2026-11-27). [D333] har VBUS på `+5V_DISPLAY`.
    - **Synlig adfærd:** En stick, der sidder i ved tænding, behandles, når opstarten er færdig, og
      ikke i de første 2,5 s. En langsom stick bliver ikke længere tavst misset. Sticken virker nu
      også under afspilning.
53. **(adfærd) Intet reset efter et VOLTAGE-skift** (beslutning 2026-11-27, §4.14), som [D333]
    FR-1301 og SVC-009.
    - **Legacy (kode læst):** Når VOLTAGE er gemt, og kvitteringen er lukket, laves
      `APP_SystemReset()` (`app_usb_cmd.c:424-426`) uden ordnet OFF. Kvitteringen siger
      `ACTION: Rebooting to apply voltage setting` (`:186`).
      - På mismatch-skærmen er det resettet, der får den nye værdi til at virke. Gentjekket
        sammenligner med den forventede værdi fra starten af AC-kontrollen (`ac_check.c:72`,
        `:157-158`) og genlæser ikke EEPROM.
      - Hvad boot-stien gør efter et software-reset (ON eller sleep, `On_Off_Control.c:588-607`), er
        ikke afklaret.
    - **2.0:** Værdien gemmes og slår igennem ved næste tænding (FR-108, FR-111). Kvitteringen siger
      `ACTION: Power-cycle required`, og firmwaren resetter aldrig selv.
    - **Undtagelse (accepteret, review af PR #47):** På fejlskærmen for ulæselig setting (FR-108)
      læser gentjekket EEPROM igen. Indtil første gentjek, hvor settingen kan læses, giver en
      stick-VOLTAGE, der matcher nettet, derfor et selv-reset (`app_usbcmd.c`, med test).
    - **Synlig adfærd:** På mismatch-skærmen skal netstikket tages, før den rettede værdi virker. I
      1.0 skete det af sig selv. I RUNNING ændrer en stick aldrig noget midt i musikken.
54. **Kvitteringen viser det gemte** (beslutning 2026-11-27, §4.14), som [D333] FR-1301 og
    FR-1302.
    - **Legacy (kode læst):** VOLTAGE gemmes, mens filen fortolkes, før kvitteringen skrives
      (`app_usb_cmd.c:347-353`). `VS` sættes til den parsede værdi, før gemningen
      (`:348`). Kvitteringen viser den derfor, også når gemningen fejler. Fejler skrivningen af
      kvitteringen, annulleres kun resettet (`:412`), og værdien forbliver gemt.
    - **2.0:** Som [D333].
      - Forudsigelige afvisninger (parsefejl og en ulæselig gemt spænding) afgøres, før første
        skrivning.
      - Udførelsen stopper ved første skrivefejl.
      - Kvitteringen viser den gemte værdi efter en eventuel skrivning. `STATUS: OK` kræver, at
        både gemning og kvittering er lykkedes.
    - **Restrisiko som [D333]:** På en skrivebeskyttet stick kan VOLTAGE være gemt, selv om der ikke
      kommer nogen kvittering (SVC-002). Volantes "bevis først" er fravalgt.
    - **Synlig adfærd:** Kvitteringen siger aldrig en værdi, der ikke er gemt.
55. **(adfærd) Kommandofilen parses som i [D333]** (beslutning 2026-11-27, §4.14), FR-1301 og
    SVC-008.
    - **Legacy (kode læst, `app_usb_cmd.c:293-372`):**
      - Der læses én gang op til 511 B, og linjer deles med `strtok`. Kun 9 linjer behandles, og en
        linje over 127 tegn afkortes.
      - Nøglerne skelner mellem store og små bogstaver (`strcmp`, `:342-364`). Værdien til VOLTAGE er
        case-insensitiv (`voltageSetting.c:47-62`).
      - Ukendte linjer og ugyldige VOLTAGE-værdier ignoreres tavst. Linjer, der starter med `#` eller
        `;`, er kommentarer (`:87`).
      - Hver VOLTAGE-linje udføres for sig, så den sidste vinder.
      - Aliaset `VOLT` og værdierne `1` og `0` accepteres. BOM håndteres ikke.
    - **2.0:** Som [D333] FR-1301, uden Helios' ekstra stavemåder:
      - Kommandoerne er `FW`, `VOLTAGE=HIGH|LOW` og `BOOT`. `=` og `:` gælder begge, og der skelnes
        ikke mellem store og små bogstaver. `ERROR` kommer ikke med (§9.58).
      - **1.0's skabelon virker** (#16, `app_usbcmd.c`):
        - Uden `=` eller `:` skiller første mellemrum eller tab, så `VOLTAGE LOW` gælder, som i
          1.0's `parse_kv` (`app_usb_cmd.c:87-96`). Linje, nøgle og værdi trimmes for mellemrum og
          tab.
        - `FW` og `BOOT` gælder også med tom værdi (`FW:`, `BOOT=`). En værdi efter dem er en fejl.
        - Linjer, der starter med `#` eller `;`, er kommentarer, som i 1.0 (`:87`). De ignoreres
          uanset længde og tæller med i linjenumrene.
      - Hele filen parses, før noget udføres. Én ugyldig, for lang (over 64 tegn) eller
        ikke-printbar linje afviser hele filen med `ERROR: Invalid command at line <n>: <linje>`.
      - Modstridende VOLTAGE afvises. En tom fil giver `No commands found`. En fil over 1 KB afvises
        uden udførelse.
      - En UTF-8-BOM afvises synligt som en ugyldig linje 1.
      - Tomme linjer ignoreres, men tæller med i linjenumrene.
    - **Synlig adfærd:** En fil med `VOLT`, `1`, `0` eller en ukendt linje afvises nu synligt i
      kvitteringen, hvor 1.0 enten udførte den eller sprang den over. Små bogstaver i nøglen, som 1.0
      afviste tavst, accepteres nu.
      Servicevejledningen skal kun bruge `VOLTAGE=HIGH` og `VOLTAGE=LOW`.
56. **(adfærd) Kvitteringen får [D333]'s ramme med 1.0's tekster** (beslutning 2026-11-27, §4.14),
    FR-1302 og SVC-007.
    - **Legacy (kode læst, `app_usb_cmd.c:161-188`):** CRLF hele vejen igennem:
      - Tre titellinjer med `****      THE GRYPHON HELIOS       *****` i midten og en tom linje.
      - `FIRMWARE VERSION: <firmwareVersion>` og `VOLTAGE SETTING: HIGH|LOW`.
      - `BOOT COUNTER: <n>`, kun når `BOOT` er bedt om.
      - `ACTION: Rebooting to apply voltage setting` ved et skift.
      - Der er ingen STATUS, ERROR eller BOOTLOADER.
    - **2.0:**
      - Titel og etiketter er 1.0's: titellinjerne, `FIRMWARE VERSION:`, `VOLTAGE SETTING:` (den
        gemte værdi, §9.54) og `BOOT COUNTER:`.
      - Rammen er [D333]'s: kvitteringen skrives altid, også ved en afvist fil, med `STATUS: OK` eller
        `STATUS: ERROR`, ved fejl en `ERROR:`-linje (første fejl) og ved et skift
        `ACTION: Power-cycle required` (§9.53).
      - Der er ingen BOOTLOADER-linje, som i §9.44. BTL 1.0 har ingen versionsblok (§4.13). Linjen
        tages op igen med BTL 2.0 (#2).
      - Rækkefølgen af linjerne følger [D333], med 1.0's etiketter.
    - **Synlig adfærd:** Kvitteringen har nye linjer (STATUS, ERROR, ACTION). De gamle etiketter er
      uændrede, så værktøjer, der læser dem, virker stadig.
57. **Filhåndtering og den gamle kvittering som i [D333]** (beslutning 2026-11-27, §4.14), FR-1302,
    [D333] #417 og SVC-003.
    - **Legacy (kode læst, `app_usb_cmd.c`):**
      - `584_ACK.RTF` åbnes med `SYS_FS_FILE_OPEN_WRITE_PLUS` og truncates (`:396`). Handlet tjekkes
        ikke, så en fejlet åbning først opdages ved skrivningen.
      - En gammel kvittering slettes aldrig. En kørsel, der fejler før skrivningen, efterlader
        sticken med det gamle svar, måske fra en anden enhed.
      - `SYS_FS_FileRead` returnerer `(size_t)-1` ved fejl. I `uint32_t nBytesRead` er det større
        end 0, så fejlen tolkes som data, og den gamle buffer parses (`:295-306`).
      - En manglende kommandofil giver unmount uden besked (`:283-285`, `:440-450`). En tom fil
        giver ingen kvittering (`:399-403`).
    - **2.0:** Som [D333] (`drv_usbmsd`, bænkbevist):
      - Ved hvert behandlet mount fjernes en eksisterende `584_ACK.RTF`, *før* kommandofilen læses.
        "Ingen fil" er normalt. En ægte fjernelsesfejl logges, og behandlingen fortsætter.
      - Kvitteringen skrives med fjern, opret, skriv og luk. En luk-fejl er en fejl, og en afbrudt
        skrivning efterlader ingen fil og ikke en halv.
      - En læsefejl er en fejl og aldrig data. En manglende kommandofil logges.
      - Logteksterne følger [D333] med Helios' filnavne og går gennem fritekst-kontakten (§9.44).
    - **Service-procedure:** Slet `584_ACK.RTF` på sticken, før den sættes i. Så betyder "ingen
      kvittering" altid "intet svar".
    - **Synlig adfærd:** En fejl giver ingen kvittering i stedet for en gammel eller halv kvittering.
58. **SN og ERROR kommer ikke med på sticken** (beslutning 2026-11-27, §4.14), som §9.17 og §9.26.
    - **SN (legacy, kode læst):** Ifølge headeren gemmer `SN:584dddd` serienummeret
      (`app_usb_cmd.c:10`). Handleren og SN-linjen i kvitteringen er udkommenteret (`:122-143`,
      `:174-175`, `:335-339`). SN sættes og læses kun via UART (§4.12).
    - **ERROR:** [D333]'s `ERROR` og `ERROR=CLEAR` læser og rydder [D333] FR-515's gemte fejlbyte. Helios har
      ingen gemt fejlstatus. [D333] FR-515 gælder ikke (§4.10), 0x51:0x00 er reserveret (§9.17), og FR-830
      gemmer intet.
    - **2.0:** Ingen `SN:`- eller `ERROR`-kommando og ingen SN-linje i kvitteringen. En sådan linje
      afvises som ugyldig (§9.55).
    - **Synlig adfærd:** Ingen. 1.0 gjorde heller intet med `SN:`. Den ignorerede bare linjen.
59. **Bootloader-pinnen polles med debounce som i [D333], også under opstart** (beslutning
    2026-11-27, §4.13), FR-1100 og TIM-22.
    - **Legacy (kode læst):**
      - CN-ISR'en på `ACTIVATE_BOOTLOADER` (RA5, aktiv lav) skriver
        `appData.state = APP_ACTIVATE_BOOTLOADER` ved lav uden debounce (`On_Off_Control.c:235-239`,
        registreret ved `:573-577`). Det er en ISR-skrivning til applikationstilstand (§3.2).
      - `appData.state` skrives 26 andre steder, så et tryk kan overskrives, før `APP_Tasks` ser det.
        ISR'en reagerer kun på en ændring, så et overskrevet tryk kræver, at pinnen slippes og
        trykkes igen.
      - Triggeren udføres tre steder: `app.c:255`, mismatch-løkken i `On_Off_Control.c:424` og
        `ac_check.c:152`.
    - **[D333] FR-1100** (`app_core.c:162-185`, `:242`, host-testet i `test_app_core.c:315`): Pinnen
      polles fra ticket i RUNNING og AC-fault. Stabil aktiv i 20 ms (TIM-22) udløser triggeren én
      gang.
    - **2.0:** Mekanismen er [D333]'s, og den gælder i alle vågne tilstande:
      - boot-stien fra AC-check til ON7,
      - RUNNING,
      - AC-fault-skærmene (FR-108).
    - **OFF-sekvensen og standby** er ikke med. I standby sover CPU'en. Holdes RA5 lav ved næste
      tænding, går BTL 1.0 selv i bootloader (`BTL app.c:131`).
    - **Synlig adfærd:** Et prel under 20 ms udløser ikke længere bootloaderen, og et tryk går ikke
      tabt.
60. **Persistent RAM deler adresse med triggeren som i [D333], og en vagt bevogter kontrakten**
    (beslutning 2026-11-27, §4.13), BTL-016 og NFR-013.
    - **Legacy (kode læst):**
      - `app_mz.ld:124-125` siger "Reserve 16 Bytes to Store Bootloader Trigger Pattern", men
        `ORIGIN = 0x80000000, LENGTH = 0xA0000 - 16` fjerner de øverste 16 bytes, og appens data
        begynder på `0x80000000` oven i triggeren.
      - Det er harmløst i 1.0, for mønstret skrives lige før et software-reset, og 1.0 har ingen
        persistent RAM.
      - BTL 1.0's data begynder på `0x80000010` (`btl.ld:276`), og BTL rydder kun ord 0, når mønstret
        matcher (`BTL app.c:120-126`).
    - **[D333]** (`drv_sysio.c:153-170`, bænkbevist 2026-10-21) har samme `app_mz.ld` og retter den
      ikke:
      - Reboot-loftets slot ligger i `.persist` (`app_mz.ld:1097`), som er den første ikke-tomme
        sektion i `kseg0_data_mem`. Altså på `0x80000000`, oven i triggeren.
      - Slottet er én cachelinje (16 B), alignet og tilgået via kseg1. Magic er `RBL1` og dermed ≠
        `0x5048434D`.
      - `tools/check_btl_contract.py` (ctest) tjekker mønster, adresse og længde mod BTL's
        `bootloader_common.h`. Desuden tjekker den, at `.persist` er første sektion, alignment,
        `_Static_assert` på størrelsen og magic ≠ mønster.
      - I en debug-session flytter `.dbg_data` slottet. Så virker loftet ikke, men intet bliver
        farligt.
    - **2.0:**
      - Som [D333]. `app_mz.ld` er ikke MCC-genereret, selvom den ligger i `src/config/default/`.
        Den er Microchips skabelon til en app bag en bootloader, og MCC-tilstanden nævner den ikke
        (MCC-009). MCC lægger kun den generiske `p32MZ2064DAR176.ld`, som skal være udelukket fra
        bygget.
      - 2.0 bruger en kopi af `v1.0`'s `app_mz.ld` med den samme `.persist`-sektion. Den rettes
        ikke, så den forbliver identisk med det linkerscript, BTL 1.0 er bevist med. Map-filen
        skal vise `.reset` på `0xBD000200` og intet i `0xBFC0xxxx`.
      - Vagten porteres og peger på `BTL/src/config/default/bootloader/bootloader_common.h` og
        Helios' `app_mz.ld`. Den køres efter hver regenerering af App eller BTL (MCC-001, BTL-007).
      - Det er rettet i forhold til #1, hvor der stod, at reservationen skulle rettes.
    - **Synlig adfærd:** Ingen.
61. **Postbuild med vagt og samlet hex som i [D333]** (beslutning 2026-11-27, §4.13), BTL-011,
    BTL-012 og BTL-013.
    - **Legacy (kode læst, `App/SW58403.X/postbuild.cmd`):**
      - `xc32-objcopy -I ihex -O binary` danner `<binFileName><firmwareVersion>.bin` uden kontrol af
        hex'ens indhold.
      - Bin'en begynder ved hex'ens laveste adresse. Ligger noget under `0x1D000000` eller uden for
        app-flashen, forskydes imaget tavst eller bliver for stort.
      - BTL 1.0 skriver det fra `0x9D000000` uden hegn (BTL-011).
      - Der laves ingen samlet hex med BTL, så en chip-slettet enhed kræver to hex-filer (BTL-013).
    - **[D333]** (`postbuild.cmd`, `tools/versioned_outputs.py`):
      - Gamle filer slettes først, og ved fejl skrives ingen fil.
      - Den samlede hex flettes med produktets frosne BTL-hex (`bootloader/release/`). Fletningen
        afviser overlap, data i config-området og en manglende EOF.
      - Et debug-byg laver hverken bin eller samlet hex.
    - **2.0:**
      - Som [D333]. Hex-vagten afviser desuden alt uden for app-flashen `0x1D000000–0x1D1FFFFF`, en
        laveste adresse ≠ `0x1D000000` og et image over 2 MB (bindingerne fra #1).
      - Den frosne BTL-hex er BTL 1.0, bygget fra `BTL/SW58403BL.X` på `v1.0` med XC32 4.60, og den
        lægges i repoet med hash i filnavnet som i [D333].
      - Om den er bit-identisk med BTL'en i marken, er ikke kendt (§11.2).
      - Releasenavnet dannes kun fra et rent, tagget commit. Ellers får bin'en et testnavn med
        major 0 (FR-1101, beslutning 2026-12-04).
    - **Synlig adfærd:** Ingen for brugeren. Et forkert placeret image bygges ikke.
62. **AI-bitten ved multi-byte-adgang til DAC-modulets expander** (beslutning 2026-11-27, FR-400,
    FR-403).
    - **Legacy:** DAC-modulets expander er en PCAL6524 ligesom U26 (Michael, 2026-11-27). U26-koden
      sætter AI-bitten (0x80) i kommandobytten. Koden til DAC-modulets expander gør ikke. Den læser
      2 bytes fra 0x00 og skriver 2–4 bytes til 0x54 og 0x60 uden bitten (`Dac_Control.c:56-76`,
      `:990-1019`). [D333] har kopieret det 1:1 (`drv_u26.c`).
    - **Risiko:** Flytter pointeren sig ikke uden AI, så læses statusordets bit 8–14 (lock, USB
      tilsluttet og DAC-mute) forkert, og init rammer kun det første register. Hvad chippen gør uden
      AI, er ikke slået op i databladet. [D333]'s DAC-paritet er bænkbevist, så læsningen virker i
      praksis, men det er ikke vist hvorfor.
    - **2.0:** Alle multi-byte-adgange til begge PCAL6524 sætter AI-bitten. Det ligger i driveren,
      så et kald ikke kan glemme den.
    - **Bænk:** Register 0x00 dumpes over UART med og uden 0x80, med og uden USB-lock. Dumpen viser,
      om 1.0 har læst rigtigt.
    - **Synlig adfærd:** Ingen, hvis 1.0 har læst rigtigt. Ellers bliver lock-gaten og USB-status
      pålidelige.
    - Foreslås tilbage til [D333].
63. **(fejl) Fs-visningen kan stå forkert til næste inputskift** (set i marken, Michael
    2026-11-30, §11.3). Set på digitale inputs. Om det er USB, S/PDIF eller begge, vides ikke.
    - **Legacy (kode læst, mekanismen ikke set på bænken):** DAC-modulets status læses kun, når
      `IO_EXP_INT` er lav (`MB_IOexp_U26_Control.c:203-212`), og U26 reagerer kun på en faldende
      flanke på P1_2 (`INTEDGE1` = 0x20, `:166`). Et inputskift tvinger en læsning frem
      (`ampStatusChangeFlg`, `Dac_Control.c:960`). Det passer med, at visningen retter sig ved
      inputskift. To mulige årsager:
      1. **INT hænger lav.** DAC-modulets PCAL6524 holder INT lav, til den ændrede port er læst.
         Læsningen udelader AI-bitten (§9.62) og springes over på analoge inputs (`curInp > 6`,
         `:197`). Bliver porten ikke læst, kommer der ingen ny flanke, og status fryser. Det rammer
         USB-Fs direkte og S/PDIF via `signalLockFlg`, som styrer AK4118-pollen
         (`screen_Action.c:1365`).
      2. **Et USB-Fs-skift giver ingen INT.** Signalet er `!DAC_MUTE/LOCK/MQA_INT`. Skifter Fs
         uden lock-tab, ses det ikke.
    - **2.0:** Begge er dækket: Hjerteslaget læser status hver TIM-80 uanset INT (FR-403), og
      AI-bitten sættes (§9.62). En forkert Fs står højst én TIM-80.
    - **Bænk (BNK-19):** Afgør, hvilken mekanisme 1.0 har, og bevis 2.0.
    - **Synlig adfærd:** Fs retter sig selv inden for ca. 1 s uden inputskift.
64. **(ny tekst) `uart eeprom error` ved `$9` og `$S`** (beslutning 2026-12-01, #11, §4.12).
    - **Legacy (kode læst):** `$9` og `$S` har ingen fejlvej (`uart_control.c:432`, `:437-473`).
      Kan EEPROM'en ikke læses eller skrives, svarer de, som om alt gik godt.
    - **2.0:** Kvitteringen sendes som i 1.0. Derefter sendes `uart eeprom error` i stedet for
      SN-linjen, når:
      - `$9` ikke kan læse SN, eller et lagret ciffer er over 9,
      - `$S` skal bruge lagrede cifre, fordi ikke alle fire er sendt, og de ikke kan læses,
      - `$S` ikke kan gemme SN. SN-linjen er da allerede sendt.
    - Når `$S` fejler, bevares de ventende cifre, så et nyt `$S` kan prøve igen.
    - Teksten følger 1.0's `uart …`-form (§10.5) og går uden om fritekst-kontakten som de andre
      fejlsvar (§9.44).
    - **Synlig adfærd:** Kun ved en EEPROM-fejl. Så får teststativet en fejltekst i stedet for
      et falsk SN.
65. **(adfærd) `$` starter altid en ny ramme** (beslutning 2026-12-01, #11, §4.12), som [D333]
    `app_testcmd.c`.
    - **Legacy (kode læst):** Parseren tjekker `$`, `:` og `;` på de faste positioner 0, 2 og 5
      i det, den har læst fra FIFO'en (`uart_control.c:330`). Alt andet giver `uart read error`
      (`:483`). En ekstra byte foran rammen giver derfor en fejl i stedet for en udført ramme.
    - **2.0:**
      - Et `$` starter altid en ny ramme, også midt i en påbegyndt ramme.
      - Bytes uden for en ramme kasseres tavst.
      - `uart read error` sendes, når en ramme, der starter med `$`, har forkert `:` eller `;`.
    - **Begrundelse:** Støj ved port-åbning (HIL-010) og en tabt byte forskyder ikke de
      efterfølgende rammer, og der kommer ingen falske fejllinjer i UART-oraklet.
    - **Synlig adfærd:** Bytes uden `$` foran giver ikke længere `uart read error`. En ramme
      efter støj udføres korrekt.
66. **(adfærd) 124 slukker, også mens wake-guarden står** (beslutning 2026-12-01, #8, §4.9).
    - **Legacy (kode læst):** Wake-guarden tjekkes, før undtagelsen for 124 gælder
      (`IR_control.c:781-788` før `shouldProcessCommand`, `:693`). Har en anden kode vækket et
      slukket display, sluges en 124 med samme togglebit, og display-timeouts genstartes.
    - **2.0:** FR-702's undtagelse går forud for wake-guarden i FR-707. I ON accepteres 124
      uanset toggle, også under guarden. Andre frames med samme toggle sluges stadig.
    - **Begrundelse:** 124 er den diskrete sluk-kode. Styringsanlæg og IR-repeatere sender ofte
      koder med fast togglebit, og sluk skal virke, uanset hvilken kode der kom før.
    - **Synlig adfærd:** Kun når 124 følger efter en vækkende kode med samme togglebit, fx fra
      et styringsanlæg. Så slukker Helios, hvor 1.0 ikke reagerede.

---

## 10. Adfærd der SKAL bevares, selv om den kan ligne en fejl

1. **Balance hæver den ene kanal** (beslutning 2026-11-27).
   - Balance lægger op til 6 relæ-trin til den ene kanal og dæmper ikke den anden
     (`ui_globals.c:131-132`).
   - Når balancen flyttes fra midten, stiger den samlede lydstyrke.
   - Fra niveau 79 og op æder loftet på 84 balancen. Ved niveau 84 er der ingen balance på
     analoge inputs, og efter §9.10 heller ikke på digitale.
   - Kurven er en parameter, som brugeren kan mærke, og den følger 1.0 (§1).
     [D333] har ingen balance.
2. **PCM-filtret går rundt på IR, men ikke på touch** (beslutning 2026-11-27).
   - IR har én tast, og den går fra 7 til 1 (`IR_control.c:366-369`).
   - Touch har op og ned og stopper ved 1 og 7 (`Screen_Digital_Setup.c:66-75`).
   - Forskellen er en parameter, som brugeren kan mærke, og den følger 1.0 (§1).
3. **Green bias følger `curLvl`, ikke det effektive relæ-indeks** (beslutning 2026-11-27).
   - Digital gain, level match og balance flytter ikke bias-trinnet
     (`MB_IOexp_U26_Control.c:365-389`).
   - Tærsklerne er de samme som i 1.0 (§4.6). Undtagelsen er AV (§9.18).
4. **Restore bevarer pickup-valget** (beslutning 2026-11-27).
   - `writeEEpromDefault()` nulstiller ikke `pickupSelection` (`eeProm_Functions.c:473` er
     udkommenteret) og skriver den aktuelle værdi tilbage (`:410`).
   - Valget følger den monterede pickup og ikke en brugerpræference. Restore udløser derfor
     hverken et relæskift eller 25 s stabilisering.
   - Kun en tom eller ugyldig byte giver default, og det er MM i 2.0 (§9.37).
5. **UART-fejlsvarene er 1.0's** (beslutning 2026-11-27, §4.12).
   - Fejl svares med fri tekst (`uart_control.c:334`, `:477`, `:483`):
     - `uart read error` ved en ugyldig ramme. I 2.0 kun ved en ramme, der starter med `$`
       (§9.65),
     - `uart parse error` ved en ugyldig værdi, og i 2.0 også ved ikke-cifre (§9.45),
     - `uart unknown command '<c>'` ved en ukendt kommando.
   - En værdi over 9 på `T`, `H`, `t`, `S` og `B` giver hverken kvittering eller fejl
     (`:437-473`).
   - Svarene er en del af kontrakten med teststativer til 1.0, og de går ikke gennem
     fritekst-kontakten (§9.44). [D333] bevarer `uart read error` og tier ved en ukendt
     kommando.
6. **Servicesticken giver ingen respons på displayet** (beslutning 2026-11-27, §4.14), som 1.0 og
   [D333] (#253, accepteret tab).
   - **Legacy (kode læst):** `app_usb_cmd.c` viser intet på display eller LED. `LED1_Off()` ved
     unmount (`:243`) er den eneste udgang.
   - **2.0:** Svaret er kvitteringen på sticken. Fejl i læsning, fjernelse og skrivning ses kun i
     `[USB]`-linjerne gennem fritekst-kontakten (§9.44, §9.57).
   - Teknikerens symptom på en fejl er, at sticken står uden `584_ACK.RTF` (§9.57).
   - SVC-005 ("fejl og succes skal se forskellige ud") er opfyldt af kvitteringen (`STATUS`) og
     af, at der ingen fil er ved en fejl. Et overlay er fravalgt, fordi det ville være ny
     GUI-funktionalitet (§1).
7. **Bootloader-triggeren resetter uden ordnet OFF** (beslutning 2026-11-27, §4.13), som 1.0 og
   [D333] FR-1100.
   - **Legacy (kode læst):** `APP_TriggerBootloader()` skriver mønstret og laver software-reset med
     det samme (`user.h:54-62`), også fra ON med relæerne trukket (`app.c:255`). Derefter gælder
     BTL 1.0's pin-init, som ikke kan ændres i 2.0 (§1).
   - **2.0:** Ingen mute og ingen OFF-sekvens før resettet (`AppCore_TriggerBootloader`, [D333]
     `app_core.c:156-160`). Det er en serviceindgang og ikke normal drift.
   - **RA5** er en knap bag et lille hul i bagpladen ved USB-stikket, som betjenes med en
     papirclips, som i [D333] (Michael, 2026-11-27). Brugeren kan nå den og bruger den selv ved en
     opdatering med apparatet tændt. Et tryk under afspilning kan give et klik i højttalerne. Det
     accepteres som i [D333], fordi det kræver en bevidst handling (beslutning 2026-11-27).

---

## 11. Åbne spørgsmål

1. ~~**Mappenavn** for 2.0 ved siden af `App/` (#1).~~ **Afgjort 2026-11-27:** `App2/` (§1).
2. ~~**Bit-identitet:** Er `v1.0` bit-identisk med det image, der er i marken? (#1) Det samme gælder
   BTL 1.0, hvis hex fryses til den samlede hex (§9.61).~~ **Afgjort 2026-11-30:** Ja. Lokale byg
   med XC32 4.60 (2026-11-26) er byte for byte identiske med release-filerne i
   `FW58403_Ver_1.0_Release 25032026`: `FW58403_Ver_1.0.bin` (1 424 124 byte) og
   `SW58403_BL_Ver.1.0.hex` (236 613 byte). Den eneste kildeændring siden `v1.0` er sletningen af
   backupfiler, der ikke indgår i bygget (`222bcaf`). BTL 1.0's hex kan derfor fryses fra
   release-filen (§9.61).
3. ~~**Kendte fejl og klager fra marken** er ikke samlet (#1).~~ **Afgjort 2026-11-30 (Michael):**
   To kendte fejl. Unmute ved skift mellem digitale inputs under user-mute er §9.13 (BNK-09). Fs,
   der står forkert til næste inputskift, er §9.63 (BNK-19).
4. ~~**dB pr. relæ-trin på Helios** (område 3).~~ **Afgjort 2026-11-30 (Michael):** 1 dB pr.
   trin, så `curLvl` 0–84 dækker 84 dB, og digital gain (+6 trin) er 6 dB som i [D333]. Mappingen
   fra bit til relæ står stadig ikke dokumenteret. Tabellerne (`VolumeByte1–3`,
   `ui_globals.c:134`) viser to fine relæer i byte 1 (bit 0 og 1, vægt 1 og 2 trin) og grove relæer i
   byte 2 og 3, der skifter i enheder af 4 trin. Oprindelig formulering:
   Level match vises som "+N dB" pr. trin, og
   digital gain lægger 6 trin til. Det tyder på 1 dB pr. trin ([D333]: 2 dB), men det står
   ikke i koden. Tabellernes mapping fra bit til relæ og dB er heller ikke dokumenteret
   ([D333] har samme åbne punkt).
   - _Område 4:_ Digital gain er +6 trin på Helios og +3 trin ved 2 dB pr. trin på [D333].
     Begge giver 6 dB, og det støtter 1 dB pr. trin.
5. ~~**Expander-navne** (område 4).~~ **Afgjort 2026-11-27:** Navnene følger funktionen.
   `drv_mbexp` er mainboardets expander (0x23, U26 i Helios), og `drv_dacexp` er DAC-modulets
   (0x20, `drv_u26` i [D333]) (§3.1, §4.6).
6. ~~**Hardware-spørgsmål til DAC-modulet og U26** (område 4).~~ **Afgjort 2026-11-27 (Michael):**
   Alle punkter er besvaret:
   - ~~U26 byte 1 bit 2.~~ **Afgjort:** U26 er en PCAL6524. P1_1 er `DAC_REGI` (DAC-modul
     tilsluttet), og P1_2 er `!DAC_MUTE/LOCK/MQA_INT`, interruptet fra DAC-modulet (§4.6).
   - ~~Autoincrement på DAC-modulets expander.~~ **Afgjort:** Den er også en PCAL6524, så AI-bitten
     (0x80) skal med ved multi-byte-adgang. 1.0 og [D333] udelader den, og det rettes i 2.0 (§9.62).
   - ~~Green bias' polaritet.~~ **Afgjort:** Mønstrene fra 1.0 virker og er kravet (§4.6, FR-410).
   - ~~Udgangen ved høj-Z på U16 og U20.~~ **Afgjort:** Den giver fuld output og håndteres som i
     [D333] (§9.32).
   - ~~Forsyningen i standby.~~ **Afgjort:** U26, U16 og U20 mister forsyningen i standby, så en
     tænding er en POR af dem. EEPROM'en har forsyning, så længe MCU'en har (§4.10).
   - ~~EEPROM-typen.~~ **Afgjort:** 24LC04B som i [D333] (§4.11).
   - ~~VBUS i ON og på AC-fault-skærmen.~~ **Afgjort:** VBUS er altid tændt og kan ikke slukkes
     (§4.14, §9.52).
   - ~~Strømbegrænsning af VBUS.~~ **Afgjort:** VBUS går gennem en MICROSMD050F som i [D333]. Efter
     PTC'en måles den halve VBUS-spænding på `USB_VBUS_ANA` (RE4), og 2.0 overvåger den (FR-1304).
7. ~~**Bootloader-pinnen RA5** (§4.13, §10.7).~~ **Afgjort 2026-11-27:** Begge punkter er besvaret:
   - ~~Hvad den er fysisk.~~ **Afgjort 2026-11-27:** En knap bag et hul i bagpladen ved USB-stikket,
     som betjenes med en papirclips, som i [D333]. Brugeren kan nå den (§10.7).
   - ~~Pull-up.~~ **Afgjort 2026-11-27:** Der er ingen ekstern pull-up. MCU'ens interne pull-up
     skal være slået til i MCC. App og BTL 1.0 gør det allerede (`CNPUASET = 0x20U`,
     `plib_gpio.c:70` i begge) (§4.13).
8. **Input-relæerne ved niveau 0** (#60, §9.11, FR-305). Skal de åbnes ved auto-mute, eller
   skal de blive lukket som ved user-mute? Afventer målingen af dæmpningen ved indeks 0
   (BNK-07).
   - Bliver de lukket, flytter relæerne sig kun ved inputskift, tænd/sluk og fejl.
   - Åbnes de, lukkes de igen ved vol-op fra 0. DC'en er da meget dæmpet ved indkoblingen,
     og servoen arbejder, mens der skrues op.
9. **Menu-mute og tænding** (#60, §9.11). Følger menu-mute (FR-314) user-mute med niveau 0 og
   lukket relæ? Får tændingen samme hold mellem lukning af input-relæet og skrivning af
   startniveauet?

---

*Dokumentet vedligeholdes efter samme meta-regel som [D333]: huller opdaget under
implementeringen rettes her, før koden skrives.*
