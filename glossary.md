# Ordbog — Helios SW58403 (2.0)

> Fælles sprog for kode, dokumenter og diskussioner i Helios 2.0
> Format som D333's `glossary.md`. Vedligeholdes af ordbogsagenten `ordbog` (global, i
> `claude-setup`-repoet). Begreber, der ikke står her, slås op i D333's ordbog, indtil de får
> en Helios-definition.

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

## V

### Vagt (guard)

**Definition:** Et Python-script i `App2/tools/`, der tjekker en konvention maskinelt og kører
som ctest-mål. Hver vagt har en selvtest, der beviser, at den fejler på et konstrueret brud.

**Kontekst:** `check_layering.py` (§1), `check_markers.py` (§6), `check_utf8.py` (NFR-017).

**Må ikke forveksles med:** En host-test af produktionskode. En vagt tester kodens form, ikke
dens adfærd.
