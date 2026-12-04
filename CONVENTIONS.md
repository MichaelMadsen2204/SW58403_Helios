# Firmware Conventions — Gryphon Audio Embedded Projects

> Version 0.54 — Til review og diskussion
> Platform: STM32U5, PIC32, ATmega (konventioner er platform-uafhængige medmindre andet er angivet)

-----

## 0. Helios-noter (SW58403, 2.0)

Dokumentet nedenfor er overtaget ordret fra D333's `CONVENTIONS.md` 0.54 (`origin/main` @
`fe1787d`, #6) og gælder Helios 2.0 (`App2/`). Noterne her oversætter det til Helios. Ved
modstrid vinder PRD'en (`PRD_HELIOS_2.0.md`), og så skal dette dokument rettes (§12).

- **Historik er D333's.** Issue-numre (`#NNN`), versionsnoter (0.25, 0.27 osv.), filnavne og
  eksempler i teksten henviser til D333's repo og kode, medmindre andet står. Reglerne gælder
  Helios; eksemplerne er dokumentation af, hvorfor reglerne findes.
- **Stier.** D333's `firmware/src` er Helios' `App2/src`. `tests/` og `tools/` er `App2/tests/`
  og `App2/tools/`, og host-bygget er `App2/CMakeLists.txt` (kør med
  `pwsh App2/tests/run_tests.ps1`). CI-filen hedder `.github/workflows/app2_unit_tests.yml`.
- **CLAUDE.md-henvisninger.** "CLAUDE.md §2" og "regel 2" (genereret kode rettes aldrig i
  hånden) svarer i Helios til `CLAUDE.md` afsnittet "Byg": `src/config/` er MCC-genereret og
  rettes aldrig i hånden (MCC-001).
