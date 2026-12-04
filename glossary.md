# Ordbog — Helios SW58403 (2.0)

> Fælles sprog for kode, dokumenter og diskussioner i Helios 2.0
> Format som D333's `glossary.md`. Vedligeholdes af ordbogsagenten `ordbog` (global, i
> `claude-setup`-repoet). Begreber, der ikke står her, slås op i D333's ordbog, indtil de får
> en Helios-definition.

-----

## A

### AI-bit (autoincrement)

**Definition:** Bit 7 (`0x80`) i PCAL6524's kommandobyte, som får expanderen til selv at gå videre
til næste register for hver byte i samme transfer.

**Kontekst:** PRD §9.62. Bitten skal med ved skrivninger og læsninger over flere bytes. Gælder alle
PCAL6524 i Helios: U16, U20, U26 og DAC-modulets expander. 1.0 er ikke konsekvent: U26-koden
sætter bitten, mens koden til DAC-modulets expander udelader den (også i D333). Det rettes i 2.0.
`App2/src/drv/drv_volctl.h` har den i begge sine registeradresser.

**Eksempel:** `0x84` er output-port 0 (`0x04`) med AI: de tre relæ-bytes lander i port 0, 1 og 2.
`0x8C` er konfiguration, altså portretning (`0x0C`), med AI. 1.0 skriver portretningen på U16 og
U20 til `0x0C` uden AI-bit (`u16InitIoExp`, `u20InitIoExp`).

**Må ikke forveksles med:** En del af registeradressen. `0x84` og `0x04` er samme register, og
forskellen er kun, om adressen tæller op. En adgang på én byte behøver ikke bitten.

-----

## B

### Budget pr. expander (E21/E22)

**Definition:** Den grænse for fejlede skrivninger og fejlede init-forsøg til en volumen-expander
(U16 eller U20), som `svc_volume` tæller op mod, før kanalen erklæres død og E21/E22 udløses.

