# Ordbog — Helios SW58403 (2.0)

> Fælles sprog for kode, dokumenter og diskussioner i Helios 2.0
> Format som D333's `glossary.md`. Vedligeholdes af ordbogsagenten `ordbog` (global, i
> `claude-setup`-repoet). Begreber, der ikke står her, slås op i D333's ordbog, indtil de får
> en Helios-definition.

-----

## B

### Budget pr. expander (E21/E22)

**Definition:** Den grænse for fejlede failsafe-skrivninger til en volumen-expander (U16 eller
U20), som `svc_volume` tæller op mod, før expanderen erklæres død og E21/E22 udløses.

**Kontekst:** PRD FR-830. En fejlet failsafe-skrivning prøves igen hvert 500 ms, og en fejl tæller
højst én gang pr. 500 ms. Ved forsøg nr. 10 (tidligst efter 4,5 s) er expanderen død, og
output-mute låses til næste `Init`. Kun volumenskrivninger tæller.

**Eksempel:** U16 svarer ikke på failsafe-skrivningen ved t = 0. Forsøgene ved 0,5 s, 1,0 s ...
4,5 s fejler også. Det tiende forsøg gør U16 død, E21 sættes, og mute holdes, indtil modulet
initialiseres igen. Tre hurtige fejl inden for samme 500 ms tæller kun som én.

**Må ikke forveksles med:** `SvcVolume_TakeFault`, som var det alternative udløsningspunkt, der
blev overvejet og fravalgt. Og fejl på andre I²C-skrivninger til samme expander, som ikke tæller
med i budgettet.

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

## H

### Host-test

**Definition:** En Unity-test, der kører på PC med MinGW gcc mod produktionskode fra `App2/src`
og mocks for drivere og tid.

**Kontekst:** PRD §7, CONVENTIONS §11, `App2/tests/README.md`. Kører med
`pwsh App2/tests/run_tests.ps1`.

**Må ikke forveksles med:** En bænktest (BNK-xx). En grøn host-test beviser logik, aldrig
hardware.

-----

## R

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
dens adfærd.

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
