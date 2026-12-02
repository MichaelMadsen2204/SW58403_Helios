/*
 * app_core.h — Application Layer: AC-kontrol og bootloader-pinnen (#13, FR-108, FR-111, FR-1100).
 *
 * Mekanismen er D333's app_core (SW_U3_REBUILD @ fe1787d, app_core.c:96-160, :162-185, :242,
 * host-testet i test_app_core.c:315): AC-beslutningen ved hver tænding og en debounced
 * bootloader-pin, der polles fra ticket. Watchdog og reboot-loft (NFR-013) og START_PWR_DWN
 * (findes ikke i Helios) er ikke med her. Helios-forskelle (PRD §4.1, §4.13, §9.4, §9.5, §9.59):
 *   - AC-checket afgør både spændingen (AC_RESULT) og venstre forsyning (AC_RESET) ved majoritet,
 *     og der er to fejlskærme: leftPowerMissingScreen og wrongAcVoltageScreen.
 *   - En korrupt setting-byte (hverken LOW, HIGH eller 0xFF) læses som HIGH, som 1.0
 *     (voltageSetting.h:26-28). Det er fail-safe: et LOW-net giver mismatch-skærmen.
 *   - En læsefejl giver fejlskærmen (wrongAcVoltageScreen) uden relæ og tænding, og intet gemmes.
 *     Gentjekket læser settingen igen (svar 2026-12-02 på #13.4). Hverken D333's DEGRADED (tænd på
 *     målt værdi, app_core.c:105-113) eller 1.0's HIGH.
 *   - Seeding (§9.5, FR-111) kræver to ens læsninger af 0xFF. Afviger anden læsning, behandles
 *     settingen som ulæselig, så en enkelt fejllæsning aldrig overskriver feltet.
 *   - På fejlskærmen er ON/STBY-LED'en slukket ved indgangen og skifter derefter hvert 1000 ms, og
 *     der gentjekkes hvert 200 ms. Ved match laves et software-reset (1.0 ac_check.c:126-174).
 *   - Bootloader-pinnen polles i alle vågne tilstande: fra AC-checket til ON7 (svc_power STARTING),
 *     RUNNING og fejlskærmen. Ikke i OFF-sekvensen og standby (§9.59). Debounce: TIM-22,
 *     SVCDEBOUNCE_T_BTLPIN_MS i svc_debounce.h.
 *
 * Ansvarsdeling: app_core læser spændingssettingen (svc_settings), seeder den ved første boot,
 * beslutter og sætter SP_RELAY. Kalderen (kompositionsroden) viser fejlskærmen med displayet tændt
 * direkte og kalder SvcPower_RequestOn() ved MATCH og SEED (svc_power.h). WRONG_VOLTAGE og
 * SETTING_UNREADABLE viser begge wrongAcVoltageScreen.
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* PRD §5 og 1.0 ac_check.c:120-121. */
#define APPCORE_AC_FAULT_BLINK_MS       1000u  /* ON/STBY-LED skifter (2 s periode) */
#define APPCORE_AC_FAULT_RECHECK_MS     200u   /* gentjek af spændingen på fejlskærmen */

/* Udfaldet af ét AC-check. */
typedef enum
{
    APPCORE_AC_MATCH = 0,          /* settingen matcher: SP_RELAY er sat, tænd */
    APPCORE_AC_SEED,               /* uprogrammeret setting: den målte værdi gemmes (seedSaved
                                      siger, om det lykkedes) og SP_RELAY sættes efter den (§9.5),
                                      tænd */
    APPCORE_AC_LEFT_MISSING,       /* fejl: leftPowerMissingScreen, intet relæ, ingen tænding */
    APPCORE_AC_WRONG_VOLTAGE,      /* fejl: wrongAcVoltageScreen, intet relæ, ingen tænding */
    APPCORE_AC_SETTING_UNREADABLE, /* fejl: settingen kunne ikke læses (EEPROM-fejl, #13.4):
                                      wrongAcVoltageScreen, intet relæ, ingen tænding, intet gemmes.
                                      Gentjekket læser igen. Synlig via AppCore_GetAcVerdict til
                                      UART (#11) og [BOOT]-linjen */
} AppCore_AcVerdict_t;