**Kontekst:** PRD FR-830, `App2/src/svc/svc_volume.h` og `App2/src/cfg/cfg_health.h`. Hver fejl
tæller for den kanal, der fejlede, og højst én gang pr. 500 ms (`CFG_HEALTH_EXPANDER_RETRY_MS`).
En fejlet failsafe-skrivning prøves igen hvert 500 ms. Ved 10 talte fejl i træk
(`CFG_HEALTH_EXPANDER_ATTEMPTS`, tidligst efter 4,5 s) er kanalen død, og output-mute låses til
næste `SvcVolume_Init`. Tællingen nulstilles, når kanalens sidste skrivning i en sekvens lykkes,
eller når init af kanalen lykkes. Fra 2026-12-04 (#19 skive A2) tæller en fejlet
`SvcVolume_InitExpanders` i samme budget som skrivningerne. Der er ikke et særskilt init-budget
som i D333.

**Eksempel:** U16 svarer ikke på failsafe-skrivningen ved t = 0. Forsøgene ved 0,5 s, 1,0 s ...
4,5 s fejler også. Det tiende forsøg gør U16 død, E21 sættes, og mute holdes, indtil modulet
initialiseres igen. Tre hurtige fejl inden for samme 500 ms tæller kun som én. Det samme sker,
hvis U16 aldrig svarer på init efter en tænding: det tiende init-forsøg gør kanalen død.

**Må ikke forveksles med:** `SvcVolume_TakeFault`, som var det alternative udløsningspunkt, der
blev overvejet og fravalgt. Og fejl på andre I²C-skrivninger (input-relæer, −6 dB, output-mute på
U26), som ikke tæller med i budgettet. Og de tre forsøg pr. skrivning i `drv_volctl`
(*robusthedsreglen*): de ligger inde i driveren, og budgettet tæller først, når driveren har
opgivet.

-----

### Bus-guard

**Definition:** En hook, som en I²C-driver kalder med `true` lige før og `false` lige efter al
aktivitet på sin bus, så IR-dekodningen holder pause imens.

**Kontekst:** PRD §9.12, D333 #97 (I²C2) og #201 (I²C3). IR-ISR'en sampler blokerende, og uden
guarden kan den fryse en interruptdrevet I²C-transfer midt i en byte. `AppIr_Init`
(`App2/src/app/app_ir.c`) sætter `DrvIrRc5_SuspendDecode` som guard på både `drv_i2c2` og
`drv_i2c3` (I²C3 kom med 2026-12-04, #19 skive A). Guarden tæller dybde, så de to busser kan dele
den, og så recovery kan kaldes inde i en transfer. Driverne kender ikke IR. De kalder kun en
funktionspeger, som App-laget har givet dem.

**Eksempel:** En volumensekvens skriver til U16. `drv_i2c3` kalder guarden med `true`, IR-dekodningen
udsættes, skrivningen kører færdig, og guarden kaldes med `false`. 1.0 slår i stedet IR-interruptet (CN) fra
under make-before-break (`Level_Control.c:126`, `:165`).

**Må ikke forveksles med:** *Vagt (guard)*, som er et Python-script, der tjekker en konvention. Og
noise-guarden, som er søgevinduet på 500 ms ved opvågning.

-----

## D

### drv_dacexp

**Definition:** Driveren for DAC-modulets I/O-expander (PCAL6524 på 0x20).

**Kontekst:** PRD §3.1 og §11.5. Rollen hed `drv_u26` i D333. Navnet følger funktionen, ikke
komponentnummeret (CONVENTIONS §0).

**Må ikke forveksles med:** *drv_mbexp* (mainboardets expander). Og U26 i Helios' diagram, som er
mainboardets expander, ikke DAC-modulets.

-----

### drv_mbexp

**Definition:** Driveren for mainboardets I/O-expander (PCAL6524 på 0x23, U26 i Helios' diagram).

**Kontekst:** PRD §3.1 og §11.5. Rollen hed `drv_u21` i D333. Polles af `svc_iostatus` på
`IO_EXP_INT`.

**Må ikke forveksles med:** *drv_dacexp*. Og D333's `drv_u26`, som er DAC-modulets expander.

-----

### Død kanal (død expander)

**Definition:** En volumen-expander (U16 venstre eller U20 højre), hvis *budget pr. expander* er
brugt, og som derfor ikke prøves igen før næste `SvcVolume_Init`, altså næste tænding.

**Kontekst:** PRD FR-830 og §9.32, `App2/src/svc/svc_volume.h` (`SvcVolume_IsExpanderDead`).
Genforsøgene af failsafe og init stopper, output-mute på U26 låses resten af tænd-cyklussen, og
kanalen giver E21 (U16) eller E22 (U20). Brugerens anmodninger skrives stadig. Kun
`SvcVolume_Init` rydder tilstanden. Koblingen til `app_health` (`expanderDeadL/R`) er #19 skive D
og er ikke lavet endnu.

**Eksempel:** U20 svarer ikke efter en tænding. Efter ti talte fejl er højre kanal død, E22 vises,
og mute holdes. Brugeren slukker og tænder: `SvcVolume_Init` rydder den døde kanal, og U20 får et
nyt budget.

**Må ikke forveksles med:** En låst I²C3 (E23/E24), hvor det er bussen og ikke én expander, der
fejler. Og fejltilstanden `SVCVOLUME_ERR_I2C`, som ryddes af en senere sekvens, der lykkes. En død
kanal ryddes ikke af sig selv. Kendt begrænsning: er begge expandere døde, bliver kun U16 talt, og
kun E21 vises, fordi sekvensen skriver U16 først og stopper ved første fejl.

-----

## H

### Host-test

**Definition:** En Unity-test, der kører på PC med MinGW gcc mod produktionskode fra `App2/src`
og mocks for drivere og tid.

**Kontekst:** PRD §7, CONVENTIONS §11, `App2/tests/README.md`. Kører med
`pwsh App2/tests/run_tests.ps1`.

**Må ikke forveksles med:** En bænktest (BNK-xx). En grøn host-test beviser logik, aldrig
hardware.

-----

### Høj-Z på U16/U20

**Definition:** Den tilstand, hvor en volumen-expanders ben ikke driver relæerne (høj impedans),
og som giver fuld output på den kanal.

**Kontekst:** PRD §9.32. U16 og U20 vågner med alle ben i høj-Z, og de mister forsyningen i
standby, så hver tænding er en POR af dem. Lyden må derfor ikke aktiveres, før *init af
expanderne* er lykkedes (`SVCVOLUME_OK`), eller kanalen er erklæret død, og mute dermed er låst.

**Eksempel:** Enheden tændes, og U20 svarer ikke på init. Blev output-mute løftet nu, ville højre
kanal spille med fuld output. `SvcVolume_InitExpanders` melder `SVCVOLUME_ERR_I2C`, og kalderen
holder lyden lukket.

**Må ikke forveksles med:** Volumenindeks 0, som er den laveste, kendte relæstilling. Høj-Z er det
modsatte: ingen styring og fuld output.

-----

## I

### Init af expanderne (SvcVolume_InitExpanders)

**Definition:** Det skridt ved hver tænding, hvor U16 og U20 sættes til volumentabellens indeks 0,
og deres porte derefter gøres til udgange.

**Kontekst:** `App2/src/svc/svc_volume.h`, D333 #211 og #235, #19 skive A2. Kaldes efter
`SvcVolume_Init()`, når expanderne har forsyning, og før den første anmodning. Rækkefølgen er
output-registret først og portretningen bagefter (`DrvVolctl_Init`), så benene går fra høj-Z
direkte til en kendt værdi. Venstre først, og der stoppes ved første fejl. En fejlet init tæller i
*budget pr. expander*. Funktionen holder selv kadencen (højst ét forsøg pr. kanal pr. 500 ms), så
kalderen må spørge hvert tick. Returværdien er meldingen: `SVCVOLUME_OK`, `SVCVOLUME_ERR_I2C`
(mindst én kanal er ikke klar) eller `SVCVOLUME_ERR_BUSY` (en sekvens kører eller venter, intet er
skrevet). `app.c` kalder den ikke endnu (#19 skive C).

**Eksempel:** Ved tænding lykkes U16, men U20 fejler. Funktionen melder `SVCVOLUME_ERR_I2C`. Ved
næste forsøg 500 ms senere prøves kun U20, for U16 er klar og skrives ikke igen.

**Må ikke forveksles med:** `SvcVolume_Init()`, som kun nulstiller modulets egen tilstand og ikke
rører bussen. Og 1.0's `u16InitIoExp`/`u20InitIoExp`, som kun skriver portretningen. Og en
almindelig volumensekvens: en fejlet init sætter hverken `GetStatus` eller `TakeFault`.

-----

## K

### Kontrolbussen (I²C2)

**Definition:** I²C2, den bus, der betjener alt andet end volumen: EEPROM'en, mainboardets
expander U26 og DAC-modulet.

**Kontekst:** PRD §3.1. 100 kHz. U26 (PCAL6524) på `0x23`, EEPROM 24LC04B på `0x50`/`0x51`, og på
DAC-modulet expanderen (PCAL6524) på `0x20`, AK4118 på `0x10` og ES9039 på `0x48`. Driver:
`App2/src/drv/drv_i2c2`. Fejl på bussen giver E11/E12.

**Må ikke forveksles med:** *Volumenbussen* (I²C3). Adressen `0x23` findes på begge busser: U26 på
kontrolbussen og U20 på volumenbussen.

-----

## R

### Robusthedsreglen

**Definition:** En enkelt fejl må ikke få en mærkbar følge (SYSTEM ERROR, lydudfald, tabte
indstillinger), når et nyt forsøg kunne have løst den.

**Kontekst:** Besluttet af Michael 2026-12-04 (#19). Står i CONVENTIONS §6. For hver I²C-adgang
afgøres det, hvad én fejl koster. Har fejlen en følge, og er adgangen den samme hver gang (samme
bytes til samme register), prøves den igen et bundet antal gange, oftest i driveren. En adgang,
der kun sker én gang (fx indlæsning ved boot), skal selv have forsøgene. En adgang, der gentager
sig selv (poll, hjerteslag), behøver ingen ekstra. Forsøgene har et loft, og en vedvarende fejl
skal stadig eskalere.

**Eksempel:** `drv_volctl` prøver hver skrivning tre gange ved en forbigående fejl, så én fejl ikke
afbryder make-before-break og kører relæerne til indeks 0. `DrvEeprom_Read` prøver hver chunk tre
gange, fordi indstillingerne kun læses én gang ved boot.

**Må ikke forveksles med:** *Budget pr. expander* og de andre tids- og forsøgskriterier bag
SYSTEM ERROR-koderne. De afgør, hvornår en vedvarende fejl eskalerer. Robusthedsreglen handler om
den enkelte, forbigående fejl og ophæver ikke budget-kravet.

-----

### Rød-beviset

**Definition:** Kørslen `run_tests.ps1 -ProveRed`, der bygger testvognen med en bevidst fejlende
test og skal give exit ≠ 0.

**Kontekst:** #6. Beviser, at en rød test slår igennem hele kæden fra Unity over ctest til
scriptets exit-kode.

-----

## S

### Seam (driver-seam)

**Definition:** Stedet, hvor host-bygget skifter en driver ud med dens mock på link-tid: modulet
kender kun `drv/drv_<x>.h`, og testmålet linker `mocks/mock_drv_<x>.c` i stedet for
`drv_<x>.c`.

**Kontekst:** `App2/tests/mocks/README.md`. Eksemplet er tidskilden (`drv_time.h` →
`mock_drv_time.c`).

**Må ikke forveksles med:** En *host-test-seam* i D333's forstand: en `#ifdef UNIT_TEST`-gren inde
i et target-modul (CONVENTIONS §11).

-----

### Skive

**Definition:** En afgrænset delleverance af et issue, som afsluttes med host-tests og target-byg,
før den næste begynder.

**Kontekst:** Arbejdsbegreb i `DAYLOG.md`. #19 er delt i skiverne A, A2 og B–E (2026-12-04).

**Eksempel:** #19 skive A er `drv_i2c3`, `drv_volctl.c` og bus-guarden for I²C3. Skive A2 er
`SvcVolume_InitExpanders`.

**Må ikke forveksles med:** Et issue. En skive har ikke sit eget nummer og lukker ikke issuet.

-----

## T

### Tastaturets tegnsæt

**Definition:** De tegn, et inputnavn må bestå af: A–Z, 0–9, mellemrum,
`. + ! ' # % & / ( ) = ? ~ < > $ ; : , - _ ^` samt Å, Æ og Ø.

**Kontekst:** PRD GUI-002. Sættet er taget fra 1.0's skærmtastatur (`App/src/Screen_Qwerty_Keypad.c:32-37`)
og bruges til at validere inputnavne, når de loades.

**Eksempel:** Et navn som `CD/SACD` er gyldigt. Et navn med `@` eller små bogstaver kan ikke
skrives på tastaturet og afvises ved load.

**Må ikke forveksles med:** Fontens tegndækning. Et tegn kan godt findes i fonten uden at være
tilladt i et inputnavn, og `%` er data i navnet, ikke en formatkode.

-----

### Testvogn

**Definition:** Hele host-testkæden: `App2/CMakeLists.txt`, Unity, mocks, testfiler, vagter og
`run_tests.ps1`.

**Kontekst:** Ordet er overtaget fra D333.

-----

### Tids-mock

**Definition:** `mock_drv_time.c`, der erstatter `DrvTime_NowMs()` på host med en ms-værdi, som
testen styrer (`MockDrvTime_SetMs`, `MockDrvTime_AdvanceMs`).

**Kontekst:** NFR-014 og PRD §7 ("mocks for alle drivere og for tiden"). Gør tidsafhængige
state machines testbare uden ægte ventetid, også over wrap.

-----

## U

### Ulæselig spændingssetting (SETTING_UNREADABLE)

**Definition:** Den AC-verdict (`APPCORE_AC_SETTING_UNREADABLE`), der gælder, når EEPROM-byten
på 0x86 med spændingssettingen ikke kan læses.

**Kontekst:** PRD FR-108, beslutning #13.4. Enheden viser `wrongAcVoltageScreen`, trækker ikke
relæet og tænder ikke. Gentjekket læser EEPROM igen, så verdicten kan skifte, når læsningen
lykkes.

**Eksempel:** Forsyningen kommer, men EEPROM svarer ikke: verdict er `SETTING_UNREADABLE`. Ved
næste gentjek kan byten læses, men matcher ikke netspændingen: verdict skifter til
`WRONG_VOLTAGE`.

**Må ikke forveksles med:** `WRONG_VOLTAGE` (settingen kan læses, men passer ikke) og en korrupt
setting (byten kan læses, men har en ugyldig værdi, og behandles som HIGH). Og det udgåede
`APPCORE_AC_DEGRADED`, som `SETTING_UNREADABLE` erstatter.

-----

## V

### Vagt (guard)

**Definition:** Et Python-script i `App2/tools/`, der tjekker en konvention maskinelt og kører
som ctest-mål. Hver vagt har en selvtest, der beviser, at den fejler på et konstrueret brud.

**Kontekst:** `check_layering.py` (§1), `check_markers.py` (§6), `check_utf8.py` (NFR-017).

**Må ikke forveksles med:** En host-test af produktionskode. En vagt tester kodens form, ikke
dens adfærd. Og en *bus-guard*, som er en hook i I²C-driverne.

-----

### Volumenbussen (I²C3)

**Definition:** I²C3, den bus, der kun betjener de to volumen-expandere: U16 på `0x22` (venstre) og
U20 på `0x23` (højre).

**Kontekst:** PRD §3.1 og §4.3. 400 kHz. Driver: `App2/src/drv/drv_i2c3`, og oven på den
`drv_volctl`. Bussen sættes op af `SvcSystem_InitVolumeBus`. Fejl på selve bussen giver E23/E24,
og en død expander giver E21/E22.

**Må ikke forveksles med:** *Kontrolbussen* (I²C2). Adressen `0x23` findes på begge busser: U20 på
volumenbussen og U26 på kontrolbussen.

-----

## Ø

### Øjebliksbillede (opvågning uden DSINT0)

**Definition:** 1.0's måde at se efter tænd-årsager på, når enheden vågner fra deep sleep uden
DSINT0 som vækkekilde: knap, 12V-link og IR tjekkes kun én gang, i ét øjeblik.

**Kontekst:** 1.0, `App/src/On_Off_Control.c:600-630`. `initAmp()` går mod OFF og sleep, men
kalder `wakeUp()` én gang først. Knap og 12V-link tjekkes én gang med 20 ms debounce, og IR polles
kun, hvis IR-linjen er lav i netop det øjeblik. Noise-guarden virker derfor ikke på denne vej.
2.0 følger ikke 1.0 her: den søger i hele noise-guardens 500 ms uanset vækkekilde (PRD FR-120,
beslutning #13.3).

**Eksempel:** Brugeren trykker på IR-fjernbetjeningen, mens enheden vågner uden DSINT0. Er
IR-linjen høj i det øjeblik, `wakeUp()` kigger, ser 1.0 ikke trykket og går i sleep igen. 2.0
fanger det, fordi den bliver ved med at søge i 500 ms.

**Må ikke forveksles med:** Noise-guarden (500 ms-søgevinduet, som 2.0 bruger ved alle
opvågninger). Og opvågning med DSINT0, hvor 1.0 også kalder `wakeUp()` én gang (`:630`), men
ikke sætter OFF med det samme (`:600-607`). Noise-guarden er armeret, men tjekkes først ved næste
`wakeUp()`-kald (PRD §9.6).
