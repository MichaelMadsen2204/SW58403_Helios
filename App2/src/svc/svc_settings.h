/*
 * svc_settings.h — Service Layer: persistens af brugerindstillingerne i EEPROM (PRD §4.11).
 *
 * Orkestrerer load og save mellem RAM-modellen (cfg_settings) og 24LC04B'en (drv_eeprom):
 * pack og unpack af Helios 1.0's layout (FR-1000), defaults ved tom EEPROM (FR-1010), validering
 * af hver byte (§9.41), update-semantik (FR-1001), persist-guard (FR-1002) og fabriksreset med
 * rollback (FR-1011, §9.42). Mekanismen er [D333] svc_settings @ fe1787d; layout og værdier er
 * Helios'. Host-testet mod mock_drv_eeprom (TST-06).
 *
 * Auto Standby ligger på 0x0E i Page0 (FR-1000) og gemmes derfor med SvcSettings_SavePage0. Både
 * 0 (1.0's defaults) og 0xFF (aldrig skrevet) læses som fra.
 *
 * Spændingssettingen (FR-111, §9.5, #13) har sine egne Load/Save på 0x86. Boot-tælleren (§9.40,
 * #16) har sine egne Load/Save på 0x84–0x85. Adresserne står i drv_eeprom.h.
 *
 * Alle funktioner er main-loop only og blokerer højst så længe som de underliggende
 * drv_eeprom-kald (NFR-011/012).
 */
#pragma once

#include <stdint.h>

typedef enum
{
    SVCSETTINGS_OK = 0,
    SVCSETTINGS_ERR_EEPROM,      /* underliggende drv_eeprom-fejl */
    SVCSETTINGS_ERR_NOT_LOADED,  /* persist-guard: skrivning før vellykket load (FR-1002) */
    SVCSETTINGS_ERR_PARAM,
    SVCSETTINGS_ERR_ROLLBACK,    /* defaults fejlede, og rollback også: EEPROM kan delvis stå på
                                    fabriksværdier */
} SvcSettings_Status_t;

/* Init: aktivér EEPROM-driveren. Sætter ikke loaded; det gør Load. */
SvcSettings_Status_t SvcSettings_Init(void);

/* Læs Page0, level match og navne ind i cfg_settings, og sæt loaded ved succes.
 * curInp over 11 (en tom EEPROM giver 0xFF) skriver og indlæser defaults (FR-1010) med pickup MM
 * (§9.37). Ugyldige bytes erstattes af deres default i RAM (§9.41); EEPROM rettes først ved næste
 * gemning. Det gælder også et inputnavn med et tegn, som fontene ikke kan vise (uden for 0x20–0x7E
 * og 0xC5–0xD8, PRD GUI-002): det bliver til default-navnet. Ved læsefejl er cfg-RAM og loaded
 * urørt. Fejler defaults-skrivningen, returneres ERR_EEPROM, eller ERR_ROLLBACK hvis rollbacken
 * også fejlede (se SvcSettings_FactoryReset). */
SvcSettings_Status_t SvcSettings_Load(void);

/* Gem Page0 (0x00–0x0F, inkl. Auto Standby på 0x0E) fra cfg_settings med update-semantik.
 * De reserverede bytes 0x08 (§9.17), 0x0D og 0x0F skrives tilbage med den værdi, der blev læst. */
SvcSettings_Status_t SvcSettings_SavePage0(void);

/* Gem level match for input 1–6 (0x10–0x15) med update-semantik. 0x16–0x1F røres ikke. */
SvcSettings_Status_t SvcSettings_SaveLevelMatch(void);

/* Gem ét inputnavn (idx 0–10 = input 1–11) med update-semantik. */
SvcSettings_Status_t SvcSettings_SaveInputName(uint8_t idx);

/* Boot-tælleren (§9.40, FR-1303, #16): 16 bit LE på 0x84–0x85 som i 1.0 ([D333] har 32 bit på
 * 0x070). To slettede bytes (0xFFFF, aldrig skrevet) læses som 0. Servicen tæller ikke selv op:
 * Application Layer ejer "hvornår" og mætningen ved SVCSETTINGS_BOOTCOUNT_MAX
 * (AppCore_IncrementBootCount). Servicen pakker og persisterer med update-semantik (FR-1001).
 * Ingen persist-guard: et selvstændigt felt uden for Page0, som [D333]. Save afviser
 * count > SVCSETTINGS_BOOTCOUNT_MAX med SVCSETTINGS_ERR_PARAM uden skrivning, for 0xFFFF er "tom" og
 * ville blive læst som 0. Load lader *count være urørt ved fejl. */
#define SVCSETTINGS_BOOTCOUNT_EMPTY 0xFFFFu   /* to slettede bytes: aldrig skrevet */
#define SVCSETTINGS_BOOTCOUNT_MAX   0xFFFEu
_Static_assert(SVCSETTINGS_BOOTCOUNT_MAX == (SVCSETTINGS_BOOTCOUNT_EMPTY - 1u),
               "en mættet tæller må ikke kunne forveksles med en tom");
SvcSettings_Status_t SvcSettings_SaveBootCount(uint16_t count);
SvcSettings_Status_t SvcSettings_LoadBootCount(uint16_t* count);

/* Fabriksreset (FR-1011, §9.42): skriv fabriksdefaults (Page0 med Auto Standby fra, level match og
 * alle navne) og indlæs dem FØRST derefter i cfg_settings. Pickup bevares (§10.4). Kræver loaded
 * (FR-1002). Level match og navne skrives før Page0. Fejler en skrivning, er cfg-RAM urørt, og det,
 * der nåede at blive skrevet, rulles tilbage fra cfg-RAM ([D333] #232, #403):
 *  - SVCSETTINGS_ERR_EEPROM: rullet rent tilbage.
 *  - SVCSETTINGS_ERR_ROLLBACK: rollbacken fejlede også, og en del af EEPROM'en kan stå på
 *    fabriksværdier. Det samme kan ske ved strømtab midt i sekvensen.
 * Rollbacken skriver cfg-RAM, ikke det, der sidst blev gemt. Ændringer, som brugeren har lavet, men
 * som endnu ikke er gemt (de gemmes ved exit fra menuskærmen og ved sluk, FR-1012), kommer derfor
 * i EEPROM ved en fejlet fabriksreset. */
SvcSettings_Status_t SvcSettings_FactoryReset(void);

/* Spændingssettingen på 0x86 (FR-111), som [D333] svc_settings.c:175-189. Load giver den rå byte
 * (CFG_PRODUCT_VOLTAGE_LOW/_HIGH, 0xFF = uprogrammeret, eller en korrupt værdi, som kalderen
 * afgør). Save skriver med update-semantik og har ingen persist-guard: feltet er en HW-målt værdi
 * uden for RAM-modellen, og seedingen ved første boot (§9.5) sker bevidst før Load af resten. */
SvcSettings_Status_t SvcSettings_LoadVoltageSetting(uint8_t* voltage);
SvcSettings_Status_t SvcSettings_SaveVoltageSetting(uint8_t voltage);
