# DAYLOG — Helios SW58403

Overdragelsesfil mellem sessioner og maskiner. Nyeste dag øverst under **Log**.

## Status

- FW 1.0 er ude i marken. Den importerede 1.0-kode er tagget `v1.0` (`271ed26`), som er
  det faste sammenligningspunkt for 2.0.
  Den er bit-identisk med release-filerne i marken, både app og BTL (bekræftet 2026-11-30, PRD §11.2).
- App og BTL bygger rent fra en frisk klon (bekræftet 2026-11-26), også efter oprydningen af
  backupfiler i `App/src`, og efter at `nbproject/Makefile-*.mk` er taget ud af git.
- PRD 2.0 er version 1.0 og merget til main (PR #4). Den er delt i 22 issues (#5–#26),
  mærket `AFK` (host) eller `HITL`. PRD-rettelserne efter review-beslutningerne er flettet til
  main (PR #28, `79a668a`).
- **Alle AFK-issues er på main, undtagen resten af #14.** Flettet 2026-12-01: #6, #5, #7, #8 og #9
  (PR #29–#34). Flettet 2026-12-02 (AFK-dag med agenter og et uafhængigt review af hver PR):
  | Issue | Indhold | PR | Merge |
  |---|---|---|---|
  | #10 | Persistens, EEPROM-layout, Auto Standby, rollback, navnevalidering | #36 | `c3bad05` |
  | #14 (delvist) | `app_health` (fejlfiltrering, SYSTEM ERROR, `$C`-byte). `app_error` mangler | #37 | `31eb7f5` |
  | #13 | Boot-beslutning, 12V-link, AC-check, seeding på 0x86, bootloader-pin | #38 | `287e296` |
  | #11 + #27 | UART-parser og orakel, `CFG_PRODUCT_*` | #40 | `d99f0d4` |
  | #12 | Mute, inputskift, `app_audio_ctrl`, −6 dB/AV i `cfg_product` | #39 | `abe5af5` |
  | #16 | Servicestick (1.0-kompatibel kommandofil), boot-tæller i `app_core` | #41 | `18d505b` |
  | #17 | GUI-modeller og `gui_bridge` uden Legato, `app_display` | #42 | `ef7cec4` |
  | #15 | DAC-modul (ES9039, AK4118, expander), `svc_iostatus`, green bias | #43 | `b1082d9` |
  Alt er bevist på host (CI på ubuntu). App2 target-bygger grønt med XC32 4.60 og alle moduler i
  projektet (`feat/app2-target-build`, 2026-12-02). Target-driverne `drv_time`, `drv_sysio`,
  `drv_uart1`, IR-ISR'en, `drv_i2c2` og `drv_eeprom` er skrevet (2026-12-03). Kompositionsroden
  `app.c` med #18's skive (tænd/sluk, AC-check, `[BOOT]`, `#0:01;`/`#0:00;`, standby i deep sleep og
  IDLE) er target-bygget (2026-12-03, `.reset` = `0xBD000200`), men endnu ikke prøvet på bænken. På
  arbejds-pc'en blokerer Defender ASR-reglen `01443614-…` nybyggede test-`.exe` (HOST-001).
- **Standby (#51) er rettet i koden, men ikke prøvet på bænken (2026-12-04):** fund 1 (`4aee8ef`) og
  fund 2 (`c14cd77`) er bevist på host. Fund 3 (racen før `wait`) har fået et loft på 10 ms med et
  periodisk gentjek i IDLE (`e1c8fac`, target-only). A+B+C er target-bygget med XC32 4.60, og
  `.reset` = `0xBD000200`. Fund 4 (DMT i IDLE) venter på NFR-013.
- **Reset-årsag (§4.12) er i koden (2026-12-04):** `[BOOT] reset RCON=0x… (<årsag>)` efter boot-linjen
  og `[WDT] watchdog-reboot` ved DMTO/WDTO. Bevist på host og target-bygget, men ikke prøvet på bænken.
- **Bænkscriptet er klar (2026-12-04, `4256eb7`):** `tools/bench/uart/helios_bench.ps1` kører SYNC,
  BNK-01a–d, BNK-02a–b og RACE med fremdriften i browseren. Det er kun afprøvet i simulering
  (`-Simulate`), ikke mod hardware. `helios_rig.ino` kompilerer rent (arduino-cli 1.6.0, `arduino:avr`
  1.8.8), men er ikke uploadet.
- **#10's tegnsæt er færdigt (2026-12-04, `0cb3f08`):** navnevalideringen bruger tastaturtabellen i
  `cfg/cfg_name_keyboard`. Host og CI er grønne, og target-bygget er grønt.
- **#53 er linket, men ikke prøvet på bænken (2026-12-04):** BTL bygget med XC32 v6.00 `-Os` i
  blandet tilstand (opstart, vektorer, ISR'er og C-bibliotek i MIPS32, resten microMIPS) fylder
  52 009 B, så der er 9 175 B fri i ét panel. Config-ordene er byte for byte ens med BTL 1.0's.
  Metoden ligger i `tools/btl2/` (`proevebyg.ps1`, `hexmap.py`).
- **#19 er startet (2026-12-04):** skive A er på branchen: `drv_i2c3` (fra D333), `drv_volctl.c` med
  `DrvVolctl_Init` og `DrvVolctl_WriteRaw`, bus-guard for I²C3 i `app_ir` og
  `SvcSystem_InitVolumeBus` (MCC-004). Host 53 af 53 lokalt, target-bygget med XC32 4.60, `.reset` =
  `0xBD000200`. Skive A2 er også på branchen: `SvcVolume_InitExpanders` sætter indeks 0 og
  portretning på begge kanaler og bruger budgettet pr. expander. Intet i `app.c` kalder volumen
  endnu (skive C), og intet er prøvet på bænken.
- **⚠️ Kendte problemer fra firmware-review 2026-12-04, ikke rettet** (se loggen, "Sessionsafslutning"):
  - #56: `svc_volume` kører sekvenser mod expandere, der ikke er klar. **Skal løses før skive C.**
  - #57: `DrvEeprom_Update` (alle gem) har ingen gentagelse og intet angivet loft.
  - Et sekvenstrin i `svc_volume` kan nu blokere op til 15 ms (tre forsøg à 5 ms) og
    `InitExpanders` ca. 45 ms, med IR-dekodningen suspenderet imens. Loftet står ved koden, men
    det er ikke vurderet, om 15 ms pr. tick er acceptabelt.
- **⚠️ Koden følger ikke PRD'en for mute og inputskift (2026-12-16, #60):** PRD §9.11, FR-202 og
  FR-310 er rettet (`98564b8`): mute er niveau 0 med lukket input-relæ, og ved inputskift lukkes
  det nye relæ før holdet, så indgangsservoen kan trække en DC på plads. `svc_mute`,
  `app_audio_ctrl` og deres host-tests kører stadig den gamle rækkefølge (relæerne åbne under
  holdet, niveauet 15 ms efter lukning). **Skal rettes før skive C.** Åbent i PRD: relæerne ved
  niveau 0 (§11.8) samt menu-mute og tænding (§11.9).
- **To fejl på 1.0 fra marken (#58, #59)** er beskrevet i DAYLOG på `feat/natlog-59` (fra main,
  2026-12-16), ikke her. Natloggen `tools/bench/uart/helios_natlog.ps1` ligger også dér.
- **Robusthedsregel (Michael, 2026-12-04):** en enkelt fejllæsning må ikke give SYSTEM ERROR eller
  anden mærkbar følge, hvis et nyt forsøg kunne have løst den. `drv_volctl` og `DrvEeprom_Read` har
  derfor tre forsøg. SYSTEM ERROR-koderne havde allerede tids- eller forsøgskriterier (se loggen).
- **#54 er afklaret i et prøvebyg, men ikke prøvet på bænken (2026-12-04):** ingen buffer mister sin
  placering under XC32 v6.00, for de ydre objekter er selv `coherent` og ligger i kseg1 i begge
  compilere. BTL bygger med `-Wall -Werror` og 0 advarsler, når undtagelserne holdes til genereret
  kode (`proevebyg.ps1 -Werror`). Hex'en er bit-identisk med bygget uden `-Werror`.
- **App2 har postbuild med hex-vagt (2026-12-04):** target-bygget danner app-bin'en ud fra
  `cfg/cfg_version.h` og afviser et forkert placeret image eller et navn, BTL 1.0 overser (FR-1101).
  Bevist på host og i et target-byg, men bin'en er ikke installeret via BTL 1.0 på bænken.
- **Samlet hex (#22, 2026-12-04):** postbuild fletter `Helios_full_FW<version>_BTL1.0.hex` af den
  frosne `BTL/release/btl_Helios_v1.0_271ed26.hex` og app-hex'en. Den frosne hex er låst med SHA-256.
  Target-bygget, men ikke programmeret på et apparat. Den frosne fil er et lokalt byg og er ikke
  sammenlignet med release-filen (se `BTL/release/README.md`).
- **Kontraktvagten kører (#22, 2026-12-04):** `App2/tools/check_btl_contract.py` holder `drv_sysio`'s
  trigger (mønster, adresse, længde) op mod `BTL/src` som ctest, med selvtest. CI kører nu også ved
  ændringer i `BTL/src/**` og `BTL/release/**`. Tjekket af `.persist` er ikke porteret, for App2 har
  intet slot. Vagten bliver rød, hvis der kommer et, før den del er porteret.
- **Releasenavnet er reserveret til en release (2026-12-04, Michael):** `FW58403_Ver_2.0.bin` dannes
  kun fra et rent commit med tagget `v2.0`. Alle andre byg hedder `FW58403_Ver_0.<antal commits>.bin`
  med en `.txt` ved siden af. Bænk-sticken må ikke indeholde en releasefil samtidig, for BTL 1.0
  vælger den numerisk højeste. `[BOOT]`-linjen følger samme regel: et testbyg melder
  `[BOOT] Helios 2.0 (test 0.<n> <commit>[+])`. Target-bygget, men ikke set på bænken.
- Åbne issues: HITL #18–#26, #51, #53–#55 (BTL 2.0) samt #1–#3. #14 er lukket (PR #46, `app_error` udgår). PR #48
  (`systemErrorScreen`, refs #21) er flettet (`df3455b`). PR #47 (opfølgninger #13.2–#13.4 og
  #15, med review-fund 0–7 rettet) er flettet (`87b5a76`). PR #50 (PRD-rettelser) er flettet
  2026-12-04. Eneste åbne PR er kladden #52 (ADR 0001).
- De åbne spørgsmål fra AFK-dagen er besvaret (log 2026-12-02, "Svar på de åbne spørgsmål").
- Mål: FW 2.0 som en komplet ombygning med lagdeling og host-tests, som på
  Volante/D333. En UART-testramme skal med fra første version af 2.0
  (`knowledge/baenk-automatisering.md`).

## Næste skridt

0. **Næste session:**
   1. **Bænk (på arbejdet):** byg riggen (se headeren i `helios_rig.ino`), upload skitsen
      (`arduino-cli upload --fqbn arduino:avr:mega -p <COM> tools/bench/arduino/helios_rig`), og flash
      App2 bag BTL 1.0. Kør derefter `.\tools\bench\uart\helios_bench.ps1 -DutPort <FTDI> -RigPort <Mega>`.
      Siden står på `http://localhost:8765/`. Start med `-Tests BNK-01a`, kør derefter det hele.
      Mål strømmen i IDLE med og uden gentjekket.
   2. Arbejds-pc'en: `winget install --id ArduinoSA.CLI -e` og `arduino-cli core install arduino:avr`.
      Hjemme-pc'en har den allerede i `C:\Program Files\Arduino CLI\` (uden for PATH).
   3. Gjort 2026-12-04: bænkscriptet, reset-årsag i `[BOOT]` og #10's tegnsæt (se loggen).
      Reset-tolkningen bevises på BNK-04 (RCON-baseline ved kendt POR og MCLR).
   4. Gjort 2026-12-04: App2's postbuild læser `cfg/cfg_version.h` og har hex-vagt (se loggen).
      Arbejds-pc'en skal have `python` og `git` på PATH, ellers bliver target-bygget rødt i pre- eller
      post-steppet. Makefilerne skal genereres igen dér (åbn projektet i MPLAB X).
      Gjort 2026-12-04: den frosne BTL 1.0-hex og den samlede hex (#22, se loggen).
   6. **Arbejds-pc'en, #22:** sammenlign den frosne hex med release-filen (kommandoen står i
      `BTL/release/README.md`). På bænken: chip-slet et apparat, programmér
      `Helios_full_FW0.<n>_BTL1.0.hex` med ipecmd (`-M -OL`, BTL-013), og se `[BOOT]` på UART.
   7. Gjort 2026-12-04: `check_btl_contract` er porteret som ctest, og CI-stierne dækker `BTL/src/**`
      og `BTL/release/**` (se loggen). **Tilbage i #22 på pc'en:** når App2 får et persistent slot
      (reboot-loft som D333 #338), porteres slot-delen af D333's vagt samtidig (`.persist` først i
      `kseg0_data_mem`, alignment, størrelse, magic ≠ mønster, PRD §9.60). Kommer slottet først, bliver vagten rød.
   5. På bænken bekræftes også det nye fra 2026-12-04: pre- og post-step fra MPLAB X IDE, at
      `FW58403_Ver_0.<n>.bin` installeres via BTL 1.0 (kun testfilen på sticken), og at
      `[BOOT] Helios 2.0 (test 0.<n> <commit>)` ses på UART.

1. **Opfølgninger på host efter svarene** (se loggen 2026-12-02, "Svar på de åbne spørgsmål"):
   - Gjort 2026-12-04: #10's navnevalidering bruger tastaturets tegnsæt fra `cfg/cfg_name_keyboard`
     (`0cb3f08`), og fyldbytes efter første NUL accepteres stadig
   - Gjort: #14.2 (PR #46 flettet, #14 lukket) og #13.2, #13.3, #13.4 og #15 i PR #47. Review-fund
     0–7 er rettet, og PR #47 er flettet (`87b5a76`). Fund 8 og 9 står under punkt 8 nedenfor
   - Gjort 2026-12-04: #16, App2's postbuild læser `cfg/cfg_version.h`
2. Gjort 2026-12-04: PR #50 er flettet til main og ind på `feat/app2-target-build` (`ff114bd`), og
   kommentaren i `app_uartcmd.c` er rettet (`e988bea`).
3. **Target: #18 (power, IR og UART med orakel) er i gang på `feat/app2-target-build`.**
   Plan med byg mellem hvert skridt:
   1. Gjort: `-Wall -Wextra`, 0 warnings i egen kode
   2. Gjort: `drv_time` og `drv_sysio` (`90c4b88`)
   3. Gjort: `drv_uart1` (`bcdf402`)
   4. Gjort: `drv_ir_rc5`'s sampling i CN-ISR'en (`e19d5aa`, PRD §9.20, ingen timer)
   5. Kompositionsroden, delt i tre (besluttet 2026-12-03):
      - 5a. Gjort: `drv_i2c2` og `drv_eeprom` fra D333 (`82b7406`). `DrvI2C2_Init()` skal kaldes i
        `APP_Initialize` før første transfer (MCC-004, se loggen)
      - 5b. Gjort i tre commits (se loggen 2026-12-03, "#18 skridt 5b"): `svc_system` ejer IR-kilden og
        I²C2-init (`3643dda`), `app_ir` ejer `drv_ir_rc5` og bus-guarden (`cb86d1f`), og `app.c` +
        `cfg/cfg_version.h` (5b-3). `AppUartcmd` venter til #19 (besluttet 2026-12-03)
      - 5c. Gjort: standby efter FR-120 (`dfbc422`, se loggen 2026-12-03, "#18 skridt 5c")
   6. **Næste:** bænk på 5b og 5c, når #51 er løst (standby kan ellers hænge med aktivt link).
      Flash App2 bag BTL 1.0, og se på UART1 (115200):
      - `[BOOT] Helios 2.0  build …` ved reset
      - tænd med knap, IR 12/123 og 12V-link: `#0:01;` ca. 25 s efter (ON7)
      - sluk med knap, IR 12/124 og link-flanke: `#0:00;` ca. 0,7 s efter (OFF3)
      - IR fra front- og bagpanel efter `irSource` i EEPROM
      - `[STBY] deep sleep` efter sluk og 500 ms efter boot uden årsag. Kort tryk på knappen vækker
        (reset). Tjek, om et kort tryk når at blive set af søgningen efter boot-tiden
      - Manuel sluk med aktivt link: `[STBY] idle (link blokeret)`. Knap og IR vækker
        (`[STBY] vaagen`). Slip linket: INT0 på stigende flanke skal vække (antagelse om
        AND-gaten, mål INT0-niveauet med alle tre inaktive), og derefter deep sleep
      - strømforbrug i deep sleep og IDLE (BNK-02)
      - Overvej Arduino som knap-, IR- og linkkilde med UART-oraklet (BNK-01/02)

   Åbent: ejerskabet af touch-reset (RH6). Både `DrvSysio_SetTouchReset` og MCC's
   `drv_touch_controller.c` styrer pinnen. Det bliver først aktuelt, når GUI'en kører (ON2).

   Kontrakter fra headerne til senere (`gæld: #18`/`#19`):
   - `SetReady(true)` og straks derefter `SetInput`
   - `GuiBridge_Init` før registreringerne
   - `AppCore_IncrementBootCount` før `SvcPower_RequestOn`
   - green bias i ON1/ON4

   Target-byg med XC32 4.60, og tjek at `.reset` = `0xBD000200`.

   **#19 (volumen, mute, input, EEPROM og SYSTEM ERROR på target)** er delt i skiver (2026-12-04):
   - A. Gjort: `drv_i2c3`, `drv_volctl.c`, bus-guard for I²C3 og `SvcSystem_InitVolumeBus` (se loggen)
   - A2. Gjort: `SvcVolume_InitExpanders` (som D333 #211 og #235, besluttet af Michael 2026-12-04, se
     loggen)
   - **B. Næste:** `drv_mbexp.c` oven på I²C2 (U26, Helios 1.0's registre, AI-bitten efter §9.62).
     Forslaget er fremlagt for Michael 2026-12-04 (se loggen, "Robusthed"), men ikke bekræftet i sin
     helhed. Afgjort af robusthedsreglen: tre forsøg ved forbigående fejl, som D333's `drv_u21`.
     Headeren mangler `DrvMbexp_Init` (1.0's `u26InitIoExp`). `SetPickup` venter til FR-850
   - **Før C (#60):** ret `svc_mute` og `app_audio_ctrl` efter PRD §9.11 og FR-202, med tests
     først. Inputskiftet er ens i begge udfald af målingen og kan rettes nu: post-actionen lukker
     relæet, og unmuten efter holdet skriver kun niveauet. User-mute (niveau 0 uden relæer, eller
     udvejen med relæer og hold ved unmute) afhænger af BNK-07. På bænken: mål dæmpningen ved
     indeks 0 med lukket relæ og servoens indsvingningstid, og kør BNK-20 med cd-afspiller og
     streamer (Audio Precision har trafo i udgangen og viser ikke problemet)
   - C. Wiring i `app.c`: `svc_volume`, `svc_mute`, `svc_input`, `app_audio_ctrl` og IR-handlingerne.
     Kontrakt fra A2: ved hver tænding `SvcVolume_Init()` og derefter `SvcVolume_InitExpanders()`,
     når U16/U20 har forsyning. Lyden aktiveres først ved `SVCVOLUME_OK`, eller når en kanal er død
     (så låser `svc_mute`, §9.32). Funktionen må kaldes hvert tick, for den holder selv kadencen
   - D. `app_health` med `expanderDeadL/R` og E2x, og `SvcVolume_Init` ved hver tænding
   - E. `AppUartcmd` med udfyldt deps-tabel (alle funktioner skal være sat, så den kommer sidst)
4. **Bænkarbejdet (BNK-01–19):** Prioritér rækkefølgen, og vurdér for hver test, om Arduino og
   UART-oraklet kan automatisere den. Disse skal måles eller bevises:
   - IR-tiderne på Helios' modtager (§9.20)
   - UART-RX-overløb (§9.49)
   - ventetiderne efter mute, 3 og 15 ms fra D333 (§9.11)
   - 12V-blokering i IDLE (BNK-02)
5. **Oprydning** (det meste er gjort 2026-12-03, se loggen). Tilbage:
   - i hånden, fordi hooken blokerer `-D`: `tmp-17-final` og 7 lokale `backup/app2-*`
   - mappen `D:/mplab/Helios_pr29`, hvor en CMake-`tmp` er låst (Defender?)
   - Gjort 2026-12-04: alle 23 flettede branches er slettet på origin, og `docs/prd-2.0` og
     `docs/prd-rettelser-2` er slettet lokalt hjemme. På arbejds-pc'en mangler `git fetch --prune`
     og sletning af de lokale kopier (`git branch -vv`, se efter `: gone]`)
6. **Forslag til D333:**
   - §9.35, §9.36 og §9.62
   - nyt i dag:
     - fejlvejen for −6 dB (D333 #231)
     - VOLTAGE uden read-back i servicesticken
     - reg 58 ved USB efter afbrudt S/PDIF
     - filterskift ved lukket gate
7. **Forstudie for BTL 2.0 (#2):** ADR-udkastet ligger i kladde-PR #52 (`docs/btl2-forstudie`,
   `adr/0001-btl-2.0-forstudie.md`). **Besluttet 2026-12-04 (Michael): BTL 2.0 med selvopdatering**,
   bygget med XC32 v6.00, `-Os` og microMIPS, og med samme app-bin som BTL 1.0. Næste skridt:
   - PR #52 gøres klar og flettes (Michael).
   - Bænkpunkterne i ADR'ens afsnit 6 er oprettet som issues (HITL): #53 microMIPS i opstarten og
     `BOOTISA`, #54 `coherent` og `-Werror` under v6.00, #55 panelskiftet med TSEQ/CSEQ (afhænger af
     #53). Holder de ikke, er mulighed 2 (uden selvopdatering) udvejen.
   - **#53, gjort på pc'en 2026-12-04:** prøvebyg i blandet tilstand linker (52 009 B, 9 175 B fri),
     og config-ordene er ens med BTL 1.0's (se loggen). Genskab med
     `.\tools\btl2\proevebyg.ps1 -Variant B -WorkDir <mappe uden for repoet>` og mål med
     `python tools\btl2\hexmap.py <ny hex> <BTL 1.0-hex>`. Repoets `BTL/` røres ikke.
   - **#53, mangler på bænken (arbejdet):** programmér prøve-hex'en med PICkit på et apparat, se at
     bootloaderen starter og installerer en app fra stick, og at samme app-`.bin` kører med
     interrupts efter hoppet. Kan automatiseres med riggen: bootloaderens UART-tekst og App2's
     `[BOOT]` og `#0:01;` er oraklet. Hex'en skal bygges igen på arbejds-pc'en (kræver XC32 v6.00
     dér) eller flyttes med over, for den ligger ikke i git.
   - **#54, gjort på pc'en 2026-12-04:** acceptkriterie 1–3 er afklaret i prøvebygget (se loggen).
     Genskab med `.\tools\btl2\proevebyg.ps1 -Variant B -Werror -WorkDir <mappe uden for repoet>`.
     **Mangler:** kriterie 4 på bænken (en hel app-`.bin` fra stick, kontrolleret mod filen). Det er
     samme forsøg som #53's bænkpunkt. I BTL 2.0-projektet skal undtagelserne sættes i MPLAB X
     (include-stien som `-isystem` og flag pr. fil), ikke ved at rette `configurations.xml` i hånden
     (MCC-010). Om IDE'en kan udtrykke `-isystem`, er ikke prøvet.
   - #2 lukkes med henvisning til ADR'en, når PR #52 er flettet.
8. **Udestående fra review af PR #47:**
   - (#19) Gentjekket laver en blokerende EEPROM-læsning hvert 200 ms, mens den fejler. Loftet skal
     dokumenteres, når `drv_eeprom` får timeouts. Fra 2026-12-04 har læsningen tre forsøg pr. chunk,
     så loftet er ca. 147 ms pr. chunk, når bussen hænger (få ms, når EEPROM'en blot NACK'er). Vurdér,
     om gentjekkets kadence på 200 ms skal op, så main-loopet ikke sulter ved en hængende I²C2.
   - Konventionshuller til CONVENTIONS:
     - NFR-011-tidsundtagelser i cooperative ticks (format og vagt)
     - periodiske blokerende transaktioner i en fejltilstand

Noter:
- **D333-stien er forskellig på de to maskiner.** På arbejds-pc'en ligger D333 i
  `D:/mplab/D333_Git`, ellers i `D:/MPLAB/d333`. Rør aldrig checkout'et, men læs med
  `git -C <sti> show origin/main:<fil>`. PRD'en er læst mod `origin/main` @ `fe1787d`.
- **Genbrug af D333 (PRD §1):** Findes der en testet løsning i D333 (`SW_U3_REBUILD`, samme MCU),
  så genbruges den. Ved konflikt gælder D333's kode og Helios 1.0's parametre, som brugeren kan
  mærke.

## Log

### 2026-12-16 (Mute og inputskift: indgangsservoen skal have tid, #60, ArbejdsPc)

Kun PRD og issue. Ingen kode er rettet, og intet er målt på bænken.

- **Udgangspunkt (Michael):** En kilde kan have en lille DC. Når input-relæet lukker, skal
  indgangsservoen trække den på plads, før niveauet skrues op.
- **1.0 (kode læst):** `setInput()` slipper alle input-relæer og lader attenuatoren stå. Ved udløb
  af vinduet lukkes relæet, og niveauet skrives lige efter (`MB_IOexp_U26_Control.c:456-484`,
  `:535-559`). Det nye input møder det gamle inputs indeks, og servoen får ingen tid.
- **2.0 før i dag:** relæerne åbne under hele holdet, lukning ved udløb og niveau 15 ms efter
  (`svc_mute.c`). Holdet på 2000 ms gjorde altså ikke servoens arbejde.
- **Besluttet (Michael), PRD `98564b8`:**
  - Inputskift: niveau 0, alle relæer åbne i 20 ms, −6 dB og nyt relæ lukket, hold med lukket
    relæ, og niveauet skrives ved udløb (FR-202).
  - User-mute fra front og IR: niveau 0 uden at røre input-relæerne (FR-310, §9.11).
  - Udvej, hvis indeks 0 ikke dæmper nok: mute er niveau 0 og løftede relæer, og unmute er lukket
    relæ, hold som ved inputskift og derefter niveau, eventuelt med rampe. Et svagt signal under
    holdet er accepteret, og relæets klik er brugerens respons.
- **Åbent:** relæerne ved niveau 0 afventer målingen (PRD §11.8), og menu-mute og tænding er ikke
  afgjort (§11.9). Mute-ikonet bør skifte ved trykket og ikke ved holdets udløb, hvis udvejen
  vælges. Det står ikke i PRD'en endnu.
- **Bænk:** BNK-07 er udvidet med dæmpningen ved indeks 0 og servoens indsvingningstid. BNK-20 er
  ny og kræver en rigtig kilde. En generator med DC-offset giver et gentageligt spring, og riggen
  kan sende IR med UART som tidsstempel. Scope-målingen er manuel.
- **Sessionsstart:** D333's `origin/main` er rykket 56 commits siden `fe1787d` (nu `32e41e4`). Nye
  fælles erfaringer efter vandmærket, ikke gennemgået: HIL-012, HIL-013, I2C-006, MCC-012, MCC-013
  og PS-008.
- **Sessionsafslutning (let):** Commits `98564b8` (PRD) og `44df858` (DAYLOG), begge pushet. Ingen
  kildekode er ændret, så der er intet til firmware-review. Arbejdstræet har stadig to
  `configurations.xml` med ændrede linjeskift (ikke committet) og en usporet kopi af
  `helios_natlog.ps1`, som er identisk med filen på `feat/natlog-59`.
- **Udskudt:** ordbog. Nye begreber: indgangsservo, hold med lukket relæ (TIM-08), udvejen (mute
  med løftede relæer og hold ved unmute).
- **Næste skridt:** natlog på 1.0 (#59, `feat/natlog-59`), de to målinger til #60 (dæmpning ved
  indeks 0 og servoens indsvingningstid), og inputskiftet i `svc_mute` og `app_audio_ctrl` med
  tests først.

### 2026-12-04 (Sessionsafslutning med firmware-review og ordbog, HjemmePc)

- **Branch:** `feat/app2-target-build`. Sessionen lavede #54 (prøvebyg), #19 skive A og A2,
  robusthedsreglen (CONVENTIONS §6) og USBH-012. Se posterne nedenfor.
- **Firmware-review af `811f249..0aa4847` (13 filer i `App2/src`):** 0 kritiske, 5 advarsler,
  5 observationer. **Ingen er rettet.** Kode læst af agenten, og jeg har efterprøvet A1, A3, A4 og O1.
  - **A1 (hurtig rettelse, afventer ja):** blokeringsloftet i `svc_volume.h` og `drv_volctl.h`
    passer ikke længere efter gentagelsen i `0aa4847`.
  - **A2 (afventer Michaels afgørelse):** NACK prøves ikke igen i `drv_volctl`. En NACK koster
    ca. 0,1 ms, så begrundelsen om overlappet holder ikke, og §6 (0.47) siger, at NACK behandles
    som forbigående, når følgen er mærkbar.
  - **A3 (kræver eftertanke, #56):** ingen spærre mod sekvenser, før expanderne er klar.
  - **A4 (kræver eftertanke, #57):** `DrvEeprom_Update` har ingen gentagelse.
  - **A5 (tests mangler):** skygge-nulstillingen i `InitExpanders` og "sætter hverken GetStatus
    eller TakeFault" (begge i #56), `DRVI2C3_ERR_BUSY` og gentagelse på config-skrivningen i
    `drv_volctl`, og hele skrivevejen i `drv_eeprom` (#57).
  - **O1 (hurtig):** `drv_volctl.c:18` regner med 100 kHz. PLIB'en sætter `I2C3BRG = 87`, ca.
    400 kHz ved 75 MHz PBCLK (tallet for PBCLK er fra en kommentar, ikke målt).
  - **O2 (i #57):** tre NACK-forsøg uden pause dækker ikke EEPROM'ens skrivecyklus på ca. 5 ms.
    Kommentarerne og eksemplet i CONVENTIONS §6 lover mere, end koden leverer.
  - **O3 (hurtig):** "drv_i2c3 har ryddet bussen efter en timeout" er for stærkt. `Reinit`
    nulstiller modulet, men der er intet 9-clock bus-clear.
  - **O4 (i #56):** `CountFailure()` flytter `s_retryBaseMs`, også fra `InitExpanders`.
  - **O5:** `mock_drv_i2c3` mangler `DrvI2C3_Read` og `DrvI2C3_BusRecover`, og `Read`/`WriteRead`
    har ingen kalder i produktionskoden.
- **Konventionshuller, agenten pegede på (ikke taget stilling til):** om lydudfald og failsafe
  er en "brugersynlig følge" i §6's NACK-regel, loft pr. tick for en tilstandsmaskine med IR
  suspenderet, og init-ejer for en busdriver, der kun bruges af en anden driver.
- **Ordbog:** 9 nye opslag (AI-bit, bus-guard, død kanal, høj-Z på U16/U20, init af expanderne,
  kontrolbussen, robusthedsreglen, skive, volumenbussen). "Budget pr. expander" er omskrevet, så
  init tæller med, og "Vagt" henviser til bus-guard.
- **Rettet samme aften efter Michaels ja (A1, A2, O1, O3):** `drv_volctl` prøver nu også NACK igen,
  og kun `ERR_PARAM` opgives straks. Loftet står med sum og led i `drv_volctl.h` og
  `svc_volume.h`, og kommentarerne om bushastighed og "ryddet bussen" er rettet. Eksemplet i
  CONVENTIONS §6 følger med. `test_drv_volctl` har 16 tests (BUSY, NACK og gentagelse på
  portretningen er nye), og mocken har fået `MockDrvI2C3_FailFromNthCall`. Fire tests var røde
  først. Host 54 af 54 lokalt, target-byg med XC32 4.60 `make exit 0`, `.reset` = `0xBD000200`.
  Ikke prøvet på hardware. `DrvI2C3_IsTransient` har ingen kalder længere.
- **Næste skridt:** #56 før skive C, og skive B (`drv_mbexp`) som planlagt.

### 2026-12-04 (Robusthed: gentagelse i `drv_volctl` og `DrvEeprom_Read`, HjemmePc)

- **Regel (Michael):** en enkelt fejllæsning må ikke give SYSTEM ERROR, hvis et nyt forsøg kunne
  have løst den.
- **Gennemgang af SYSTEM ERROR-koderne (kode læst):** ingen udløses af én fejl. E11/E12 og E23/E24
  kræver 2 s uden bus-OK (`CFG_HEALTH_T_BUS_MS`), E13 kræver 5 s uden en OK-læsning af U26, E21/E22
  kræver 10 forsøg over 4,5 s (også init fra skive A2), og E31 kræver 10 forsøg med 500 ms imellem.
- **To steder havde en enkelt fejl alligevel en mærkbar følge:**
  - `drv_volctl` prøvede ikke igen (mit valg i skive A, mod D333). Én forbigående fejl afbrød
    sekvensen, kørte relæerne til indeks 0 og droppede brugerens anmodning. Nu har hver skrivning
    `DRV_VOLCTL_WRITE_ATTEMPTS` = 3 forsøg ved BUSY, TIMEOUT og BUS, som D333 #190. NACK prøves ikke
    igen. D333's status `NOTSENT` er ikke taget med.
  - `DrvEeprom_Read` havde ingen gentagelse, og `app.c` læser indstillingerne én gang ved boot. Én
    fejl gav IR-kilde front og ingen gemte indstillinger i hele tænd-cyklussen. Nu har hver chunk
    `DRV_EEPROM_READ_ATTEMPTS` = 3 forsøg, også ved NACK (EEPROM'en NACK'er under sin skrivecyklus).
    Det dækker også AC-checket, boot-tælleren og SN. Det er en afvigelse fra D333's `drv_eeprom`.
- **Pris:** ved en hængende I²C2 blokerer en læsning op til ca. 147 ms pr. chunk mod 49 ms før (se
  Næste skridt punkt 8).
- **TDD:** `test_drv_volctl` har 11 tests (3 nye om gentagelse), og `test_drv_eeprom` er ny med 6
  tests mod `mock_drv_i2c2`. Syv tests var røde af den rigtige grund, før koden blev skrevet.
- **Bevist:** host-suiten lokalt 54 af 54. Target-byg med XC32 4.60: `make exit 0`, ingen advarsler
  i egen kode, `.reset` = `0xBD000200`. **Ikke bevist:** intet er kørt på hardware.
- **Forslag til `drv_mbexp` (skive B), fremlagt men ikke bekræftet:** `DrvMbexp_Init` med 1.0's
  værdier (`0x84`: `00 00 0C`, `0x8C`: `00 07 00`, `0xCC`: `00 04 00`, `0xD4`: `FF FB FF`, `0x62`:
  `20`), hver Set skriver kun sin egen byte (`0x04` eller `0x06`, uden AI), timeout 25 ms (D333 #60)
  og host-test mod `mock_drv_i2c2`. At `0x20` i `0x62` er faldende kant på P1_2, er efter
  hukommelsen og skal slås op i PCAL6524-databladet.
- **Reglen står i CONVENTIONS §6** (godkendt af Michael 2026-12-04): "En enkelt fejl må ikke få en
  mærkbar følge, når et nyt forsøg kunne have løst den". Den er mærket som en Helios-tilføjelse,
  for §6 er ellers D333's tekst.
- **USBH-012 er skrevet ind i `claude-setup`** (godkendt af Michael 2026-12-04): v6.00 afviser
  `coherent` på struct-felter, men feltet følger det ydre objekt. Den gælder Helios' BTL 2.0 (#54),
  og vandmærket i `CLAUDE.md` er flyttet til USBH-012.

### 2026-12-04 (#19 skive A2: `SvcVolume_InitExpanders`, HjemmePc)

- **Beslutning (Michael):** init af expanderne følger D333. En fejlet init tæller i budgettet pr.
  expander, og en død kanal låser mute (§9.32).
- **`SvcVolume_InitExpanders()`** kalder `DrvVolctl_Init` med tabellens indeks 0, venstre først, og
  stopper ved første fejl. Efter en lykket init følger skyggen hardwaren, og budgettet nulstilles.
  Forskelle fra D333's `SvcVolume_InitExpander`:
  - To kanaler. En kanal, der er klar, skrives ikke igen, mens den anden prøves.
  - Funktionen holder selv kadencen (`CFG_HEALTH_EXPANDER_RETRY_MS`), så kalderen må spørge hvert
    tick. I D333 ligger kadencen i `app.c`.
  - Budgettet er det samme som skrivningernes (`CFG_HEALTH_EXPANDER_ATTEMPTS`, 10 forsøg over
    4,5 s), ikke et særskilt init-budget.
  - Ny status `SVCVOLUME_ERR_BUSY`: init afvises, mens en sekvens kører eller venter.
  - `SvcVolume_Init` rydder "klar", for U16 og U20 mister forsyningen i standby.
- En fejlet init sætter hverken `GetStatus` eller `TakeFault`. Returværdien er meldingen, som i D333.
- **TDD:** 10 nye tests i `test_svc_volume`. Mod en tom stub fejlede 9 af den rigtige grund. Den
  tiende (`InitExpandersSuccessResetsBudget`) er bevist ved mutation: uden nulstillingen bliver den rød.
- `mock_drv_volctl` har fået `DrvVolctl_Init` med egen log, så `WriteRaw`-tællingen i de gamle tests
  er uændret.
- **Bevist:** host-suiten lokalt 53 af 53. Target-byg med XC32 4.60: `make exit 0`, ingen advarsler
  i egen kode, `.reset` = `0xBD000200`.
- **Ikke bevist:** intet er kørt på hardware. `app.c` kalder ikke funktionen endnu (skive C).

### 2026-12-04 (#19 skive A: `drv_i2c3` og `drv_volctl`, HjemmePc)

- **`drv_i2c3`** er porteret fra D333 (`SW_U3_REBUILD/firmware/src/drv/drv_i2c3.c` @ `fe1787d`):
  blokerende wrapper om I2C3-PLIB'en med timeout, bus-guard og recovery ved abort og re-init.
  To afvigelser fra D333:
  - `DrvI2C3_Init` registrerer en tom callback (MCC-004, samme fælde som på I2C2). 1.0 gør det
    samme (`On_Off_Control.c:555`).
  - Recovery rydder sekvensbits og IWCOL efter re-init (I2C-001). Det er bænkbevist på I2C2 i
    D333, men ikke på I2C3.
  Der er intet 9-clock bus-clear på I2C3, heller ikke i D333.
- **`drv_volctl.c`** er Helios' egen, for 1.0 har to expandere (U16 `0x22`, U20 `0x23`) og D333 én.
  Den er fri for Harmony og testes på host mod den nye `mock_drv_i2c3` (`test_drv_volctl`, 9 tests).
  - `WriteRaw` skriver `0x84, b1, b2, b3` som 1.0 (`Level_Control.c:125`).
  - `DrvVolctl_Init(ch, b1, b2, b3)` er ny: output-registret først, mens benene er høj-Z, og
    derefter portretningen på `0x8C` (D333 #211, AI-bitten efter §9.62). 1.0 skriver kun
    portretningen, og til `0x0C` uden AI-bit (`u16InitIoExp`, `u20InitIoExp`).
  - Ny status `DRVVOLCTL_ERR_PARAM` for en ugyldig kanal.
  - Driveren prøvede oprindeligt ikke igen ved en fejl. Det er omgjort samme dag efter Michaels
    robusthedsregel (se posten "Robusthed" ovenfor).
- **Wiring:** `app_ir` sætter `DrvIrRc5_SuspendDecode` som guard på I²C3 (D333 #201), og `app.c`
  kalder `SvcSystem_InitVolumeBus` i `APP_Initialize`. TDD: rød på linket (`SvcSystem_InitVolumeBus`)
  og derefter på `test_Init_WiresI2c3BusGuardToIrSuspend`, før koden blev skrevet.
- **Fund:** `svc_volume` kalder aldrig `DrvVolctl_Init`, så portretningen på U16/U20 sættes ikke
  i skive A. Kommentaren i `SvcVolume_Init` lagde opgaven hos driveren, men kaldet manglede. Det er
  løst i skive A2 (posten ovenfor). PRD §9.32: en expander i høj-Z giver fuld output.
- **Bevist:** host-suiten lokalt 53 af 53 (52 før, plus `test_drv_volctl`). Target-byg fra
  kommandolinjen med XC32 4.60 efter `prjMakefilesGenerator.bat`: `make exit 0`, ingen advarsler i
  egen kode, `.reset` = `0xBD000200`. De to nye `.c`-filer og `drv_i2c3.h` er føjet til
  `configurations.xml` i hånden som i `0cb3f08`. På arbejds-pc'en skal makefilerne genereres igen.
- **Ikke bevist:** intet er kørt på hardware, og intet kalder `DrvVolctl_*` på target endnu.

### 2026-12-04 (#54: `coherent` og `-Werror` under XC32 v6.00, HjemmePc)

- **Prøvebyg variant B med XC32 v6.00 `-Os`** (kopi af `BTL/` uden for repoet): 53 advarsler, alle i
  genereret kode. 46 er `-Wattributes` og 7 er `-Warray-bounds`.
- **`coherent` (kriterie 1):** v6.00 afviser attributten på tre struct-felter: `FATFS.win` og
  `FIL.buf` (`ff.h`) og `SYS_FS_OBJ.fileName` (`sys_fs_local.h`). De 46 advarsler er de tre felter
  set fra 22 kildefiler.
  - `win` og `buf` bruges af DMA (USB bulk via `disk_read`). De mister ikke placeringen, for de ydre
    objekter `FATFSVolume` og `FATFSFileObject` er selv erklæret `CACHE_ALIGN`.
  - `fileName` er et filnavn og bruges hverken af DMA eller NVM. `gSYSFSFileObj` ligger i kseg0
    også i 4.60-bygget, så attributten på feltet har heller ikke virket dér.
  - Målt med `xc32-nm` på begge ELF'er: `fileBuffer` (NVM-siden), `FATFSVolume`, `FATFSFileObject`,
    `FATFSDirObject`, `gSysFsDiskData`, `gSYSFSMediaBuffer`, `gUSBSCSIBuffer`, `gUSBHostMSDCBW` og
    `gUSBHostMSDCSW` ligger i `0xA000xxxx` med samme størrelser i 4.60 og 6.00.
    `gSYSFSMediaBlockBuffer` findes i ingen af dem (ubrugt, fjernet af linkeren).
- **`-Warray-bounds`:** SFR-adresseregning i `plib_evic.c` (`&IEC0 + n`, `&IFS0 + n`) og i makroer
  fra `drv_usbhs_variant_mapping.h` (`&CNPDBSET + n`), brugt i `drv_usbhs.c` og `drv_usbhs_host.c`.
  Compileren ser ét register som et array på ét element. Vurderet som falsk alarm ud fra koden.
- **`-Werror` (kriterie 2 og 3):** `proevebyg.ps1 -Werror` beholder `-Wall -Werror` og giver 0
  advarsler og `make exit 0`. Ingen genereret fil er rettet. Undtagelserne:
  | Undtagelse | Rammer | Begrundelse |
  |---|---|---|
  | `-isystem` i stedet for `-I` | de tre include-stier under `src/config/default` | `coherent` på felterne meldes i alle filer, der inkluderer headerne |
  | `-Wno-attributes` | `ff.c`, `ffunicode.c` | de henter `ff.h` fra egen mappe, så den ikke bliver systemheader |
  | `-Wno-array-bounds` | `plib_evic.c`, `drv_usbhs.c`, `drv_usbhs_host.c` | SFR-adresseregning |
  BTL's egne filer (`app.c`, `main.c`, `filenameCheck.c`, `uart_driver.c`) har ingen undtagelser.
  Prisen er, at advarsler i genererede headere ikke længere ses.
- **Hex'en er bit-identisk med og uden `-Werror`** (SHA-256 `AE533DEF…`, 52 009 B kode), så
  undtagelserne ændrer ikke koden.
- **Ikke bevist:** intet er kørt på hardware. Kriterie 4 står tilbage. At DMA faktisk læser rigtigt
  gennem `win` og `buf`, er kun vist ved adresserne.
- **Fælles erfaring:** skrevet ind som USBH-012 samme dag (se posten "Robusthed").

### 2026-12-04 (Kontraktvagten `check_btl_contract`, #22, hjemme)

- **Porteret fra D333** (`SW_U3_REBUILD/tools/check_btl_contract.py` @ `fe1787d`) til
  `App2/tools/check_btl_contract.py` som ctest. Den sammenligner `DRVSYSIO_BTL_PATTERN`,
  `_RAM_START` og `_WORDS` i `App2/src/drv/drv_sysio.c` med `BTL/src`.
- **Tre forskelle fra D333:**
  - En manglende BTL-fil giver exit 2 i stedet for at springe over (PRD §8).
  - Mønstret læses fra `BTL_TRIGGER_PATTERN` i `BTL/src/app.c`, som er koden, der faktisk
    sammenligner. D333 læser kun eksemplet i kommentaren i `bootloader_common.h`. Her skal de to
    være ens, og BTL'en skal sammenligne netop de ord, appen skriver (`ramStart[0..3]`).
  - Adressen skal stå i `KVA0_TO_KVA1(...)` på begge sider, så et cachet alias i appen giver rødt.
- **Slot-delen (#338 i D333) er ikke porteret**, for App2 har intet `.persist`-slot. I stedet fejler
  vagten, hvis `section(".persist")` eller `__attribute__((persistent))` dukker op i `App2/src`
  uden for `config/`. Så kan slottet ikke komme ind uden vagten.
- **Selvtest:** `test_check_btl_contract.py` muterer kopier af repoets filer (17 tests): hver
  konstant på begge sider, færre sammenlignede ord, omdøbte defines, manglende filer og et slot.
- **CI-stier:** `BTL/src/**` og `BTL/release/**` er tilføjet til `paths` i
  `.github/workflows/app2_unit_tests.yml`, så en ændring af BTL alene kører både kontraktvagten og
  SHA-låsen på den frosne hex.
- **Bevist:** hele suiten lokalt på hjemme-pc'en, 52 af 52 ctest-mål grønne. Ingen firmwarekode er
  ændret, så der er intet nyt target-byg.
- **Ikke bevist:** #22's bænkpunkt (2.0-bin installeret via BTL 1.0, og bootloaderen aktiveret fra
  2.0) er stadig åbent.
- **Bemærk:** CONVENTIONS' afsnit om persistent RAM siger, at mønstret håndhæves af
  `tools/check_btl_contract.py`. Det gælder først, når slot-delen er porteret.

### 2026-12-04 (Samlet hex med frossen BTL 1.0, #22, hjemme)

- **Frossen hex:** `BTL/release/btl_Helios_v1.0_271ed26.hex` er dagens CLI-byg af `BTL/` (XC32 4.60,
  236 613 B, SHA-256 `7afa6b93…b11d`). `BTL/src` er uændret siden `v1.0`. Release-mappen findes ikke
  på hjemme-pc'en, så filen er ikke sammenlignet med `SW58403_BL_Ver.1.0.hex` (valgt af Michael:
  frys nu, tjek på arbejdet).
- **Fletningen ligger i `postbuild_app.py`** og ikke i et eget script som i D333. D333's
  `merge_full_hex.py` låner parser og regler fra `bootloader/tools/check_btl_hex.py`, som Helios
  ikke har. Her bruges postbuildens egen, testede parser.
- **BTL-delen vagtes med SHA-256** i stedet for D333's områderegler, fordi BTL 1.0 ikke bygges om.
  Desuden: præcis én fil med navneformen, alt i boot flash, app-delen begynder med ELA, intet
  overlap, og den samlede hex er netop de to dele. Ved fejl skrives hverken bin eller samlet hex.
- **Navn:** `Helios_full_FW<tallet fra bin-navnet>_BTL1.0.hex`, så et testbyg har major 0 også her.
  Filen skrives med CRLF som MPLAB's egne.
- **Bevist:** 79 Python-tests lokalt (18 nye). Target-byg fra kommandolinjen med XC32 4.60:
  `Helios_full_FW0.293_BTL1.0.hex` på 2 846 053 B (= BTL-hex + app-hex − EOF-linjen), config-ordene
  byte for byte som den frosne (`hexmap.py`), `.reset` = `0xBD000200`.
- **Ikke bevist:** intet er programmeret på et apparat.
- **Fælde i CLI-bygget:** med `NoDefaultCurrentDirectoryInExePath=1` i skallen finder `cmd /c call
  prebuild.cmd` ikke filen (PS-006). Fjern variablen i den session, der kører `make`.

### 2026-12-04 (Testmærke i `[BOOT]`-linjen, FR-1202, hjemme)

- **Besluttet (Michael):** firmwaren får sin identitet fra git i et pre-step, og mærket vises kun i
  `[BOOT]`-linjen. `$8:00;` og kvitteringen er uændrede, så et testbyg sender releasens formater.
- **Tekst:** release `[BOOT] Helios 2.0  build …`, testbyg
  `[BOOT] Helios 2.0 (test 0.431 0123abc+)  build …` (`+` = ændringer i arbejdskopien, uden git
  `(test 0.0 ukendt)`).
- **Nyt:** `App2/tools/prebuild_app.py` og `App2/SW58403.X/prebuild.cmd`. Pre-steppet er slået til i
  `configurations.xml` og skriver `App2/src/cfg/cfg_build_gen.h` (ignoreret i git), som `app.c`
  inkluderer. Headeren skrives kun, når teksten er ændret.
- **Én regel:** `build_identity` i `postbuild_app.py` giver både filnavn og versionstekst.
- **Postbuild tjekker sammenhængen:** headeren skal have netop den tekst, filnavnet svarer til, et
  testbyg skal indeholde teksten i bin'en, og en release må ikke indeholde testmærket. Det fanger et
  tag sat mellem pre- og post-step og et byg uden pre-step.
- **Længde:** teksten er højst 40 tegn (`MAX_TEXT_LEN`, `APP_BOOT_VERSION_TEXT_MAX`, vagtet af
  selvtesten og en `_Static_assert` i `app.c`). `APP_BOOT_LINE_CAP` er hævet fra 80 til 96.
- **Konsekvens:** `app.c` kan ikke kompileres, før pre-steppet har kørt. Det sker i ethvert byg fra
  MPLAB X eller `make`, men makefilerne skal genereres igen på den anden maskine.
- **Bevist:** selvtesten (62 tests) og to nye C-tests af boot-linjen. Target-byg med XC32 4.60 gav
  `2.0 (test 0.291 4a09908+)` i headeren og `FW58403_Ver_0.291.bin`, og `.reset` = `0xBD000200`.
- **Ikke bevist:** linjen er ikke set på UART, pre-steppet er ikke kørt fra MPLAB X IDE, og
  release-vejen er kun prøvet i selvtesten.

### 2026-12-04 (Navnepolitik for app-bin'en, FR-1101, hjemme)

- **Besluttet (Michael):** releasenavnet bruges ikke, før der er en release. Testbyg får major 0.
- **Regler i `postbuild_app.py`:**
  - Release, `FW58403_Ver_<firmwareVersion>.bin`: kun når HEAD har tagget `v<firmwareVersion>`, og
    sporede filer er uændrede.
  - Testbyg, `FW58403_Ver_0.<n>.bin`: alt andet. `<n>` er `git rev-list --count HEAD`.
  - Kan git ikke læses: `FW58403_Ver_0.0.bin`.
  - Fejl: `firmwareVersion` med major 0, og et rent HEAD med et andet releasetag end `firmwareVersion`.
  - En `.txt` med samme navn siger commit, tilstand, tags og `firmwareVersion`.
- **Hvorfor major 0:** BTL 1.0 kræver formen `<tal>.<tal>` og vælger den numerisk højeste, så en
  testfil taber til enhver release og kan ikke fortrænge rigtig firmware. Det nyeste testbyg vinder
  blandt flere testfiler.
- Mærket for testbyg på UART er lavet bagefter, se posten "Testmærke i `[BOOT]`-linjen".
- **Bevist:** selvtesten (48 tests) er grøn. Et target-byg med ændringer i arbejdskopien gav
  `FW58403_Ver_0.290.bin` og `.txt`. Release-vejen er kun bevist i selvtesten, ikke med et rigtigt tag.
- PRD (FR-1101, §9.61), `cfg_version.h` og `CLAUDE.md` er rettet. Postbuild kræver nu `git` på PATH.

### 2026-12-04 (App2's postbuild med hex-vagt, #16 og FR-1101, hjemme)

- **Omfang (Michael):** vagten nu, den samlede hex senere. PRD §9.61 kræver et postbuild som D333's,
  så en ren kopi af 1.0's `postbuild.cmd` blev fravalgt.
- **Nyt:** `App2/tools/postbuild_app.py` med selvtest (`postbuild_app_selftest`, 35 tests) og en tynd
  `App2/SW58403.X/postbuild.cmd`. Post-steppet er slået til i `configurations.xml`:
  `cmd /c call postbuild.cmd "${DISTDIR}" "${PROJECTNAME}.${IMAGE_TYPE}"`.
- **Regler (alle skal holde, ellers skrives ingen fil):**
  - `firmwareVersion` er `<maj>.<min>` med tal, og `binFileName` er `FW_PREFIX` i
    `BTL/src/filenameCheck.c`. Mangler BTL-kilden, er det en fejl.
  - Hex'en er gyldig, alle bytes ligger i `0x1D000000–0x1D1FFFFF`, og den laveste adresse er
    `0x1D000000`.
  - Hop-ordet på `0x1D000200` findes og er ikke `0xFFFFFFFF`. Det står ikke i FR-1101, men er
    bindingen i §4.13, og BTL 1.0 starter ikke appen uden.
  - Gamle `FW*_Ver_*.bin` slettes først. Et debug-byg laver ingen fil.
- **Afvigelse fra D333:** bin'en skrives af Python-scriptet og ikke af `xc32-objcopy`, så den testede
  kode laver filen, og projektfilen har ingen fast sti til toolchainen. Målt på App2's hex: filen er
  byte for byte ens med `xc32-objcopy -I ihex -O binary` (905 396 B, samme SHA-256).
- **Navngiven undtagelse:** den samlede hex laves ikke (`FULL_HEX_ISSUE = 22`). Den kræver den
  frosne BTL 1.0-hex i repoet.
- **Bevist:** host-suiten er grøn lokalt (50/50). Target-byg med XC32 4.60 fra kommandolinjen er
  grønt, post-steppet danner `FW58403_Ver_2.0.bin`, og `.reset` = `0xBD000200`. En manglende
  dist-mappe giver exit 1, og et debug-basenavn giver exit 0 uden fil.
- **Ikke bevist:** post-steppet er ikke kørt fra MPLAB X IDE, og bin'en er ikke installeret via
  BTL 1.0 (#22's tredje acceptkriterie).
- `__pycache__/` er ignoreret i git. Generatoren ændrede igen kun linjeskift i
  `configurations.xml`, og de er sat tilbage.

### 2026-12-04 (#53: prøvebyg af BTL i blandet tilstand, hjemme)

- **Målt (XC32 v6.00 `-Os`, kopi af `BTL/` uden for repoet, `tools/btl2/hexmap.py`):**
  | Variant | Kode | Fri i ét panel (61 184 B) | Opstart, vektorer og ISR'er |
  |---|---|---|---|
  | A: alt i microMIPS | 49 531 B | 11 653 B | microMIPS |
  | B: blandet tilstand | 52 009 B | 9 175 B (15 %) | MIPS32 |
  Referencen (4.60 `-O2`) måler 78 248 B med samme script, som i forstudiet. Variant A er 0,9 KB
  større end forstudiets 48 628 B. Årsagen er ikke isoleret, men bygget her har
  `-minterlink-compressed` med.
- **Config-ordene er byte for byte ens med BTL 1.0's i begge varianter** (24 byte i
  `0x1FC0FFBC–0x1FC0FFF3`, sammenlignet med CLI-bygget af BTL 1.0).
- **Variant A passer ikke til `BOOTISA = MIPS32`** (kode og ELF-symboler læst): DFP'ens `crt0.S` har
  en reset-stub, der virker i begge ISA'er, men alle exception- og interruptvektorer bliver
  microMIPS, og `crt0.S` sætter kun `ISAONEXC` for PIC32WK. At `BOOTISA = MIPS32` giver
  `ISAONEXC = 0`, er fra databladet efter hukommelsen og ikke målt.
- **Variant B:** der linkes uden `-mmicromips`, så `crt0`, vektorer og C-bibliotek er MIPS32.
  `interrupts.c`, `exceptions.c` og `xc32_monitor.c` kompileres som MIPS32, resten som microMIPS
  med `-minterlink-compressed`. `xc32_monitor.c` skal med, fordi bibliotekets `__fwrite_min` hopper
  direkte til `write`, og linkeren afviser hop mellem ISA'er. MIPS32-biblioteket koster ca. 2,5 KB.
- **Hoppet til appen (kode læst):** `run_Application` er microMIPS og kalder appen gennem en
  funktionspointer med lige adresse, så CPU'en skifter til MIPS32. `ISAONEXC` røres aldrig.
- **Ikke bevist:** intet er kørt på hardware. Acceptkriterie 3 og 4 i #53 står tilbage. Marginen på
  9,2 KB skal også rumme rettelserne fra D333, BL-filvalget og panel-opdateringen.
- `tools/btl2/proevebyg.ps1` og `hexmap.py` er nye. Scriptet afviser en arbejdsmappe inde i repoet.

### 2026-12-04 (Forstudie BTL 2.0, #2, hjemme)

- **ADR-udkast i kladde-PR #52** (`docs/btl2-forstudie` fra main, `adr/0001-btl-2.0-forstudie.md`).
  Mappen hedder `adr/`, fordi `/Docs/` er ignoreret, og Windows ikke skelner mellem `docs` og `Docs`.
- **Spørgsmålet (præciseret af Michael):** Kan BTL 1.0 og BTL 2.0 bruge samme app-bin, så der kun
  distribueres én fil? BTL 2.0 programmeres med PICkit på nye apparater og skal kunne opdatere sig
  selv fra en stick. Apparater med BTL 1.0 beholder den.
- **Svar:** Ja, når BTL 2.0 holder app-kontrakten i PRD §4.13, herunder config-ordene.
- **Målt (CLI-byg af BTL, hex 236 613 byte som release-filen, prøvebyg på kopier i scratchpad):**
  | Variant | Kode | Mod ét panel (61 184 B) |
  |---|---|---|
  | XC32 4.60 `-O2` (BTL 1.0) | 78 248 B | 17 064 B over |
  | XC32 6.00 `-O2` | 77 208 B | 16 024 B over |
  | XC32 6.00 `-Os` | 69 219 B | 8 035 B over |
  | XC32 6.00 `-Os -mmicromips` | 48 628 B | 12 556 B fri |
- **XC32 v6.00 er installeret på hjemme-pc'en** ved siden af 4.60, som stadig er den pinnede compiler
  til App, App2 og BTL 1.0. Fra v6.00 er `-Os` gratis. 4.60 afviser `-Os` uden PRO-licens, og `-mpa`
  findes ikke til PIC32M.
- **Fund under v6.00:** `coherent` afvises på struct-felter i Harmony-koden (46 advarsler, bl.a.
  FatFs' `win` og `buf`, jf. USBH-011), og BTL bygger ikke med `-Werror`.
- **Kode læst:** BTL-010 og BTL-011 er bekræftet i BTL 1.0. Hverken BTL eller app rører `NVMBWP`.
- **Ikke bevist:** Intet er prøvet på bænken. microMIPS i opstarten (`BOOTISA`), `coherent` og
  panelskiftet med TSEQ/CSEQ står som bænkpunkter i ADR'ens afsnit 6. PRD'en er ikke rettet.
- **Mulige fælles erfaringer (afventer Michael):** v6.00 giver `-Os` gratis, men ikke `-mpa` på
  PIC32M, og v6.00 ignorerer `coherent` på struct-felter.
- CLI-bygget ændrede kun linjeskift i `BTL/.../configurations.xml`, og det er sat tilbage.

### 2026-12-04 (Bænkscript med browser-visning, #10's tegnsæt, hjemme)

- **Bænkscript (`4256eb7`):**
  - `tools/bench/uart/helios_bench.ps1` ejer helios_rig og Helios' FTDI (HIL-002) og bedømmer hvert
    trin på UART-linjerne (HIL-003). En hændelse, der ikke er bestilt, er FEJL. Ved første fejl
    stopper scriptet uden at røre apparatet.
  - Fremdrift, trin, race-statistik og log står på `http://localhost:8765/`, serveret af scriptet
    selv (`HttpListener`, kræver ikke administrator). Kørslen kan startes og stoppes fra siden eller
    terminalen. Hver kørsel gemmer `report.html`, logs og CSV'er i `tools/bench/runs/` (ignoreret).
  - Tests: SYNC, BNK-01a–d, BNK-02a–b og RACE. De starter og slutter alle i deep sleep.
- **Valg i scriptet, som bænken skal bekræfte:**
  - Ingen livsprøve, før #19 bringer `$8:00;`, så stilhed kan ikke skelnes fra en død FTDI.
  - Fra deep sleep vækker den første IR-frame kun, så `r` sendes efter `[BOOT]`. Bænken viser, om én
    frame er nok.
  - IR 124 med aktivt link er den manuelle sluk til IDLE, så BNK-02b og RACE kører uden knap.
  - Tidsvinduerne for `#0:01;` (25 ± 5 s) og `#0:00;` (700 ± 500 ms) giver kun en advarsel.
- **Afprøvet i simulering (`-Simulate`):** 8/8 tests bestod, IR-tab blev gentaget og talt, og en
  tvunget race-fejl stoppede kørslen med exit-kode 1. Ikke kørt mod hardware.
- **Rig:** `helios_rig.ino` kompilerer rent med `--warnings all` (5,5 kB flash og 367 B RAM).
- **#10's tegnsæt (`0cb3f08`):** tastaturlayoutet flytter fra `gui_name_edit` til
  `cfg/cfg_name_keyboard` og er nu også `svc_settings`' validering. Små bogstaver, `@ { Ç` og
  backspace giver default-navnet ved load, hvor intervallerne 0x20–0x7E/0xC5–0xD8 før godtog dem.
  TDD: 4 røde tests med en tom tabel, derefter host 49/49 grønne og CI grøn. Target-bygget med
  XC32 4.60, 0 warnings i egen kode og `.reset` = `0xBD000200`.

### 2026-12-04 (Reset-årsag i `[BOOT]`, hjemme)

- **Format (beslutning 2026-12-04):** En egen linje lige efter `[BOOT]`, fx
  `[BOOT] reset RCON=0x00000400 (deep sleep)`. Ved DMTO/WDTO følger `[WDT] watchdog-reboot`. D333's
  `[WDT]`-dump med DMT-registre kommer med NFR-013. PRD FR-1202 er rettet.
- **Lagdeling:**
  - `drv_sysio` læser RCON én gang (beskyttet mod et kald mere), gemmer den rå værdi og rydder alle
    årsagsbits efter §4.12. Bitsene står som tal i headeren og tjekkes mod DFP'ens `_RCON_*_MASK`
    med `_Static_assert`.
  - `svc_system` maskerer bit 30–31 og tolker med fast prioritet: watchdog > deep sleep (DPSLP) >
    POR/BOR > MCLR > software > ukendt.
  - `app_uartfmt` formaterer linjen, og `app.c` kalder `SvcSystem_CaptureResetCause()` først i
    `APP_Initialize`.
- **Antagelse, bevises på BNK-04:** DPSLP (bit 10) står ved opvågning fra deep sleep, eventuelt sammen
  med POR, og DPSLP afgør. Den rå værdi står altid i linjen, så bænken kan se, om tolkningen holder.
  MCC's genererede kode rører ikke RCON.
- **Bevis:** Host 48/48 grønne lokalt (18 nye tests i `test_svc_system`, 10 i `test_app_uartfmt`).
  Target-bygget med XC32 4.60 og 0 warnings i egen kode, og `.reset` = `0xBD000200`.

### 2026-12-04 (PR #50 ind på branchen, Docs/ ignoreret, bænkrig, hjemme)

- **`origin/main` flettet ind** på `feat/app2-target-build` (`ff114bd`, uden konflikter, kun PRD'en).
  Kommentaren til `uart health error` i `app_uartcmd.c` henviser nu til PRD §4.12 og §9.50,
  beslutning #11.2 (`e988bea`).
- **`Docs/` er ignoreret** (`a9617ed`). FRM-PDF'en `61130F.pdf` ligger kun på hjemme-pc'en og kan
  hentes igen hos Microchip.
- **Bænkrig `tools/bench/arduino/helios_rig/helios_rig.ino` (`772cb8f`, besluttet 2026-12-04):**
  - Mega2560 med D333's RC5-kode og samme system, 0x10.
  - To IR-LED'er (front på pin 5, bag på pin 6) deler bæreren på pin 9. Katoden vælger LED'en, og
    en fravalgt LED står som INPUT.
  - Link på pin 7, hvor 5 V er nok (Michael). Knappen automatiseres ikke.
  - Race-forsøg `Z`: tilfældig ventetid 0–20 ms, kommando 21 (Monitor, vækker og gør intet).
    Mega'en lytter på Helios TX via RX1 (pin 19, kun GND og RX) og måler med `micros()` fra framens
    slutning til `[STBY] vaagen`. 3,3 V ligger tæt på AVR's VIH på 3,0 V, så en 74HCT-buffer
    kommer ind, hvis lytningen er ustabil.
  - Kompileret med arduino-cli 1.6.0 og arduino:avr 1.8.8, 0 warnings i sketchen. Ikke prøvet på
    bænken.
- **Hul fundet:** `[BOOT]` har ingen reset-årsag, men BNK-02 skal kunne skelne deep sleep fra POR og
  DMT-reset.

### 2026-12-04 (#51 skive C, branch-oprydning, hjemme)

- **FRM afviste planen for skive C.** PIC32 FRM DS61130F §10.3.3 og §10.4.1 siger: "If the assigned
  priority for the interrupt is less than or equal to the current CPU priority, the CPU will remain
  halted and the device enters or remains in an idle mode." Med IPL hævet til 7 ville `WAIT` hænge.
  `di`+`wait` blev valgt fra, fordi FRM ikke beskriver det, og det er implementeringsafhængigt i MIPS.
  PDF'en ligger i `Docs/61130F.pdf`, som ikke er i git.
- **Racen i dag var ikke uendelig:** den eneste periodiske vækning i IDLE var SYS_TIME's
  core-timer-compare på halv periode, ca. 2³¹ / 75 MHz ≈ 28,6 s. TMR2 startes aldrig, og touch-timeren
  er en enkelt timer efter reset. Tallet er udledt af koden og ikke målt.
- **Skive C (`e1c8fac`, besluttet 2026-12-04):** `DrvSysio_IdleArm` registrerer en tom, periodisk
  SYS_TIME-callback på 10 ms, og `IdleDisarm` sletter den. Løkken i `app_boot.c` tjekker flagene ved
  hver vækning. Michaels krav var, at standbyforbruget ikke må stige. Deep sleep er uændret, og i IDLE
  skønnes tillægget til titals µA (bekræftes på BNK-02). Fejler registreringen, gælder det gamle loft.
- **Target-byg A+B+C:** XC32 4.60 og MPLAB X v6.25 (makefiler genereret med v6.25's
  `prjMakefilesGenerator.bat`). Grønt, 0 warnings i egen kode, `.reset` = `0xBD000200`. Generatoren
  ændrer kun linjeskift i `configurations.xml`, og den ændring er sat tilbage.
- **Branches:** De 23 branches på origin, som var flettet ind i `origin/main`, er slettet, ligesom
  `docs/prd-2.0` og `docs/prd-rettelser-2` lokalt. Kun `main` og `feat/app2-target-build` er
  tilbage. `PRD_HELIOS_2.0.md` er selve PRD'en og bliver.

### 2026-12-04 (PR #50 flettet, #51 skive A og B, hjemme)

- **PR #50:** Gennemlæst mod 1.0-koden og App2 på main, og der var ingen indholdsfejl. Rettet
  (`c12d4bf`): §4.1 legacy sover kun uden `APP_LEFT_AC_ERROR` (`On_Off_Control.c:600`), og FR-1301
  er ombrudt. Flettet af Michael.
- **#51 med TDD:** Stederne A, B og C er aftalt. C ligger i `drv_sysio`, så host-testen kun kan vise,
  at løkken bruger funktionen.
  - **A (`4aee8ef`):** Et aktivt link, der ikke er blokeret, giver `APPBOOT_STANDBY_AWAKE`: ingen
    sleep, og søgningen tænder på linket (beslutning 2026-12-04, FR-121).
    `test_StandbyMode_ActiveUnblockedLink_IsDeepSleep` er vendt om til `…_IsAwake`. `app.c` logger
    `[STBY] ingen sleep (link aktivt)`.
  - **B (`c14cd77`):** IDLE læser linkets niveau efter `IdleArm` og venter ikke, hvis linket
    allerede er sluppet. Deep sleep springes også over, når linket er aktivt på pinnen, men endnu
    ikke debounced (INT0 er allerede lav). Var det en glitch, sover søgningen efter noise-guarden.
  - **Beslutning 2026-12-04:** En knap, der holdes ved IDLE-armeringen, vækker ikke. Ellers tænder
    et langt tryk på sluk enheden igen, fordi søgningen starter med "ikke trykket". Knappen skal
    slippes og trykkes igen (CN-flanker), som 1.0's flankeadfærd. Låst fast i
    `test_EnterStandby_Idle_ButtonHeldAtArm_StillWaits`.
  - Host: 48 af 48 grønne. Ikke target-bygget og ikke prøvet på bænken.
- **Bænk (BNK-02):** Tjek, at sluk med knap og derefter link fra forstærkeren under OFF giver
  `[STBY] ingen sleep (link aktivt)` og `#0:01;`, og at et langt tryk på sluk ikke tænder igen.
- **Hooken** blokerede `git branch -d docs/prd-2.0`, selvom claude-setup er pullet med rettelsen
  `a7053f8`. Den installerede kopi under `~/.claude/hooks/` er ikke opdateret. Slet den lokale
  `docs/prd-2.0` i hånden.

### 2026-12-03 (Sessionsafslutning, fuld, `feat/app2-target-build`)

- **Gjort i sessionen:** oprydning (se nedenfor), PRD-rettelserne i PR #50 og firmware-review af
  de 20 kildefiler fra #18 mod main.
- **Review:** 1 🔴, 7 🟡 og 9 🟢.
  - **Rettet (hurtige rettelser, kun host-byg):**
    - `SVCPOWER_STEP_OFF_STATUS` eksporteres fra `svc_power.h` og erstatter `APP_OFF_STEP_STATUS 3u`
    - `gæld: #19` på de fire EEPROM-traces ved boot i `app.c` (PRD §6: ingen kode, tvivl → gæld)
    - §1-markør i `DrvUart1_DrainTx`
    - kommentarer: `drv_time.c` (core timer 75 MHz, wrap ~57 s), `drv_i2c2.h` (`app_ir` binder
      guarden), `svc_power.h` (OFF4 ejer ikke længere IR/INT0)
  - **Afventer verifikation:** target-byg i MPLAB med XC32 4.60 (`app.c`, `drv_*`) og CI for
    host-suiten. Lokalt er der konfigureret og bygget grønt, men ctest blokeres af Defender (HOST-001).
  - **Kræver eftertanke → #51:** deep sleep med aktivt link (🔴), IDLE-armering, race før `wait`,
    DMT i IDLE og PRD §4.1.
  - **Noteret, ikke issue:**
    - navnene i `cfg_version.h` (`binFileName`/`firmwareVersion`) bryder §2. Hænger sammen med #16's
      postbuild
    - navngivning af getters (`IdleWoken`, `StandbyMode`, `RxErrorGetAndClear`)
    - svc_system som ejer af I²C2-init, som bør begrundes i headeren
    - IR-ISR'ens 24,6 ms mod UART-RX-overløb, som bør stå ved markøren (§9.49, bænkpunkt)
    - `drv_eeprom` mapper BUSY/BUS til NACK (D333)
  - **Konventionshuller** (forslag til CONVENTIONS, punkt 8):
    - makronavne, som et byg-værktøj parser
    - armering af kantudløste wake-kilder før sleep, som kan blive en fælles erfaring
    - DMT i lavstrømstilstande
- **Ordbog:** fire nye begreber: budget pr. expander, tastaturets tegnsæt, ulæselig
  spændingssetting og øjebliksbillede. Én slutning fra agenten er rettet mod 1.0-koden.
- **Præcisering:** Svaret på #13.3 i tabellen 2026-12-02 ("Følg 1.0: søg … i 500 ms") er beslutningen
  for 2.0. 1.0 søger kun i 500 ms med DSINT0. Uden DSINT0 tager 1.0 et øjebliksbillede (PRD §4.1).
- **Manuelt, i morgen:** `git branch -D tmp-17-final`, de 7 lokale `backup/*` og mappen
  `D:/mplab/Helios_pr29`.

### 2026-12-03 (PRD-rettelser, PR #50)

- Branch `docs/prd-rettelser-2` fra main, 4 commits, PR #50 åbnet. Hvert punkt er tjekket mod
  1.0-koden eller App2 på main:
  - A (`ed5ddd1`): FR-120, §4.1, FR-108, TST-53, §9.53, NFR-011 og `app_error`
  - B (`485aa43`): FR-830 E21/E22 og FR-881
  - C (`dde9568`): §4.6/FR-203/FR-400, `uart health error` og GUI-002/§4.11
  - D (`702ab91`): §9.55 og FR-1301
- 0x0E og startLvl/maxLvl → FR-303 var allerede rettet i PR #28. De stod tilbage på listen.
- **Fund i 1.0:**
  - Begge baglysfades ligger i ON-sekvensen, ind i ON3 og ud i ON6. Der er ingen fade ved OFF.
  - Uden DSINT0 kalder `initAmp()` `wakeUp()` én gang (`:630`) før sleep. Det er
    øjebliksbilledet.
  - Edge-registeret 0x60 ligger på DAC-modulets expander (`Dac_Control.c:1011`).
- **Til Michael:** §9.55's "Synlig adfærd" sagde, at små bogstaver afvises. Det er rettet til, at
  de nu accepteres, fordi det er sådan, 2.0-reglen og koden virker.

### 2026-12-03 (Oprydning)

- Fjernet: 7 agent-worktrees under `.claude/worktrees/` og deres `worktree-agent-*`-branches, alle
  0 commits uden for main, samt worktree'en `D:/mplab/Helios_pr29` (`ddf5a60`, i main).
- Slettet: de 24 `backup/*`-branches på origin (fra før rebase og squash 2026-12-02, PR #36–#43
  er flettet).
- `tmp-17-final` (`c451c8b`) er kontrolleret. Det er #17 fra før review-rettelserne, og den har
  intet, som main mangler. Den kan slettes.
- `.gitignore`: `/.claude/worktrees/` og `**/build log/` (gemte MPLAB-byglogs).

### 2026-12-03 (#18 skridt 5c: standby efter FR-120)

- Deep sleep efter OFF4 og efter boot-beslutningen SLEEP. INT0 vækker på faldende flanke, og
  opvågningen er et reset. IR-modtagerens CN slås fra før sleep, som 1.0 (`On_Off_Control.c:1140`).
- IDLE, når linket er blokeret af en manuel sluk og stadig er aktivt (FR-120, 1.0 `:1155`). Knappens
  CN og IR vækker. **Besluttet:** INT0 på stigende flanke i IDLE, så det ses, når linket slippes.
  Ellers ville blokeringen stå, til knappen eller IR vækker. Det bygger på en antagelse om
  AND-gatens niveauer, som skal bekræftes på bænken.
- IDLE vækkes af alle interrupts (core timer, TMR2 når baglyset kører). `AppBoot_EnterStandby` går
  derfor i IDLE igen, indtil INT0, knappens CN eller en afkodet IR-frame har sat et flag (NFR-010).
  Framen ligger klar til `app_ir`, så IR 12 tænder direkte.
- UART1 drænes før sleep med `DrvUart1_DrainTx` (bundet 5 ms, PRD §4.1's undtagelse).
- `[STBY]`-linjer viser deep sleep, idle og opvågning til bænken.
- Kendt risiko: Efter et deep-sleep-reset skal knappen stadig være trykket i 20 ms, når søgningen
  starter (beslutningen på #13.3). Et meget kort tryk kan gå tabt. Det afgøres på bænken.
- Host-bygget og vagterne er grønne, og target-bygget gik grønt med `.reset` = `0xBD000200`.
### 2026-12-03 (#18 skridt 5b: kompositionsroden)

- `check_layering` forbyder Drv-kald fra `app.c`, også `DrvX_Init()` (§1, 0.41). Driverkaldene i
  planen fra 5a er derfor flyttet til modulerne, som i D333:
  - `svc_system`: `SvcSystem_InitControlBus` (`DrvI2C2_Init`, MCC-004) og `SvcSystem_SetIrSource`
    (ny `DrvSysio_SetIrSource`, Set = front som 1.0). Commit `3643dda`
  - `app_ir`: `AppIr_Init` starter `drv_ir_rc5` og wirer bus-guarden på I²C2 (markører 0.27 og
    0.26). Ny `AppIr_Tick(ctx)` henter en frame. Guarden på I²C3 følger med `drv_i2c3` (#19).
    Commit `cb86d1f`
- `app.c` (5b-3):
  - `[BOOT]`-linjen skrives i init
  - EEPROM-læsningen (settings → IR-kilde) og `AppBoot_BeginAfterReset` ligger i første tick, som i
    D333, fordi I²C2 kræver interrupts
  - Knappens sluk-debounce ligger i `app.c`, fordi `svc_power.h` kræver, at kalderen debouncer
  - Statuslinjerne sendes ved trinskift: `#0:01;` ved ON7 og `#0:00;` ved OFF3
  - Både SLEEP-beslutningen og STOPPING → STANDBY kalder `BeginAfterIdle` (`gæld: #18`, 5c)
  - AC-fejl giver en `[BOOT]`-linje med udfaldet og ingen tænding. Skærmen hører til #21
- Besluttet: `AppUartcmd` initialiseres først i #19. Deps-tabellen skal være komplet, og stubs ville
  give falske kvitteringer. `cfg/cfg_version.h` er oprettet med 1.0's navne (`binFileName`,
  `firmwareVersion` = "2.0"). Postbuild-delen af #16 venter.
- Target-bygget kan køre fra kommandolinjen med MPLAB's genererede makefiler (`make -f
  nbproject/Makefile-default.mk CONF=default build` med `gnuBins` på PATH). Det gik grønt,
  `.reset` = `0xBD000200`. CI er grøn for 5b-1 og 5b-2.

### 2026-12-03 (#18 skridt 5a: drv_i2c2 og drv_eeprom)

- Skridt 5 er delt i 5a (I²C2 og EEPROM), 5b (`app.c`) og 5c (sleep). Første kompositionsrod
  holder enheden vågen i standby, så tænd/sluk og UART-linjerne kan bænktestes før sleep.
- `drv_i2c2.c` fra D333 med timeout, 9-clock bus-clear (RA2/RA3), bus-guard og recovery.
  Bus-tællere og registerdump (E11/E12, `$I:02;`) venter til #19. `drv_eeprom.c` er 1:1 fra D333.
  Commit `82b7406`.
- **MCC-004 i App2:** MCC har `DRV_I2C`-instanser på I2C1, I2C2 og I2C3, men kun touch (I2C1)
  bruger `DRV_I2C`. Instansen på I2C2 registrerer sin handler i PLIB'ens callback-slot, og den
  læser `transferObj->clientHandle` gennem NULL, når en direkte PLIB-transfer afsluttes. Ny
  `DrvI2C2_Init()` registrerer en tom callback (1.0 gør det samme, `On_Off_Control.c:554`).
  `I2C2_Initialize` rører ikke callbacken, så BusClear er sikker. Samme fælde venter på I2C3 (#19).
- **MPLAB X 6.25:** To filer tilføjet i `configurations.xml` i hånden blev ikke kompileret,
  heller ikke efter genåbning og Clean and Build. Makefilerne blev ikke genereret igen. Først
  remove + add i IDE'en virkede. Filer føjes til projektet i IDE'en. Forslag om at udvide MCC-010
  med det er ikke taget stilling til.
- Target-bygget grønt, 0 warnings i egen kode, `.reset` = `0xBD000200`. MCC-warnings 667 → 701,
  fordi `drv_i2c2.c` inkluderer `definitions.h` (34 pr. fil).

### 2026-12-03 (#18 skridt 2–4: target-drivere)

- `drv_time.c` (`SYS_TIME_Counter64Get`, MCC-006) og `drv_sysio.c` med Helios' pins og 1.0's
  polariteter: ON_OFF_BUTTON og AC_RESET aktiv høj, AC_RESULT/SP_RELAY 1 = LOW-net, LINK_12V,
  ACTIVATE_BOOTLOADER, IO_EXP_INT og touch-reset aktiv lav. BTL-triggeren matcher BTL 1.0's
  `bootloader_common.h`. `SoftwareReset` slutter i `for (;;)`. Commit `90c4b88`.
- `drv_uart1.c` 1:1 fra D333 (`bcdf402`). MCC giver ca. 115031 baud (PBCLK2 75 MHz, BRGH=1,
  U1BRG=162), som 1.0. MCC's `stdio/xc32_monitor.c` sender `printf` til den ubundne `UART1_Write`.
  Egen kode bruger ikke stdio. En vagt som D333's `check_uart_contract.py` kunne håndhæve det.
- IR: PRD'en har valgt sampling i CN-ISR'en (§4.9, §9.20), ikke en timer. Samplene ligger på 1.0's
  tider (1333/889 µs), regnet absolut fra flanken, ikke med D333's re-synk (448/910). En bundet hale
  (≤ 1 ms) venter på hvile, før interrupts slås til igen, så sidste flanke ikke starter en falsk
  afkodning. Højst ca. 24,6 ms uden interrupts. `GetCommand` læser i en kritisk sektion. Begge
  afvigelser fra D333 bevises på bænken (BNK-11). Commit `e19d5aa`.
- Alle tre trin bygget grønt i MPLAB med XC32 4.60, 0 warnings i egen kode og `.reset` = `0xBD000200`.
  Warnings i MCC-koden steg fra 530 til 667, fordi hver ny driver inkluderer `definitions.h`.
- Ikke ordnet: `App2/build log/` er ikke ignoreret, og `configurations.xml` giver en
  CRLF→LF-advarsel ved `git add`.

### 2026-12-02 (Første target-byg af App2, #18 skridt 1)

- Michael har lagt `app/ cfg/ drv/ gui/ svc/` ind i MPLAB-projektet. Det første target-byg er grønt
  med XC32 4.60, og `.reset` = `0xBD000200` (`app_mz.ld`). Commit `83c7b77`.
- Grønt betyder kun, at koden kompilerer. Intet kalder modulerne (`app.c` er MCC's skabelon), så
  `--gc-sections` smider dem væk (map-filen: "Discarded input sections"). Derfor ingen
  `undefined reference` til de 8 drivere uden `.c` (`drv_eeprom`, `drv_i2c2`, `drv_mbexp`, `drv_sysio`,
  `drv_time`, `drv_uart1`, `drv_usbmsd`, `drv_volctl`). Det kommer først med kompositionsroden.
- `-Wall -Wextra` slået til (`29929d4`). Egen kode giver 0 warnings. Alle 530 ligger i MCC-koden under
  `src/config/`, mest i USB-stakken (`-Wunused-parameter`, `-Wold-style-declaration`). Derfor ingen `-Werror`.
- MPLAB X 6.25 gemmer "Additional options" som elementet `<appendMe value="…"/>`, ikke som
  `<property key="appendMe">`. En håndrettelse af property-formen blev fjernet af IDE'en. Sæt den i GUI'en.
- Loaderens meldinger om FPLLRNG og DMTCNT er ikke nye i 2.0. App har de samme `#pragma config`-værdier.

### 2026-12-02 (PR #48 flettet, review-fund på PR #47 rettet)

- **PR #48** (`systemErrorScreen`) er flettet (`df3455b`). Main er merget ind i
  `feat/app2-opfoelgninger`, og DAYLOG-konflikten er løst ved at beholde begge poster.
- **Review-fund på PR #47** (listen i posten nedenfor):
  - **0:** Vandmærket er rykket til GIT-003 (`2f83dd8`).
  - **1 og 2:** Gentjekket skifter verdict. TDD, rødt i CI på `f48fe13` med de 2 forventede fejl
    og grønt på `3459220`:
    - LEFT_MISSING → SETTING_UNREADABLE, når forsyningen kommer, men EEPROM stadig fejler.
    - SETTING_UNREADABLE → WRONG_VOLTAGE, når settingen kan læses, men ikke matcher. Derefter
      læses EEPROM ikke mere.
  - **3:** Selv-resettet ved en stick-VOLTAGE er dokumenteret ved ACTION-linjen i `app_usbcmd.c`.
    To tests fastholder grænsen før og efter første læsbare gentjek. De beskriver eksisterende
    adfærd og var grønne fra start (`4288c20`).
  - **4:** Testen for uprogrammeret felt kører på et LOW-net, så 0xFF-mutationen ikke længere
    overlever. Der er en ny test for ulæselig → korrupt byte på et HIGH-net. Begge er skærpelser og
    var grønne fra start.
  - **5:** `WokeFromDsInt0` er fjernet fra svc, drv og mock (`a4c0d11`).
  - **6:** Formuleringerne er rettet (`2788b21`). "(1.0)" er også fjernet fra FR-120 på PRD-listen.
  - **7:** §9.53 og §4.1 er føjet til PRD-listen.
  - **8 og 9:** Står under Næste skridt, punkt 8.
- Kun host. Lokalt bygger alt, men Defender blokerer ctest (HOST-001), så CI er beviset.
- PR-teksten er rettet før merge (påstanden "som 1.0" ved #13.3 er fjernet), og PR #47 er flettet
  (`87b5a76`).
- **Ucommittet på arbejds-pc'en:** `App2/SW58403.X/nbproject/configurations.xml` og `project.xml`
  har App2's kildefiler lagt ind i MPLAB X-projektet (`app/ cfg/ drv/ gui/ …`). Det er
  forberedelse til target-bygget i #18. Det er ikke committet og ikke gennemgået.
- **Næste session:** Vælg mellem #10 og #16 (host), PRD-branchen (Næste skridt 2) og #18 (target).

### 2026-12-02 (Små opfølgninger, branch `feat/app2-opfoelgninger`)

PR #46 er flettet (`8883f81`), og #14 er lukket i hånden ("Lukker #14" på dansk lukker ikke
automatisk på GitHub; brug "Closes #N" i PR-teksten). Hvert punkt er lavet med TDD, og hvert rødt
trin er bevist i CI før rettelsen. Kun host.

- **#15:** ES9039 reg 83 = 0x01 (1.0 `Dac_Control.c:212`).
- **#13.2:** AC-målingens ventetid har en `CONVENTION-EXCEPTION`-markør for NFR-011, område 2, i
  `svc_system.c` efter præcedensen i `svc_dac.c:514`. Bemærk: CONVENTIONS beskriver kun markøren
  til lag-undtagelser, mens PRD NFR-011 også bruger den til tidsundtagelser. `check_layering`
  ignorerer NFR-markører og validerer dem ikke (rettet efter review, punkt 6).
- **#13.3:** Trin 2 i `app_boot` er fjernet. Der søges efter knap, IR og 12V i 500 ms, også uden
  DSINT0. `SvcSystem_WokeFromDsInt0` bruges ikke længere af beslutningen. De midlertidige tests er
  vendt.
- **Uafhængigt review af PR #47: ingen kritiske fund. Disse rettelser venter (næste session):**
  1. **Beslutning (Michael):** Venstre forsyning mangler, og settingen er ulæselig. Når
     forsyningen kommer, men EEPROM stadig fejler, skifter verdict til `SETTING_UNREADABLE`
     (`wrongAcVoltageScreen`). Testen `test_AcFault_LeftMissingUnreadable_RecheckNeedsReadableSetting`
     skal også tjekke verdict.
  2. **Følge af 1:** Kan settingen læses igen, men matcher den ikke nettet, skifter verdict til
     `WRONG_VOLTAGE`. Derefter holder gentjekket op med at læse EEPROM og opfører sig som den
     almindelige mismatch-skærm.
  3. **Beslutning (Michael):** En stick-VOLTAGE på fejlskærmen for ulæselig setting må give
     selv-reset. Det accepteres og dokumenteres i §9.53 og i `app_usbcmd.c:396`, med en test.
     Efter punkt 2 kan det kun ske, før EEPROM første gang kan læses igen.
  4. **Testhuller:**
     - `test_AcFault_Unreadable_ResetWhenReadableAndUnprogrammed` skal bruge `AC_LOW`. På et
       HIGH-net overlever en mutation, der fjerner 0xFF-grenen.
     - Der mangler en test for "ulæselig → læsbar korrupt byte" på et HIGH-net (reset).
  5. **Getter uden kalder:** Fjern `SvcSystem_WokeFromDsInt0`, `DrvSysio_WokeFromDsInt0` og
     mock-API'et (CONVENTIONS:913-916). Boot-testene mister `SetWokeFromDsInt0(false)`.
  6. **Formuleringer:**
     - "som 1.0" → "efter beslutningen på #13.3" i `app_core.c` og `app_boot.h`/`.c`. 1.0 tager
       kun et øjebliksbillede uden DSINT0.
     - `svc_system.c`-markøren skal nævne, at PRD's NFR-011/område 2 endnu ikke er rettet.
     - Ret "Vagten accepterer begge" ovenfor: `check_layering` ignorerer NFR-markører, den
       validerer dem ikke.
     - `tests/README.md` (boot-rækken, "vækkekilde").
     - Testnavnet `InitSequenceIsD333sWithVolRateSettles`.
  7. **PRD-listen:** tilføj §9.53 (selv-reset, se 3) og §4.1 (:315, legacy-beskrivelsen af
     initAmp).
  8. **Senere (#19):** Gentjekket laver en blokerende EEPROM-læsning hvert 200 ms, mens den fejler.
     Loftet skal dokumenteres, når `drv_eeprom` får timeouts.
  0. **Første commit i næste session:** Ryk vandmærket i `CLAUDE.md` (`## Fælles erfaringer`) fra
     GIT-002 til GIT-003. Michael har godkendt GIT-003 (claude-setup `1364136`, "Closes #N").
  9. **Konventionshuller til CONVENTIONS:** NFR-011-tidsundtagelser i cooperative ticks (format og
     vagt) og periodiske blokerende transaktioner i en fejltilstand.
- **#13.4:** `APPCORE_AC_DEGRADED` er erstattet af fejl-verdicten `APPCORE_AC_SETTING_UNREADABLE`
  (`wrongAcVoltageScreen`, intet relæ, ingen tænding). Gentjekket læser settingen igen og laver
  reset, når den kan læses og matcher eller er uprogrammeret. Med ulæselig setting er venstre
  forsyning alene ikke længere nok til et reset.

### 2026-12-02 (SYSTEM ERROR-skærmen i Legato, branch `feat/app2-gui-system-error`)

Michael har lavet `systemErrorScreen` i MCC 5.7.0 / core 5.9.0. Den erstatter `errorDisplay` (id 8).
- **Widgets:** `titleLabel`, `line1Label`, `line2Label`, `codeTitleLabel`, `codesLabel` og
  `okButton`. OK-knappen er skjult fra start.
- **Tekst:** D333 FR-530's ordret. En slåfejl ("offand", intet punktum) og en tom streng `String`
  blev rettet i Legato før commit.
- **`codesLabel`:** pladsholderen `E01 E23 E45 E67 E89` i Avenir18 dækker alle tegn fra
  `AppHealth_FormatCodes` (GUI-002) og den største mængde, fem koder.
- **Byg:** `gui_stubs.c` er regenereret, og bygget går igen. Den inkluderede den slettede
  `errorDisplay`-header. App2 er target-bygget med XC32 4.60 (clean build) uden
  compiler-advarsler, og `.reset` = `0xBD000200`.
- **Ikke bænkbevist.** `gui_system_error` (visning af koder, OK kun for E31/E41/E42) hører til #21.
- **Til en anden PC:** Makefilerne er ignoreret i git. De skal genereres fra
  `configurations.xml` (`prjMakefilesGenerator.bat -v SW58403.X@default`) eller ved at åbne
  projektet i MPLAB X.

### 2026-12-02 (Budget pr. expander, #14)

Branch `feat/app2-expander-budget`. TDD: rød i CI (`e75190f`, 7 nye fejl af den rigtige grund),
grøn i CI (`98753c1`). Kun host. Lokalt er der kompileret, og vagterne er kørt (HOST-001).

- **Rettelse af #12.1/#14.2:** Audio-sekvensernes fejl rammer ikke U16/U20. Input-relæer, −6 dB og
  output-mute går gennem `svc_input` til `drv_mbexp`, som er U26 på I2C2. Michael valgte, at kun
  volumenskrivningerne tæller mod E21/E22. U26 dækkes af E11–E13.
- **Budgettet:** `svc_volume` prøver nu en fejlet failsafe igen hvert `CFG_HEALTH_EXPANDER_RETRY_MS`
  (500 ms) i stedet for kun én gang. Hver fejlet skrivning tæller for U16 eller U20, højst én gang
  pr. 500 ms. Tællingen nulstilles, når kanalens sidste skrivning i en sekvens (fase 3) lykkes.
  Ved forsøg nr. 10 er kanalen død (`SvcVolume_IsExpanderDead`), tidligst 4,5 s efter første fejl.
  Præcis 4,5 s gælder for U16, når første skrivning fejler. For U20 er det ca. 9 × 502 ms, fordi
  L skrives først. Herefter stopper
  genforsøgene, og kun `Init` rydder. Loftet på én tælling pr. 500 ms holder `T_bus < budget`
  (`_Static_assert` i `app_health.c`), selvom brugeren drejer hurtigt.
- Et ventende genforsøg tæller ikke i `SvcVolume_IsBusy`, fordi `svc_mute` venter på den.
- Koblingen `SvcVolume_IsExpanderDead` → `expanderDeadL/R` sker i kompositionsroden (gæld: #19).
- **Uafhængigt review af PR #46:** Der var ingen kritiske fund. Disse er rettet:
  - A1: tællingen blev nulstillet ved hver OK-skrivning. En expander, der ACK'er fase 1 og NAK'er
    fase 2, ville så aldrig dø, og resultatet var permanent mute uden fejlkode.
  - A3–A5 og O3: testhuller lukket.
  - O1: kommentarer rettet.

  **Beslutning (A2):** Er både U16 og U20 døde, vises kun E21, fordi sekvensen skriver U16 først
  og afbrydes. Det accepteres som kendt begrænsning i FR-830.

### 2026-12-02 (Svar på de åbne spørgsmål)

Michael har besvaret alle 17 spørgsmål fra AFK-dagen. Svarene står også som kommentar på hvert issue.

| # | Spørgsmål | Svar |
|---|---|---|
| #10 | Navnevalidering ved load | Tastaturets tegnsæt er sandheden: valideringen bruger præcis de tegn, tastaturet kan lave (A–Z, 0–9, mellemrum, `. + ! ' # % & / ( ) = ? ~ < > $ ; : , - _ ^`, Å Æ Ø). Valideringen bliver, fordi den fanger korrupt EEPROM (0xFF, afbrudt skrivning), ikke tastaturet. #21 skal sikre, at navnefonten har alle tastaturtegn |
| #11.1 | UART-kommando til Auto Standby | Nej, kun GUI |
| #11.2 | `uart health error` i PRD | Ja |
| #12.1 | Fejlkode for fejlet audio-sekvens | Ingen egen kode. Årsagen vises, ikke følgen. Audio-sekvensernes skrivninger (input-relæer, −6 dB, output-mute) går til U26 på I2C2 og dækkes af E11–E13. De tæller ikke mod E21/E22 (rettet 2026-12-02, se loggen "Budget pr. expander") |
| #12.2 | Failsafe-mute | Slippes automatisk efter næste vellykkede volumentrin (uændret) |
| #13.1 | 12V-debounce | 30 ms (uændret) |
| #13.2 | AC-målingens 800 µs | Navngiven undtagelse fra NFR-011 |
| #13.3 | Opvågning uden DSINT0 | Følg 1.0: søg efter knap, IR og 12V i 500 ms. FR-120 rettes |
| #13.4 | Ulæselig AC-setting | Hverken D333's DEGRADED eller 1.0's HIGH: fejlskærm altid, intet relæ, gentjek med ny EEPROM-læsning |
| #14.1 | `app_error` | Udgår. Ingen temperatur- eller DC/HF-skærm. I²C-fejl vises på SYSTEM ERROR-skærmen som koder, som D333 (#21) |
| #14.2 | Hvad udløser E21/E22 | Budget pr. expander i `svc_volume`, som kun volumenskrivningerne til U16/U20 tæller i (rettet 2026-12-02) |
| #14.3 | `$C:01;` med E41 og E42 | Ja, rå kildeflag som side 0 |
| #15 | reg 83 | 1.0's 0x01, fordi rampen kan høres |
| #15 | edge-reg 0x60, reg 89, kun I2S, reg 58 = 0x01 | Som koden (D333 + reg 58) |
| #16 | Firmwareversionens kilde | Én header (`cfg/cfg_version.h`), som postbuild også læser, som 1.0 |
| #17.1 | Fade (FR-881) | Følg 1.0: ind i ON3, ud i ON6. FR-881 rettes |
| #17.2 | Auto Standby med åben menu | Action-skærmen som D333 (uændret) |

### 2026-12-02 (AFK-dag: 8 issues lukket, 0 åbnet)

- Michael var AFK. Arbejdet blev orkestreret med agenter, op til 3 parallelt i hver sin worktree.
  Hver PR fik et uafhængigt `firmware-review`, og fundene blev rettet før fletning.
  - Michael gav lov til at flette, når CI var grøn, og der ikke var kritiske fund.
  - Hver PR blev flettet med merge-commit og rød→grøn-par squashet.
  - Backup-branches ligger på origin.
- **Lukket:** #10, #11, #12, #13, #15, #16, #17 og #27. #14 er delvist flettet (`app_health`).
- Reviewene fandt kritiske fund i #12, som er rettet:
  - En fejlet −6 dB-skrivning unmutede alligevel.
  - Produktparametre var hardkodet.
- Reviewene fandt også flere stier, hvor enheden kunne spille, selvom den burde være mutet:
  `LockMuted`, en fejlet unmute på digital og en slugt DAC-mute. De er alle rettet og testet.
- Agenterne deler scratchpad-mappe. En agent fik en anden agents `msg.txt` med i et commit. Det blev
  fanget før push, og siden brugte agenterne unikke filnavne.
- **Åbne spørgsmål til Michael.** Alle er implementeret med et standardvalg. Hvert svar er enten et
  "ja" eller en lille rettelse.
  - **#10:** Navne valideres ved load mod fontintervallerne 0x20–0x7E og 0xC5–0xD8, og et ugyldigt
    navn bliver til defaultnavnet. Reglen er udledt af PRD'ens fonttabel.
  - **#11:**
    1. Skal der være en UART-kommando til Auto Standby? Hvis ja: hvilket tegn, hvilke værdier og
       hvilket fejlsvar?
    2. Skal `uart health error` skrives ind i PRD'en?
  - **#12:**
    1. Hvilken fejlkode skal en fejlet audio-sekvens give?
    2. Failsafe-mute slippes i dag automatisk efter næste vellykkede volumentrin. Skal brugeren i
       stedet unmute selv?
  - **#13:**
    1. 12V-blokeringen ophæves efter 30 ms stabilitet. 1.0 brugte ét sample.
    2. AC-målingen blokerer 800 µs. Skal det være en navngiven undtagelse fra NFR-011?
    3. Uden DSINT0 går enheden i sleep efter FR-120. 1.0 søger efter knap/IR, og et fejl-reset
       tænder ikke af sig selv (§9.53).
    4. Ved læsefejl bliver resultatet DEGRADED som i D333. 1.0 brugte HIGH.
  - **#14:**
    1. Skal `app_error` findes i Helios? D333's version handler kun om effekttrinnet.
    2. Hvad skal udløse E21/E22: et budget pr. expander (FR-830) eller `SvcVolume_TakeFault`?
    3. Skal `$C:01;` sætte både E41 og E42?
  - **#15:** Koden følger D333 på fire punkter, hvor D333 og 1.0 er uenige:
    - reg 83 er `0xFF` i D333 og `0x01` i 1.0. Det er mute-rampen, og forskellen kan måske høres.
    - edge-reg 0x60 skrives ikke.
    - reg 89 skrives én gang.
    - init sætter kun I2S.
    Init skriver nu også reg 58 = 0x01. Det gør hverken D333 eller 1.0.
  - **#16:** Hvor kommer firmwareversionen fra i 2.0? I dag gives den via `AppUsbcmd_Init(fwVersion)`.
  - **#17:**
    1. FR-881 siger fade "ved ON og OFF". 1.0 fader ind i ON3 og ud i ON6, og forslaget er at
       følge 1.0.
    2. Auto Standby-udløb med åben menu viser action som i D333. Skal det være sådan?
    3. Auto Standby-labelens "h" findes ikke i avenir48 (GUI-002). Det skal løses i #21.

### 2026-12-01 (#10 rebaset, review-skridt 1–4)

- Hjælpe-branches (`backup/*`, `squash/app2-volume`, `wip/2026-11-30`) var allerede væk, både
  lokalt og på origin.
- **Skridt 1:** `feat/app2-persist` er rebaset på main (`bd982de` → `8851e6e`), og der er
  force-pushet med lease. Den eneste konflikt var den trivielle i `CMakeLists.txt` og
  `tests/README.md`.
- **Skridt 2, én kilde** (rød `d3fdf48`, grøn `f41c0ca`):
  - `cfg_settings.h` afleder inputantal og level match-antal af `cfg_product.h` og balance-,
    level match- og volumendefaults af `cfg_volume.h`.
  - `STARTLVL_MAX`/`MAXLVL_MAX` er fjernet. Load klemmer start til 0–66, max til 20–84 og
    max ≥ start.
  - Max under 20 fra en 1.0-EEPROM bliver nu til 20. Legacy accepterede det.
- **Skridt 3, Auto Standby på 0x0E** (rød `f4e1973`, 6 fejl, alle på adressen; grøn `cf968b7`):
  - 0x0D er nu reserveret og skrives tilbage uændret.
  - En test viser, at en 1 på 0x0D ignoreres.
- **Skridt 4, rollback** (rød `b51fe16`, præcis de 2 nye fejl; grøn `48c83ee`):
  - `WriteDefaults` læser den gamle level match-side før skrivning, og rollback gendanner hele
    0x10–0x1F.
  - `s_page0Raw` sættes altid tilbage til de gamle reserverede bytes efter rollback.
  - Fejler læsningen, skrives intet. Det er testet i den grønne commit.
- CI er grøn på `48c83ee`: 19/19 og rød-beviset holder. Lokalt er bygget og vagterne grønne, mens
  test-`.exe`'erne blokeres af Defender (HOST-001).
- **Timeout-fundet** (OBS fra skridt 5) er lukket. Michael pegede på, at en ændring af timeouten
  selv er en betjening, der nulstiller nedtællingen, så "slukker straks" kan ikke ske fra GUI
  eller IR. Den resterende vej var UART (#11), hvis set-kommandoen ikke regnes som betjening.
  **Beslutning:** `AppStandby_SetTimeoutHours()` kalder selv `NoteActivity()`, så det gælder
  uanset kilde (rød `f8689b9`: præcis den nye test fejlede).
- ⚠️ Ikke rettet endnu: review-skridt 5–7 (se Næste skridt 1). Intet er target-bygget.
- Udskudt: firmware-review og ordbog (let afslutning). Nye begreber: ingen.

### 2026-12-01 (overdragelsen flettet til main, hook rettet)

- `wip/2026-11-30` er merget ind på `docs/overdragelse-til-main` fra main, og den har en PR mod main.
  Den eneste konflikt var vandmærket i `CLAUDE.md`, hvor `HOST-001` fra wip blev valgt. Mains
  afsnit om App2 og linkerscript (`app_mz.ld`, `.reset` = `0xBD000200`) manglede på wip og er
  bevaret.
- `claude-setup` `a7053f8`: `block-dangerous-git.ps1` bruger nu `-cmatch`, så den sikre
  `git branch -d` ikke længere blokeres som `-D`. Testet med 8 tilfælde. Den anden maskine
  henter rettelsen med `pull --ff-only` i `claude-setup`.

### 2026-12-01 (PR #34 flettet)

- Michael har flettet PR #34 (#9, volumen) som merge commit `ff3009d`. #9 er lukket.

### 2026-12-01 (#9 rebaset, review-fund rettet, PR #34)

- `feat/app2-volume` er rebaset på main. Den eneste konflikt var den trivielle i `CMakeLists.txt`
  og `tests/README.md`. Includes havde allerede lagmappe.
- `CFG_VOLUME_FIRST_DIGITAL_INP` er nu `CFG_PRODUCT_FIRST_DIGITAL_INP` (#27). Grænsen 6/7 var
  allerede låst af testene for gain på input 6 og 7.
- **Beslutning, I²C-fejl som hændelse (NFR-005):** `GetStatus()` er den aktuelle tilstand og ryddes
  af en sekvens, der lykkes. `SvcVolume_TakeFault()` er læs og ryd og ryddes kun af læsning og
  `Init`. App sender den videre til `app_health` (FR-830), ligesom D333. Beslutningen står på #9.
  Rød fase i CI (`2976a12`): 53 tests og 1 fejl, præcis på `TakeFault() == true`.
- OBS-fundene er lukket med tests for failsafe-ventetiden ved −1/præcis TIM-09 og for
  `app_volrepeat` hen over tids-wrap.
- Squashet med `cherry-pick -n` (rød ind i grøn) til 4 commits, og træet er bit-identisk med
  `3f41a72`. Branchen er flyttet med `update-ref` med tjek af den gamle værdi. Hookens mønster for
  `branch -D` er ufølsomt for store og små bogstaver, så det rammer også `branch -d`.
  PR #34 er åben, og CI er grøn på `ed74cf5` (63 tests for #9).

### 2026-12-01 (PR #33 flettet)

- PR #33 (#8, IR) er flettet som merge commit `054baa3`, ligesom #32. Før fletningen var den
  CLEAN, og CI var grøn på `9e29fb5`. #8 er lukket.
- `backup/app2-ir-presquash` er ikke slettet endnu, fordi hooken blokerer `git branch -D`.

### 2026-12-01 (#8 skridt 4, squash og PR #33)

- **S1-kontrakten:** `drv_ir_rc5.h` siger nu, at ISR'en skal lægge `(IDLE, !IDLE)` i halvbit 0–1
  (`DRV_IR_RC5_IDLE_LEVEL`, som D333). Kernen tjekker ikke S1's værdi: `(0,1)` afkodes. Begge
  dele er låst af tests.
- **Mock:** D333's API (`Init`, `GetCommand`, `SuspendDecode`) er erklæret og implementeres i #18.
  `mock_drv_ir_rc5` er taget fra D333 1:1, med egen test.
- **Beslutning, FR-707 som legacy:** I ON med slukket display tænder enhver tilladt kode
  displayet og sætter wake-guarden, også 21, ukendte koder og 123 (`IR_control.c:747-767`).
  App2's `known`-filter var en afvigelse fra PRD'en og er fjernet.
- **Beslutning, sentinel:** `AppIr_HasAccepted()` fortæller, om der har været en accept, og 0 er
  et almindeligt tidsstempel.
- **Beslutning, FR-705:** IR-kilden hører ikke til #8. EEPROM ligger i #10, pinden i #18 og
  skærmen i #21. Det står på alle fire issues.
- Røde faser i CI: `00231ba` (FR-707) og `286b67b` (HasAccepted), med præcis de forventede
  fejl. Squashet uden interaktiv rebase (cherry-pick `-n` parvis), og træet er bit-identisk med
  `49e4a7e`. PR #33 er åben, og CI er grøn på `9e29fb5`.

### 2026-12-01 (#8 skridt 3, mutationstests og §9.66)

- Fire tests dræber de fire mutationer fra review-kommentaren på #8: 124 uanset toggle fra ON4,
  124 før wake-guarden, Display-overlayet er ikke eksklusivt, og gain-grænsen på input 6.
- Rød fase bevist i CI på `d3b6435` med mutationerne lagt ind i kilden: præcis de fire tests
  fejlede. Grøn på `bdc4e19`. Kilden er `280d142` plus en kommentar.
- **Beslutning (§9.66):** 124 slukker i ON, også mens wake-guarden står. Legacy tjekkede guarden
  først (`IR_control.c:781-788`) og slugte en 124 med samme toggle efter en vækkende kode. FR-707
  og TST-08 henviser til §9.66.

### 2026-12-01 (PR #32 flettet, #8 skridt 1–2)

- PR #32 (#7) er flettet (`3f57b12`).
- `feat/app2-ir` er rebaset på main. Den eneste konflikt var den trivielle i `CMakeLists.txt` og
  test-README. Branchen er force-pushet med lease (`5cfe517` → `fe3067b`).
- Skridt 1 (`04b3776`): `app_ircmd` bruger `CFG_PRODUCT_INPUT_PHONO`, `_FIRST_DIGITAL_INP` og
  `_INPUT_DSD`. `INPUT_MIN` og `DIRECT10` er blevet i `app_ircmd.h` som IR-semantik, og
  `SELECT_MAX` og `DIRECT10` er bundet til `CFG_PRODUCT_INPUT_COUNT` med `_Static_assert`. De
  fire testfiler inkluderer med lagmappe. CI er grøn.
- Skridt 2: `AppIr_PowerFromSvc()` i `app_ir`. ON afgøres kun af `IsUserControlAllowed()`, og
  RUNNING ON7 giver STARTING_LATE. Den tabeltestes ved at køre den rigtige `svc_power` gennem
  hele cyklussen, et trin pr. række. §9.22 er testet (volumen i ON7 bliver blokeret, 124 slukker,
  volumen i ON8 virker). Den røde fase er bevist i CI på `80a4168` (præcis de 4 nye tests
  fejlede), og den grønne er `280d142`.

### 2026-12-01 (#7 squashet, PR #32 åbnet)

- **OBS-punkterne på #7 er afgjort: behold som D333.** `s_offReason` starter som `BUTTON` uden
  `NONE`, og `GetStep` er tvetydig uden tilstand (D333 har begge dele, PRD §1). Headeren
  præciserer kontrakten: læs `GetState()` før `GetStep()`, og `GetOffReason()` er kun gyldig
  efter et accepteret sluk.
- De røde commits (`a428820`, `a10cd1b`) er squashet ind i deres grønne (`fixup -C`), så der nu er 5 commits oven på
  `256bcc5`. Træet er identisk med træet før squashen. Branchen er force-pushet med lease
  (`7f30fab` → `7112fe3`), og CI er grøn.
- PR #32 er åbnet med "Closes #7". Den nævner, at target-bygget mangler, og den uafklarede
  observation om FR-106c i ON1–ON3.

### 2026-12-01 (#7 svc-power: rebase og review-fund)

- `feat/app2-svc-power` er rebaset på main (konflikten i `App2/CMakeLists.txt` var triviel) og
  force-pushet med lease. Den har nu 6 commits oven på `256bcc5`, og HEAD er `7f30fab`.
  CI er grøn (54 tests i `test_svc_power`).
- Rettet: include med lagmappe i `test_svc_power.c` (§7) og en række i `App2/tests/README.md`.
- **Venstre forsyning (FR-106d), besluttet:** Vagten er aktiv i hele STARTING og RUNNING, også
  ON1–ON3. Legacy poller først fra ON4, fordi `app.c:166-169` springer pollen over, mens
  `wakeUpFlg` er sat, og den ryddes i `initOnSekvens4()` (`On_Off_Control.c:946`). Det er en
  bevidst afvigelse, og den står i PRD §9.7. TODO'en i `svc_power.c` er fjernet. PRD-rettelsen
  ligger på feature-branchen og kommer på main med PR'en for #7.
- **Uafklaret observation:** `PollPowerInputs_12V_ForOff()` (`app.c:168`) ligger bag samme
  `wakeUpFlg`-return. Det er ikke undersøgt, om FR-106c ("under opstart") holder i ON1–ON3 i 1.0.
- `SvcPower_IsUserControlAllowed()` er sand i RUNNING fra ON8 (`SVCPOWER_STEP_USER_CONTROL`), til
  OFF starter. Den er tabeltestet over ON1–ON7, ON8, OFF1–4 og næste ON-sekvens. Rød i CI på
  `a10cd1b` (2 forventede fejl), grøn på `7f30fab`.
- Review-fundet om guarden i `SetPhonoStabilization` var delvist forkert, for den var allerede
  dækket af `PhonoStabilizationIgnoredBeforeOn5`. Den manglende test af at trække phono tilbage i
  ON5 er tilføjet.

### 2026-12-01 (cfg_product, PR #31 flettet)

- `App2/src/cfg/cfg_product.h` er kun data: antal input 11, phono 6, første digitale 7, DSD 7,
  `"Helios"` og `"584"`. Med `_Static_assert` på reglerne mellem tallene. `test_cfg_product` oversætter
  headeren på host. CI 9/9 grøn. PR #31 er flettet som `256bcc5` med "Refs #27", og issue'et er
  stadig åbent (se Næste skridt).
- Issue #27 sagde 10 input. Det rigtige tal er **11** (FR-200, 1.0 `screen_Action.c:483`,
  `CFG_SETTINGS_INPUT_COUNT` på persist). Issue-teksten er rettet, og branch-basen er rettet til `main`.
- Omfanget blev holdt smalt (Michaels valg): ingen produktblok, spændingsvariant eller PCM-/level-match-
  grænser fra D333-skabelonen.

### 2026-12-01 (PR #30 flettet, ON7/ON8-ejerskab)

- PR #30 er flettet til main som merge-commit (`b50aab0`), og #5 er lukket. Branchen er ikke
  slettet. Target-beviset er fortsat fra `5bee8d0`, og der er ingen hardwaretest endnu.
- Beslutning om ON7/ON8 (reviewet på #7): `svc_power` ejer begrebet "brugeren må styre" med et
  predikat, der er sandt fra ON8. App-laget har én mappefunktion til IR-konteksten (STARTING_LATE
  = ON4–ON7, ON = ON8 og frem). RUNNING forbliver ON7, så FR-107 og §4.14 er uberørt. Beslutningen
  er skrevet som kommentar på #7 og #8.
- D333 `origin/main` står stadig på `fe1787d`. Der er ingen nye fælles erfaringer efter vandmærket.

### 2026-12-01 (PR #29 flettet, PR #30 åbnet)

- PR #29 er flettet til main som merge-commit (`e1fc1c1`), og #6 er lukket. Michael valgte at
  flette uden endnu en gennemlæsning. Grundlaget var reviewet fra 2026-11-30 med alle fund rettet
  og grøn CI.
- Tjekket mod D333 `origin/main` @ `fe1787d` (som ikke har flyttet sig): Unity er bit-identisk.
  `CONVENTIONS.md` afviger kun i §0 (Helios-noter), §1-undtagelsen for `svc_settings` og §7-noten
  om host-stien.
- MCC-009 er tjekket mod `feat/app2-skeleton`, og alle punkter er opfyldt: `app_mz.ld` er identisk
  med `v1.0` og aktiv, `p32MZ2064DAR176.ld` er udelukket (`ex="true"`), `_RESET_ADDR = 0xBD000200`,
  og RAM-reservationen er på plads. Vandmærket er flyttet til MCC-009 (`06c3eea`).
- main er flettet ind i `feat/app2-skeleton` uden konflikt (skeleton byggede på host-infra).
  Vagter, selvtests og host-byg er grønne lokalt. PR #30 er åbnet, og CI er grøn.
- OBS: CI advarer om, at `actions/checkout@v4` kører på Node.js 20, som er udfaset. Det er ikke
  akut, men kan løftes til v5 på et tidspunkt.

### 2026-12-01 (PR #29 for host-infra)

- PR #29 er åbnet for `feat/app2-host-infra` mod main og lukker #6. Main har kun PRD-commits fra
  PR #28 ud over branchen, og en prøvefletning giver ingen konflikt.
- Windows-kørsel i worktree `D:\mplab\Helios_pr29` på arbejds-pc'en: Konfiguration og byg er
  grønne, og 7/8 ctest-mål består. `test_smoke.exe` nægtes start af Defender ASR-reglen
  `01443614-CD74-433A-B99E-2ECDC07BFC25` (hændelse 1121 i Windows Defender/Operational), også når
  Michael kører den selv. Den tidligere antagelse om, at det var Claude Codes sandbox, var forkert.
- D333 har haft det samme problem siden september og har brugt CI som bevis. Hjemme-pc'en har
  ikke reglen. **Michaels valg:** CI er også beviset for Helios' host-tests. Det står nu i CLAUDE.md
  under Byg.

### 2026-12-01 (#6 review-fund rettet)

- PR #28 var flettet, da sessionen startede. Byg-resterne i `App2/` på `wip/2026-11-30` er slettet.
- **`feat/app2-host-infra`, `c1938f1`..`ddf5a60`, CI grøn.** Opsummeringen står som kommentar på #6.
  - Rød-beviset dømmes nu i `run_tests.ps1 -ProveRed`: netop `test_Smoke_ForcedRedFails:FAIL` skal
    stå i loggen. Det er set i CI-loggen. ctest kører med `--no-tests=error`.
  - Lagvagten fanger flade includes og drv→Cfg. Markørvagten læser `//`. UTF-8-vagten dækker
    scripts, docs og `CMakeLists.txt` (Michaels valg).
  - **§7 håndhæves på host (Michaels valg):** Host-include-stien er smal som på target (`src`,
    `tests`, `mocks`), og vagten flager bare kryds-lags-includes. En selvtest i `18c7cbe` holdt
    fejlagtigt en bar include nedad for grøn. Det er rettet i `e5bee95`.
  - CONVENTIONS har fået §7-noten og §1-undtagelsen for `svc_settings` (beslutningen på #10).
- Alle seks `feat/app2-*`-branches er grønne mod de nye vagter (kørt lokalt mod `origin`). De fem
  testfiler med bare includes står under Næste skridt 3.

### 2026-12-01 (PRD-rettelser, PR #28)

- **PRD-rettelserne efter review-beslutningerne** står på `docs/prd-review-rettelser` (`8f2a3a1`),
  og PR #28 er åbnet mod main:
  - Auto Standby ligger på 0x0E, og 0x0D er reserveret.
  - Volumengrænserne er ens i FR-303 og §9.41.
  - `$E` har fået kvittering og resultatlinjer.
  - Nye punkter: §9.64 (`uart eeprom error`) og §9.65 (resync på `$`).
  - §9.60 siger nu, at `app_mz.ld` ikke er genereret (MCC-009).
- **`$E`-kvitteringen:** [D333] svarer `#E:<status>;`, mens Helios altid svarer `#E:00;`, og kun
  resultatlinjen skiller fejl fra succes. Michael har valgt at beholde `#E:00;`, og forskellen er
  noteret i §9.50.
- **Kode, der skal følge PRD'en** (rettes med review-fundene):
  - `app_uartcmd.c` skal have sine TODO'er erstattet af henvisninger til §9.64 og §4.12.
  - Filhovedet i `app_uartcmd.c` skal sige, at `$E` kvitterer efter sletningen.
  - `app_testcmd.h:7` skal ikke længere love `read error` ved en manglende `$`.
- **`App2/` på `wip/2026-11-30`** er kun byg-rester fra `feat/app2-skeleton` (build, dist,
  `.generated_files` og `tests/build`), og mappen er ikke tracket. Den kan slettes.

### 2026-12-01 (#5 afsluttet)

- **Frisk klon:** `feat/app2-skeleton` @ `5bee8d0`. App2 og `App/` bygger begge rent med XC32 4.60,
  bekræftet af Michael. I map-filen står `.reset` på `0xbd000200`. Beviset står som kommentar på #5,
  og alle kriterier er krydset af. Issuet står åbent til fletning.
- **Diff af `config/` mod 1.0 (15 filer):** Ingen håndrettelser i App2. 1.0's håndrettelser er væk
  som forventet, og hver af dem har en plads i PRD'en: gating i `tasks.c` i Application Layer
  (NFR-015), `APP_TriggerBootloader` i #22, `ActionTouch_*` og touch-genopretningen i #21.
- **Fund:** 1.0 havde `DRV_TOUCH_POST_RESET_DELAY_MS 300` som håndrettelse, og optionen var ikke sat i
  MCC, så App2 fik 10 ms. Værdien er nu sat i MCC (`PostResetDelay = 300`) som i D333, og diffen er
  gennemgået (`5bee8d0`).
- **Linjeskift:** Et MPLAB-byg skriver `configurations.xml` med CRLF, så filen ser ændret ud i
  `git status`, men indholdet er uændret (GIT-001).

### 2026-12-01 (review-beslutninger)

- **§1 (#10):** CONVENTIONS §1 får en navngiven undtagelse. Persistens-servicen må lægge en
  indlæst eller defaultet model i cfg (`LoadModel`/`SetLoaded`) og intet andet. D333 gør det
  samme (`svc_settings.c:130`, `:337`). Koden ændres ikke.
- **Volumengrænser (#9):** Én kilde i `cfg_volume.h`. Ved indlæsning: start 0–66, max 20–84 og
  max ≥ start. Afviger fra 1.0 kun ved en korrupt max under 20.
- **Auto Standby (#10):** Flyttes fra 0x0D til 0x0E. 1.0's kommentar `eeProm_Functions.c:503`
  peger på spændingen på 0x0D. 0x0E skrives i v1.0 kun som 0 af defaults og læses aldrig.
- **IR-kilde (#11):** Den interne model er EEPROM's og pinnens kodning (1 = front). Kun
  `app_uartcmd` oversætter `$5`'s 00 = front og 01 = bag (§9.48).
- **UART-tekster (#11):** `$E`'s resultatlinjer (D333) og `uart eeprom error` skrives ind i PRD §9.
- **Resync (#11):** `$` genstarter rammen som i D333. Bytes uden for en ramme kasseres tavst. Det
  bliver et nyt §9-punkt. `$`-tjekket i `app_testcmd.c:115` er dødt.
- **cfg_product:** Nyt AFK-issue #27, branch `feat/app2-cfg-product` ud fra host-infra.
- **Skelettet target-bygger (#5)** med XC32 4.60, bekræftet af Michael. Det krævede to ting:
  - 141 Legato-callbacks som stubs i `App2/src/gui/gui_stubs.c`, genereret af
    `App2/tools/gen_gui_stubs.py`, der er en port fra D333 (`8a945c5`).
  - `app_mz.ld` kopieret fra 1.0 (`0514c4b`). MCC havde kun lagt den generiske
    `p32MZ2064DAR176.ld` med reset på `0xBFC00000`, så BTL 1.0 ikke kunne starte appen, selvom
    bygget var grønt. Map-filen er tjekket: `.reset` ligger på `0xBD000200`, og intet ligger i
    `0xBFC0xxxx`.
  - `CLAUDE.md` har nu App2's MCC-version, stub-reglen og app_mz.ld-reglen.
- **Fælles erfaring:** MCC-009 er skrevet i `claude-setup` (`82484ab`), og vandmærket er flyttet.

### 2026-11-30 (AFK-kørsel K1–K8)

- **Metode:** Hver klump er kørt af en subagent med frisk kontekst, og sessionen har kun
  styret. Det holder hovedkonteksten lille. Klumperne kørte én ad gangen. K7 kørte i sit eget
  worktree, fordi Michael samtidig arbejdede i MCC i hovedmappen.
- **K1:** 22 issues (#5–#26) med labels `AFK` og `HITL`.
- **K2–K7:** Én branch pr. issue ud fra `feat/app2-host-infra`. Rød-fasen er bevist i CI på
  asserts, undtagen i #8, hvor den kun var link-fejl. Hver branch er squashet til én commit med
  test og implementering (CONVENTIONS §11), undtagen #7. Uafklarede punkter står i
  TODO'er i koden.
- **Skelet (#5):** Michael genererede `App2/SW58403.X` med MCC. Det er committet som `acb04cf`.
  Under arbejdet stemplede MCC 1.0's tilstand i `App/` med core 5.9.0. Det er rullet tilbage
  (`git restore`), så 1.0 er fortsat pinnet til 5.8.4.
- **Review (K8, firmware-review):**
  - Tre KRITISK: produktparametre i App-laget (#8 og #11) og svc_settings, der skriver til cfg (#10).
  - Vigtigste ADVARSLER:
    - CI-rød-beviset og `--no-tests=error` (#6).
    - Huller i lagvagten (#6).
    - Fire mutationer overlever i IR (#8).
    - ZERO rydder I²C-fejl-latchen (#9).
    - Rollback-huller (#10).
    - RX-overløb (#11).
  - Detaljerne står i kommentarer på #6–#11.
- **Hullet i CONVENTIONS:** Den siger ikke, hvem der ejer en mapping mellem to modulers tilstandsrum. Et eksempel er svc_power's RUNNING fra ON7 mod IR's POWER_ON fra ON8 (§9.22).
- Lokal hjælpe-branch `worktree-agent-a2000b427cd3558c2` kan slettes. Hook'en blokerer `branch -D`
  fra Claude.

### 2026-11-30 (PRD 1.0)

- PRD'en er krydstjekket med et script (alle FR-, NFR-, TIM-, TST- og BNK-ID'er og alle
  §-henvisninger): Ingen §-henvisning peger forkert, og §9.1–9.63 er uden huller.
- Rettet (`949133b`): Version 1.0 i hovedet, [D333]-referencen med hash i stedet for en
  maskinsti, §11.6 og §11.7 markeret afgjort, `[D333]` foran FR-515, og TST/BNK i nummerlisten.

### 2026-11-30 (§2 og §11)

- **§2:** `IO_EXP_INT` drives af U26's INT, som kun er slået til for P1_2 (DAC-interruptet).
  `SN_CHANGE` RB5 udgår, `WAKE_UP` RH14 er samme net som INT0, og `BSP_MAXTOUCH_CHG` RE1 er ikke
  forbundet.
- **§11.2:** App-`.bin` og BTL-`.hex` fra release-mappen er byte for byte identiske med lokale byg.
- **§11.4:** 1 dB pr. relæ-trin. Bit-til-relæ-mappingen er stadig ikke dokumenteret.
- **§11.3:** To fejl fra marken. Unmute ved digitalt inputskift under mute er §9.13, nu bekræftet.
  Forbeholdet om D333's `SvcDac_SelectInput` er afgjort: Unmuten fjernes, fordi D333's user-mute
  er udgangsrelæet og Helios' ikke er. En forkert Fs til næste inputskift er det nye §9.63 med
  BNK-19. To mulige årsager er udledt af koden: INT hænger lav, eller et Fs-skift giver ingen
  INT. TIM-80 og §9.62 dækker begge. Et UART-orakel for Fs findes ikke endnu.
- Release-mappen `FW58403_Ver_1.0_Release 25032026/` ligger untracked i repoets rod.

### 2026-11-30 (§9.23, D333 tjekket)

- **Fund:** 1.0 viser intet remote view ved et IR-inputvalg. `keyAccept` genstarter T_DIM og
  T_ACTIONVIEW (`IR_control.c:513-541`), og `irInputChangeFlg` skriver kun det samme navn igen.
  §9.23's tekst om remote view var forkert og er fjernet.
- I [D333] gør et gyldigt IR-genvalg intet: `AppAudioCtrl_SetInput` returnerer ved `from == inp`
  uden `s_dirty` (`fe1787d`). IR tæller ikke som aktivitet i D333, så FR-707's genstart af
  timerne skal bygges til Helios, fx på `AppIr_GetLastAcceptMs()`.
- **Beslutning:** Enhver gyldig frame genstarter T_DIM og T_ACTIONVIEW, uanset handlerens
  udfald. Det står i FR-707 og §9.23.

### 2026-11-30 (FR-403)

- 1.0 læser kun DAC-modulets expander ved `IO_EXP_INT` (`checkStatus()`). Pollen på 200 ms i
  `screen_Action.c:1363` er AK4118 til S/PDIF-Fs (FR-406), ikke expanderen.
- D333 (#165, bænkbekræftet) bruger to veje: en hændelsespoll hver 50 ms med stop 400 ms efter
  sidste INT (TIM-10 og TIM-13), og et hjerteslag med én enkelt læsning hver 1000 ms
  (`APP_AMPSTATUS_SAFETY_MS`, intet TIM-nummer).
- **Beslutning:** Det samme bruges i Helios. TIM-10 og TIM-13 har D333's numre, og hjerteslaget
  får TIM-80 i en ny blok, "I/O-status 80–84". E13 henviser nu til TIM-80.

### 2026-11-30 (§9.23)

- **Fund:** §9.23's legacy-tekst var forkert. Et genvalg via IR giver intet mute-hold, for
  `setInput()` returnerer ved `curInp == oldInp` (`MB_IOexp_U26_Control.c:458`). Touch kan ikke
  vælge igen, fordi knappen er disabled (`screen_Action.c:616`). Kun UART `$2` giver et lydudfald
  (mute og 50 ms, `uart_control.c:353-357`).
- D333's `AppAudioCtrl_SetInput` ignorerer et genvalg (tjekket mod `origin/main` i
  `D:/mplab/D333_Git`).
- **Beslutning:** Der gælder én regel for alle kilder, som D333. §9.23 er omskrevet, FR-207 har
  fået reglen, og §9.47 henviser til afgørelsen.

### 2026-11-27 (§8 status)

- De fire "Tjekkes"-rækker er udfyldt fra D333's `origin/main` (`fe1787d`), issues og DAYLOG: GUI
  (#45, #51), pickup og AV (#421, #424 og #172, bænk 2026-11-03), persistens (#55, bænk 2026-07-01,
  rollback #403/#411 kun host-testet) og BTL-vagten (ctest, negativt tjekket).
- Ny række: `drv_ddr` og `check_ddr_contract.py` (USBH-010, D333 #249/PR #262, bænkbevist).
- **Fund:** Hvis bootloaderens header mangler, springer D333's `check_btl_contract.py` over med exit 0.
  I Helios ligger BTL i samme repo, så vagten skal pege på `BTL/src` og fejle (beslutning).
- Linjen, der forklarede "Tjekkes", er fjernet fra §8.

### 2026-11-27 (§3.1)

- §3.1 er bygget på modulerne i D333's `SW_U3_REBUILD/firmware/src` på `origin/main` (`fe1787d`).
  D333's egen §3.1-tabel er bagud for koden (beslutning). Der er tilføjet NFR-001–005.
- **§11.5 afgjort:** `drv_mbexp` (0x23, U26) og `drv_dacexp` (0x20, D333's `drv_u26`).
- D333's `svc_ampstatus` bliver til `svc_iostatus` uden effekttrinnets fejlbit. INT-poll, hjerteslaget
  (E13) og DAC-status bevares (beslutning).
- `app_fan`, `svc_fan`, `drv_u13` og `drv_u21` udgår. `drv_adc` til RE4 er nyt (FR-1304).
- **Fund:** USB kører i RUNNING i 2.0 (FR-1300), mens framebufferen ligger i DDR. Derfor er
  `drv_ddr` (USBH-010) med. PRD'en havde ikke nævnt USBH-010 før.

### 2026-11-27 (§2)

- §2 er udfyldt fra `App/SW58403.X`'s MCC-tilstand og `App/src/config/default`. Indholdet er
  display og PWM (OC9/TMR2, 10 kHz), I²C1–3 med hastigheder og adresser, UART1, USB, interrupts
  og ubrugte pins.
- **Fund:** `USB_VBUS_ANA` (RE4) er digital i 1.0, og der er ingen ADC i projektet. FR-1304
  kræver ADCHS i MCC og RE4 analog. Det står i §2.
- CPU'en kører 150 MHz og PBCLK2–5 75 MHz.

### 2026-11-27 (§8)

- `_Udfyldes_`-noterne i §4 og §10 er fjernet. Noterne i §2 og §3.1 er bevaret, fordi afsnittene
  stadig er tomme.
- §8 har fået rækker for GUI, pickup/AV, persistens, UART, servicestick og bootloader-kontrakten.
  Status er hentet fra D333's PRD på `origin/main` (`fe1787d`).
- "Tjekkes": GUI som helhed, pickup/AV, persistens og `check_btl_contract.py`. D333's PRD nævner
  ingen bevis for dem. De skal slås op i D333's issues.

### 2026-11-27 (§11.6)

- **Svar fra Michael:** U26 er en PCAL6524, P1_1 er `DAC_REGI`, og P1_2 er
  `!DAC_MUTE/LOCK/MQA_INT`. Green bias følger 1.0. Høj-Z på U16 og U20 giver fuld output, som i
  D333. Expanderne mister forsyningen i standby, og EEPROM'en har forsyning, så længe MCU'en har.
  EEPROM'en er en 24LC04B. VBUS er altid tændt og kan ikke slukkes. Den går gennem en
  MICROSMD050F, og den halve VBUS-spænding måles efter PTC'en på `USB_VBUS_ANA` (RE4).
- **Nyt fund, §9.62:** DAC-modulets expander er også en PCAL6524 (registerkortet i D333's
  `drv_u26.c` passer, og Michael bekræfter). 1.0 og D333 udelader AI-bitten ved multi-byte. Det
  rettes i 2.0 og bænkbevises med en dump af 0x00 med og uden 0x80. Det foreslås tilbage til D333.
- **VBUS-overvågning (Michael):** Kun en UART-hændelse, ingen visning. Det er skrevet som FR-1304,
  og BNK-18 er tilføjet (relæ-last fra Arduinoen udløser PTC'en). Tærsklen fastlægges på bænken.
- **§11.7 (Michael):** RA5 er en knap bag et hul i bagpladen ved USB-stikket (papirclips), som i
  D333. Brugeren kan nå den, så §10.7's forudsætning holdt ikke. Michael har valgt at bevare
  reset uden mute som i D333, fordi det kræver en bevidst handling.
- **Pull-up (Michael):** Knappen har ingen ekstern pull-up, så den interne skal sættes i MCC. App og
  BTL 1.0 gør det (`CNPUASET = 0x20U`). Det står i kontrakttabellen i §4.13. §11.6 og §11.7 er
  dermed lukket.
- Rettet i §4.6, FR-403, FR-410, §4.10, §4.11, §4.14 og §9.32/§9.52.

### 2026-11-27 (§7)

- **Numre (Michael):** Som TIM i §5. D333's TST-numre bruges kun ved samme rolle, og Helios-specifikke
  numre ligger fra TST-50. TST-05 (effekttrinnets bit) og TST-09 (blæser) udgår.
- **Host-tests:** TST-01–04, 06–08 og 10 har D333's roller, og TST-50–58 er Helios-specifikke.
- **Bænktests:** BNK-01–17 med stimulus og orakel, samlet fra de bænkkrav, der står i PRD'en, plus
  D333's target-liste. HIL-001…006 er fælles regler.
- **Skøn, der ikke er besluttet:** Grupperingen af TST-50–58 (fx samler TST-58 fem GUI-emner).
  BNK-17 (EEPROM-endurance) er ny hos Helios og kommer kun fra D333's liste. BNK-06 siger ikke,
  hvordan E11/E12 og E23/E24 fremkaldes. Det fastlægges i testplanen.
- Den tomme tabeloverskrift i §5 (fra `942f914`) er fjernet.

### 2026-11-27 (§6)

- **Status og lag:** Statuskoder, lagansvar og NFR-030 er taget 1:1 fra [D333] §6.
- **Fejlkilder:** En samletabel over det, der allerede er besluttet: FR-830's koder, FR-108, EEPROM
  (§9.43), touch (§9.29), UART-RX (§9.46) og servicesticken (§9.57). Tabellen indfører ingen nye krav.
- **`$C` (Michael):** [D333]'s `$C` svarer med effekttrinnets fejlbyte (`app_uartcmd.c:207`, læst på
  `origin/main` `fe1787d`). Den byte findes ikke i Helios. Afgjort: en bitmaske i to sider, hvor
  `$C:00;` giver E11–E31 og `$C:01;` giver E41/E42. Bitmasken viser de rå latch-flag, før
  undertrykkelse og kvittering. FR-1200-tabellen og §9.50 er rettet.

### 2026-11-27 (§1 og §5)

- **§1:** Produktet og begrundelsen for ombygningen står nu i §1. Begrundelsen bygger kun på fund,
  der allerede står i PRD'en (§3.2, §5, §9.59, MCC-001). Phono- og DAC-modulet er begge valgfri
  (Michael).
- **Mappenavn afgjort:** `App2/` ved siden af `App/` (§1, §11.1 markeret afgjort).
- **§5:** Alle TIM-numre er tildelt. D333's nummer bruges kun ved samme rolle (TIM-04, 08, 09,
  15–20, 22–25), med Helios' værdi. Helios-specifikke numre ligger fra TIM-50 i blokke pr. område
  (power 50–59, GUI 60–64, IR 65–69, input 70–74, DAC 75–79), så de ikke kolliderer med nye
  D333-numre. Helios' ON-trin får ikke D333's TIM-01–05, fordi trinene gør noget andet. Rækken
  med IR-poll-vinduet er fjernet (§9.25). FR-850 peger nu på TIM-19.

### 2026-11-27 (§4.13)

Bootloader-kontrakten er læst i `On_Off_Control.c`, `ac_check.c`, `app.c`, `user.h`, `app_mz.ld` og
`postbuild.cmd` på `v1.0` og i `BTL/src`. [D333] FR-1100, `app_core.c`, `drv_sysio.c`,
`check_btl_contract.py` og `postbuild.cmd` er læst på `origin/main` (`fe1787d`, intet nyt siden).
BTL-001–017 er læst.

- **Bindingerne fra #1 holder** og står nu som tabel i §4.13.
- **Fund 1:** Der er ingen debounce, og et tryk kan gå tabt (ISR-skrivning til `appData.state`, 26
  andre skrivere). **Placeret: §9.59** (som [D333] FR-1100, 20 ms TIM-22, også i boot-stien).
- **Fund 2:** Der resettes uden ordnet OFF. **Placeret: §10.7** (som 1.0 og [D333], forudsat at RA5
  kun nås af en tekniker, §11.7).
- **Fund 3:** `app_mz.ld:124-125` reserverer de øverste 16 B og ikke triggeren. **Placeret: §9.60**
  (som [D333]: `.persist` på `0x80000000` deler adresse med triggeren, og magic ≠ mønster).
  **Rettelse:** Linkerscriptet rettes *ikke*. Det er genereret og identisk med [D333]'s. "Rettes" i
  #1 var forkert.
- **Fund 4:** Postbuild har ingen vagt og laver ingen samlet hex. **Placeret: §9.61** (som [D333],
  frossen BTL 1.0-hex).
- **Nyt krav, ikke fra [D333]:** Postbuild afviser en `firmwareVersion`, der ikke er `<maj>.<min>`
  (FR-1101), for BTL 1.0 overser filen tavst.
- **Til #2:** BTL-010, 011, 014 og 015 og den manglende nedgraderingsspærre.

### 2026-11-27 (område 9, læst)

Servicesticken er læst i `app_usb_cmd.c` (uændret siden `v1.0`), `tasks.c:93-104`,
`On_Off_Control.c` og `ac_check.c`. [D333] PRD §4.14 (FR-1300–1303) og §9.38 er læst på `origin/main`
(`fe1787d`), og SVC-001–009 er læst.

- **Filerne:** `/mnt/myDrive1/584_CMD.TXT` læses, og `584_ACK.RTF` skrives (`app_usb_cmd.c:40-41`).
- **Kommandoer:** `VOLTAGE` eller `VOLT` med `HIGH`, `LOW`, `1` eller `0` (værdien er
  case-insensitiv), `FW` (no-op) og `BOOT` (16-bit tæller fra 0x84). `SN:` er udkommenteret, selv om
  headeren nævner den.
- **Fund til placering:**
  1. **Vinduet:** USB kører kun ved `!powerOnFlg`, men i standby sover CPU'en. Reelt er det boot-stien
     (højst ca. 0,5 s), AC-check til ON4 (ca. 2,5 s) og mismatch-skærmen. **Placeret: §9.52** (som
     [D333]: RUNNING og AC-fault, et mount under opstart venter). VBUS i ON står i §11.6.
  2. `APP_SystemReset()` efter et VOLTAGE-skift (`:425`) kan ramme ON1–ON3 uden ordnet OFF. [D333]
     resetter ikke (`ACTION: Power-cycle required`). **Placeret: §9.53** (som [D333], intet reset,
     heller ikke på mismatch-skærmen).
  3. Der gemmes før kvitteringen, og kvitteringen viser den parsede værdi, også når gemningen
     fejler (`:348-350`). En skrivefejl annullerer kun resettet (SVC-002, SVC-004). **Placeret:
     §9.54** (som [D333]. Volantes "bevis først" er fravalgt).
  4. **Parseren:** Nøglerne skelner mellem store og små bogstaver, ukendte linjer ignoreres tavst, den
     sidste VOLTAGE vinder, og der læses højst 9 linjer og 511 B. Desuden findes aliaset `VOLT` og
     `1`/`0` (SVC-008). [D333] FR-1301. **Placeret: §9.55** (ren [D333], `VOLT` og `1`/`0`
     udgår).
  5. **Kvitteringen** har titlen `THE GRYPHON HELIOS`, `FIRMWARE VERSION:`, `VOLTAGE SETTING:` og
     `BOOT COUNTER:`, men ingen STATUS, ERROR, ACTION eller BOOTLOADER (SVC-007). **Placeret:
     §9.56** ([D333]'s ramme, 1.0's titel og etiketter, ingen BOOTLOADER-linje).
  6. **Den gamle kvittering** truncates og slettes ikke, før kommandofilen læses. [D333] #417.
  7. **Læsefejl:** `(size_t)-1` i en `uint32_t` tolkes som data, så den gamle buffer parses
     (`:295-296`). En tom fil giver ingen kvittering, og ACK-handlet tjekkes ikke (`:396`).
     **Fund 6 og 7 placeret samlet: §9.57** (som [D333], #417 er hermed afgjort for Helios).
  8. **SN** er udkommenteret, og kvitteringen har intet SN.
  9. [D333]'s `ERROR` og `ERROR=CLEAR`: Helios har ingen gemt fejlstatus (§9.17).
     **Fund 8 og 9 placeret samlet: §9.58** (begge udgår. SN valgt af Michael, ERROR følger af, at
     der ingen gemt fejlbyte er).
  10. **Ingen synlig respons** ved fejl eller succes. [D333] har kun loggen (#253) (SVC-005).
      **Placeret: §10.6** (bevares, kun log som [D333]).
- **Alle 10 fund er placeret.**
- **§4.14 er skrevet** med legacy og FR-1300–1303. **Område 9 er gennemgået.**
- **Rettet bagefter:** §9.3 er bragt i overensstemmelse med §9.51, og SVC-009 er rettet i
  `claude-setup` (`d9495a4`).
- **Rettet:** §9.2 sagde "USB kun i standby". Den henviser nu til §9.52.
- **Bemærket fra område 8:** §9.3 ("altid aktiv", fejlramme) modsagde §9.51 (bytes uden for
  vinduet kasseres). **Rettet:** §9.3 dækker nu kun RX-tømning, og §9.51 gælder.

### 2026-11-27 (område 8, læst)

UART-testinterfacet er læst i `uart_control.c` (uændret siden `v1.0`), `app.c` og
`On_Off_Control.c`, og [D333] PRD §4.12, §9.9, §9.29, §9.35 og §9.45 er læst på `origin/main`
(`fe1787d`):

- **Linjen:** UART1 kører 115200 8N1 (BRG 162 med BRGH og PBCLK2 75 MHz,
  `plib_uart1.c:94-100`, `plib_uart1.h:64`). RX polles uden ringbuffer, og stdio går til UART1.
  TX venter på UTXBF uden timeout (`plib_uart1.c:225`).
- **Hvor kommandoer læses:** På actionScreen og simpleView efter opstart (`app.c:192`, `:214`) og
  i `APP_STATE_IDLE` uden opstartstjek (`app.c:280`). `APP_STATE_IDLE` er hovedmenuen og
  init-tilstanden. Om den også gælder i standby, er ikke afklaret. RX tømmes i ON5
  (`On_Off_Control.c:975`).
- **Rammen `$c:vv;`** (`uart_control.c:313`): Der ventes 10 ms blokerende, og så læses alt i
  FIFO'en. Kun position 0, 2 og 5 tjekkes. Værdien læses med `sscanf("%2hhu")`, så `$1:0X;` giver
  værdien 0 og udføres. Står der flere rammer i FIFO'en, udføres kun den første.
  Kvitteringen er `#c:vv;\r\n`.
- **Kommandoer:**
  - `1` volumen: over maxLvl ignoreres, og kvitteringen viser curLvl.
  - `2` input: `≤ maxInp` accepteres, også 0. Mute og relæ skiftes med 50 ms blokerende ventetid,
    og der gemmes ikke.
  - `3` mute: alt andet end 1 er unmute.
  - `5` IR-kilde: pinden sættes direkte, uden appData og uden EEPROM. Kvitteringen gentager alle
    værdier, også ugyldige.
  - `6` fabriksreset (§9.42).
  - `8:00` FW og spændingssetting.
  - `9:00` SN.
  - `T`/`H`/`t`/`S` er SN-cifre, og `S` gemmer.
  - `B` er AC-resultatet.
  - Over 9 på T/H/t/S/B giver hverken kvittering eller fejl.
  - [D333] har også `4`, `C`, `D`, `E`, `I`, `N` og `W`.
- **Fejltekster:** `uart read error`, `uart parse error` og `uart unknown command '<c>'`.
- **Faste linjer:** `#0:01;` når tændsekvensen er færdig (`On_Off_Control.c:1093`), og `#0:00;` ved
  sluk (`:1134`). Ellers kommer der kun `left missing` og `left ok - reset` (`:455`, `:469`) og to
  EEPROM-læsefejl (`eeProm_Functions.c:237`, `:246`). `DEBUG_PRINT` er slået fra i 1.0
  (`app.h:61`), så der er ingen boot-linje og ingen reset-årsag.
- **Overrun:** OERR ryddes aldrig. På PIC32 stopper modtagelsen, til OERR ryddes, så én overrun gør
  kommando-UART'en død til næste reset. Det er kode læst og ikke målt.
- **Fund til placering:**
  1. Der er ingen boot-linje og ingen hændelseslinjer (HIL-003). [D333] har `[BOOT]`, `$D` til fri
     tekst (§9.29) og BTL-version (§9.45). **Placeret: §9.44** (`[BOOT]` og `$D` som [D333], ingen
     BTL-linje).
  2. Rammevalideringen er løs (`$1:0X;` udføres). [D333] §9.9 kræver cifre. **Placeret: §9.45.**
  3. OERR ryddes ikke. **Placeret: §9.46** (som [D333], med `[UART] rx-fejl <n>`).
  4. `$2:00;` sætter curInp til 0. **Placeret: §9.47** (0 som over maxInp, og mute-blinket
     forsvinder efter §9.23, afgjort 2026-11-30).
  5. `$5` opdaterer hverken appData eller EEPROM og kvitterer ugyldige værdier. **Placeret:
     §9.48** (via settings som [D333], 0 = front på linjen, og over 1 ignoreres).
  6. Værdier over 9 afvises tavst, og fejlteksterne er fri tekst. **Placeret: §10.5** (1.0's
     svar bevares).
  7. TX blokerer uden timeout, og der er 10 ms og 50 ms blokerende ventetid. [D333] §9.35 binder
     TX pr. byte. **Placeret: §9.49** (som [D333]).
  8. Hvilke af [D333]'s ekstra kommandoer skal Helios have (`C`, `D`, `E`, `I`, `N`, `W`)?
     **Placeret: §9.50** (alle fire grupper og `M`. `D` er §9.44).
  9. Hvor er interfacet aktivt? [D333] lytter også i fejltilstand. **Placeret: §9.51** ([D333]
     plus hovedmenuen, og bytes uden for vinduet kasseres).
  10. Baudraten: Helios har 115200. Teststativer afhænger af den, så den bevares som parameter.
      **Afgjort af PRD §1:** [D333] kører 230400 (BRG 108 ved 100 MHz), og Helios beholder 115200.
- **Alle 10 fund er placeret.**
- **§4.12 er skrevet** med legacy, FR-1200 (linje, ramme, vindue og kommandotabel), FR-1201
  (`#0:01;`, `#0:00;`) og FR-1202 (`[BOOT] Helios <version>  build …` og `[WDT]` som [D333]).
  **Område 8 er gennemgået.**
- **Åbent:** Hvilke Helios-enheder `$N` kan simulere (§4.6). Formatet på `[BOOT]` er mit forslag
  og venter på Michaels gennemsyn.

### 2026-11-27 (område 7, læst)

Persistens er læst i `eeProm_Functions.c` (uændret siden `v1.0`) og [D333] PRD §4.11 på
`origin/main` (`fe1787d`):

- **Layout (0x50):**
  - 0x00 curInp. 0 gemmes aldrig og ignoreres ved læsning (`:206`, `:340`).
  - 0x01–0x03: startLvl, maxLvl, balance.
  - 0x04: dispMode med simpleView i bit 7.
  - 0x05 irSource og 0x06 avInp.
  - 0x07–0x0A: pcm, dsd (reserveret), dsdLp, digiGain.
  - 0x0B pickup og 0x0C greenBias. 0x0D–0x0F er reserveret, og defaults skriver 0.
  - 0x10–0x15 inpSens[1..6], og 0x16–0x1F skrives til 0.
  - 0x20–0x77: 11 navne à 8 B.
  - 0x80–0x83 SN, 0x84–0x85 boot-tæller (16 bit LE) og 0x86 spændingssetting. Kommentaren
    `:503` siger 0x0D, men den er forkert.
  - Fejlstatus på 0x51:0x00 kaldes aldrig.
  - Chippen ligner en 24LC04B (0x50/0x51, 16 B pages), men det er ikke bekræftet.
- **Første boot:** Er `curInp > 11`, skrives defaults (`On_Off_Control.c:934`).
- **IR i standby (område 5):** ON4 genlæser `curInp` fra EEPROM (`On_Off_Control.c:932`, `:940`),
  så et input valgt i standby overskrives.
- **PRD §4.11** henviser til #1 for layoutet, men det står ikke dér.
- **Fund til placering:**
  1. Boot-tælleren tæller 2 pr. tænding. **Placeret: §9.40** (16 bit, D333 FR-1303).
  2. Der er ingen validering ved indlæsning ud over volumen (`:45-53`). Det dækker også de
     åbne spørgsmål om avInp og IR-kilden. [D333] tolker alt andet end front som bag, og avInp
     som en bitmaske. **Placeret: §9.41** (en ugyldig værdi giver default i RAM).
  3. De to default-veje er forskellige. UART-fabriksreset (`uart_control.c:411`) genindlæser
     hverken navne eller værdier, og ingen af vejene sætter `dsdFilter` eller `curInp` i RAM.
     **Placeret: §9.42** (én vej som [D333] FR-1010/1011).
  4. Skrivefejl ignoreres, og der er ingen persist-guard og ingen read-compare-write ([D333]
     FR-1001, FR-1002).
  5. Blokerende `while (I2C2_IsBusy());` uden timeout (`:99`, `:115`, `:125`).
     **Fund 4 og 5 placeret: §9.43** ([D333]'s driver).
  6. Fejlstatus på 0x51 er død. Skal FR-830 gemme noget, som [D333] gør på 0x100?
  7. Adresse til Auto Standby. Ledigt: 0x0D–0x0F (1.0's restore skriver 0), 0x78–0x7F og
     0x87–0xFF (aldrig skrevet).
     **Placeret: 0x0D i Page0** (0, 0xFF og over 10 betyder fra).
- Fund 6 var allerede afgjort af §9.17, som fjerner skelettet. 0x51 er reserveret.
- **§4.11 er skrevet** med legacy, layouttabellen (FR-1000), FR-1001/1002/1010/1011/1012 og
  §9.40–9.43. De 11 henvisninger til "område 7" er erstattet af adresser. Chipspørgsmålet står i
  §11.6. **Område 7 er gennemgået.**

### 2026-11-27 (område 6, GUI-001)

GUI-001 er skrevet i §3.3 sammen med §9.39 (Michael: én teknik, D333's):

- 1.0 har ikke GUI-001-fejlen, men bruger to teknikker. A er toggleable med `setPressed`, og den
  valgte knap er disabled. B skifter released-image, og den valgte knap er disabled.
- Under A kører `OnShow` handlerne, fordi Legatos `setPressed` kalder `pressedEvent` og
  `releasedEvent`. IR, green bias og pickup har ingen vagt mod det.
- 2.0: Knapperne er ikke toggleable, og released-image skiftes ud fra modellen. Det gælder også
  AV 3/4. Visningen kalder ingen handler.
- Ikke undersøgt: om en disabled knap tegnes anderledes.

### 2026-11-27 (område 6, Pickup og AV)

FR-850, FR-855 og FR-861 er skrevet i §4.10, sammen med §9.37, §9.38, §10.4 og en TIM-række for
pickup-stabilisering (Michael):

- Default for pickup er MM som D333. I 1.0 er den MC. En ugyldig byte giver også MM (§9.37).
  Helios 1.0 havde ikke D333's inkonsistens mellem relæ og menu, fordi begge tester `== MM`.
- Restore bevarer pickup-valget som i 1.0 (§10.4).
- AV-inputs dæmpes i level match som D333 FR-861 (§9.38).
- Legacy-forskelle, der bevares uden beslutning: pickup skrives ved ON med phono- eller
  DAC-modul (D333: kun phono), og AV gemmes ved hver `OnHide`.
- Kilde: D333 PRD på `origin/main` (`fe1787d`).

### 2026-11-27 (område 6, Auto Standby)

FR-815 og FR-816 er skrevet i §4.10, TIM-24 og TIM-25 i §5, og §9.34–9.36 er tilføjet (Michael):

- Menupunktet står nederst til venstre på Exit-rækken. De 10 eksisterende knapper flytter sig ikke.
- +/− gentager ved tryk-hold som D333. Det gælder nu også volSettings (§9.34, FR-303).
- Enhver gyldig IR-frame nulstiller nedtællingen, også én, der kun tænder displayet. Frames,
  der sluges, fordi de har samme toggle, nulstiller ikke (FR-707).
- Overlayet vises med 100 % baglys, og `T_DIM` står stille (§9.35). D333 sætter ikke baglyset.
- Annullering fra menuen kører menu-exit, så mute ikke bliver hængende (§9.36). D333 går
  direkte til action.
- Kilde: D333 `app_standby.c` og `gui_auto_timeout_overlay.c` på `origin/main` (`fe1787d`).

### 2026-11-27 (område 6, SYSTEM ERROR)

FR-830 er skrevet i §4.10, og §9.32 og §9.33 er tilføjet (Michael):

- Kodetabellen følger [D333] FR-530 og er tilpasset Helios' busser. I2C2 har U26, EEPROM og
  DAC-modulet. I2C3 har U16/U20.
- E21/E22 er U16/U20 døde, og E23/E24 er SDA/SCL på I2C3. Det er nyt i forhold til D333.
- E21–E24 låser output-mute på U26 som D333 §9.40 (§9.32). Det virker også ved en låst I2C3.
- E13 bygger på et hjerteslag på U26 byte 1 (`T_E13` = 5 s).
- E31 vises som i D333 (§9.19). Hængelås-ikonet er ikke afgjort.
- To nye hardwarespørgsmål i §11.6: udgangsniveauet ved høj-Z på U16/U20, og om standby er en POR.

### 2026-11-27 (område 6, krav til skærme)

Kravene til skærmkatalog og skift er skrevet i §4.10 (Michael):

- FR-800, FR-810, FR-811 og FR-812 følger [D333] med Helios' forskelle: ingen monitor og
  ventilator, Green bias, AV på input 3 og 4, to AC-fejlskærme og `T_DIM` på 8 s.
- FR-880 (300 ms ved skærmskift) og FR-881 (fade) er Helios-specifikke. D333 har ingen af dem.
- Fade blokerer ikke i 2.0 (§9.31).
- FR-882 (menu) henviser til FR-314 for mute. D333 løser det med FR-316 i `app_audio_ctrl`.

### 2026-11-27 (område 6, legacy)

Legacy-afsnittet i §4.10 er skrevet (Michael godkendte udkastet):

- Skærmkatalog med 23 skærme (`le_gen_init.h:40-62`), drift-skærme og menu ind og ud
  (`app.c:107-125`), display-modes, omdøbning og fade.
- Det er præciseret, at kun off sætter `dispSleepActiveFlg` (`screen_Action.c:345` er
  udkommenteret). Dim tæller derfor som dæmpet over for IR.
- Fade (40 × 50 ms) er tilføjet i §5 som TIM-xx.
- Undermenuernes egen adfærd er ikke læst. Den er dækket af område 3–5 eller hører til
  område 7.

### 2026-11-27 (område 6, fund placeret)

De 8 fund fra log-posten "område 6, læst" er placeret (Michael):

1. **Format-string:** §9.28. Inputnavne er data, `%` er et almindeligt tegn, og tastaturet er
   uændret.
2. **Buffere:** NFR-021 er udvidet. `setFromCStr` klipper og skriver ingen terminator
   (`legato_fixedstring.c:193-205`), så der er intet overløb uden fund 1. Display-modeteksterne
   er op til 8 tegn ("AUTO OFF"), ikke 4.
3. **Genereret kode:** NFR-015 og §9.29 følger [D333] rebuild: `touch_bridge.c` med en egen
   `SYS_INP`-lytter. Touch-genopretningen i `DRV_TOUCH_STATE_ERROR` (#60, #103) er den eneste
   sanktionerede håndrettelse med en genindsættelsesprocedure.
4. **§3.2:** Linjen om volumenskrivningen er rettet. Den sker i `updateActionScreen` og
   `updateSimpleViewScreen`.
5. **Pickup og AV:** Noteret som legacy i §4.10. Kravene skrives sammen med [D333] FR-850 og
   FR-861.
6. **Død overlay-logik:** §9.30.
7. **Mute-krydset:** Observation under NFR-020. Skærmtjekket hører hjemme i GUI-funktionen.
8. **Fonte:** GUI-002 er skrevet ind i §3.3 med en fonttabel. Alle dynamiske kilder er dækket
   (inputnavne bruger `Avenir18` og `Avenir64`). GUI-001 er ikke undersøgt.

### 2026-11-27 (D333-referencer)

- D333-referencerne i PRD'en er sammenlignet med D333 `origin/main` (`fe1787d`, 2026-11-17).
  Grundlaget var det lokale checkout (`d0cde33`, 2026-10-28), som område 1–5 blev læst fra.
- Alle refererede moduler og filer findes. Ingen FR-, TIM- eller §9-numre er flyttet. D333 har
  tilføjet FR-530, FR-850/860/861 og §9.40–9.45.
- **Rettet i PRD:** §9.19 havde "en NACK eskalerer straks", men siden D333 #408 bruger NACK
  budgettet, og kun `ERR_PARAM` eskalerer straks. §8 har nu bænkstatus i stedet for
  "_tjekkes_": Auto Standby (#115, 2026-06-30), `svc_power` (#52, 2026-06-25), IR-kilde (#56,
  2026-06-30). Superloopen har intet eget issue og er kun bevist indirekte gennem #52–#56.

### 2026-11-27 (område 6, læst)
- **Beslutninger (PRD §1 og §4.10):** D333 læses fra `origin/main`. `SN_SET` udgår.
  `errorDisplay` bliver SYSTEM ERROR-skærm efter D333 FR-530 (fx I²C-busfejl), med en
  kodetabel til Helios.
- **Fund, der venter på Michaels placering i §9 eller §10 (kode læst):**
  1. **Format-string:** Et inputnavn med `%` fra tastaturet (`Screen_Qwerty_Keypad.c:36`) bruges
     som format i `sprintf(cCharBuffer2, inpNames[...])` (`Screen_SimpleView.c:51`, `:92`,
     `uart_control.c:308`). Det er udefineret adfærd og kan skrive ud over `cCharBuffer2[16]`.
  2. **NFR-021:** Buffer mod kapacitet:
     - `Screen_SimpleView.c`: 8 mod 16 (`:10`/`:91`) og 9 mod 16 (`:12`/`:160`).
     - `Screen_Qwerty_Keypad.c`: 9 mod 16 (`:29-30`/`:272-273`).
     - `legatoCharBuffer`: 8 mod 16 (`ui_globals.c:24`, `screen_Action.c:758`,
       `Screen_SimpleView.c:101`).
     - Ok: inputnavne, Fs og FW (16 mod 16) og SN (8 mod 6).
  3. **MCC-001:** De genererede filer `le_gen_harmony.c:114-130` (touch-hooks til
     volumen-repeat) og `drv_touch_controller.c:403-415` (I²C1-genstart og
     `ActionTouch_OnError` ved touch-fejl) er rettet i hånden. En regenerering fjerner
     rettelserne. NFR-015 nævner kun `tasks.c`.
  4. **§3.2 linje 108 er forkert:** Volumenskrivningen over I²C sker i `updateActionScreen`
     (`screen_Action.c:1394-1404`), ikke i `ActionScreen_VolumeUiPump`.
  5. **Huller:**
     - **Pickup MM/MC:** Ved et skift sættes niveauet til 0, valget gemmes, U26 sættes, og der
       vises en progressbar til 100 med et trin hver 250 ms, i alt 25 s
       (`Screen_Pickup_Selection.c:49-74`).
     - **AV-skærmen:** Ingen, input 3 og 4 er toggles, og valget gemmes på `OnHide`
       (`Screen_AV_Setup.c`).
     - Ingen af de to står i PRD'en.
  6. **Død logik:**
     - `prevStateForOverlay` tildeles aldrig, så overlayenes `OnHide` sætter tilstanden til
       `INIT` (`Screen_SimpleView.c:256-272`, `app.c:84`). Den nye skærms `OnShow` overskriver
       den.
     - `uiOverlayActive` sættes aldrig til 1.
     - `filterSimpleView_OnShow` sætter `APP_STATE_IDLE` (`:179`), men de to andre overlays
       gør ikke.
  7. **NFR-020:** `updateSimpleViewScreen` skriver mute-krydset hvert tik uden at tjekke den
     aktuelle skærm (`Screen_SimpleView.c:28-31`). Kaldet er dog gated i `app.c:205`.
  8. **GUI-002 (ikke færdigt):** De fleste fonte har 0x20–0x7E og 0xC5–0xD8. `avenir48` har kun
     0x20 og 0x23–0x5A, så den mangler Æ, Ø, Å og `! ' ^ _ ~`, som tastaturet har. Det er ikke
     fastslået, hvilken font de dynamiske inputnavne bruger (`fontList`,
     `le_gen_stringtable.c:378`).
- **Adfærd, der skal ind i §4.10 (kode læst):**
  - **Display-modes:** 100/75/50/25 % giver PWM 100/60/40/15. Dim og off giver 100 % ved
    aktivitet og derefter 15 % eller 0 efter T_DIM (`Screen_Display_Setup.c:14-45`,
    `screen_Action.c:336-369`).
  - **Skærmskift:** Baglyset står, og `setDisplayIntensity()` kaldes 300 ms efter `OnShow` på
    action og simple view (`Display_Backlight.c:38-46`, `screen_Action.c:769-775`). Touch på
    simple view slukker baglyset før skiftet (`Screen_SimpleView.c:78-86`).
  - **Menuen:** Baglys 100 %. Knapperne Digital og Pickup skjules uden modul
    (`Screen_Main_Menu.c:65-77`). Green bias er altid synlig.
  - **Omdøbning:** 8 tegn. Tastaturet har A–Z, ÆØÅ, cifre og symboler. Navnet gemmes ved OK
    (`Screen_Qwerty_Keypad.c`).
  - **Fade:** Fade ind og ud tager 40 × 50 ms og blokerer (`Display_Backlight.c:4-24`, kaldt
    fra `On_Off_Control.c:919`, `:1059`).

### 2026-11-27 (område 5, krav)
- Krav til 2.0 i §4.9: FR-700–705 efter D333, FR-706 (power og opvågning) og FR-707
  (display slukket eller dæmpet) er Helios-specifikke. Kravet om en UART-hændelseslinje pr.
  IR-kommando er lagt videre til område 8. Område 5 er gennemgået.

### 2026-11-27 (område 5)
- Legacy i §4.9: dekoder, toggle og hold, kommandotabel, overlays, display-wake, standby og
  opstart samt IR-kilde. D333's løsning er bænkbevist (#56, #162, #280 del B).
- §2 er rettet: `IR_RC5` er RH3, og RH11 er `IR_SOURCE`. Kommentaren i
  `On_Off_Control.c:1162` er forkert.
- **Beslutninger:**
  - §9.20: IR samples i CN-ISR'en som D333, med RC5X og Helios' tider. Tiderne bevises på
    bænken med en Arduino som IR-kilde. §9.12 og NFR-010/011 er rettet til D333's bus-guard.
  - §9.21: I standby tæller kun 12/123.
  - §9.22: Under opstart virker kun sluk (12/124) fra ON4.
  - §9.23: Et inputvalg, der intet ændrer, gør intet.
  - §9.24: Overlay-timeren genstartes ved tryk.
  - §9.25: IR blokerer ikke.
  - §9.26: Død kode, og kode 21 ignoreres.
  - §9.27: IR-kilden gemmes straks som D333 FR-705. Først placeret i §10.4 under den forkerte
    antagelse, at D333 ingen IR-kilde har.

### 2026-11-27 (område 4, krav)
- Krav til 2.0 i §4.6: FR-203, FR-400–406 efter [D333], FR-407 (moduldetektion) og FR-410
  (green bias). FR-106 har ingen fejl-triggere fra DAC/U26. Område 4 er gennemgået.
- **Beslutninger:**
  - DAC-init i ON5 blokerer med watchdog-strobe som [D333] (undtagelse i NFR-011).
  - Et fejlet digitalt skift prøves igen som [D333] §9.28 (§9.19).
- §5 har seks nye TIM-rækker, og §8 har rækker for DAC-modul (bænkbevist, D333 #53), retry
  (host-verificeret, D333 #234) og green bias.

### 2026-11-27 (område 4)
- Område 4 (DAC-modul, U26, digital setup og green bias): legacy er beskrevet i §4.6 (kode
  læst).
- §3.2 er rettet: amp-status polles også via `checkStatus()` i seks skærmtilstande.
- **D333-genbrug:** Det er samme DAC-modul med de samme adresser. `drv_es9039`,
  `drv_ak4118`, `drv_u26` og `svc_dac` er bænkbevist med Audio Precision (D333 #53).
- **Beslutninger:**
  - User-mute holder på tværs af digitale skift. Der unmutes kun i `svc_mute` med lock-gate
    på USB og uden mute-blip (§9.13).
  - Phono gendannes også uden DAC-modul (§9.14).
  - Fs opsamles i `svc_dac`, uafhængigt af skærmen (§9.15).
  - Fs-opslag tjekkes mod tabellens længde (§9.16).
  - Død kode droppes, og EEPROM 0x08 reserveres (§9.17).
  - Green bias på AV bruger 66 (§9.18).
  - Filtret går rundt på IR og stopper på touch (§10.2).
  - Green bias følger `curLvl` (§10.3).
- **Fælles erfaringer:** WDT-005 er afgjort og har givet et krav om reset-årsag i §4.12.
  Vandmærket er nu WDT-005. Tilføjelser til SVC-009 (Helios er ikke ramt) og GUI-002
  (glyf-intervaller) er skrevet i `claude-setup`.
- **Åbent:** expander-navne (§11.5) og hardwarespørgsmål (§11.6). Digital gain støtter 1 dB pr.
  trin (§11.4). FR-320 bruges ikke i D333.

### 2026-11-27 (område 3)
- Område 3 (input, volumen, level match, balance og AV) er gennemgået i PRD §4.2, §4.3, §3.3,
  §5, §8, §9.10–9.12, §10.1 og §11.4 (kode læst).
- **D333-genbrug:** `drv_volctl`, `svc_volume`, `svc_mute`, `svc_input` og `app_audio_ctrl`
  er bænkbevist på D333 (#54, #169, #170, #173–175).
- **Helios-parametre:**
  - 11 inputs, AV på input 3 og 4 med indeks 66, og −6 dB på input 4 og 5.
  - To expandere (L og R) med indeks 0–84 og make-before-break i tre faser på 2 ms.
  - Balance og start/max-grænserne 0–66 og 20–84.
- **Beslutninger:**
  - Relæ-indekset har altid loft ved 84 (§9.10).
  - Mute sætter niveauet til 0 før relæerne, som på D333 (§9.11). Helios er en forforstærker.
  - Ingen IR-guard under make-before-break (§9.12).
  - Balance bevares (§10.1).
  - Legato-kapaciteten afledes af bufferen (NFR-021).
- **Åbent:** Er det 1 dB pr. relæ-trin på Helios (§11.4)?
- FR-320 (balance) er et nyt nummer. Det er ikke tjekket, at D333 ikke bruger det.

### 2026-11-27 (område 2)
- Område 2 (power) er gennemgået i PRD §2, §4.1, §5, §8 og §9.4–9.9 (kode læst).
- **Standby på Helios:** MCU'en har forsyning i standby og ligger i deep sleep, eller i IDLE
  ved manuel sluk med aktivt 12V-link.
  - Opvågning fra deep sleep er et reset.
  - D333 har ingen tilsvarende kode, for dér ejer U12 tænd/sluk og 12V-linket.
- **INT0 er en AND-gate** af knap, IR og 12V-link. Signalerne er bekræftet af Michael;
  polariteten er udledt af koden og ikke tjekket i diagrammet.
- **Beslutninger (§9):**
  - AC-målingen afgøres ved majoritet som på D333.
  - Spændingssettingen seedes ved første boot.
  - Noise-guarden evalueres i hvert tick.
  - Låsen for venstre forsyning nulstilles i hver ON-periode.
  - OFF gemmer ikke under opstart.
  - Død power-kode videreføres ikke.
- **Beslutning:** Udløber Auto Standby, mens 12V-linket er aktivt, behandles det som en
  manuel sluk (FR-107/121).
- **Afvist kandidat:** Timer-handles i `SYS_TIME` er sikre mod genbrug, fordi handlet
  indeholder en token (`sys_time.c:137-147`, `:580`).

### 2026-11-27
- PRD for 2.0 er startet på branch `docs/prd-2.0` (`PRD_HELIOS_2.0.md`). Skelettet følger
  D333, og kravnumrene genbruger D333's numre, hvor områderne svarer til hinanden.
- Område 1 (eksekveringsmodel) er kode læst. Det nye fund i forhold til #3 er, at der
  udføres arbejde i interrupt-kontekst:
  - INT0 kører `wakeUp()` med IR-poll i op til 500 ms og 20 ms delays.
  - `SYS_TIME`-callbacks kalder Legato og backlight.
  - Bootloader-CN skriver `appData.state` fra ISR.

  Guarden i `app.c:187` er død kode. Det hele står i PRD §3.2 og §9.
- Beslutning: UART-testinterfacet er altid aktivt i 2.0, i alle tilstande (PRD §9.3).
  _Erstattet 2026-11-27 af §9.51: Kommandoer udføres kun i et vindue. §9.3 dækker nu kun, at RX
  tømmes i alle tilstande._
- Beslutning: Helios 2.0 genbruger D333's testede løsninger. Ved konflikt gælder D333's kode
  og Helios' parametre, som brugeren kan mærke (PRD §1 og §8).
- Ventende: claude-setup er 8 commits bagud og har ucommittede ændringer i `PLAN.md` og
  `README.md` på denne maskine. Ny erfaring efter vandmærket: WDT-005 (MX-specifik).

### 2026-11-26
- De fælles erfaringer er gennemgået mod 1.0 (kode læst, intet set på hardware). Vandmærket
  står i `CLAUDE.md`. Kendte fejl i 1.0 står i #3, som er reference og ikke rettes nu. Kravene
  til 2.0 og BTL 1.0's bindinger står i en kommentar på #1. Følgende gælder ikke for Helios:
  - USBH-001, USBH-002 og USBH-008, fordi Helios bruger USBHS og ikke drv_usbfs.
  - USBH-007, fordi MCU'en ikke styrer VBUS (`portPowerEnable = NULL`).
  - BTL-008, I2C-002 og WDT-004, som er PIC32MX-specifikke.
  - MCC-002, som er MX-specifik. På MZ gælder `PMDL1WAY = ON` i stedet.
  - HIL-007…010, PS-001…003 og PS-005, fordi der hverken er Arduino-rig eller PowerShell-scripts.

  GIT-001 og PS-004 er allerede opfyldt af `.gitattributes`.
- `CLAUDE.md` er rettet: BTL er genereret med MCC 5.6.2 / core 5.8.2 og ikke 5.6.4.
- Branch `cleanup/backupfiler`: Følgende 10 backupfiler er slettet fra `App/src`: `Ny mappe/` (4 filer),
  `bu/Dac_Control.c`, `IR_Control_bu.c`, `app_usb_cmd_BU.c`, `_On_Off_Control.c`,
  `screen_Action_clean.c` og `ir_control.zip`. `configurations.xml` nævner ingen af dem, ingen
  kildefil `#include`'r dem, og `Ny mappe/` står ikke i nogen include-sti. Filerne kan hentes
  tilbage fra `v1.0`. Michael har bekræftet, at App og BTL bygger rent efter oprydningen,
  og branchen er merget til `main`.
- Branch `chore/ignorer-makefiler`: MPLAB X skriver `nbproject/Makefile-*.mk` om ved hvert byg
  med maskinafhængig `ProjectDir` og flag-hashes. Filerne er derfor fjernet fra git og
  ignoreret (MCC-007). Michael har bekræftet, at en frisk klon uden dem bygger rent, både App
  og BTL. Branchen er merget til `main`.
- Rammen for 2.0 er besluttet (#1). 2.0 er en ny arkitektur med 1.0's adfærd, og Auto Standby
  er den eneste nye feature, 1:1 som på D333. D333 er skabelonen. Koden ligger i en ny mappe ved siden af `App/`.
  App 2.0 skal kunne installeres via BTL 1.0. En selvopdaterbar BTL 2.0 er et separat forstudie (#2).
- Repoet er sat op med `.gitignore` og `.gitattributes`, som følger Volantes regler.
  Byggeoutput, MCC-backups og lokal IDE-tilstand ignoreres. Al tekst gemmes som LF, og
  `*.cmd` og `*.bat` checkes ud som CRLF.
- `dist/` er ignoreret, så `FW58403_Ver_1.0.bin` er ikke i repoet. Det kan i stedet lægges i
  en GitHub Release.
- Michael har bekræftet, at App og BTL bygger rent fra en frisk klon.
