# CLAUDE.md — Helios SW58403

Firmware til Helios (Gryphon Audio). FW 1.0 er ude i marken. Version 2.0 bliver en
komplet ombygning (se `DAYLOG.md`).

## Projektet

- **MCU:** PIC32MZ2064DAR176 (PIC32MZ DA), DFP `PIC32MZ-DA_DFP` 1.5.231.
- **Toolchain:** XC32 **4.60**, MPLAB X v6.25. Byg ikke med andre versioner. App er genereret
  med MCC 5.6.4 / core 5.8.4, BTL med MCC 5.6.2 / core 5.8.2, og App2 (2.0) med MCC 5.7.0 /
  core 5.9.0 (se `mcc-manifest-generated-success.yml` i hvert `.X`). MCC-versionen står i
  regenererings-commit'en (MCC-008). Åbn ikke `App/` i en nyere MCC, for den stempler 1.0's
  tilstand med den nye core.
- **App2:** `App2/SW58403.X`, kilde i `App2/src` (`app/ cfg/ svc/ drv/ gui/`). Legato-callbacks
  ligger som stubs i `src/gui/gui_stubs.c`, som er genereret af `App2/tools/gen_gui_stubs.py`.
  Kør scriptet efter hver Legato-ændring, og ret aldrig filen i hånden.
- **Linkerscript:** `src/config/default/app_mz.ld` (App og App2) er Microchips skabelon til en
  app bag en bootloader. Den er **ikke** MCC-genereret, selvom den ligger i `config/`, og MCC
  opretter den ikke i et nyt projekt. Den skal være aktiv, mens `p32MZ2064DAR176.ld` skal være
  udelukket fra bygget. Ellers linker appen med reset på `0xBFC00000`, og BTL 1.0 kan ikke starte
  den (PRD §4.13). Tjek `.reset` = `0xBD000200` i map-filen efter hver ændring af projektet.
- **App:** `App/SW58403.X`, kilde i `App/src`. Legato GUI (480×272, PDA TM4301B), USB host
  MSD, I²C ×3, UART1.
- **BTL:** `BTL/SW58403BL.X`, kilde i `BTL/src`. Filsystem-bootloader over USB MSD.
- **Postbuild:** `App/SW58403.X/postbuild.cmd` danner `<binFileName><firmwareVersion>.bin`
  ud fra defines i `App/src/app.h`. Filen skal være CRLF (`.gitattributes`).
- **Postbuild (App2):** `App2/SW58403.X/postbuild.cmd` kalder `App2/tools/postbuild_app.py`, som
  læser `App2/src/cfg/cfg_version.h`, afviser et image uden for app-flashen eller med et navn, BTL 1.0
  overser, og først derefter skriver bin'en (FR-1101). Kræver `python` og `git` på PATH. Reglerne har
  host-tests (`postbuild_app_selftest`).
- **Samlet hex (App2):** Samme postbuild fletter `Helios_full_FW<version>_BTL1.0.hex` af den frosne
  BTL 1.0-hex i `BTL/release/` og app-hex'en (#22, BTL-013). Den er til en chip-slettet eller ny
  enhed, for config-ordene ligger kun i bootloader-hex'en. Den frosne hex er låst med SHA-256 i
  `postbuild_app.py`: ret den aldrig, og byt den kun sammen med hashen (se `BTL/release/README.md`).
- **Navnepolitik (App2):** Releasenavnet `FW58403_Ver_<firmwareVersion>.bin` dannes kun fra et rent
  commit med tagget `v<firmwareVersion>`. Alt andet er et testbyg, `FW58403_Ver_0.<antal commits>.bin`,
  med en `.txt` ved siden af, der siger hvilket commit det er. Kald aldrig et testbyg for en release,
  og omdøb aldrig en testfil til releasenavnet.
- **Pre-step (App2):** `App2/SW58403.X/prebuild.cmd` kalder `App2/tools/prebuild_app.py`, som skriver
  `App2/src/cfg/cfg_build_gen.h` med `[BOOT]`-linjens versionstekst efter samme regel som filnavnet
  (FR-1202). Filen er genereret og ignoreret i git: ret den aldrig i hånden, og commit den ikke.
  Et testbyg melder fx `[BOOT] Helios 2.0 (test 0.431 0123abc+)`.
- **MCC-tilstand:** Den levende tilstand ligger i `<proj>.X/<proj>_default/` (`components/` +
  `mcc-config.mc4`). `*.bak*` er backups og aldrig kilde til en regenerering. BTL har ingen
  `SW58403BL.mc3`, kun en ignoreret `.bak0`.

## Sessionsstart

1. `git fetch --all --prune` og bekræft branch (`git branch --show-current`).
2. Læs **Status** og **Næste skridt** i `DAYLOG.md`.
3. Opgaver styres som GitHub issues; tjek de åbne før nyt arbejde startes.

## Byg

- Byg App og BTL i MPLAB X. En frisk klon bygger rent (bekræftet 2026-11-26).
- `src/config/` er MCC-genereret og rettes aldrig i hånden. Læs hele diffen efter en
  regenerering (MCC-001).
- **Host-tests (`App2/`): CI er beviset.** På arbejds-pc'en blokerer Defender ASR-reglen
  "prevalence, age, or trusted list" nybyggede test-`.exe` ("Adgang nægtet", ctest
  `BAD_COMMAND`, hændelse 1121), ligesom i D333. Lokalt kompileres og bygges der med CI's
  flag, og Python-vagterne køres. Test-pass bekræftes med `gh run list` efter push.
  Hjemme-pc'en kan køre hele suiten lokalt.
- Host-tests erstatter ikke target-verifikation. Påstå aldrig, at noget virker på
  hardware, før Michael har bekræftet det på bænken.

## Fælles erfaringer

Gennemgået til og med: USBH-011, SVC-009, BTL-017, WDT-005, MCC-011, I2C-005, GUI-002,
HIL-011, PS-007, GIT-003, HOST-001, PWR-001.

Relevante filer i `D:/Github/claude-setup/knowledge/` for dette projekt: `mcc-harmony.md`,
`legato-gui.md`, `usb-host.md`, `bootloader.md`, `usb-servicestick.md`, `i2c.md`,
`watchdog.md`, `baenk-automatisering.md`, `powershell.md`, `git.md`, `host-tests.md`, `power.md`.
Format og regler:
`knowledge/README.md`.

## Sessionsafslutning

Opdatér **Status** og **Næste skridt** i `DAYLOG.md`, commit og push. Uafsluttet arbejde
går på en feature-branch eller `wip/<YYYY-MM-DD>`, aldrig direkte på main.