typedef struct
{
    AppCore_AcVerdict_t verdict;
    uint8_t             measured;  /* målt variant (CFG_PRODUCT_VOLTAGE_LOW/_HIGH) */
    bool                seedSaved; /* kun ved SEED: true = gemt på 0x86. false = skrivningen
                                      fejlede; feltet er stadig tomt, og næste boot seeder igen */
} AppCore_AcResult_t;

/* Nulstil: ingen AC-fejl, bootloader-pinnen ikke udløst. */
void AppCore_Init(void);

/*
 * AC-checket før ON1 (FR-108). Læser settingen på 0x86 (svc_settings, som skal være Init'et).
 * Venstre forsyning afgøres først (som 1.0's AC_ReadActualFromPins), og uden den seedes der ikke.
 * Ved LEFT_MISSING, WRONG_VOLTAGE og SETTING_UNREADABLE går app_core i fejltilstand
 * (AppCore_IsAcFault) til reset.
 */
AppCore_AcResult_t AppCore_AcCheck(void);

/* Sand på fejlskærmen; GetAcVerdict giver da hvilken (LEFT_MISSING, WRONG_VOLTAGE eller
   SETTING_UNREADABLE). Gentjekket kan skifte skærm, når settingen var ulæselig ved checket
   (review af PR #47): LEFT_MISSING -> SETTING_UNREADABLE, når forsyningen kommer, men EEPROM
   stadig fejler, og SETTING_UNREADABLE -> WRONG_VOLTAGE, når settingen kan læses, men ikke
   matcher. */
bool                AppCore_IsAcFault(void);
AppCore_AcVerdict_t AppCore_GetAcVerdict(void);   /* seneste udfald: AC-checket eller gentjekket */

/*
 * Kaldes hvert main-loop-gennemløb. På fejlskærmen: LED-blink, gentjek og software-reset ved
 * match. I de vågne tilstande (fejlskærm, STARTING, RUNNING): bootloader-pinnen med debounce, og
 * triggeren udløses højst én gang.
 */
void AppCore_Tick(void);

/* Udløs bootloaderen: trigger + software-reset uden ordnet OFF (§10.7). Returnerer ikke på target. */
void AppCore_TriggerBootloader(void);

typedef enum
{
    APPCORE_OK = 0,
    APPCORE_ERR_PERSIST,   /* boot-tælleren kunne ikke læses eller skrives */
} AppCore_Status_t;

/*
 * Boot-tælleren (FR-1303, §9.40, #16): læs, +1 og skriv (svc_settings, 16 bit på 0x84–0x85). Som
 * [D333] AppCore_IncrementBootCount (app_core.c:137-154, app_core.h:44-50).
 *  - Kan tælleren ikke læses, skrives der ikke (APPCORE_ERR_PERSIST); der gættes ikke på en værdi.
 *  - Ved SVCSETTINGS_BOOTCOUNT_MAX (0xFFFE) mætter den: ingen skrivning, APPCORE_OK.
 *  - Fejler skrivningen, gives APPCORE_ERR_PERSIST.
 * Kontrakt for kaldstedet (kompositionsroden, #18): kaldes én gang pr. godkendt tænding, dvs. når
 * AppCore_AcCheck har givet MATCH eller SEED, lige før SvcPower_RequestOn(). Ikke ved
 * LEFT_MISSING, WRONG_VOLTAGE eller SETTING_UNREADABLE (fejlskærmen). Opstarten fortsætter uanset udfaldet; en fejl logges som
 * "[BOOT] boot-taeller ikke opdateret (EEPROM)" ([D333] app.c:510-521).
 */
AppCore_Status_t AppCore_IncrementBootCount(void);