- **Expandere hedder efter funktion (PRD §3.1, §11.5).** `drv_mbexp` er mainboardets PCAL6524 på
  0x23 (U26 i Helios' diagram, rollen hed `drv_u21` i D333). `drv_dacexp` er DAC-modulets
  PCAL6524 på 0x20 (`drv_u26` i D333). Komponentnumre bruges aldrig som modulnavn, fordi samme
  nummer er forskellige kredse i D333 og Helios. Hver fil nævner komponentnummeret i sin
  kommentar.
- **Tidskilden** (NFR-014, "NowMs()" i PRD'en) hedder `DrvTime_NowMs()` i `drv/drv_time.h` og er
  en af §1's tværgående primitiver.
- **Ingen produktvarianter.** Helios har ikke D333/G40's `CFG_PRODUCT_TYPE`; `cfg_product`
  indeholder kun Helios' konstanter.
- **Vagter i Helios.** Maskinelt håndhævet som ctest-mål: §1 (`check_layering.py`), §6
  (`check_markers.py`) og NFR-017 UTF-8 (`check_utf8.py`), hver med selvtest. Endnu ikke
  porteret: §11 TESTSPEJL (`check_testspejl.py`, tilføjes når `App2/src/app.c` findes) og D333's
  modulspecifikke kontraktvagter (UART, DDR, BTL, USB, MPLAB-projekt), som porteres, når modulet
  findes i Helios. Indtil da holdes de regler af review.
- **Platform.** Kun PIC32-afsnittene i §10 er relevante for Helios (PIC32MZ DA, Harmony 3,
  Legato).

-----

## 1. Arkitekturel lagdeling

Dette er det vigtigste princip. Et lag må **aldrig** kalde direkte ned i et lag det ikke ejer, og **aldrig** kalde opad.

```
┌─────────────────────────────┐
│         GUI Layer           │  TouchGFX / Legato
├─────────────────────────────┤
│       Application Layer     │  Audio ctrl, input sel, state machines
├─────────────────────────────┤
│     Configuration Layer     │  Produkt-parametre, input-navne, startup-adfærd
├─────────────────────────────┤
│        Service Layer        │  Volume svc, input svc, error svc
├─────────────────────────────┤
│       Hardware Layer        │  I2C, GPIO, DAC, relay drivers
└─────────────────────────────┘
```

**Regler:**

- **GUI** kender kun Application Layer. Den kalder aldrig en HAL-funktion direkte.
- **Application Layer** kender Configuration Layer og Service Layer. Den ved ikke om I2C eller register-adresser.
- **Configuration Layer** indeholder kun *hvad* produktet er konfigureret til at være — ingen logik, ingen hardware-kald. Lagets **runtime-tilstand** (indstillingslager, live-værdier) læses af Application og Service Layer og tilgås aldrig direkte fra GUI. GUI må dog læse lagets rene **compile-time produkt-konstanter** (se undtagelsen nedenfor).
- **Service Layer** kender Hardware Layer via abstrakte interfaces (function pointers eller HAL-wrappers) og må *læse* Configuration Layer (produkt-parametre) — aldrig skrive til den (én navngiven undtagelse: persistens-servicen, se nedenfor). Den ved ikke om TouchGFX.
- **Hardware Layer** kender ingen af de øvrige lag. Den eksponerer et rent API.

**Tegn på at et lag skrider (rød flag):**

- `#include "TouchGFX/..."` i en service- eller hardware-fil
- `HAL_I2C_Master_Transmit()` kaldt direkte fra en GUI-callback
- En state machine der også indeholder display-opdateringer
- Hardkodede produkt-parametre i Application eller Service Layer (hører i Configuration Layer)
- GUI der skriver direkte til konfiguration
- En hardware-linje/-pin/-signal der ejes af et modul, læst eller skrevet **råt fra et højere lag** i stedet for gennem modulets driver (og eksponeret opad via en service-getter)

### Tværgående primitiver (undtagelse til lag-reglen)

Lag-reglen ovenfor gælder *funktionalitet* — et lag må ikke nå ned i et andet lags
**logik, hardware eller produktviden**. Den gælder **ikke** rene, tilstandsløse primitiver
der er fundamentale på tværs af hele systemet, på linje med sprogets egne byggesten
(`<stdint.h>`, `<string.h>`). Sådanne primitiver må læses fra ethvert lag.

En primitiv kvalificerer **kun** når den opfylder alle fire:

1. den er tilstandsløs og side-effekt-fri set udefra (et rent opslag/en ren beregning),
2. den indkapsler ingen produkt-parametre (Configuration Layer) og ingen device-logik,
3. den eksponeres af præcis ét modul med et rent API, og
4. den er listet eksplicit nedenfor — dette er ikke en generel "utils må kaldes overalt"-fritagelse.

**Godkendte tværgående primitiver:**

- **Monoton tidskilde** — `drv/drv_time.h`, `DrvTime_NowMs()` (monoton millisekund-tæller,
  wrap-sikker). Tid er ikke en *enhed*; at tråde en klokke gennem hvert lags funktionssignaturer
  er upraktisk og fejlbart i sig selv. Modulet wrapper Harmony-`SYS_TIME` ét sted, så ingen anden
  fil kalder `SYS_TIME_*` direkte.

  **Undtagelse — rå SYS_TIME-poll til lokale timeouts:** Hardware Layer-drivere (herunder
  den bundne putc i `drv_uart1.c`, #224/#265) må kalde `SYS_TIME_CounterGet()`/`SYS_TIME_CountToMS()`
  direkte til **korte, lokale** busy-wait-timeouts (sub-sekund, fx I²C-transfer-vagt eller en
  diagnostisk udgang der ikke må blokere boot), forudsat at DIFF'en tages på den **rå tæller før**
  ms-konvertering — `SYS_TIME_CountToMS(SYS_TIME_CounterGet() - t0)` — så den er wrap-sikker.
  Dette er **ikke** en monoton tidsbase og må ikke bruges til varighedsmåling på tværs af kald;
  brug `DrvTime_NowMs()` til alt andet. Markér hvert sådant sted inline med
  `/* jf. CONVENTIONS §1 */`.

- **Global touch-event-tid** — `touch_bridge.h`, `TouchBridge_GetLastEventMs()`
  (nu-tid ved seneste SYS_INP-touch-event, samme wrap-sikre ms-base som DrvTime_NowMs).
  Wrapper Harmony-`SYS_INP` ét sted, så ingen anden fil registrerer egne touch-lyttere.
  Skærm-agnostisk → tillader inaktivitets-features (auto-dim, Auto Standby #115) at
  observere touch uden GUI→App-opkald. KUN tidsstempel-opslaget er primitivt; selve
  touch-tilstands-API'et (IsTouchDown/GetLastPoint) forbliver GUI-lag.

- **Diagnostisk udgang** — `drv/drv_dbglog.h`, `DrvDbglog_Puts()` (fri udviklertekst på UART1,
  kun når runtime-kontakten `$D` er tændt; #224). **Bevidst afvigelse fra krav 1:** modulet har
  én bit tilstand (kontakten) og én sideeffekt (bytes på UART1). Den tillades fordi udgangen pr.
  definition ligger uden for produktets funktionelle adfærd: den må aldrig læses tilbage, aldrig
  styre en beslutning og aldrig bruges som fangst-mekanisme (§6 krav 2, 0.19 — en trace er
  udviklerdiagnostik, ikke eksponering til brugeren). Må kaldes fra Hardware, Service og
  Application Layer samt `app.c`; **ikke fra GUI**. FR-1200/1201-kvitteringerne (`#..;`) går
  aldrig herigennem og påvirkes ikke af kontakten. Udgangen er bundet (pr.-byte-timeout) og kan
  ikke hænge opstarten; al anden fri tekst på UART1 (`printf`, egne putc-loops) er forbudt.
  **Udførelseskontekst (0.37):** kaldet er en bundet busy-wait (op til `DRV_UART1_TX_BYTE_TIMEOUT_MS`
  pr. byte, dvs. op til len × 2 ms pr. linje) og må derfor **aldrig ske fra ISR-, callback- eller
  NMI-kontekst** — kun fra main-loop/task-tick (§4). drv_uart1 arbitrerer ikke mellem kaldere;
  forudsætningen om én kontekst er det, der holder linjerne hele. Dukker der en ISR-kalder op,
  skal linje-serialisering indføres i drv_uart1, ikke i kalderen.

  **Kontakt-API'et er medtaget i fritagelsen, men snævert fenced (0.23, #255).**
  `DrvDbglog_Init()`, `DrvDbglog_SetEnabled()` og `DrvDbglog_IsEnabled()` er navngivet her, så de
  må kaldes uden en mellemliggende service — men kun sådan:

  - `Init()` kaldes **kun fra `app.c`** (`APP_Initialize`, med `CFG_PRODUCT_DBGLOG_DEFAULT`).
    Det er ikke et lagbrud, fordi `drv_dbglog` er en tværgående primitiv og `Init()` er navngivet
    i fritagelsen her — ikke fordi `app.c` er kompositionsroden (0.41, #381: rodens `_Init`-kald
    følger lag-reglen som alle andre kald, se "Fritagelsens omfang" nedenfor).
  - `SetEnabled()` kaldes **kun fra den UART-kommando der implementerer `$D`** (`app_uartcmd`).
  - `IsEnabled()` må **kun** bruges til at rapportere kontaktens tilstand i kvitteringen
    `#D:xx;` — **aldrig til at forgrene funktionel adfærd.** Det er hele grunden til at
    fritagelsen er forsvarlig: læses kontakten aldrig af logik, kan produktets adfærd ikke
    afhænge af om en udvikler har en terminal tilkoblet. Bryder en fremtidig ændring den regel,
    er det ikke længere en diagnostisk udgang, og fritagelsen bortfalder.

  En hel service for en debug-kontakt ville være over-engineering; fencingen ovenfor rammer
  præcis det der gør en kontakt farlig. Bemærk at dette er en **anden** afvigelse end krav 1
  ovenfor: den dækker modulets tilstand, denne dækker hvem der må stille på den.

**"Må aldrig læses tilbage" gælder PRODUKTIONSKODE — testkode må assertere (0.25, hul C).**
Forbuddet ovenfor var skrevet uden at skelne, og gjorde dermed en hel klasse tests formelt
ulovlige: `test_drv_usbmsd.c` og `test_svc_usb.c` læser den opsamlede tekst fra
`mock_drv_dbglog` og påstår på `[USB]`-linjerne. Efter #258 er loglinjen den **eneste**
virkning af mount/unmount — tilstandsgetterne blev fjernet netop fordi de var kalderløse
(§6) — så uden den assertion var adfærden slet ikke dækket. Enten var testene et regelbrud,
eller også var reglen for bredt formuleret. Det sidste er tilfældet. Præcisering:

- **Produktionskode må aldrig læse udgangen tilbage.** Uændret, uden undtagelse. Det er hele
  grundlaget for fritagelsen: kan produktets adfærd ikke afhænge af loggen, kan en tilkoblet
  terminal ikke ændre hvad apparatet gør.
- **Testkode må assertere på udgangen — men kun når der ikke findes en bedre observable.**
  Findes der en statuskode, en getter eller et mock-kaldstal, er det den testen skal påstå på;
  en log-assertion ved siden af er tilladt, men bærer ikke beviset alene **og kræver ingen
  markør** (0.40).
- Er loggen den eneste observable, skal testen **sige det ved assertionen** og navngive det issue
  som skal give adfærden en rigtig observable. Markøren gør synligt at rettelsen **vil** bryde
  testen, og at netop det brud er meningen. Hvilken markør afhænger af hvorfor observablen
  mangler:
  - Er den manglende observable **kasseret fejlinformation**, gælder §6's vokabular og markøren
    er `gæld:` med issue-nummer. Eksempel: `test_drv_usbmsd.c`s USB-fejlstier bar `gæld: #253`,
    indtil #253 afgjorde dem som `accepteret-tab:` (næste punkt).
  - Er fejlinformationen kasseret som `accepteret-tab:` (§6, alle tre spærrer argumenteret væk),
    er loggen den **tilsigtede** observable. Testen siger det ved assertionen med
    `accepteret-tab:` og henviser til kode-markøren, der bærer argumentet; intet issue (0.49).
    Eksempel: `test_drv_usbmsd.c`s USB-fejlhændelser (#253).
  - Er observablen derimod bare **endnu ikke bygget** — fx en tilstand der blev fjernet fordi
    den var kalderløs (§6) og kommer igen med sin kalder — er der ingen fejl at have gæld i.
    Så er en almindelig issue-henvisning ved assertionen nok. Eksempel: mount/unmount i
    `test_drv_usbmsd.c`, hvor tilstanden faldt i #258 og vender tilbage i #225.
  - Er loglinjen derimod **selv den specificerede adfærd** — udviklerdiagnostik by design, hvor
    ingen produkt-observable er tilsigtet og ingen fejlinformation går tabt — er der hverken gæld
    eller et issue at henvise til (0.30, H2). Så skriver sektionsbanneret tre ting: at
    **loglinjen ER adfærden** (ordret, så tilfældet er grep-bart), hvilken **rigtig observable**
    den underliggende tilstand har og hvor den testes, og hvorfor ingen produkt-observable er
    tilsigtet. Eksempel: `[UART] rx-fejl N` i `test_app_testcmd.c` (#273) — tælleren testes mod
    `DrvUartTest_GetRxErrorCount` i `test_drv_uart_test.c`; linjen findes for at en bænk-pc kan se
    fejl på et link kun bænken har.

    Prøven for om tilfældet er dette og ikke `gæld:`: **ville en bruger uden terminal savne
    oplysningen?** Ja → det er kasseret fejlinformation, §6 krav 2 gælder, markøren er `gæld:`.
    Nej → loglinjen er adfærden. Tvivl afgøres til `gæld:`. Der indføres bevidst intet nyt
    nøgleord i §6's lukkede vokabular: tilfældet er ikke et *tab* (§6's akse) men en
    *test-begrundelse* (denne regels akse).

  Det er ikke ordkløveri: `gæld:` betyder i §6 at et tab rammer en af de tre spærrer. Bruges
  ordet om en observable der blot mangler endnu, holder markørerne op med at kunne søges efter.

  Deler en **afgrænset gruppe** tests samme manglende observable, må markøren stå én gang ved
  gruppens sektionsoverskrift frem for på hver enkelt assertion — men kun når gruppen er
  visuelt afgrænset (sektionsbanner) og markøren nævner hvilke logtekster den dækker. Otte
  enslydende markører gør ikke testfilen mere sand, kun sværere at læse.

**Det flytter ikke §6 krav 2.** At en test kan læse loglinjen gør den ikke til eksponering til
brugeren: en assertion beviser at kodestien blev kørt, ikke at nogen kan se resultatet på
apparatet. De to regler måler hver sin ting og skal blive ved med det.

**Prisen, sagt højt:** en log-assertion binder testen til fri udviklertekst. Omdøbes `[USB] mount`
til `[USB] monteret`, bliver testen rød uden at adfærden er ændret. Det er acceptabelt fordi
markøren gør tilstanden midlertidig — og det er samtidig grunden til at en rigtig observable
altid vinder, når der findes én.

**Fritagelsens omfang: de listede FUNKTIONER, ikke modulet (0.22, hul A).**
Listen ovenfor navngiver funktioner, mens prosaen taler om moduler — det gav et hul. Præcisering:

- **Brugs-API'et** (den listede funktion, fx `DrvDbglog_Puts()`) er fritaget og må kaldes fra de
  lag posten angiver.
- **Kontrol-API'et** — tilstandsændrende kald på samme modul, fx en `SetEnabled()` og dens
  `IsEnabled()`-modstykke — er **ikke** fritaget by default. Det er device-styring, og krav 1
  (tilstandsløs, side-effekt-fri) rammer det direkte. Skal et højere lag kunne stille på et
  primitiv, er der to lovlige udveje: før det gennem en service som al anden hardware-styring,
  **eller** navngiv kontrol-funktionerne eksplicit i posten med en fencing der siger hvem der må
  kalde dem og hvad returværdien må bruges til (§12-proces). `drv_dbglog` er gået ad den anden
  vej — se posten ovenfor.
- **`<Modul>_Init()` fra kompositionsroden følger lag-reglen som ethvert andet kald (0.41, #381).**
  Kompositionsrodens opgave er at wire modulerne sammen, men den initialiserer kun de moduler den
  selv må kalde: services, og de drivere §1 i forvejen fritager (primitiverne ovenfor) eller
  undtager (0.26/0.27 nedenfor). En driver med en service-ejer initialiseres **af den service**
  (`SvcSettings_Init` → `DrvEeprom_Init`; U12: `SvcPower_Init` → `DrvI2c1_Init`, #374) — den der
  ejer driverens politik, ejer også dens livscyklus. Et `DrvX_Init()` direkte fra `app.c` er et
  lag-spring og kræver 0.27-markør med alle seks krav opfyldt; har driveren ingen service-ejer og
  opfylder den ikke 0.27, er det netop tegnet på at et servicelag mangler.
  *Historik:* indtil 0.41 sagde dette afsnit det modsatte ("ikke omfattet af lag-reglen
  overhovedet"), mens `tools/check_layering.py` håndhævede lag-spring også for `_Init`. Teksten er
  rettet ind efter guarden (#381), fordi guardens adfærd er den MZ de facto har fulgt siden 0.25,
  og fordi en driver uden ejer er den situation 0.27 findes for at fange. Primitivernes egne
  `Init()`-regler (fx `DrvDbglog_Init` kun fra `app.c`) står uændret — de hviler på
  primitiv-fritagelsen, ikke på kompositionsrod-rollen.

Pointen er at en udvidelse skal **skrives ind**, ikke antages. Et modul der bare tilfældigvis
har en listet funktion, får ikke hele sin header fritaget.

Kryds-lags-include af et primitiv-modul præfikses med lagmappe som al anden kryds-lags-include (§7):
`#include "drv/drv_time.h"`, `#include "drv/drv_dbglog.h"`. `touch_bridge.h` ligger i kilde-roden (ikke en lagmappe) og inkluderes
derfor uden præfiks; en evt. fremtidig flytning til en lagmappe er ren hygiejne. Nye primitiver
tilføjes kun til listen ved samme proces som enhver anden konventions-ændring (§12).

### Compile-time produkt-konstanter i GUI (undtagelse til §1)

§1 forbyder GUI at tilgå Configuration Layers **runtime-tilstand** (indstillingslager, live-værdier)
— det skal fortsat gå via Application Layer. Reglen gælder **ikke** lagets rene, tilstandsløse
**compile-time produkt-konstanter** (clamp-grænser, navnelængder, mode-koder o.l.). De er
single-source-of-truth for både App og GUI; at duplikere dem gennem App-laget ville skabe to kilder
til samme tal.

En Cfg-konstant må læses direkte fra GUI **kun** når den opfylder alle fire:

1. den er en ren compile-time-værdi — et `#define`, en `enum`-konstant, en dimension brugt i
   `_Static_assert`, eller et `const`-kvalificeret produkt-objekt (fx en versionsstreng) — ingen
   runtime-tilstand,
2. den er tilstandsløs og indkapsler ingen logik, hardware eller runtime-indstilling,
3. den er single-source-of-truth (samme konstant bruges af App/Svc), og
4. adgangen er **læse-kun** — GUI skriver aldrig til Configuration Layer.

Runtime-**indstillinger** (aktuelt input, volumen, valgte modes, navne-*værdier* osv.) er IKKE
omfattet: dem henter/skriver GUI fortsat via Application Layer (fx `AppSettings_*`). GUI må aldrig
kalde en runtime Cfg-getter/-setter (`CfgSettings_*`/`CfgProduct_*`-funktioner) direkte.

Kryds-lags-include præfikses med lagmappe som al anden kryds-lags-include (§7):
`#include "cfg/cfg_product.h"`.

### Persistens-servicen lægger modellen i Configuration Layer (Helios, #10)

§1 siger, at Service Layer aldrig skriver til Configuration Layer. Persistens-servicen
(`svc_settings`) er den ene undtagelse. Den må lægge en indlæst eller defaultet model i cfg-laget
med `CfgSettings_LoadModel()` og `CfgSettings_SetLoaded()`, men kun i to situationer:

1. ved boot, når modellen er læst fra EEPROM, og
2. når defaults skrives (tom eller ugyldig EEPROM).

Alle andre ændringer af indstillinger går fortsat gennem Application Layer via `CfgSettings_Set*()`.
Ingen anden service må skrive til Configuration Layer.

Begrundelse: D333 gør det samme (`SW_U3_REBUILD/firmware/src/svc/svc_settings.c:130` og `:337`,
`origin/main`), og PRD §1 siger, at D333's testede kode gælder ved konflikt. Reglen dækkede ikke
mønstret. Koden var ikke forkert. Besluttet 2026-12-01 (kommentar på #10), og foreslås også til
D333's CONVENTIONS.

### Peer-service dataoverdrag via kompositionsroden

Nogle gange ejer én service en HW-læsning som en **anden** service skal fortolke — fx U21 (amp) og
U26 (DAC) deler INT-linje og poll-kadence, så `svc_ampstatus` ejer den fælles I²C-transaktion, mens
`svc_dac` ejer U26-bittenes betydning. Den **rå** læsning må relæes peer-til-peer gennem
app-kompositionsroden, forudsat **alle tre**:

1. **Producenten fortolker ikke** — den udlæsende service videregiver en rå driver-værdi uden at
   kende dens bit-semantik.
2. **Forbrugeren ejer afkodningen** — den modtagende service dekoder værdien via sin egen driver;
   registersemantik bor i præcis ét lag.
3. **App fortolker ikke** — kompositionsroden transporterer kun (rå værdi + driverens læseudfald);
   den forgrener aldrig på de enkelte bit. Læseudfaldet bæres videre som driverens egen status, ikke
   kollapset til én bool — forbrugeren kan have brug for skellet transient/permanent (§6
   liveness-tællere; 0.31, #312).

Bryder én af de tre → indkapsl i stedet i en service-ejet type, så råt register-format ikke lækker
på tværs af lag.

### Peer-driver-wiring via App-laget (0.26, #264)

De to mønstre nedenfor og ovenfor handler om **peer-services**. Der findes et tredje tilfælde:
to peer-**drivere**, hvor den ene skal kalde en funktion i den anden, og ingen af dem må kende
den anden. `drv_i2c2`/`drv_i2c3` skal kunne suspendere `drv_ir_rc5`s blokerende afkodning under
en transfer (#97/#201) — ellers fryser IR-ISR'ens ~24 ms interrupt-deaktivering en igangværende
transfer midt i en byte og wedger bussen. En `#include` den ene vej ville binde to drivere
sammen; det er værre end problemet.

**Wiringen udføres derfor af det App-modul der ejer domænet** (`app_ir.c`), ikke af `app.c`.

**Hvorfor ikke kompositionsroden — det blev målt.** Det oplagte svar er "flyt det til `app.c`,
den wirer jo moduler". Det blev prøvet under #264 og forkastet på tre målte grunde:

1. §1 tillader kun `app.c` at røre de **listede primitiver** (`drv_time`, `touch_bridge`,
   `drv_dbglog`). `DrvI2C2_SetBusGuard` er ikke blandt dem, så flytningen **flyttede bare
   bruddet** — `check_layering` gav uændret ni advarsler, nu med `app.c` i stedet for `app_ir.c`.
2. Flytningen ville **udvide** kompositionsrodens hardware-flade med tre driver-includes —
   det stik modsatte af hensigten med §1's snævre liste.
3. `app.c` linkes aldrig i host-testvognen. Wiringen ville gå fra at være **testet på
   produktionskode** til i bedste fald et `TESTSPEJL` — en håndkopi, hvis markør kun tjekkes
   for eksistens (§11). Det den beskytter mod er en bus-wedge der kostede en bænksession.

**Krav — alle fire:**

1. **Begge parter er drivere**, og wiringen findes netop fordi ingen af dem må inkludere den
   anden. Er den ene en service, hører sagen under peer-service-mønstrene i stedet.
2. **App fortolker ikke.** Der overdrages en funktionspeger, intet andet. App forgrener aldrig
   på noget den to drivere udveksler — samme krav som "App fortolker ikke" ovenfor.
3. **Engangs-wiring i modulets `Init`**, med et eksplicit rækkefølgekrav skrevet i kilden, når
   wiringen forudsætter at den ene driver allerede er initialiseret.
4. **Wiringen SKAL være host-testet på produktionskode** — en test der påstår hvilken funktion
   App faktisk registrerede. Det er hele prisen for at undtagelsen ikke flyttes til roden, og
   den skal betales, ikke loves. Mock'en gemmer pegeren som spy; den simulerer ikke selve
   guard-kaldene. (Netop dette krav afslørede at #97's I²C2-kobling var **utestet**, mens dens
   #201-tvilling var dækket: `mock_drv_i2c2` kasserede pegeren. Lukket i #264.)

**Markering:** `// CONVENTION-EXCEPTION:` ved hvert kaldsted, der navngiver mønsteret
(*peer-driver-wiring*), begge drivere, issuet og den test der verificerer koblingen.
`tools/check_layering.py` skelner undtagelsestype på markørteksten: en markør der hverken nævner
*peer-driver-wiring* eller *eksklusiv driver-ejerskab* er en **fejl** (#279) — en undtagelse der
dæmper uden at sige hvilken regel den hviler på, er ingen undtagelse. Peer-wiring-kald tælles
**ikke** under 0.27's krav 1; dette mønster har intet enkelt-forbruger-krav. Markøren dæmper
**kun** lag-spring nedad. Et opadgående kald kan aldrig ties med en markør; den regel har ingen
undtagelsessti.

### Eksklusiv driver-ejerskab i App-laget (0.27, #264; 0.35, #265)

Hovedreglen står fast: App orkestrerer via services, og en driver nås gennem det servicelag der
ejer den. Men der findes kæder hvor servicelaget ville være **tomt** — ren videresendelse uden
politik. IR-kæden er én: `drv_ir_rc5` leverer færdigt afkodede RC-5-kommandoer, og al politik
(toggle/nyt tryk, to-fase typematic, FR-702/703-gating, handler-dispatch) er FR-kortlagt
applikationslogik. Et `svc_ir` ville bestå af `SvcIr_GetCommand` → `DrvIrRc5_GetCommand` og
intet andet.

Et lag uden indhold er ikke gratis: det er en fil mere at holde synkron, en mock mere, og en
indirektion der får læseren til at lede efter politik der ikke findes.

**Et App-modul må eje sin driver direkte, når ALLE seks gælder:**

1. **Præcis én forbruger.** Driverens API kaldes fra ét og kun ét App-modul. Er der to, er der
   arbitrering at udføre — og arbitrering er service-arbejde.
2. **Ingen delt perifer-enhed.** Ingen anden driver driver den samme hardware. Deles den, hører
   ejerskabet i Service Layer (jf. "Eksklusivt ejerskab via komposition" nedenfor).
3. **Driveren leverer færdig-fortolkede værdier.** Ingen registersemantik lækker opad — der er
   ikke noget for et servicelag at afkode.
4. **Politikken i App-modulet er FR-kortlagt applikationslogik**, så et servicelag ville være
   ren videresendelse.
5. **Host-testet mod driverens mock**, som al anden App-logik.
6. **Undtagelsen falder ved forbruger nummer to.** Opstår en anden kalder, er kravet et
   servicelag — ikke en markør mere.

**Markering:** `// CONVENTION-EXCEPTION:` ved hvert kaldsted, der navngiver mønsteret
(*eksklusiv driver-ejerskab*), driveren, issuet og hvilket af de seks krav der bærer.
`tools/check_layering.py` honorerer markøren **og håndhæver krav 1** mod **alle** forbrugere af
driveren i `app/` og `svc/`, markerede eller ej: har en undtaget driver mere end én, er det en
**fejl**, ikke en advarsel. (Før #279 talte guarden kun markerede forbrugere, så en umarkeret
anden forbruger gav blot en advarsel — præcis det tavse råd krav 1 skal forhindre.) Krav 1 er
netop det der rådner tavst — de øvrige fem holdes af review. Guardens egen korrekthed bevises af
`tools/test_check_layering.py` (ctest `check_layering_selftest`), én mutation pr. test.

**Eksempel 2 — `app_testcmd` (afgjort i #265).** Indtil #265 var kæden udtrykkeligt IKKE
omfattet: `drv_uart_test` og `drv_dbglog` kaldte begge plib_uart1 direkte, uden ejer og med hver
sin ventestrategi — krav 2 fejlede, og en markør ville have dæmpet en ægte ejerskabssag.
Løsningen var ikke et servicelag (ren videresendelse, og `drv_dbglog` kaldes fra Hardware Layer
og kan ikke gå den vej), men en **perifer-ejer i Hardware Layer**: `drv_uart1` ejer UART1, som
`drv_i2c2` ejer I²C2, og `drv_uart_test`/`drv_dbglog` er dens forbrugere. Dermed holder krav 2,
og `app_testcmd` ejer `drv_uart_test` under samme seks krav som `app_ir`. Ejerskabet håndhæves af
`tools/check_uart_contract.py` (kun `drv_uart1.c` må kalde `UART1_*`). Læren: **"delt
perifer-enhed" løses nedad (én driver ejer perifer-enheden), ikke opad (et tomt servicelag)** —
Service Layer er til arbitrering mellem *forbrugere*, ikke til at skjule at to drivere rører
samme register.

### Eksklusivt ejerskab via komposition (peer-service om delt HW-output)

Ovenstående mønster dækker dataoverdrag. Det omvendte tilfælde er **eksklusivt ejerskab**: to
peer-services har hver en gyldig grund til at skrive til **samme** hardware-output, og den ene
skal midlertidigt overtage det eksklusivt fra den anden — fx `svc_power` der under nedlukning
(`SVCPOWER_STOPPING`) overtager mute-relæet fra `svc_mute` (#193).

**Krav:**

1. **Kompositionsroden gater, den underliggende service kender ikke gaten.** Den overtagne
   service (`svc_mute`) har ingen viden om at den er gatet ude — gaten sidder som et if i
   `app.c`, ikke som en tilstand inde i den gatede service.
2. **Den overtagne service SKAL have sin sekvens sat i hvile ved selve overdragelsen** — ikke
   først når gaten (ude)lukker den. En sekvens der blot gates ude, men fortsat står midt i sine
   egne trin, kan genoptage blindt i det øjeblik gaten åbner igen og ramme et trin der forudsætter
   hardware ejeren netop har initialiseret. "Pause og genoptag ukritisk" er **ikke** standard —
   eksplicit `Abort()`/`Reset()` af den overtagne services sekvens er.
3. **Testkrav dækker BÅDE under og efter overdragelsen**: mindst én test der beviser sekvensen
   forbliver i hvile gennem mange ticks mens overdragelsen varer, og mindst én test der beviser
   den korrekte, harmløse tilstand EFTER overdragelsen ophører igen (ikke kun at overtagelsen selv
   virker).
4. **Event-drevne indgange er også kilder (0.28, #276).** Krav 1–3 og kompositionsgates dækker
   *tick-drevne* kilder (`*_Tick()`-kald). En delt bus kan også nås fra *event-drevne* indgange:
   UART-kommandohandlere, GUI-callbacks (Legato-touch) og IR-handlere, som ikke går gennem nogen
   gate i superloopen. Når en sekvens overtager en delt bus eksklusivt (fx STOPPING om I²C2), skal
   den kommentar der påstår quiesce opremse **både** tick- og event-drevne kilder udtømmende, og
   hver event-drevet indgang der kan nå bussen skal enten **deaktiveres ved overdragelsen** (fx
   `AppTestcmd_SetEnabled(false)` på samme kant som `Abort()`-kaldene) eller markeres
   `accepteret-tab:` med vinduets længde og hvad der kræves for at ramme det. Baggrund: legacy
   dækkede disse kilder implicit ved at slå interrupts fra; rebuild holder dem tændt (PRD §9.31),
   så hullet er reelt og ikke arvet.

**Eksempel:** `app.c` (`APP_Tasks`) kalder `SvcMute_Abort()` ved selve STOPPING-indgangen og
gater `SvcMute_Tick()` ude mens `SvcPower_GetState() == SVCPOWER_STOPPING` varer
(`SW_U3_REBUILD/firmware/src/app.c`, STOPPING-kant-blokken og gaten foran `SvcMute_Tick()`-kaldet).
Testkrav opfyldt af `SW_U3_REBUILD/tests/test_svc_power.c`:
`test_MuteTick_AbortedAtStoppingEntry_FrozenUnmute_NoResumeAcrossManyTicks` (under overdragelsen)
og `test_MuteTick_AbortedAtStoppingEntry_FrozenAtRestoreVolume_NoI2C3RetryResumes` (tilstanden
efter overdragelsen — ingen genoptaget I2C3-retry mod en uinitialiseret ekspander).
Krav 4 opfyldt af samme STOPPING-kant-blok (#276, PR #282): udtømmende kildeliste i kommentaren,
`AppTestcmd_SetEnabled(false)` for UART-interfacet, `accepteret-tab:` for GUI-setters og IR;
testet af `test_Testcmd_DisabledAtStoppingEntry_FrameNeverDispatched`.

### Ukonkurreret skrivning til et peer-ejet output (0.51, #425)

Det modsatte tilfælde af eksklusivt ejerskab: en service skriver én gang til et HW-output, som en
**anden** service ellers er eneste skriver af, og ingen af dem konkurrerer om det i det øjeblik.
Eksempel: `svc_power` ON-trin 5 sætter pickup-relæet (`DrvU21_SetPickup`), så phono-trinnet
stabiliserer på det gemte valg (FR-850, #421). Ellers er det `svc_input` (`SvcInput_SetPickup`), der
ejer outputtet.

**Tilladt direkte via driveren, når alle fire krav er opfyldt:**

1. **Ingen konkurrence i fasen.** Ejeren kan ikke kaldes, mens skrivningen sker, og det er sekvensens
   fase, der udelukker det. Eksempel: ejerens eneste kalder er pickup-menuen
   (`AppSettings_SetPickup` fra `gui_pickup_select.c`), og den kan ikke nås i ON-trin 5, fordi
   betjeningsskærmen først vises i trin 6. Kan ejeren nås samtidig, gælder "Eksklusivt ejerskab via
   komposition" i stedet.
2. **Ejeren tilføjer ingen politik.** Ejerens API sender kun videre til driveren. Har ejeren politik
   (validering, sekvens, arbitrering), skal skrivningen gå gennem ejerens API.
3. **Samme værdi-semantik som ejeren.** Skriveren afleder værdien præcis, som ejerens kaldere gør, så
   hardware og visning ikke kan komme ud af trit.
4. **Konvergens ved fejl er beskrevet.** Kommentaren nævner den skrivning, der senere bringer outputtet
   i den rigtige tilstand, hvis denne skrivning fejler.

**Markering:** `// PEER-OUTPUT:` ved kaldstedet. Markøren nævner ejeren (service + funktion), issuet
og den fase, der udelukker konkurrence. Ejerens funktion får en tilsvarende linje i headeren
(`Øvrige skrivere: …`), så eneste-skriver-påstanden ikke står forkert dér. `check_layering.py`
håndhæver ikke mønstret; de fire krav holdes af review.

-----

### Committet bænk-API i produktionskode (0.37)

Funktioner der kun findes, for at en bænkmåling kan udløse eller observere noget, firmwaren ikke
gør af sig selv (ordbogen: *bænk-hook*, form 2 — fx `DrvU26_BenchSetAbsent`,
`SvcSystem_WdtHangEmptyLoop`), må committes i produktbuildet på disse vilkår:

1. Navnet bærer `Bench` eller `Hang`, og headeren siger eksplicit "kun fra UART-kommandoen `$x`;
   må aldrig kaldes fra produktlogik".
2. **Eneste kalder er `app_uartcmd`** via en egen `$`-kommando, der følger lagdelingen (App→Svc→Drv).
   Hooken bor i det lag der ejer det, den manipulerer (§1).
3. En hook der ændrer tilstand, skal have en **genopretningskommando** (`$N:00;`), og headeren skal
   sige, hvad der sker, hvis den glemmes (fx "U26 forbliver omdirigeret til næste POR").
4. Kommandoen host-testes i `test_app_uartcmd` og dokumenteres i PRD §9 (afvigelse fra legacy) med
   hvad den gør ved enheden — særligt hvis den er destruktiv (`$W:0x` giver en garanteret DMT-reset).
5. **Armeret hook (0.38, #338):** en hook hvis virkning er udskudt til næste boot via persistent RAM
   (fx `$W:04;`) kan pr. definition ikke læses af `app_uartcmd` og ikke have en `$`-genopretning
   (enheden hænger straks). For den erstattes vilkår 2–3 af: ét navngivet læsested i produktionskoden
   (dokumenteret i hookens header), armering kun via `$`-kommando, indbygget afarmering på en
   produkt-defineret grænse (fx reboot-loftet) **og** ved enhver ikke-watchdog-boot, og begrundet
   usandsynlighed for utilsigtet armering (eget magic-ord bag slottets magic).

Bænkkommandoer er aktive fra `AppTestcmd_Init`, dvs. gennem hele tændsekvensen; det er accepteret,
fordi 6-byte-rammen ikke kan opstå tilfældigt fra en flydende U1RX, og fordi ingen IR-/GUI-vej når dem.

## 2. Navngivning

### Variable

|Scope              |Præfiks|Eksempel         |
|-------------------|-------|-----------------|
|Global (fil-extern)|`g_`   |`g_currentVolume`|
|Static (fil-lokal) |`s_`   |`s_retryCount`   |
|Lokal              |ingen  |`timeout`        |
|Konstant (global)  |`k_`   |`k_MaxVolume`    |

**`static const`-tabeller (præfiks-afgørelse):** En fil-lokal `static const` (opslagstabel, layout,
font-id-liste o.l.) har konstant-karakter og bruger `k_`-præfikset — ikke `s_`. `s_` reserveres til
*foranderlig* fil-lokal state. En `static const` opfylder formelt begge kategorier; konstant-karakteren
vinder. Eksempel: `static const int32_t k_NameFontId[]`, men `static leFixedString s_nameStr[]` (mutérbar).

### Funktioner

- Format: `<Modul>_<Handling><Objekt>()` — fx `AudioCtrl_SetVolume()`, `InputSvc_Select()`
- Intet modul må have funktioner der hedder `Init()` alene — altid `ModulNavn_Init()`
- Boolean-returværdier: `Is`, `Has`, `Can` — fx `ErrorSvc_IsFaultActive()`
- Alt der eksporteres i en header SKAL have modulpræfiks. Fil-lokale `static` helper-funktioner
  må undlade modulpræfiks, men skal have et beskrivende navn (fx `NowMs()`, `Accept()`).
- **Getters (`Get`/`Is`/`Has`/`Can`/`Should`) er rene set udefra (0.44, #392-review).** Et kald må ikke
  ændre, hvad et efterfølgende kald til modulet returnerer, og hverken rækkefølgen af kald eller antallet af
  kald må påvirke udfaldet. To slags tilstandsændring er tilladt:
  1. **Forbrugende læsning** skal hedde `Take` (§10, fx `SvcUsb_TakeRedrawRequest()`). Kalderen *ejer*
     ændringen. Et `Get`/`Is` må aldrig forbruge.
  2. **Doven opfriskning**, hvor getteren bringer intern afledt tilstand (dirty-flag, kvittering, cache)
     ajour med kilderne, før den svarer. Det er kun tilladt, når opfriskningen er idempotent og ikke afhænger
     af kaldsrækkefølgen. Erklæringen i `.h` SKAL have en linje `Sideeffekt: <hvad opfriskes>`, så læseren
     ikke antager, at funktionen er ren. Eksempel: `AppHealth_ShouldShow()` slipper E31-kvitteringen og
     sætter dirty-flaget (#392).

  Alt andet, fx I/O, timere, state-machine-overgange eller tilstand som en anden kalder ser ændret, hører
  i `Tick`/`Set`/`Request`-funktioner.

### Filer

- Et modul = én `.c` + én `.h` fil
- Filnavn matcher modulnavn: `audio_ctrl.c` / `audio_ctrl.h`
- Hardware drivers: `drv_` præfiks — fx `drv_i2c.c`, `drv_pcal6524.c`

### Typer

- Alle custom typer ender på `_t` — fx `InputSource_t`, `AmplifierState_t`
- Enums har modulpræfiks: `AUDIOCTRL_STATE_IDLE`, ikke bare `STATE_IDLE`
- **Fil-lokale enums (defineret i `.c`) følger samme regel** (0.42, #360-review K3): konstanter med
  modulpræfiks (`SVCPOWER_BOOTSTEP_DELAY`), typen `<Modul>_<Navn>_t`. Undtagelsen for fil-lokale
  `static`-funktioner (§2 *Funktioner*) gælder ikke enums: enum-konstanter deler navnerum med alt,
  filen inkluderer (MCC/Harmony-headere og makroer), og de optræder i `case`-labels og debugger
  langt fra definitionen.
- **Fil-lokale `struct`/`union`-typedefs følger samme regel** (0.43, #360-review): typen hedder
  `<Modul>_<Navn>_t` (`AppUsbcmd_Request_t`, ikke `Request_t`) — af samme grund som enums.
- **Præfikset på fil-lokale makroer, enum-konstanter og typer** (0.43, #360-review) er enten det
  mekaniske (filnavnet i store bogstaver, `GUI_VOL_SETTINGS_`, eller uden understreg) eller en
  forkortelse, når alle tre gælder: (a) den starter med laget (`GUI`/`APP`/`SVC`/`DRV`) — fx
  `GUIVOLSET_`, `APPCMD_`, `GuiRv`; (b) den er entydig i firmware-træet — intet andet modul bruger
  samme forkortelse; (c) filen bruger den konsekvent. Generiske præfikser uden lag og modul (`RAW_`,
  `PIN_`, `ACK_`, `LSTR`) er forbudt — de kolliderer med MCC/Harmony-navne og siger intet om ejeren.
  Undtagelse: en host-shim, der stand-in'er et navn fra genereret kode (`USB_ALIGN` i `drv_usbmsd.c`),
  beholder det genererede navn. Reglen gælder produktionskode; testfilers lokale makroer er fri.

-----

## 3. State Machines

State machines er hjertet i dine produkter. De har egne regler.

**Struktur:**

- Én state machine per modul — aldrig to state machines i samme `.c` fil
- **Hierarkiske undertilstande er én state machine** (0.42, #360-review K2), når alle fire gælder:
  (a) undertilstanden har kun betydning i én overtilstand (eller et par søskende som
  `STARTING`/`STOPPING`); (b) den nulstilles ved indgang i overtilstanden; (c) den drives kun fra
  overtilstandens `case` i samme tick-funktion (og fra overgangsfunktioner efter formerne nedenfor);
  (d) dens værdier er et `enum` med modulpræfiks (`<MODUL>_<OVER>STEP_*`) — eller, når trinnene
  spejler en nummereret legacy-sekvens, tal i `case` med kommentar, der navngiver legacy-trinnet, og
  navngivne konstanter for de trin, der bruges uden for switchen.
  To tilstandsvariabler, der hver drives uafhængigt i hvert tick, er to state machines ⇒ del modulet.
  Eksempler: U12 `svc_power` `SVCPOWER_BOOTSTEP_*`; MZ `svc_power` `s_step` (`SVCPOWER_STEP_STABILIZE`).
- States defineres som `enum` med modulpræfiks
- Transitions sker kun i modulets egen kode og kun fra den ene opgave/hovedløkke, der ejer state
  machinen — aldrig fra interrupts og aldrig direkte fra GUI-callbacks. Tre former er tilladt
  (0.42, #360-review K1; form 3 og navnet *udskudt anmodning* 0.43):
  1. **Udskudt anmodning (foretrukket):** `<Modul>_Request*()` sætter kun et flag; overgangen sker i
     tick-funktionen. Brug den altid, når anmodningen kan komme fra en GUI-callback eller fra et
     sted, hvor kalderen bagefter handler på en tidligere læst tilstand. Eksempel: `svc_mute` (MZ).
  2. **Hændelses-API med direkte overgang:** `<Modul>_Request*()`/`<Modul>_Notify*()` må skifte
     tilstand synkront, når (a) headeren markerer funktionen *main-loop only*, (b) funktionen selv
     validerer kilde-tilstanden — en ugyldig anmodning ignoreres som spec'et adfærd, ikke som
     fejl — og (c) kalderen ikke genbruger en tilstand, den har læst før kaldet (læs igen efter).
     Eksempel: `svc_power` (U12 og MZ; fælden i (c) er dokumenteret i MZ `app.c` efter
     `SvcPower_RequestOff`).
  3. **Husket anmodning (blandingsform):** `<Modul>_Request*()` udfører straks efter form 2, når
     kilde-tilstanden tillader det; blokerer en midlertidig tilstand den (lås, igangværende sekvens),
     huskes den i et flag og udføres, når blokeringen ophører. Tilladt når alle gælder:
     (a) en kommentar ved flagets erklæring nævner udtømmende de tilstande, hvor det sættes, hver
     vej der rydder det (mindst `Init` og enhver modsat anmodning — seneste ønske vinder) og det ene
     sted, det forbruges; (b) forbrugeren rydder flaget, før den udfører anmodningen; (c) ved flaget
     står som invariant, at enhver ny vej ind i en blokerende tilstand også skal rydde flaget;
     (d) tests: én pr. tilstand, hvor flaget sættes, én pr. modsat anmodning, der rydder det, og én
     negativ pr. tilstand, hvor en fejlagtig huskning ville kunne ses udefra (rydning i `Init` og i
     tilstande, hvis eneste udgang selv rydder flaget, kræver ingen egen test).
     Eksempel: U12 `SvcPower_RequestOnFromLink` / `s_linkOnPending`.
- State machine-funktionen kaldes fra én og kun én opgave/loop

**Forbudt:**

```c
// FORBUDT — state sættes fra interrupt
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    g_appState = STATE_ERROR;  // ← bryder alt
}
```

**Korrekt:**

```c
// Interrupt sætter kun et flag
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    g_faultPending = true;  // atomisk, intet andet
}

// State machine læser flaget i næste tick
case STATE_RUNNING:
    if (g_faultPending) {
        g_faultPending = false;
        return STATE_ERROR;
    }
```

-----

## 4. Interrupt-sikkerhed

- **Delt tilstand mellem ISR og main-kontekst skal altid beskyttes** — ikke kun rundt om IR-transmission
- Variable der skrives fra ISR og læses fra main: deklarér `volatile` + beskyt kritisk sektion
- Kritisk sektion: `__disable_irq()` / `__enable_irq()` (STM32) eller `cli()` / `sei()` (AVR)
- Hold ISR-kroppe minimale: sæt ét flag, increment én counter, intet andet
- Ingen `HAL_Delay()` eller blokerende kald i ISR

**WDT-perioden er et tal, ikke et skøn (0.31, #315; 0.33, #321; 0.34, #328).** Produktets watchdog er
Deadman-timeren (NFR-013). Perioden er 2^31 instruktionsfetches. I vægur-tid afhænger den
af fetch-raten: ≈ 14,4 s i `$W:01`-løkken (målt 145–149 M fetches/s), men **10,45 s i en tom
løkke** (`$W:03;` = `for (;;) {}` uden interrupts; bænk 2026-10-22/#328: fem kørsler, t0 = den
loggede `DMTCNT`-linje lige før løkken, rest-korrigeret med (2^31 − DMTCNT), 10,445–10,460 s,
spredning 15 ms). Det svarer til ≈ 205 M fetches/s ≈ 1 fetch pr. cyklus ved 200 MHz; PLL'en
kører på FRC, så tallet følger FRC-tolerancen (få %). DMT tæller fetches, ikke tid, så den
tomme løkke er den *korte* ende — stalls og rigtigt arbejde gør perioden længere. Ethvert loft
i dette afsnit der siger "under WDT-perioden" regnes derfor mod **10 s**, ikke 14,4 s
(rundet ned fra 10,45 s). Clear-vinduet åbner når tælleren når 1/128 og står
åbent til udløb; det begrænser intet (byg 8, #298). Påstanden belægges på bænken med
`[WDT]`-linjens `DMTMIN` (mindste rest-margin ved clear siden boot): periode − DMTMIN =
længste stræk uden clear, aflæst efter en session der har rørt alle betjeningsveje
(bænk 2026-10-22: ≈ 0,8 s, dvs. ≈ 118 M fetches). **Forudsætning (0.37):** hele regnestykket
hviler på `DEVCFG1.DMTCNT = DMT31` og `DMTINTV = WIN_127_128`. De config-bits ejes af
**bootloader-hex'en** (uden for repoets scope), ikke af app'ens MCC-pragmas, og bevogtes ikke af
nogen guard; `[WDT]`-linjen logger DEVCFG1, men først efter boot. Røres bootloaderen, skal
tallene her genbekræftes.

**Persistent RAM (0.38, #338).** Data der skal overleve en DMT-/software-reset lægges i linker-sektionen
`.persist` (første sektion i `kseg0_data_mem` = bunden af SRAM) som felter i `drv_sysio`s ene slot — aldrig
på en håndvalgt adresse. Begrundelse: både app'ens og bootloaderens stak vokser nedad fra toppen af RAM
(`_stack`), så enhver "ledig" adresse øverst er stak; `.stack`-sektionen i map-filen er kun linkerens
minimumsreservation. Slottet tilgås kun via kseg1-alias (kseg0 er write-back-cachet) og fylder hele
cache-linjer, så ingen cachet tilgang deler linje med det. Et magic-ord afviser tilfældig RAM efter POR.
Slottets størrelse er et helt antal cache-linjer og håndhæves compile-time (`_Static_assert`), ikke kun i
kommentar. Mønstret gælder produktionsbyg: i en debug-session reserverer `.dbg_data` plads foran `.persist`,
slottet flytter ind i bootloaderens `.bss` og ryddes af dens crt0 — reboot-loftet virker da ikke, men intet
bliver farligt. Håndhæves af `tools/check_btl_contract.py`.

**Blokering i cooperative task-ticks (ikke ISR):**
Modsat ISR'er (som aldrig må blokere) må en cooperativ task-tick undtagelsesvis udføre en
langvarig synkron/blokerende operation (fx en fler-side EEPROM-skrivning, ~100–200 ms) NÅR
alle gælder:

1. Stien er **diagnostik, reset/fabriksreset eller shutdown** — enheden er ved at power-cycle,
   eller tilstanden er ikke tidskritisk (ingen igangværende volumen-/mute-/audio-interaktion).
1. Varigheden er **bundet** (driverens egne timeouts) og ligger sikkert under WDT-perioden.
1. Det er en **bevidst, sjælden** bruger-/service-handling — ikke noget der sker i normal drift.

Normal-drifts-ticks (audio, GUI, IR, fan) må **IKKE** blokere — de skal bruge ikke-blokerende
state-machines (NFR-011). Eksisterende accepterede stier: UART `$6` fabriksreset, `$8`
(voltage-læs), `$E` EEPROM-slet.

**Kort bundet transaktion i normal drift (0.42, #360-review K4).** Én synkron transaktion via en
driver med eget timeout-loft er ikke "blokering" i ovenstående forstand — heller ikke fra en
GUI-callback (`OnShow`/`OnHide`/knap-event) — når alle gælder:

1. Den udløses af **én hændelse** (skærmskift, knaptryk, kommando) — aldrig pr. tick, og aldrig
   flere transaktioner i træk i samme hændelse.
1. **Loftet er belagt** (jf. "Loftet er belagt, ikke skønnet") og omfatter alt, ét driverkald kan
   gøre: forudgående recovery (fx `RecoverIfBusy`), selve transaktionen med timeout, efterfølgende
   recovery/abort og evt. gentagelser (ACK-poll, retries) (0.43). Summen og leddene står i driverens
   header (eller ved kaldstedet); summen ligger sikkert under WDT-perioden (regnet mod 10 s, ovenfor).
1. **Status håndteres efter §6** — observerbar tilstand eller en `best-effort:`-begrundelse.

Brydes ét punkt (periodisk, fler-transaktions-sekvens, eller et loft der ikke kan belægges), skal
arbejdet være en ikke-blokerende state machine. Eksempler: `restoreSettingScreen_OnShow`
(U12-version, én læsning), `displayIntensityScreen_OnHide` (én gem).

**Engangs-hardware-genkalibrering i normal drift.**
En hardware-sekvens der hverken er diagnostik, reset eller shutdown, men som skal køre ÉN
gang i normal drift (fx DDR2's SCL-genkalibrering efter USB-PHY-start, #249/#252), er
tilladt i en task-tick når alle gælder:

1. Den er **engangs pr. tænd-cyklus**, bevogtet af et flag der sættes FØR sekvensen køres
   (så en fejlet sekvens ikke gen-udløser sig selv).
1. Varigheden er **bundet af vores egen kode** — ikke af et PLIB-kald vi ikke kontrollerer —
   og loftet ligger sikkert under WDT-perioden.
1. Den returnerer en **statuskode**; et fejlet udfald bliver observerbar tilstand (§6),
   ikke kun en trace.

   **Undtagelse (0.24, hul A) — når sekvensen køres via CONVENTION-EXCEPTION-stien nedenfor
   og den kaldte PLIB-funktion er `void` uden fejludfald**, bortfalder dette krav. En sådan
   funktion har ingen returkanal at rapportere fra: udfaldene er "returnerer" eller "hænger til
   WDT-reset". At konstruere en statuskode der kun kan bære `OK` ville være en ubrugt returkanal
   — §6's "ingen kalderløs getter" i omvendt form — og en tilstand ingen kan sætte.
   Prisen for undtagelsen er at markøren **udtrykkeligt skal anføre** at de eneste udfald er
   returnering eller WDT-reset, så bortfaldet er synligt der hvor det tages.
   Uden denne afgrænsning ville `drv_ddr` blive flagget forfra i hvert eneste fremtidige review.
1. **Loftet er belagt, ikke skønnet** — se det generelle afsnit nedenfor (0.22 hul D,
   generaliseret 0.30 H3). Gælder her som overalt.
1. **Fejlstien efterlader hardwaren passiv (0.22, hul E).** En sekvens der afbrydes af sit
   eget loft skal efterlade hardwaren i en defineret, passiv tilstand — afbrudt eller faldet
   til ro. **En statuskode alene er ikke tilstrækkelig**, når kalderen bagefter fortsætter
   med at bruge den samme hardware: kalderen ser "det fejlede", ikke "en operation kører
   stadig". Gælder også den sti hvor budgettet netop er brugt op — start ikke en ny
   hardware-operation lige før løkken forlades. Kan en igangværende operation ikke afbrydes,
   skal den tilstand have sin **egen statusværdi**, så kalderen kan skelne "fejlede, men
   passiv" fra "svarer ikke, tilstand udefineret".

   Dette er et ansvar vi *arver* ved at binde en ubunden PLIB-løkke: Harmonys `for(;;)`
   forlader aldrig sekvensen uafsluttet, så den har aldrig en post-betingelse at bryde.
   Vores bundne udgave har.

   *Historisk note (0.24):* reglen blev afdækket af `drv_ddr`s bundne SCL-udgave, beskrevet i
   `agent_notes/ddr_recal_postcondition_252.md`. **Den kode findes ikke længere** — bænken
   viste at SCL-alene ikke virker, og `drv_ddr` kalder nu Harmonys fulde `DDR_Initialize` ad
   CONVENTION-EXCEPTION-stien nedenfor (#252). Notatet er markeret afløst og skal kun læses som
   baggrund. **Reglen selv står ved magt** og gælder enhver fremtidig bunding af en PLIB-løkke.

**Et loft er belagt, ikke skønnet (0.22, hul D — generaliseret 0.30, H3).** Gælder ETHVERT loft
der binder en løkke i tick- eller ISR-kontekst: engangs-sekvenser, normal-drifts-polls, de
bundne vente-løkker i ISR-undtagelsen nedenfor. Er loftet udtrykt i løkkeiterationer frem for i
tid, skal værste tilfælde stå skrevet ved konstanten som et regnestykke —
`iterationer × omkostning pr. iteration × clock` — eller være **målt** på hardwaren. Et tal uden
belæg er ikke en bunding, det er et gæt der ser ud som en bunding. Indgår flere indlejrede
lofter, er det **produktet** der skal holde under WDT-perioden — hvert loft for sig siger intet.
Kravet er symmetrisk med `CONVENTION-EXCEPTION`-stien nedenfor, som kræver *målt* varighed.

To fælder, begge set i praksis:

- **Loftet er ikke det du tror.** En indre løkke kan genarmes af hændelser udefra, så "bundet af
  FIFO-dybden" er usandt når nye bytes ankommer under drænet. Belægget skal da være et
  *tidsargument* (én SFR-læsning ≪ én byte-tid ⇒ højst én ekstra iteration), ikke en
  størrelseskonstant. Eksempel: `drv_uart_test.c`'s `POLL_MAX_BYTES` (#273, review A1).
- **Et loft i normal drift rammes hele tiden.** Prisen for et forkert gæt er derfor højere end i
  en engangs-sekvens, ikke lavere — og det er grunden til at reglen ikke kun gælder
  engangs-genkalibrering, som den oprindeligt stod under (0.22–0.29).

**PLIB-kald med ubundne løkker — efterses FØR de kaldes fra en tick.**
Genereret Harmony-kode er ikke bundet blot fordi den er genereret. Indeholder et PLIB-kald
en `for(;;)`/`while` der venter på hardware uden loft, må det **IKKE** kaldes fra en
task-tick. Enten skrives sekvensen om som vores egen bundne udgave i Hardware Layer — med
drift-guard mod den genererede kilde (jf. `tools/check_ddr_contract.py`) — eller også skal
`// CONVENTION-EXCEPTION:` bære en reel WDT-vurdering med *målt* varighed.
"Blokerer til hardwaren er færdig" er ikke en bunding: "færdig" kan være aldrig.

**En måling forældes — den skal bevogtes (0.24, hul B).** Måles varigheden på GENERERET kode,
ejes den kode af MCC og kan regenereres frit (CLAUDE.md §2). Målingen gælder en bestemt
arbejdsmængde, og ændrer regenereringen indholdet, er tallet tavst forkert. En måle-baseret
undtagelse mod genereret kode skal derfor ledsages af:

1. en **guard der fejler ved enhver ændring i den målte kodes INDHOLD** — ikke kun ved at den
   forsvinder eller skifter rækkefølge. Et fingeraftryk af funktionskroppene er den simple form;
   tilstedeværelses-tjek er ikke nok, for det er netop arbejdsmængden der bestemmer varigheden.
2. at markøren **daterer** målingen, så det kan ses hvor gammel den er.
3. at guardens fejltekst siger **genmål på bænken** — ikke "opdatér hashen", som ville lade
   nogen kvittere for en ændring de ikke har målt.

Bemærk også at en sekvens kan indeholde **flere** ubundne løkker. Markøren skal opremse dem
alle: binder leverandøren kun nogle af dem, står undtagelsen ved magt, men opremsningen er
blevet usand — og en guard der kun kender én af dem vil råde til at fjerne en undtagelse der
stadig er nødvendig. Se `drv_ddr` og `tools/check_ddr_contract.py` for begge dele.

**Undtagelse — timing-kritisk synkron sampling (jf. §11 "Timing-kritiske sekvenser"):**
En ISR må undtagelsesvis blokere med afbrydelser slået fra, når en hardware-protokol kræver
synkron sampling der ikke kan rekonstrueres pålideligt bagefter (fx RC-5 in-ISR sample-decode).
Undtagelsen gælder kun når ALLE krav er opfyldt:

1. Varigheden er bundet (timeout på alle vente-løkker) og dokumenteret i kilden
1. WDT-konsekvensen er vurderet — hovedløkkens WDT-strobe er på pause mens ISR'en kører, så
   den bundne varighed skal ligge sikkert under WDT-perioden
1. Exit-stien gendanner interrupt-state (`SYS_INT_Restore`) på ALLE veje — også timeout/fejl
1. Bundingen er wrap-sikker (usigneret diff castet til signed, ikke `nu + lim`)
1. Kroppen er markeret `// CONVENTION-EXCEPTION: <årsag>` (grep-bar, jf. dokument-foden)

**Tjekliste for delt variabel:**

1. Er den `volatile`?
1. Er læs-modificer-skriv beskyttet?
1. Er flaget nulstillet *inden* det bruges, ikke efter?

**Guard-invariant — beskyt ALLE hardware-indgange ens.**
Når en driver wrapper sin hardware-aktivitet i en beskyttelses-/guard-primitiv (fx en hook der
suspenderer en lang interrupt-deaktiverende kontekst mens hardwaren er aktiv), skal ENHVER
offentlig indgang der rører samme hardware være wrappet identisk — også sekundære stier som
recovery, abort og re-init, ikke kun den primære transfer. En enkelt uguardet indgang genåbner
præcis det vindue guarden skulle lukke. Guard-kald skal være dybde-tællende, så nestede stier
(transfer → intern recovery) forbliver balancerede.

**Flertrins-nøglesekvenser mod SFR'er ejes af én kontekst (0.31, #315).** En ikke-atomisk
nøgle-/unlock-sekvens (DMT `STEP1`→`STEP2`, `WDTCLRKEY`, `SYSKEY`-unlock) er en protokol, ikke
en variabel: en interleaving skrivning fra en anden kontekst bryder sekvensen og kan udløse
reset, og tjeklisten for delt variabel dækker den ikke. Sekvensen ejes af én kontekst (tick,
aldrig ISR), nestes aldrig, og invarianten står ved API'et i driverens header (eksempel:
`DrvSysio_WdtStrobe` i `drv_sysio.h`).

-----

## 5. Magic Numbers

Ingen numeriske literaler i kode undtagen `0` og `1`.

```c
// FORBUDT
if (temperature > 85) { ... }
HAL_Delay(250);

// Korrekt
#define TEMP_FAULT_THRESHOLD_C   85u
#define RELAY_SETTLE_TIME_MS     250u

if (temperature > TEMP_FAULT_THRESHOLD_C) { ... }
HAL_Delay(RELAY_SETTLE_TIME_MS);
```

- Alle `#define` konstanter i relevant `.h` fil — ikke spredt i `.c` filer
- Timeouts, adresser, tærskler, baud rates — alt defineres
- **Undtagelse:** fil-lokale, ikke-eksporterede konstanter må defineres i `.c`-filen. Kravet
  om placering i `.h` gælder konstanter der deles på tværs af moduler eller udgør modulets API
  (jf. §7 — en header eksponerer kun det andre moduler skal bruge)
- Undtagelsen gælder **ikke** produkt-dimensionerende værdier (antal inputs/kanaler,
  tabelstørrelser o.l.). De er produkt-parametre og hentes altid fra Configuration Layer (§1)
  — aldrig som fil-lokal literal, heller ikke når talværdien tilfældigvis er ens på tværs af
  moduler
- **Undtagelse for rene, lag-uafhængige logikmoduler:** En host-testbar tilstandsmaskine uden
  cfg-/HAL-afhængighed (jf. §11) må definere en lokal dimension der *spejler* en Configuration-
  konstant, **når** modulet bevidst holdes runtime-cfg-frit for at kunne host-testes uden cfg-mocks.
  Drift skal da forhindres med en compile-time-binding til kilden — `_Static_assert(LOKAL ==
  CFG_PRODUCT_X, "...")` — der kun trækker produkt-konstanter (rene `#define`/`const`) ind, ikke en
  runtime-afhængighed. Bindingen begrundes inline. Uden en sådan binding gælder hovedreglen: hent
  værdien fra Configuration Layer
- **Undtagelse for eksplicit byte-pakning (0.39, #227-review):** skift og masker i endian-pakning/
  -udpakning af et fastlagt byte-layout må skrives som literaler — skift med multipla af 8
  (`>> 8`, `>> 16`, `>> 24`) og `0xFFu`. De er byte-aritmetik, ikke parametre. Krav: layoutets
  længde er en navngivet konstant (fx `DRV_EEPROM_BOOTCOUNT_LEN`), og byte-rækkefølgen står i en
  kommentar ved pakningen. Adresser, feltpositioner og sentinel-værdier er **ikke** omfattet

-----

## 6. Fejlhåndtering

- Enhver funktion der kan fejle returnerer en statuskode — aldrig `void` hvis der kan opstå fejl
- Fejlkoder defineres som `enum` per modul, ikke som rå integers
- Fejl propageres opad — de ties ikke ihjel i et underlag
- Hardware Layer rapporterer fejl til Service Layer; Service Layer rapporterer til Application Layer
- GUI viser fejl — den *genererer* dem ikke
- **GUI's håndtering af fejl fra en setter den selv udløste** (rename, persist, fabriksreset o.l.):
  en setter der returnerer fejl skal enten **(a)** vises for brugeren, eller **(b)** bevidst ignoreres
  som best-effort med inline-begrundelse — aldrig sluges tavst uden begrundelse. For *ikke-handlingsbare*
  persist-fejl på indstillings-skrivninger (værdien er allerede anvendt i RAM, og flowet fortsætter
  uanset) er **(b)** det sanktionerede mønster: `(void)Setter()` med `/* best-effort: <årsag> */`. En fejl
  der ændrer **hvad brugeren ser** (en handling der ikke kunne udføres) hører under **(a)**
- **Kald hvis eneste fejlmode er en programmeringsfejl** må `(void)`-castes **uden** inline-begrundelse.
  Kriteriet er at fejlen ikke kan opstå af en runtime-tilstand, men kun af forkert kode — typisk et
  argument der er compile-time-konstant på kaldstedet. Undtagelsen gælder **hele** funktionens
  returtype: har den bare én anden fejlkode der kan nås af en runtime-tilstand, falder kaldet
  uden for. Eksempler: init-tids-registreringer (`GuiBridge_RegisterScreen`,
  `AppIr_RegisterHandler` — `ERR_PARAM`/`ERR_FULL` på konstante argumenter). Ægte handlings-
  eller persist-fejl kræver derimod best-effort-mærkning (a/b ovenfor).
  **Modeksempel (#179):** `GuiBridge_ShowScreen` stod oprindeligt her som eksempel med
  begrundelsen "ukendt `screenID`" — men funktionen validerer slet ikke `screenId`
  (`gui_bridge.c`), og dens eneste fejlkode er `GUIBRIDGE_BUSY`, en runtime-tilstand der er
  bevist nåbar (se §10's Legato-fælde). Den hører derfor under markør-kravet, ikke under
  undtagelsen. Tjek altid den kaldte funktions faktiske returstier, ikke dens navn eller
  dens statustypes fulde enum. (#153, udvidet #179)
- **Markør-kravet gælder fejlbare kald** — dvs. kald der returnerer en status-/fejlkode. Det gælder
  *ikke* interne `bool`-prædikater hvor returværdien betyder "skete der noget" og ikke "gik det galt"
  (`VolStep`, `HandleIdle` o.l.), og heller ikke stdlib-formatering (`(void)snprintf(...)` til en
  display- eller UART-buffer, hvor trunkering er afgrænset by design). (#179)
- **HW-anvendelsesfejl på indstillingsskærme** (fx et DAC-filter der ikke slog igennem): når RAM/cfg-
  værdien og GUI-visningen allerede afspejler brugerens valg, og anvendelsen gentages i næste kontekst
  (næste ændring / volumen-kontekst / lock-gate), er fejlen *ikke-handlingsbar* → **(b)** best-effort med
  begrundelse, som persist-fejl. BENIGNE tilstande (intet modul til stede, bevidst gated op) er slet ikke
  fejl: de mappes til OK i App-laget og propageres ikke som fejlkode — kun en ægte HW-/driver-fejl gør. (#152)
- **En getter uden nogen produktionskalder er selv et §6-brud** — den er en ubrugt returkanal:
  fejlen/tilstanden den eksponerer bliver aldrig faktisk propageret eller vist, uanset hvor
  korrekt den beregnes. Fundet skal derfor rettes ligesom manglende propagering: enten giv
  getteren en reel kalder (før den videre op gennem lagene til noget der handler på den), eller
  fjern den. "Den findes til fremtidig brug" er ikke tilstrækkeligt. Eksempel: `app.c`s
  begrundelse for hvorfor `SvcPower_HasOffMuteAsserted()` (`svc_power.c`) HAR en kalder — "uden en
  forbruger ville [den] være en getter uden nogen kalder (CONVENTIONS §6)" — gør kravet eksplicit
  i praksis. Samme mønster i #183: `SvcFan_IsMonitorBlind()` (`svc_fan.c`) blev flagget KRITISK i
  review for ingen produktionskalder og rettet ved at føre den gennem `AppFan_IsError()`
  (`app_fan.c`).

  **Eneste undtagelse — `gæld:`-markeret eskalerings-getter (0.22, hul B).** Krav 2's
  præcisering nedenfor tillader at vejen til brugerfladen mangler i dag, med `gæld:` +
  issue-reference (samlet i #244). En getter der ER det eskalerings-punkt, må derfor stå uden
  produktionskalder indtil issuet lukkes — men kun når **alle tre** holder:

  1. getteren eksponerer et **eskaleret-flag** efter krav 2, ikke almindelig driftstilstand,
  2. `gæld:`-markøren med issue-nummer står **ved getteren selv** (ikke kun ved fejlstedet, hvor
     den ellers kun dokumenterer at fejlen fanges — ikke at kanalen ud er død), og
  3. issuet ejer netop den manglende brugerflade.

  Alt andet falder tilbage på hovedreglen. **"Forbruges af fase 2+" kvalificerer ikke** — en
  planlagt fremtidig kalder er stadig ingen kalder, og et fase-nummer er ikke et issue der ejer
  en brugerflade. Er tilstanden nødvendig senere, lever den i modulet; getteren tilføjes når
  kalderen findes.

  Uden denne afgrænsning trak §6's to regler hver sin vej, og samme fund ville blive rejst og
  afvist i hvert review af hver indikationsløs resttilstand under #244.
- **Ukaldt getter/tilstandskopi: fjern den, fremfor at holde den synkroniseret.** Er en getter
  eller en lokal tilstandskopi ikke i brug af nogen reel kalder, og eksisterer den kun parallelt
  med en anden, kanonisk kilde til samme værdi — løs IKKE ved at tilføje synk-logik der holder de
  to ens. To kilder til samme sandhed kan divergere igen ved næste ændring et af stederne; nul
  kilder kan ikke. Fjern i stedet duplikatet og lad kaldere læse den kanoniske kilde direkte.
  Eksempel: `SvcInput_Get()` blev fjernet (#181, commit `8b33546`) frem for at synkronisere dens
  `s_curInp`-kopi med Application Layers egen (`s_curInp` i `app_audio_ctrl.c`) — en test bevidste
  først divergensen (`093561b`), men fixet var sletning, ikke en synk-mekanisme.

```c
typedef enum {
    AUDIOCTRL_OK = 0,
    AUDIOCTRL_ERR_I2C_TIMEOUT,
    AUDIOCTRL_ERR_VOLUME_OUT_OF_RANGE,
} AudioCtrl_Status_t;

AudioCtrl_Status_t AudioCtrl_SetVolume(uint8_t volume);
```

**Terminal fejlhåndtering (øverste lag / sikkerhedsstier).**

- Når en funktion er øverst i propageringskæden (Application Layer — GUI håndterer ikke
  fejllogik), returnerer den **stadig** en statuskode; "ingen modtager opad" retfærdiggør
  ikke `void`. Kalderen (typisk main-loop/`app_core`) afgør om fejlen logges eller ignoreres.
- På sikkerheds- og teardown-stier (fx OFF-sekvens ved kritisk fejl) **udføres den kritiske
  handling uanset** udfaldet af underordnede operationer (fx persistens). Fejlen sluges ikke —
  den rapporteres via returværdien, **medmindre** kalderen er en `void`-funktion uden returkanal;
  da gælder klausulen nedenfor. I begge tilfælde må fejlen ikke blokere handlingen.
- `(void)Funktion()` på et fejlbart kald kræver **altid** en inline-markør fra det lukkede
  vokabular nedenfor (`best-effort:`, `accepteret-tab:`, `gæld:`, `ingen-fejlsti:`) — hvilken af
  dem afgøres af hvor langt tabet rækker, ikke af hvor bekvemt det er. Har handlingen
  sikkerhedsbetydning, er `(void)` kun tilladt når kalderen er en `void`-funktion uden returkanal —
  se klausulen nedenfor. Kravet gælder produktionskode; i testkode må `(void)` bruges frit på
  arrange-/setup-kald uden markør.
- **`void`-kaldere uden returkanal** (undtagelse til punktet ovenfor, #176, udvidet #179). Et
  fejlbart kald inde i en `void`-funktion hvis signatur er **påtvunget** — enten af modulets eget
  design (et state machine-trin, et trin i OFF-sekvensen, fremført af `Tick`) eller af et framework
  eller registreringsinterface (Legato `event_*`-callbacks, IR-/UART-handlere, `APP_Initialize`,
  superloop-trin i `APP_Tasks`) — må `(void)`-castes **også når handlingen har sikkerhedsbetydning**:
  der findes ingen returkanal at rapportere på. Til gengæld er inline-markøren **påkrævet** —
  aldrig valgfri — og skal nævne at der ingen returkanal er, plus det kategorien kræver: en
  navngiven fangst **og dens aktør** (`best-effort:`), hvad der uigenkaldeligt går tabt og hvorfor
  det er afgrænset (`accepteret-tab:`), eller hvorfor det ikke er acceptabelt plus et issue-nummer
  (`gæld:`).

  ```c
  /* accepteret-tab: forstærkeren forbliver umutet indtil næste U21-skrivning, og pop-beskyttelsen
     for denne sekvens er tabt for altid — ingen fangst kan indhente en pop der allerede er sket.
     best-effort: selve mute-bitten konvergerer via U21-shadow'en (sat FØR skrivningen, ingen
     rollback); aktøren er sekvensens egen post-action, ellers brugeren drevet af at lyden ikke
     forsvandt. Se "Driver-shadow og kalder-tilstand". */
  (void)DrvU21_SetMuteRelay(true);
  ```

  Eksemplet er med vilje et kald med **to** fejlstier i hver sin kategori — det er det almindelige
  tilfælde, ikke undtagelsen.

  Undtagelsen gælder **kun** kalderens propagering. Den ophæver ikke kravet om at den kaldte
  funktion selv returnerer en statuskode, og den er ikke en licens til at gøre en funktion `void`
  for at slippe for fejlhåndtering: kan signaturen vælges frit, og er der en meningsfuld
  fejlrespons, skal den have en returkanal i stedet.

  **Et produceret artefakt som fejlkanal (0.39, #227-review).** En handler hvis output selv er
  brugerfladen (fx en ACK-fil), må udtrykke sine fejl *i outputtet* frem for i en returkode — også
  når signaturen er modulets eget valg — når **begge** holder: (1) artefaktet er fejlens eneste
  meningsfulde modtager (kalderen kunne ikke handle anderledes på en kode), og (2) outputbufferen er
  dimensioneret så fejlteksten ikke kan trunkeres væk — worst case begrundet ved definitionen — ellers
  skal trunkeringen kunne opdages af kalderen. Fejl i at *aflevere* artefaktet (skrivning, luk) er
  stadig kalderens og følger hovedreglen. Eksempel: `SvcUsb_CmdHandler_t` (`svc_usb.h`) og
  `s_ackText` (`svc_usb.c`).

  **Kalder af en funktion, der har kodet udfaldet i artefaktet (0.42, #360-review K5).** Returnerer en
  funktion både en skelnende status **og** har skrevet udfaldet ind i det artefakt, kalderen
  viser (fx en label-tekst), må kalderen kassere statussen, når alle gælder: (1) kalderen har ingen
  returkanal eller kunne ikke handle anderledes på koden; (2) artefaktets fejlform er **entydig** —
  adskilt fra enhver gyldig værdi (fx `"U12 ?"` for læsefejl vs. `"U12 -"` for legacy-U12) — og
  fastlåst af en test; (3) markøren er `best-effort:` og navngiver fejlformen i artefaktet som
  fangst og brugeren som aktør. Statussen beholdes i signaturen for de kaldere og tests, der kan
  handle på den. Eksempel: `restoreSettingScreen_OnShow` → `AppSettings_FormatU12Version`.
- **Ekstern tekst-input (0.39, #227-review)** — filer, rammer og strenge udefra. Hardware Layer
  leverer de rå bytes **og den sande længde** og validerer kun størrelse/fuldstændighed (det kender
  ikke formatet). Længden følger dataene gennem alle lag; en NUL-byte er **aldrig** slutningen på
  ekstern data. Det lag der *fortolker* formatet, validerer kodningen: en byte der ikke er lovlig i
  formatet gør input ugyldigt — den må aldrig tavst afkorte eller springes over. Ekstern tekst der
  gengives på en brugerflade (ACK, display, log), har ikke-printbare tegn neutraliseret. Eksempel:
  `DrvUsbmsd_ReadTextFile` → `SvcUsb_CmdHandler_t(cmdText, cmdLen, …)` → `app_usbcmd`'s `ParseAll`
  og `CopyPrintable`.
- **Markørens indhold skal være SANDT og efterprøveligt (#179).** Den påståede fangst-mekanisme
  skal navngives konkret — et funktionsnavn, en gate, en navngiven invariant — så en reviewer kan
  slå den op i træet. En markør der navngiver en mekanisme som ikke eksisterer, eller som ikke
  virker i netop det fejltilfælde, behandles i review som en **defekt på niveau med en manglende
  markør** — den er værre, fordi den får en ubehandlet fejl til at se behandlet ud.
  To fælder set i praksis (#179):
  - **Intern driver-retry er ikke en fangst-mekanisme.** Retry-loopet er *udtømt* før fejlkoden
    returneres — når kalderen ser en fejl, har retry'en allerede fejlet. Skriv aldrig "driveren
    retry'er internt" som begrundelse for at kassere en fejl.
  - **Har kaldet ingen nåbar fejlsti, skal der ikke skrives en BEGRUNDELSE** — der er intet at
    begrunde. Skriv i stedet en kort `ingen-fejlsti:`-note med argumentet, så stedet ikke bliver
    flagget forfra ved hver gennemgang. Se også "eneste fejlmode er en programmeringsfejl" ovenfor.
- **Markør-vokabularet — LUKKET liste (#179).** Nøgleordene findes for at kunne skelnes ved en
  grep og i review, så der er præcis fire, de skrives i lowercase, og de står **først** i
  kommentaren (`/* <nøgleord>: …`). Andre formuleringer er ikke tilladt.

  Testen er **ikke** "findes der en fangst", men **betyder det tabte noget senere**. Skellet mellem
  de to første er skarpest sådan: *konvergerer tilstanden til sidst uden at noget er væk*
  (`best-effort:`) — eller *er noget uigenkaldeligt tabt*: en pop, et lydhul, en kommando der aldrig
  blev udført (`accepteret-tab:`)? At aktøren i begge tilfælde kan være "brugeren" er derfor ikke
  det der adskiller dem.

  | Nøgleord | Hvornår | Skal indeholde |
  |---|---|---|
  | `best-effort:` | Fejlen fanges af en navngivet mekanisme, **eller** den er en ikke-handlingsbar persist-fejl uden senere konsekvens (§6 (b)) | Fangst-mekanismen **og hvem der udløser den**, eller hvorfor tabet er uden senere konsekvens |
  | `accepteret-tab:` | Fejlen er nåbar, ingen fangst, og tabet **har** en senere konsekvens som er vurderet acceptabel | Hvad der konkret går tabt, at der ingen fangst er, og hvorfor tabet er afgrænset |
  | `gæld:` | Fejlen er nåbar, og tabet rammer en af de tre spærrer nedenfor | Hvad der går tabt, hvorfor det ikke er acceptabelt, og et **issue-nummer** |
  | `ingen-fejlsti:` | Fejlstien er ikke nåbar, eller eneste fejlmode er en programmeringsfejl | Argumentet — ikke påstanden |

  **Hvad "uden senere konsekvens" betyder for persist-fejl.** §6 (b)'s ikke-handlingsbare
  persist-fejl hører under `best-effort:` — men kun når den eneste senere konsekvens er at *netop
  den ene indstilling falder tilbage ved næste opstart, og brugeren kan sætte den igen*. Rækker
  konsekvensen længere, er det ikke §6 (b): et helt sessions-sæt af indstillinger (en sluk-tids
  `SavePage0`), en gemt fejlstatus der styrer om fejlskærmen vises (FR-515), eller en
  halv-gennemført fabriksreset uden fangst rammer spærrerne og er `gæld:`. Har stedet en fangst
  (fx en rollback), og opstår tabet kun når også fangsten fejler (dobbeltfejl) eller ved strømtab
  midt i sekvensen, afgøres restrisikoen efter de tre spærrer nedenfor, typisk `accepteret-tab:`
  (0.46, #403). Testen er altså ikke
  "kan brugeren gøre noget lige nu", men "hvor langt rækker tabet". Markøren skrives da på formen
  `gæld: <kort beskrivelse af den manglende fangst> (#<issue>)`. Nummeret er med vilje ikke
  udfyldt her: det skal pege på det issue der ejer netop DEN gæld, og en konkret sag i dette
  dokument forælder i samme øjeblik issuet lukkes.

  `ingen-fejlsti:` er en kort *note*, ikke en begrundelse for at kassere en fejl: der er ingen fejl
  at kassere. Den findes fordi et bart `(void)`-kald ellers bliver flagget forfra ved hver
  gennemgang. Skriv argumentet (hvilket argument der er compile-time-konstant, hvilken gate der
  udelukker fejlstien), så en reviewer kan efterprøve det i stedet for at genopdage det.

  **De tre spærrer** — rammer tabet en af dem, er det `gæld:`, ikke `accepteret-tab:`:

  1. Tabet **akkumulerer** over gentagne fejl i stedet for at være bundet til den enkelte handling.
  2. Det efterlader **sikkerhedsrelevant relæ- eller shadow-tilstand** utaktig (jf. "Driver-shadow
     og kalder-tilstand") **uden en navngiven aktør der bringer dem i overensstemmelse igen**.
     Bemærk at write-through-shadow-doktrinen med vilje efterlader App og hardware midlertidigt
     uenige — det er ikke i sig selv gæld, netop fordi næste skrivning konvergerer. Spærren rammer
     når ingen kan udpeges til at udføre den skrivning; er aktøren "brugeren, drevet af et hørbart
     eller synligt symptom", er det et `accepteret-tab:` og symptomet skal nævnes i markøren.
  3. Det fjerner en **fejlindikation brugeren ellers ville have set** — eller lader et symptom ligne
     succes. En tabt fejlskærm er ikke et afgrænset tab — den ER fangst-mekanismen for noget andet.
     **Et `accepteret-tab:`-symptom skal kunne skelnes fra succes (0.50):** "ingen fil" er et
     symptom, men en efterladt artefakt fra en tidligere kørsel med `STATUS: OK` er ikke — den
     erstatter fejlindikationen med en vildledende. Kan firmwaren ikke selv fjerne artefakten (fx
     uden mount), skal markøren nævne, hvad der dækker restrisikoen (en procedure el.lign.).
     Eksempel: `svc_usb.c`s fjernelse af en gammel `565_ACK.RTF` før kommandofilen læses (#417).

  **Navngiv hvem der prøver igen.** En fangst der beror på en fremtidig skrivning ("næste
  vellykkede skrivning flusher shadowen") er kun en fangst hvis nogen faktisk udsteder den.
  Markøren skal navngive aktøren — en Tick, en sekvens, en brugerhandling. Er svaret "en
  brugerhandling der måske aldrig kommer", er det ikke `best-effort:` **hvis noget går tabt
  imens**; konvergerer tilstanden derimod uændret når handlingen endelig kommer, er `best-effort:`
  korrekt — jf. den skelnende sætning ovenfor: det er tabet, ikke aktøren, der afgør kategorien.
  (#179: en unmute-fejl i `svc_mute` har ingen planlagt efterfølgende U21-skrivning, mens
  mute-grenens post-action har — og imens er der et hørbart lydhul, som derfor er `accepteret-tab:`.)

  **Et kald med flere fejlstier i forskellige kategorier** får ét markør-afsnit **pr. kategori**,
  hvert med sit nøgleord først på sin egen linje. Kollaps dem aldrig til én kategori-fri prosa:
  en enkelt begrundelse der dækker to ulige fejlstier skjuler den værste af dem (#179,
  `gui_pickup_select`).

  **Det gælder også, når kategorien afhænger af *konteksten* og ikke af kaldstedet** (0.45,
  #393-review). Samme returkode kan have forskellig konsekvens, alt efter hvilken sti der satte den
  i gang. Så får kaldstedet ét afsnit pr. kontekst, hvor konteksten nævnes i afsnittet. Hvert
  afsnit beskriver kun de konsekvenser, der gælder for netop den kontekst. Eksempel:
  `(void)AppError_Tick()` i `app.c`. Er persist-budgettet brugt op efter en kritisk fejl, er det
  `accepteret-tab:`, fordi fejlskærmen udebliver. Efter en fejl-kvittering er det `best-effort:`,
  fordi fejlskærmen vises igen, og brugeren kvitterer igen.

  **Eksempel (`accepteret-tab:`):** `app_commands.c`s IR-volumen-handlere (#191). Handler-signaturen
  er `void` (påtvunget af `AppIr_RegisterHandler`), og intet fejlikon melder en tabt IR-kommando.
  Tabet er afgrænset af at `svc_volume` kun spejler brugerniveauet ved `SVCVOLUME_OK` (#182), så et
  fejlet tryk ikke efterlader en strandet tilstand, og af at displayet viser
  `AppAudioCtrl_GetVolume()` live — niveauet ændrer sig ikke, og brugeren trykker igen.
  **Modeksempel (`gæld:`):** en kasseret `APPERROR_ERR_PERSIST` på fejlstatus-stien rammer spærre 3
  — uden den gemte fejlstatus udebliver boot-fejl-skærmen ved næste opstart (FR-515). Et sådant tab
  er `gæld:` med issue-reference, ikke `accepteret-tab:`, uanset hvor lille selve skrivningen er.
- **Tilbage-referencer** (`/* best-effort: som ovenfor */`, og tilsvarende for de øvrige nøgleord)
  er kun tilladt inden for **samme funktion** — funktionens egen doc-blok umiddelbart over
  signaturen tæller med — **eller** til en note ved den KALDTE funktions deklaration i dens header.
  Den sidste form er at foretrække når mange kaldsteder deler samme begrundelse: én kilde ved
  kalden holdes ajour, N kopier ved kaldstederne gør det ikke. Referencen skal navngive headeren.
  I øvrigt kun når den refererede begrundelse faktisk holder for det nye
  kaldsted. En kæde af "som ovenfor" på tværs af en fil driver og ender med at pege på noget der
  ikke gælder (#179). En reference til et **linjenummer** (`jf. markør ved fil.c:81`) er aldrig
  gyldig — den peger et andet sted efter første redigering. Referér til funktions- eller blok-navn
  i stedet. Forbuddet gælder også dette dokument selv og CI-scripts. **Eneste undtagelse:**
  henvisninger ind i det frosne legacy-træ (`SW_U3_Pic32MZ2064DAR`), som ikke kan drifte.
  Henvisninger ind i MCC-/Legato-**genereret** kode er omfattet af forbuddet — den regenereres.

**Driver-shadow og kalder-tilstand.**
Holder en driver et *write-through*-shadow-register (RAM-kopi af et write-only output, se
`glossary.md`), afgør shadow'ens opdateringsrækkefølge hvad kalderen skal spejle:

- **Shadow sat FØR skrivningen, uden rollback ved fejl** (`drv_u21`): den fejlede værdi er ikke
  tabt — næste vellykkede skrivning til samme register flusher hele shadow'en, så hardwaren
  konvergerer mod den nye værdi. Kalderens spejlede tilstand skal derfor følge **shadow'en
  ubetinget**, ikke returstatussen. Opdaterer kalderen kun ved `OK`, ender App og hardware
  *varigt* uenige efter én enkelt fejl (#179, `MonitorPostAction`).
- **Shadow først sat ved vellykket skrivning (eller rullet tilbage ved fejl):** den stik modsatte
  kalder-adfærd — spejl kun ved `OK`.
- **Flerfase-skrivning uden selvhelende flush** (`svc_volume`s make-before-break, #182): en
  tredje kategori, hvor ingen af de to ovenstående gælder. Skrivningen sker i faser (fase 1 =
  `old|new`, fase 2 = `new` alene), og fejler fase 2, står hardwaren i en **mellemtilstand som
  intet tabel-indeks beskriver** — begge relæsæt sluttet. Fase 2 er i sig selv absolut og rydder
  strøbits, så en senere *vellykket* skrivning konvergerer hardwaren. Det der IKKE selvheler er
  **overlappet**: beregnes fase 1 ud fra en forkert antagelse om hardwaren, brydes relæer uden
  overlap. Næste operation bygger netop videre på den tilstand modulet *tror* hardwaren er i.
  To krav:
  1. **Spejl brugerens niveau kun ved `OK`.** Hæves det uanset udfald, klatrer det væk fra
     hardwaren under en vedvarende busfejl, og første vellykkede skrivning springer i ét hug
     (#182). Sammenligninger på tværs af lag — fx GUI'ets `før != efter` til at stoppe en
     repeat — bliver samtidig usande.
  2. **Registrér den faktisk opnåede mellemtilstand**, ikke den ønskede og ikke den gamle.
     Ellers bygger næste fase-1 sit overlap på en forkert antagelse og bryder de strandede
     relæer *uden* overlap — altså præcis det make-before-break skal forhindre.
  3. **Er udfaldet UKENDT, skal tilstanden over-approksimeres.** En afbrudt transfer (timeout
     meldt efter abort, NACK på en vilkårlig databyte) kan være landet helt, delvist eller slet
     ikke, og kollapser driveren udfaldene til én fejlkode, kan kalderen ikke skelne. Asymmetrien
     afgør valget: et **supersæt** fejler sikkert — en senere absolut skrivning rydder de bits der
     ikke skulle være der — mens et **undersæt** fejler farligt, fordi netop de bits der måtte
     være latchet udelades af næste overlap og brydes uden det. Antag derfor det mest sluttede
     udfald, ikke det mest bekvemme.
- **Fælde:** en service-funktion der returnerer tidligt ved en *tidligere* fejl når måske aldrig
  at røre shadow'en. Så er der intet at spejle, og kalderen må ikke antage at værdien blev sat.
  Tjek altid hvilke shadow-skrivninger der faktisk blev udført på fejlstien.

**Retry kun ved transiente fejl.**
Gen-forsøgs-/retry-logik må kun udløses af fejl der kan være TRANSIENTE (timeout, buskollision,
optaget bus). PERMANENTE fejl (ugyldigt argument, protokol-NACK fra forkert/fraværende chip)
lykkes aldrig ved gentagelse og skal propageres straks — et gen-forsøg spilder kun tid og slører
fejlkilden. Driveren skal bevare den underliggende differentierede fejlkode længe nok til at
kunne skelne, før den evt. mappes til en grovere status opad.

**Præcisering (0.47, #408): NACK fører ikke alene til en brugersynlig fejlkode.** Ét NACK kan
skyldes et glitch, der forvansker adresse eller data, så ingen chip svarer. Det kan ikke skelnes fra
en fraværende chip. Når en eskalering ender som en fejlkode, brugeren ser, behandles NACK derfor
som transient og bruger det samme bundne budget (krav 1–3 nedenfor). Kun ugyldigt argument
(`ERR_PARAM`) propageres straks. Driveren bevarer fortsat skellet (`_ERR_I2C_PERMANENT`); det er
kalderen, der vælger at gen-forsøge. Princip: en fejlkode vises kun ved en vedvarende fejl, aldrig
ved noget kunden oplever af og til. Præciseringen gælder ikke helbreds-/liveness-gates (0.31, #312),
der lukker uden brugersynlig kode og heler ved første succes.
**Eksempel:** `svc_dac.c`s input-valg (`IsSelectRetryable`): NACK går pending og eskalerer (E31)
først, når `SVCDAC_SELECT_RETRIES` er brugt; #97-gaten i samme modul lukker fortsat på ét NACK.

**En enkelt fejl må ikke få en mærkbar følge, når et nyt forsøg kunne have løst den (Helios,
2026-12-04, #19).** Princippet ovenfor gælder ikke kun fejlkoder. En enkelt fejlet læsning eller
skrivning må heller ikke give SYSTEM ERROR, lydudfald, tabte indstillinger eller en anden følge,
som brugeren mærker, eller som varer ud over selve kaldet. For hver I²C-adgang afgøres det, hvad
én fejl koster:
- Har fejlen en følge, og er adgangen absolut og idempotent (de samme bytes fra samme
  registeradresse), prøves den igen med et bundet antal forsøg, dér hvor følgen ellers ville opstå.
  Det er oftest i driveren.
- En adgang, der kun sker én gang (fx indlæsning ved boot), har ingen senere lejlighed til at
  rette sig selv. Den skal derfor selv have forsøgene.
- En adgang, der gentages af sig selv (poll, hjerteslag), og hvis kriterium er tid eller antal,
  behøver ingen ekstra forsøg.
- Forsøgene har et loft, og loftets pris i blokerende tid står ved koden (§4). Reglen ophæver
  ikke budget-kravet nedenfor: en vedvarende fejl skal stadig eskalere.
**Eksempler:** `drv_volctl.c` prøver en skrivning tre gange, også ved NACK (0.47), så én fejl ikke
afbryder make-before-break og kører relæerne til indeks 0. `DrvEeprom_Read` prøver hver chunk tre
gange, også ved NACK, fordi indstillingerne læses én gang ved boot, og EEPROM'en NACK'er under sin
skrivecyklus.

**En fejlet skrive-operation beviser ikke, at intet blev skrevet (0.48).** Melder driveren fejl
efter datafasen (fx ACK-poll, timeout efter abort), kan skrivningen være landet. Har kalderen
rollback eller atomicitet at tage hensyn til, behandles fejlen som en mulig skrivning.

**Øvre grænse og eskalering for BUSY-/transient-retry-loops.**
Et gen-forsøgs-loop mod en transient fejl (§ ovenfor) skal have et **bundet budget** — et max
antal forsøg eller en max varighed — og en **observerbar eskalering** når budgettet er brugt op.
Et ubundet "prøv igen næste tick for evigt" er ikke selvhelbredende hvis fejlen rent faktisk er
permanent (forkert/fraværende chip, død bus): det skjuler fejlen i stedet for at rapportere den,
og kan i værste fald hamre en bus ubegrænset (jf. eksklusivt-ejerskabs-eksemplet i §1, hvor netop
dette blev forhindret med `SvcMute_Abort()`). Krav:

1. Budgettet er en navngiven konstant (§5) — antal forsøg eller ms — ikke et løst `while(1)`.
2. Et brugt budget sætter et observerbart eskaleret-flag, som en ejer højere i lagene (typisk
   Application Layer) eksponerer videre til brugeren via en `Is*Error()`-getter — det forsvinder
   ikke tavst.

   **Præcisering — hvad tæller som eksponering til brugeren.** Den *diagnostiske udgang*
   (`DrvDbglog_Puts` på UART1) er **udvikler-diagnostik og opfylder ikke krav 2**: den kræver en
   tilkoblet terminal, og
   den kan ties ved runtime (`$D:00;`, #224) — en permanent regel kan ikke hvile på den. Eksponering betyder **skærm, fejlikon eller anden brugerflade**, dvs. at
   eskaleret-flaget faktisk når frem til noget brugeren kan se, typisk via `Is*Error()`-getteren.
   Findes den vej ikke i dag, er restfejlen `gæld:` med issue-reference — den manglende
   skærmindikation er i dag samlet i #244 — eller `accepteret-tab:`, men kun hvis alle tre spærrer
   (se "De tre spærrer" ovenfor) er argumenteret væk for netop det tab, ikke blot konstateret.
   Bemærk at spærre 3 rammer direkte, når det eskalerede flag ER den fejlindikation brugeren
   ellers ville have set.
3. En efterfølgende **ny** anmodning (ikke et gen-forsøg af den gamle) starter med et friskt,
   fuldt budget — et gammelt eskaleret-flag må ikke smitte af på en ny, urelateret handling.

   **Præcisering — hvornår er en anmodning ny? (0.49)** Kan API'et ikke skelne en ny anmodning
   fra samme kalders gentagne kald (fx en idempotent `Request*()`, der må kaldes pr. tick), må et
   kald efter udtømning **ikke** genfylde budgettet. Grænsen for "ny" bindes da til noget
   observerbart: en hændelse, en tilstandsovergang eller `Init`. Grænsen står i headerens
   kontrakt. Ellers genindfører en kalder, der anmoder pr. tick, den ubundne hamren (#256, samme
   klasse som #234).

**Eksempel:** `app_fan.c`s `AppFan_Tick()` gen-forsøger en fejlet `AppFan_SetProfile()`-skrivning
med et bundet budget (`APPFAN_PROFILE_RETRIES`, `app_fan.h`) og eskalerer ved udtømt budget via
`s_profileEscalated`, som `AppFan_IsError()` (`app_fan.c`) inkluderer i sin retur (#184/#202).

**Navngivet undtagelseskategori: kontinuerlig baggrunds-polling uden anmodnings-koncept.**
Budget-kravet ovenfor antager et **engangs-forsøg**: nogen beder om noget, det lykkes eller
opgives, og en NY anmodning nulstiller budgettet (krav 3). Den model passer ikke på et loop der
overvåger en HW-tilstand *kontinuerligt* uden at nogen har bedt om noget — fx en periodisk
tach-vinduesstart eller en anden liveness-poll. Her findes der ingen "ny anmodning" at nulstille
på: enten forbliver chippen død for evigt, eller den heler af sig selv, og et hårdt stop ved
udtømt budget ville betyde at en helet chip aldrig blev opdaget igen, fordi ingen ekstern kalder
nogensinde trigger et nyt forsøg.

For denne kategori er det sanktionerede mønster i stedet:

1. **Loft på polling-INTERVALLET, ikke på antal forsøg.** Intervallet backer eksponentielt af ved
   hver sammenhængende fejl op til en navngiven maks-konstant (§5) — pollingen stopper aldrig, men
   dens busbelastning bliver asymptotisk ubetydelig. Det er kravets egentlige formål (ikke at
   hamre bussen), opnået uden at give afkald på selvheling.
2. **Observerbar eskalering, som i krav 2 ovenfor** — uændret. Den må gerne være afledt af den
   SAMME tæller som backoff'en; en separat "budget brugt op"-tilstand er ikke nødvendig, og en
   ekstra tæller ville være redundant tilstand (§6: ingen kalderløs getter).
3. **Selv-nulstilling ved første succes** træder i stedet for krav 3's "ny anmodning". Det er
   samme ånd — en frisk, sund tilstand må ikke arve et gammelt eskaleret-flag — blot trigget af
   hardwaren i stedet for af en kalder.

Vælges denne kategori, skal det stå eksplicit ved mekanismen, ikke kun være underforstået:
`/* §6-kategori: kontinuerlig baggrunds-polling uden anmodnings-koncept */`.

**Eksempel:** `svc_fan.c`s vinduesstart-gen-forsøg (#183/#185). Én tæller (`s_consecStartFails`)
driver både den eksponentielle backoff (`SVCFAN_RETRY_MS` → loft `SVCFAN_RETRY_MAX_MS`) og
blindheds-eskaleringen (`SvcFan_IsMonitorBlind()`, videreført af `AppFan_IsError()`), og begge
nulstilles ved første vellykkede læsning. Målt effekt: ~397 → 24 recover-kald over 200 s mod en
permanent død U13, uden at ændre den hurtige 500 ms-respons på en blot forbigående flaky bus.

**Afgrænsning mod engangs-mønsteret:** har mekanismen en identificerbar kalder der bad om en
konkret handling (skriv denne fan-profil, assertér dette mute-relæ), er det IKKE denne kategori —
så gælder budget-kravet ovenfor med hårdt stop og eskalering. `app_fan.c`s `AppFan_Tick()`-retry
af en fejlet `AppFan_SetProfile()` er netop engangs-mønsteret, og de to lever side om side i
blæser-koden med hver sin tidshorisont på samme mulige rodårsag (#185).

**Helbreds-/liveness-tællere: en PERMANENT fejl tæller som N straks (0.31, #312).** En tæller
der lukker en gate efter N på-hinanden-følgende fejl (fx `SVCDAC_UNRESPONSIVE_AFTER`) måler
*transiente* udfald; N i træk er beviset for at bussen ikke blot var flaky. En PERMANENT fejl
(NACK = forkert/fraværende chip) er ikke et udfald men et bevis i sig selv, og gaten lukker
straks. Ellers holdes den åben i N−1 polls, mens andre operationer fortsat sender mod samme
modul. Selv-nulstilling ved første succes er uændret, så en fejlklassificeret "permanent" heler
som i baggrunds-polling-kategorien. Reglen forudsætter at fejlklassen **når frem** til tælleren:
ligger tælleren et lag over driveren, må mellemlaget ikke kollapse status til én `bool ok`. Det
er netop den "grovere status opad", som "Retry kun ved transiente fejl" advarer mod. Vælges
"tæl som 1" alligevel, står begrundelsen ved tæller-konstanten.

**Init-værdi for en endnu ikke leveret driver-status (0.32, #319).** En variabel der skal holde en
driver-status, men som endnu ikke har modtaget én (et service-felt mellem to polls, en lokal i
kompositionsroden før `Take…`-kaldet), initialiseres eksplicit til driverens TRANSIENT-værdi. OK
ville åbne en gate falsk (den farlige retning), PERMANENT ville lukke den falsk; TRANSIENT tæller
højst som ét udfald i en liveness-tæller og heler ved første rigtige OK. Eksplicit init er krævet,
fordi OK pr. konvention er enum-værdi 0: en `static` uden initialisering står dermed på OK, og et
svigtende flag ville åbne gaten lydløst. Init-værdien er dog kun anden forsvarslinje. Det primære
værn er et separat fresh-/valid-flag (strobe) hos ejeren, så værdien aldrig når en forbruger før
første rigtige leverance. Begge dele skal være der. Der tilføjes IKKE en "ingen prøve"-værdi til
driverens statustype for forbrugerens skyld: "ikke målt endnu" er forbrugerens tilstand, ikke et
driver-udfald (§1), og en sådan værdi ville blive slået sammen med PERMANENT af enhver catch-all i
aftagerne. Eksempel: `svc_ampstatus.c` (`s_dacSampleStatus` + `s_dacSampleFresh`) og `app.c`
(`readStatus` før `SvcAmpstatus_TakeDacSample`), #312.

**Navngivet undtagelseskategori: driver-status kollapser fejlklasser.**
Nogle driveres statustype kan (endnu) ikke skelne transient fra permanent — kalderen kan derfor
ikke vide om et gen-forsøg er meningsfuldt eller spild. Er distinktionen reelt uopnåelig uden at
håndrette genereret kode (fx en PLIB), er en `// CONVENTION-EXCEPTION:` ved retry-stedet fortsat
den rette markering — men den skal navngive kategorien eksplicit, ikke kun det lokale symptom:
`// CONVENTION-EXCEPTION: <DriverStatustype> kollapser transient/permanent til <fejlkode> (§6-
kategori: driver-status kollapser fejlklasser)`. Er distinktionen derimod opnåelig (fx ved at
tilføje en finere statuskode i driverens EGEN kode, ikke i det genererede lag), er markøren ikke
en undtagelse men en reminder om manglende arbejde — opret et issue der lukker den, jf. §12's
meta-regel om at en gentaget undtagelse med samme rodårsag er en manglende regel, ikke en
undtagelse. Eksempel på netop DEN situation: `svc_power.c` (`TryAssertOffMute`) markerer at
`DrvU21_Status_t` kollapser transient og permanent til `ERR_I2C` — men distinktionen ER opnåelig
uden at røre genereret kode: `DrvU21_WriteOutputs` (`drv_u21.c`) beregner allerede
`DrvI2C2_IsTransient(s)` i driverens egen kode til sit interne retry-loop; den beregnede værdi
kasseres blot af `DrvU21_MapStatus` (`drv_u21.c`), som slår alt andet end `DRVI2C2_OK` sammen
til `DRVU21_ERR_I2C`. Markøren i `svc_power.c` er derfor en reminder-markør, ikke en etableret
undtagelse — den lukkes af #198, uden PLIB-ændring.

Kategorien "driver kan ikke skelne uden genereret kode" findes stadig som ægte tilfælde — men
brug den kun hvor det faktisk er efterprøvet, ikke antaget. En KANDIDAT under afklaring er
`drv_volctl.c`/`DrvI2C3_Status_t` (#189, foreslået løst i PR #204, endnu ikke merget): #189's
akse er "bevist NOTSENT" (adresse-NACK vs. data-NACK — begge betyder at intet/noget nåede
hardwaren, men hvor meget er ukendt) over for #198's akse, som er "transient vs. permanent"
(kan et gen-forsøg nogensinde lykkes). Det er to FORSKELLIGE skel, ikke samme rodårsag under to
navne — antag ikke at den ene løsning afgør den anden. Endelig afklaring af hvilke af de to akser
der reelt kræver PLIB-håndretning, og hvilke der ikke gør, sker i #198.

### Byg-værktøjer: fejl som udgangspunkt, advarsel kun ved navngiven undtagelse (0.52, #464 fund 1+2)

Et postbuild-trin, der ikke kan lave et komplet, korrekt leverbart output, skal give et rødt
byg (exit ≠ 0).

- En **advarsel** frem for en fejl kræver en *navngiven, smal undtagelse* i koden, fx
  `PRODUCTS_WITHOUT_RELEASED_BTL = {"G40"}` (#464, fjernet igen i #465). Undtagelsen skal have en kommentar, der peger på
  det issue, som fjerner den. En generel "spring over, hvis filen mangler" er ikke tilladt.
- **Et rødt byg efterlader ingen leverbare filer.** Validering kører før noget kopieres til
  leveringsmappen, og delvist skrevne filer slettes, hvis et senere trin fejler. Det skyldes, at
  en fil med det rigtige navn ved siden af et rødt byg ligner en release.

-----

## 7. Header-filer

- Ingen implementering i `.h` filer (undtagen `static inline` i veldefinerede tilfælde)
- Include guards i **alle** headere: `#pragma once` foretrækkes
- En header eksponerer kun det API som andre moduler har brug for — intet internt
- Rækkefølge i `.c` fil: egen header først, derefter system-includes, derefter andre moduler
- **Kryds-lags-includes præfikses med lagmappe** (`#include "cfg/cfg_product.h"`,
  `#include "drv/drv_u21.h"`), mens samme-lags-includes er bare (`#include "svc_input.h"`).
  Begrundelse: MPLAB-projektets compiler-include-sti er kun `-I"../src"` +
  `-I"../src/config/default"`; et bart kryds-lags-include findes ikke på target (quote-include
  søger kun kildefilens egen mappe + `-I`-stier, ikke søster-lag). Host-CMaken har `../src`
  på include-stien, så de samme præfiksede includes virker begge steder. (Harmony-genererede
  headere som `definitions.h` forbliver bare — de findes via `-I"../src/config/default"`.)
  **Helios (review af #6):** Host-stien må ikke have lagmapperne (`src/drv`, `src/svc` …) med.
  Ellers bygger en bar kryds-lags-include på host, mens target afviser den. `App2/CMakeLists.txt`
  har kun `src`, `tests` og `tests/mocks`, så testfiler inkluderer også med lagmappe
  (`#include "svc/svc_power.h"`). `check_layering.py` flager desuden en bar include med
  lag-præfiks i `src/`, når headeren ikke ligger i samme mappe. Det fanger også headere, som ingen
  test kompilerer.

**`definitions.h` trækker Application Layer med ind — en MCC-ejet realitet, ikke en tilladelse
(0.25, hul D).** Harmonys genererede `definitions.h` slutter sin include-blok med
`#include "app.h"` (`SW_U3_REBUILD/firmware/src/config/default/definitions.h:87`). Enhver fil
der inkluderer `definitions.h` for at nå en PLIB — i dag elleve drivere i `drv/` — får derfor
Application Layer-headeren med **transitivt**. Filen ejes af MCC (CLAUDE.md §2: nul
håndrettelser), så inkluderet kan ikke fjernes lokalt; en håndrettelse ville forsvinde ved næste
regenerering. Følger heraf:

- **Det er ikke et lagbrud og skal ikke rapporteres som ét.** §1 handler om hvad et lag
  *kalder*, ikke om hvad en genereret header tilfældigvis gør synligt. Uden denne afgrænsning
  genopdager hver reviewer det samme forhold og flagger elleve drivere på stribe.
- **Synlighed er ingen tilladelse.** At `app.h`s erklæringer er i scope i en driver gør det ikke
  lovligt at bruge dem. Et `App*_`-kald fra Hardware eller Service Layer er stadig et opadgående
  kald og stadig et §1-brud — det er blot ikke længere compileren der fanger det. Netop derfor
  står det skrevet her: den tilbageværende spærre er review, og en spærre man ikke ved man har,
  bliver ikke passet.
- `#include "definitions.h"` skal fortsat ledsages af en kommentar der navngiver de
  Harmony-symboler filen faktisk bruger — som alle elleve drivere gør i dag, fx
  `/* Harmony: I2C2_*, SYS_TIME_*, I2C_ERROR */`. Det gør det synligt ved review at inkluderet er
  til PLIB-adgang, ikke til `app.h`.
- **Spærren er maskinel: `tools/check_layering.py` (ctest `check_layering`, med selvtest
  `check_layering_selftest`, #279).** En regel uden
  håndhævelse rådner — det fastslog hul B (0.24) — og her er compileren netop holdt op med at
  håndhæve. Guarden gør opadgående kald og opadgående includes til en **fejl**, og siden #335
  også nedadgående lag-spring uden markør (fra 0.25 til #335 var de en **advarsel**, fordi der var
  arvede tilfælde, og en altid-rød guard bliver ignoreret; med tieren tom efter #264/#265 er en
  advarsel ingen læser værre end en fejl).
  Den kan ikke se **funktionspegere**: en callback er den lovlige måde at vende en afhængighed
  om, så kun review skelner den fra en smuglet opadgående afhængighed.

### Byte-layout delt med værktøjer (0.52, #464)

En struct, hvis bytes læses af noget uden for firmwaren (postbuild-script, bootloader,
PC-værktøj), er en *ekstern kontrakt*. Den skal opfylde fire krav:

1. **Layout-version** som navngivet konstant i første eller andet felt (fx
   `CFG_PRODUCT_BLOCK_LAYOUT_VER`). Ændres et felts position, størrelse eller betydning, hæves
   versionen, og alle læsere rettes i samme commit.
2. **Størrelsen bindes compile-time:** `_Static_assert(sizeof(T) == T_SIZE, ...)`.
3. **Hvert felts offset testes:** `offsetof` på *alle* felter i en host-test, ikke kun
   størrelsen. Det skyldes, at padding kan flytte et felt uden at ændre totalen.
4. **Hver ekstern læser har sin egen drift-vagt** (fx `ProductBlockContract` i
   `versioned_outputs.py`), som fingeraftrykker headeren, så en ændring i C-siden får læserens
   test til at fejle.

Layoutet dokumenteres som en offset-tabel i headeren. Byte-rækkefølgen angives, hvis et felt
fylder mere end én byte.

### Adresser og layout lånt fra genereret kode (0.54, H1)

Hardkoder vores kode en adresse, en størrelse eller et layout, som MCC/Legato ejer (fx
memtestens DDR-vinduer mod framebuffer- og GPU-adresserne), skal en guard bevogte det:

- En `_Static_assert` mod den genererede konstant, når den står i en header, der kan inkluderes.
- Ellers en ctest (`tools/check_<modul>_*.py`), der læser konstanten i den genererede fil og
  kræver, at vores værdi er afledt korrekt. Guarden mutationstestes (§11, krav 4).
- En kommentar "skal genberegnes ved regenerering" er ikke en guard. En host-test, der hardkoder
  de samme tal, er heller ikke.

Mønster: `check_memtest_windows.py`. Søster til §4 hul B (varighed målt på genereret kode).

### Host-testet kerne i en driver-header (0.54, H2)

Ren logik i et target-modul må eksporteres alene for host-testen (§11), som undtagelse til
"eksponerer kun det API som andre moduler har brug for", når:

1. Den står i en afgrænset sektion i headeren:
   `/* ===== Host-testet kerne — ingen produktionskaldere uden for modulet ===== */`
2. Ingen anden produktionsfil kalder den (review).

Fejl i kernen, der kun kan skyldes programmeringsfejl, må returnere stille (`void`) og kræver
ingen statuskode.

### Variant-makroer valideres dobbelt (0.52, #464 fund 3)

En build-variant, der vælges via `-D` (fx `CFG_PRODUCT_TYPE`), skal valideres både i
preprocessoren og som C-udtryk:

- `#ifndef X` → `#error` (makroen mangler).
- `_Static_assert((X == A) || (X == B), ...)`. Et `#if` alene er ikke nok, fordi en ukendt
  identifikator dér tavst evalueres som `0`. Er en af de gyldige værdier tilfældigvis `0`,
  accepteres en tastefejl som den variant. Som C-udtryk giver en ukendt identifikator derimod en
  compile-fejl.

Variant-makroen har aldrig en standardværdi. Det skal være et bevidst valg i MPLAB-profilen,
ikke en fallback.

- **Flere byggeprofiler i samme projektfil (0.53, #465-review):** en vagt for profilindstillinger
  tjekker *pr. profil*, så indstillingen skal stå i netop den profils `<conf>`-blok. Den må ikke
  matche som delstreng i hele filen. Ellers dækker én profil over en anden, og ombyttede
  variant-makroer går grønt (#465).

-----

## 8. Kommentarer og dokumentation

- Funktioner i `.h` filer dokumenteres med formål, parametre og returværdi (én linje er nok)
- Kommentarer forklarer **hvorfor**, ikke **hvad** — koden viser hvad
- `// TODO:` og `// FIXME:` er lovlige, men må ikke committes til main-branch uden tilhørende issue
- Markeret midlertidig debug (fx `#if`-gated trace-blokke, `// TEMP`-mærket diagnostik) sidestilles
  med `// TODO`/`// FIXME`: bundet til et issue, og må ikke committes til main i kendt-midlertidig
  stand uden det. Tværlags-koblinger til debug (`extern volatile g_*Dbg*`) **frarådes** — fjern
  hellere diagnostikken når dens issue lukkes (jf. #85)
- **Linjenummer-citater i legacy-, genereret eller ofte-flyttet kode skal ledsages af
  funktionsnavn — linjenummeret alene bærer ikke beviset.** Et rent `(app.c:1500)`-citat siger
  intet om hvilken af flere hundrede linjer lange funktioner linjen sidder i; er filen genereret
  (fx en Harmony/PLIB-fil under `config/`) flytter linjenummeret ved regenerering, mens
  funktionsnavnet typisk overlever. Citér derfor altid som `(<funktion>, <fil>:<linje>)` eller
  navngiv funktionen i den omgivende sætning. Eksempel på hullet: `app.c:422`
  (`SW_U3_REBUILD/firmware/src/app.c`) citerer `legacy errorCheckFlg=0 ved OFF (app.c:1500)` uden
  at navngive den ~300 linjer lange `onOffSekvens()` linjen sidder i — sammenlign med den
  allerede korrekte praksis samme sted i filen, fx `svc_power.c`s `(legacy muteOn, OFF_SEKVENS_1
  @app.c:1476)`, som navngiver funktionen. Reglen gælder symmetrisk for citater af genereret
  target-kode (PLIB, MCC) i den nye kodebase.

```c
// GODT — forklarer hvorfor
// Delay kræves for at relay-kontakterne kan sætte sig inden bias måles
HAL_Delay(RELAY_SETTLE_TIME_MS);

// DÅRLIGT — fortæller hvad koden allerede viser
// Vent 250ms
HAL_Delay(250);
```

-----

## 9. Commit-konventioner (GitHub)

Format: `<type>(<modul>): <kort beskrivelse>`

|Type      |Hvornår                            |
|----------|-----------------------------------|
|`feat`    |Ny funktionalitet                  |
|`fix`     |Fejlrettelse                       |
|`refactor`|Omstrukturering uden adfærdsændring|
|`style`   |Navngivning, formatering           |
|`docs`    |Kommentarer, README                |
|`test`    |Testkode                           |

Eksempler:

```
feat(audio_ctrl): tilføj softstart synkroniseret til zero-crossing
fix(drv_i2c): ret timeout-håndtering ved NACK fra PCAL6524
refactor(state_machine): udskil fejlhåndtering til eget lag
```

**Hvornår committer man?**

- Når én afgrænset ting virker — ikke når alt virker
- Inden du starter en større refaktorering (sikkerhedsnet)
- Aldrig en commit der ikke bygger

-----

## 10. Platform-specifikke noter

### STM32 (HAL/ThreadX)

- HAL-funktioner tilhører Hardware Layer — aldrig eksponér dem direkte opad
- ThreadX-tråde kommunikerer via message queues eller event flags — aldrig delte globale uden mutex
- RTOS-primitiver (mutex, semaphore) oprettes i Service Layer, ikke i Hardware Layer

### PIC32 (Harmony / Legato Graphics)

- Harmony-callbacks tilhører Hardware Layer
- Ingen Harmony-specifikke typer i Application Layer eller derover
- Harmony pin-/PLIB-makroer (`*_Get()`, `*_Set()`, `LATx`, `PORTx`) tilhører Hardware Layer. En digital linje der semantisk ejes af et modul (fx en IO-ekspanders fælles INT-ben) læses gennem modulets driver — fx `drv_sysio` — og eksponeres opad via en service-getter (fx `SvcAmpstatus_IsIntAsserted()`); aldrig som rå pin-makro i Application Layer eller i `app.c`.
- `app.c` (Harmony `APP_Tasks`-skallen) er en **kompositionsrod**: den wirer moduler og driver main-tick'et, men er ift. §1/§10 underlagt Application Layer-reglerne — orkestrér via services, rør aldrig pins/registre. Eneste hardware-nære undtagelser er dem der er eksplicit listet i §1 (de tværgående primitiver `drv_time`, `touch_bridge` og den diagnostiske udgang `drv_dbglog`).
- **Et service-lag må ikke kalde opad i GUI.** Skal en hændelse i Service Layer udløse noget visuelt, kalder servicen ALDRIG `gui_*` selv: den rejser en anmodning (fx et engangs-flag hentet med en `Take`-getter), som kompositionsroden henter og omsætter til GUI-kaldet. Det bevarer retningen GUI→App→Cfg→Svc→HW og gør samtidig rækkefølgen eksplicit — anmodningen findes først når servicens arbejde er udført. Mønster: `SvcUsb_TakeRedrawRequest()` → `GuiBridge_RedrawAll()` i `app.c` (#249/#251).

**Legato widget-sikkerhed — KRITISK:**
Det er forbudt at læse status for eller opdatere et widget der ikke tilhører det aktuelle skærmbillede (current screen). Det medfører totalt crash uden undtagelse.

Konsekvenser:

- Application Layer må aldrig kalde en **skærm- eller widget-specifik** GUI-opdateringsfunktion
  direkte — det er GUI Layers ansvar at kalde opdateringer, og kun når skærmen er aktiv

  **Afgrænsning (0.22, hul C).** Forbuddet står her som en *konsekvens* af widget-sikkerheden
  ovenfor, og det er widget-tilgangen der crasher — ikke enhver GUI-indgang. Reglen rammer
  derfor kald der navngiver et skærmbillede eller et widget (`VolumeScreen_UpdateSlider`,
  `screenX_SetY`). Den rammer **ikke** at kompositionsroden (`app.c`) kalder en
  **skærm-agnostisk** `gui_bridge`-indgang som svar på en `Take`-anmodning fra en service —
  mønstret §10 selv foreskriver ovenfor (`SvcUsb_TakeRedrawRequest()` →
  `GuiBridge_RedrawAll()`). Uden denne afgrænsning forbød og påbød §10 det samme mønster
  syv linjer fra hinanden.

  En `gui_bridge`-indgang er skærm-agnostisk når den er sikker uanset hvilken skærm der er
  aktiv, og uanset om et skærmskift er undervejs. Det skal **begrundes ved indgangen** med den
  konkrete kæde — ikke påstås. Eksempel (`GuiBridge_RedrawAll`): `leRedrawAll()` invaliderer
  `layer->root`, som ejes af laget (oprettet ved `leAddLayer`, destrueret først ved
  `leRemoveLayer`); skærmens `root0` er kun et *barn* af den, og `screenHide_*` fjerner netop
  `root0` og efterlader `layer->root` intakt. Derfor er kaldet også sikkert i vinduet hvor den
  gamle skærm er nedtaget og den nye endnu ikke opbygget.
- `gui_bridge.c` skal altid verificere at det relevante skærmbillede er aktivt inden et widget tilgås
- Skærmskift skal være fuldt gennemført inden widgets på det nye skærmbillede tilgås

```c
// FORBUDT — app-lag opdaterer widget uden at vide om skærmen er aktiv
void AppAudioCtrl_SetVolume(uint8_t vol) {
    VolumeScreen_UpdateSlider(vol);  // crash hvis VolumeScreen ikke er current
}

// KORREKT — GUI Layer poller selv når den er aktiv
void VolumeScreen_OnShow(void) {
    // Skærmen er nu aktiv — hent og vis nuværende tilstand
    leSliderWidget_SetValue(g_volumeSlider, AppAudioCtrl_GetVolume());
}
```

**`bool` som statuskode i skærm-`Show()`-funktioner — sanktioneret, snævert.**
§6 kræver som hovedregel en `enum`-fejlkode, ikke en rå `bool`, for enhver funktion der kan fejle.
En `GuiXxx_Show()`-wrapper omkring `GuiBridge_ShowScreen()` (som selv returnerer den fulde
`GuiBridge_Status_t`: `OK`/`BUSY`/`ERR_PARAM`/`ERR_FULL`) må kollapse den til `bool` **kun** når
alle tre gælder:

1. Kalderen kun nogensinde skal skelne to udfald — "skiftet blev udført" vs. "afvist, prøv igen
   næste tick (BUSY)" — begge sider har allerede en reel forbruger (§6: ingen kalderløs getter).
2. De øvrige statuskoder (`ERR_PARAM`, `ERR_FULL`) er udelukkende programmeringsfejl på et
   `screenID` der er compile-time-konstant på kaldstedet — samme carve-out som §6's "eneste
   fejlmode er en programmeringsfejl" — ikke en runtime-tilstand kalderen kan reagere forskelligt
   på.
3. Den bagvedliggende, fulde statuskode (`GuiBridge_Status_t`) forbliver tilgængelig i
   `gui_bridge.h` — `bool` er kun tilladt i selve `Show()`-wrapperen, ikke som generel
   statuskode-repræsentation andre steder.

Opfylder et fremtidigt `Show()`-tilfælde ikke alle tre — fx skal kalderen skelne `ERR_FULL` fra
`BUSY` — kræves en rigtig `enum`-retur, ikke `bool`. Eksempel: `GuiSimpleView_Show()` (og søster-
funktionerne i `gui_action_screen.c`, `gui_error_display.c`, `gui_voltage_mismatch.c`) returnerer
`(GuiBridge_ShowScreen(...) == GUIBRIDGE_OK)`; kaldere som `app.c`s tænd-sekvens og
`gui_action_screen.c`s `T_ACTIONVIEW`-timeout reagerer på `false` ved at gen-forsøge næste tick
(#188/#192).

**`GUIBRIDGE_BUSY` er en NÅBAR runtime-tilstand — ikke en programmeringsfejl (#179).**
`GuiBridge_ShowScreen` afviser med `GUIBRIDGE_BUSY` når `legato_showScreen` allerede har et skift
i gang (`changingToScreen >= 0`). Vinduet er ikke begrænset til én `legato_update`-runde, og der
findes tre nåbare stier — den sidste helt uden tegne-timing:

1. **Flere frames.** `legato_updateScreenState()` afbryder på `if(leIsDrawing()) return;`
   (`legato_updateScreenState`, `le_gen_init.c`). Med `LE_PREEMPTION_LEVEL == 1` (`legato_config.h`) tages ét
   renderer-trin pr. `Legato_Tasks`-kald, så en frame kræver mange runder — og `leEvent_ProcessEvents()`
   leverer touch **ugated** i hele intervallet.
2. **Flere events i én pass.** `leEvent_ProcessEvents()` tømmer hele køen i ét while-loop, og
   `SYS_INP_Tasks()` broadcaster alle ventende events i ét kald. To events i samme pass ⇒ den
   anden handler ser garanteret BUSY.
3. **Deterministisk, via superloop-rækkefølgen.** `Legato_Tasks()` kører før `APP_Tasks()` i samme
   runde (`tasks.c`), så et skift sat i en touch-handler hænger gennem hele den runde's `APP_Tasks`.
   Inde i `Legato_Tasks` kører `legato_updateScreenState()` desuden FØR `leUpdate()` →
   `leEvent_ProcessEvents()`, så et skift sat af en touch-handler overlever garanteret ind i samme
   rundes `APP_Tasks`.
   Inde i `APP_Tasks` kører `GuiActionScreen_Tick()` før `GuiAutoTimeoutOverlay_Tick()` (`app.c`) —
   lykkes et skift i den første, ser den anden **garanteret** BUSY. Det er rækkefølgen i træet, ikke
   en race.

Konsekvensen af BUSY er ikke korrupt tilstand: `legato_showScreen` dropper selv det andet skift
tavst (`le_gen_init.c`), så det første fuldføres pænt og kun det andet tabes. Det er **ikke** en
fangst — skærmskiftet er uigenkaldeligt væk — men det er grunden til at tabet er **afgrænset**, og
dermed den begrundelse en `accepteret-tab:`-markør på et `ShowScreen`-kald skal navngive, sammen
med hvem der udløser et nyt forsøg.

**Fælde: `ShowScreen` i en `OnShow`/`OnHide`-handler giver ALTID BUSY.** `screenHide_*` og
`screenShow_*` kaldes begge **inde i** `legato_updateScreenState`s `if(changingToScreen >= 0)`-blok
(`le_gen_init.c`), før nulstillingen i samme blok. Et skærmskift udløst derfra kan aldrig lykkes —
det skal udskydes til næste tick i stedet.

**Efter hver Legato-regenerering: tjek `LE_PREEMPTION_LEVEL`.** Værdien er MCC/Legato-genereret;
er den 0, falder frame-spredningen i punkt 1 bort (punkt 2 og 3 består). Jf. README_REBUILD's
regenererings-procedure.

### AVR (CodeVisionAVR)

- `volatile` er kritisk — compileren optimerer aggressivt
- Interrupt-vektorer er Hardware Layer — al logik uddelegeres til flags

-----

*Dette dokument er levende. Undtagelser skal begrundes og dokumenteres inline med `// CONVENTION-EXCEPTION: <årsag>`*

-----

## 11. Test-drevet udvikling (TDD)

### Princip

Test skrives **før** implementering. Ikke efter. En funktion der ikke har en test er ikke færdig.

### Hvad skal testes på PC (Unity)

- Alle state machines i Application Layer
- Al service-logik (beregning, validering, polling)
- Kommandofilparser
- Konfigurationsload/save (med mock driver)
- Fejlpropagering opad gennem lagene

### Hvad testes kun på target

- Driver-integration (I2C, EEPROM, relæ, IR)
- Harmony-callbacks
- Timing-kritiske sekvenser

### Spejlet test af Harmony-only orkestreringskode (kompositionsroden)

`app.c` (`APP_Tasks`) er Harmony-only og linkes aldrig i host-testvognen (findes ikke i
`CMakeLists.txt`). Dens tick-rækkefølge og gate-logik kan derfor ikke testes direkte — kun
verificeres ved at en host-test **håndkopierer** (spejler) den relevante del af rækkefølgen/gaten
lokalt i testfilen.

En sådan spejling er tilladt, men SKAL forsynes med en grep-bar markør i **begge** ender, så en
fremtidig ændring af den ene side er synlig som en søgbar reference til den anden — ikke kun en
kommentar i prosa:

- I `app.c`, ved den spejlede logik: `/* TESTSPEJL: <testfil>:<testfunktion> */`
- I testfilen, ved spejlingen: `/* TESTSPEJL: app.c <funktion/gate> */`

Markøren tjekkes for **eksistens**, ikke indhold — den er en pejling for en reviewer/agent, ikke
en automatisk synk-garanti. Selve PARRINGEN håndhæves derimod af CI
(`.github/workflows/unit_tests.yml`, steppet "CONVENTIONS §11: TESTSPEJL-markørpar", #209):
en markør i `app.c` skal navngive en testfil der findes, indeholder den navngivne funktion OG
selv bærer en `TESTSPEJL: app.c`-markør — og omvendt skal enhver `TESTSPEJL: app.c` i `tests/`
have en modpart i `app.c` der peger tilbage på netop den fil. En halv markør fejler bygget.

**Eksempel:** `test_svc_power.c`s `AppTickOrderGated()`-helper spejler `app.c`s STOPPING-gate
foran `SvcMute_Tick()`-kaldet (samme mønster som eksklusivt-ejerskabs-eksemplet i §1). Testens
egen kommentar erkender allerede risikoen ved håndkopien — markørparret gør den søgbar i stedet
for kun beskrevet. Dette par er indført som det første i kodebasen (#209) og er samtidig CI-
tjekkets levende testcase: uden mindst ét ægte par ville vagthunden være grøn uden nogensinde at
have kørt på rigtige data.

### Host-seam der modellerer genereret kode (0.30, H1)

En *host-test-seam* (`#ifdef UNIT_TEST` inde i et target-modul, jf. ordbogen) erstatter normalt
svar fra hardware med testkontrollerede variabler. Modellerer seamen i stedet **adfærden i
MCC-/Legato-genereret kode** — fx at `UART1_ErrorGet` rydder flag OG dræner hele RX-FIFO'en —
er seamen en håndkopi af noget der regenereres frit (CLAUDE.md regel 2). Driveren kan være
korrekt mod kopien og forkert mod den plib der faktisk linkes, og CI forbliver grøn, fordi
seamen tester sin egen model.

En sådan seam er tilladt, men SKAL opfylde alle fire:

1. **Navngivne funktioner, navngivne egenskaber.** Seam-kommentaren opremser hvilke genererede
   funktioner den modellerer, og hvilken egenskab ved hver (én sætning pr. egenskab). "Modellerer
   UART'en" er ikke en model; "`UART1_ErrorGet` dræner hele FIFO'en" er.
1. **Kontrakt-guard som ctest.** `tools/check_<modul>_contract.py` fingeraftrykker de navngivne
   funktionskroppe (whitespace-normaliseret) og efterprøver de navngivne egenskaber strukturelt,
   så fejlen er *talende* ("ErrorClear læser kun én byte") og ikke kun "hash ændret". Mønster:
   `check_ddr_contract.py` (§4 hul B) og `check_uart_contract.py` (#299).
1. **Fejlteksten siger "efterse seamen og genbekræft driveren på bænk" — ikke "opdatér hashen".**
   Symmetrisk med §4 hul B pkt. 3: hashen må først flyttes når seamen er efterset mod den nye
   plib OG driveren igen er bænkbevist i den situation seamen dækker.
1. **Guarden er mutationstestet** (selvtest som ctest, jf. `test_check_layering.py`, #279): hver
   modelleret egenskab har mindst én mutation af en temp-kopi der gør guarden rød, og ren
   omformatering holder den grøn. Genereret kode røres aldrig i testen.

Forbyder driveren samtidig et plib-kald (§4 "PLIB-kald med ubundne løkker", fx `UART1_Read`),
bevogter samme guard forbuddet — et kald der sneg sig ind ville ellers først vise sig på bænken.

**Afgrænsning:** Reglen gælder seams der modellerer *genereret* kode. En seam der blot erstatter
et hardware-svar med en variabel (`DrvUsbmsd_TestSetBusEnableAccepted`) modellerer ingen fremmed
adfærd og kræver ingen guard. Og TESTSPEJL (ovenfor) er fortsat reglen for håndkopier af
*vores egen* `app.c`-logik — der er intet fremmed indhold at fingeraftrykke.

### Mock-krav

Enhver driver **skal** have en tilhørende mock-implementation i `tests/mocks/`.
Mocken eksponerer samme interface som den rigtige driver plus kontrolfunktioner til tests:

```c
void MockDrvI2C_SetReturnValue(DrvI2C_Status_t value);
void MockDrvI2C_SetReadData(const uint8_t* data, size_t len);
uint8_t MockDrvI2C_GetLastAddress(void);
```

**Assertion på den diagnostiske udgang (0.25, hul C; præciseret 0.40).** `mock_drv_dbglog`
opsamler teksten, og tests **må** påstå på den. Markørkravet afhænger af om loggen bærer beviset,
og det afgøres **pr. adfærd**, ikke pr. modul:

- **Sekundær log-assertion** — adfærden har en rigtig observable (statuskode, getter,
  mock-kaldstal), og testen påstår på den: så må en log-assertion stå ved siden af **uden
  markør**. Den bærer ikke beviset, og der er intet issue at pege på.
- **Loggen er den eneste observable** — så kræves markør ved assertionen (eller ved gruppens
  sektionsbanner): issuet som skal give adfærden en rigtig observable, eller ordene "loglinjen ER
  adfærden" med den rigtige observable for den underliggende tilstand.

Reglen med sin begrundelse — og hvornår det er `gæld:`, en almindelig issue-henvisning eller
"loglinjen ER adfærden" (0.30, H2) — står i §1 under "Diagnostisk udgang". §6 krav 2 er uberørt:
en log-assertion er ikke eksponering til brugeren.

### TDD-rytmen

```
1. Skriv én test der fejler (rød)
2. Implementer mindst muligt for at testen bliver grøn
3. Refaktorer hvis nødvendigt
4. Commit — test + implementering i samme commit
```

### Navngivning af testfiler og testfunktioner

- Testfil: `test_<modulnavn>.c` — fx `test_svc_usb.c`
- Testfunktion: `test_<hvadTestes>_<forventetResultat>()` — fx:

  ```c
  void test_SvcUsb_CmdFileReportedOnlyOncePerMount(void)
  void test_AppCfgUpd_UserCancelledLeavesNoSideEffects(void)
  void test_SvcVolume_ClipsAtMaxVolume(void)
  ```

### Commit-type for tests

Brug `test` som commit-type når du tilføjer eller retter tests:

```
test(svc_usb): tilføj test for én rapport pr. mount
```

-----

## 12. Dokumentets eget vedligehold

Dette dokument er ikke færdigt — det forbedres løbende.

**Meta-regel:** Hvis der under kodegennemgang, review eller diskussion identificeres en svaghed, et hul eller en modstrid i disse konventioner, skal det adresseres og dokumentet opdateres. Det er ikke valgfrit.

**Hvornår skal dokumentet opdateres?**

- Når en ny platform eller framework introduceres
- Når en konvention viser sig umulig at håndhæve i praksis
- Når der opstår en situation som dokumentet ikke dækker
- Når agenten flagger et mønster der ikke er beskrevet her endnu
- Når en `// CONVENTION-EXCEPTION:` bruges mere end én gang — så er det sandsynligvis en manglende regel, ikke en undtagelse

**Hvordan opdateres det?**

1. Beskriv svagheden konkret — hvad mangler eller er forkert?
1. Formulér en ny eller justeret regel
1. Opdatér dokumentet og commit med type `docs(conventions): <beskrivelse>`
1. Versionsnummeret i toppen øges ved hver substantiel ændring

**Agentens ansvar:**
Firmware-review-agenten skal aktivt flage situationer hvor den møder kode der afslører et hul i dette dokument — ikke kun rapportere om brud på eksisterende regler.
