/*
 * app_core.h — Application Layer: AC-kontrol og bootloader-pinnen (#13, FR-108, FR-1100).
 *
 * Mekanismen er D333's app_core (SW_U3_REBUILD @ fe1787d, app_core.c:96-160, :162-185, :242,
 * host-testet i test_app_core.c:315): AC-beslutningen ved hver tænding og en debounced
 * bootloader-pin, der polles fra ticket. Watchdog og reboot-loft (NFR-013) og START_PWR_DWN
 * (findes ikke i Helios) er ikke med her. Helios-forskelle (PRD §4.1, §4.13, §9.4, §9.5, §9.59):
 *   - AC-checket afgør både spændingen (AC_RESULT) og venstre forsyning (AC_RESET) ved majoritet,
 *     og der er to fejlskærme: leftPowerMissingScreen og wrongAcVoltageScreen.
 *   - På fejlskærmen skifter ON/STBY-LED'en hvert 1000 ms, og der gentjekkes hvert 200 ms. Ved match
 *     laves et software-reset (1.0 ac_check.c:126-174).
 *   - Bootloader-pinnen polles i alle vågne tilstande: fra AC-checket til ON7 (svc_power STARTING),
 *     RUNNING og fejlskærmen. Ikke i OFF-sekvensen og standby (§9.59).
 *
 * Ansvarsdeling: app_core beslutter og sætter SP_RELAY. Kalderen (kompositionsroden) læser den
 * gemte setting (svc_settings, #10), skriver den målte værdi ved seeding, viser fejlskærmen med
 * displayet tændt direkte og kalder SvcPower_RequestOn() ved match (svc_power.h).
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* PRD §5 og 1.0 ac_check.c:120-121. */
#define APPCORE_AC_FAULT_BLINK_MS       1000u  /* ON/STBY-LED skifter (2 s periode) */
#define APPCORE_AC_FAULT_RECHECK_MS     200u   /* gentjek af spændingen på fejlskærmen */
#define APPCORE_BOOTLOADER_DEBOUNCE_MS  20u    /* TIM-22: pinnen stabilt aktiv (FR-1100) */

/* Udfaldet af ét AC-check. */
typedef enum
{
    APPCORE_AC_MATCH = 0,          /* settingen matcher: SP_RELAY er sat, tænd */
    APPCORE_AC_SEED,               /* uprogrammeret setting: SP_RELAY er sat efter den målte
                                      værdi, kalderen gemmer den (§9.5), tænd */
    APPCORE_AC_DEGRADED,           /* settingen kunne ikke læses: SP_RELAY efter målt, intet
                                      gemmes, tænd (D333 app_core.c:105-113) */
    APPCORE_AC_LEFT_MISSING,       /* fejl: leftPowerMissingScreen, intet relæ, ingen tænding */
    APPCORE_AC_WRONG_VOLTAGE,      /* fejl: wrongAcVoltageScreen, intet relæ, ingen tænding */
} AppCore_AcVerdict_t;

typedef struct
{
    AppCore_AcVerdict_t verdict;
    uint8_t             measured;  /* målt variant (CFG_PRODUCT_VOLTAGE_LOW/_HIGH); gemmes ved SEED */
} AppCore_AcResult_t;

/* Nulstil: ingen AC-fejl, bootloader-pinnen ikke udløst. */
void AppCore_Init(void);

/*
 * AC-checket før ON1 (FR-108). storedReadOk = false betyder, at EEPROM ikke kunne læses; så
 * ignoreres stored. Ellers er stored CFG_PRODUCT_VOLTAGE_LOW, _HIGH eller _UNPROGRAMMED; en anden
 * værdi behandles som ulæselig. Venstre forsyning afgøres først (som 1.0's AC_ReadActualFromPins).
 * Ved LEFT_MISSING og WRONG_VOLTAGE går app_core i fejltilstand (AppCore_IsAcFault) til reset.
 */
AppCore_AcResult_t AppCore_AcCheck(bool storedReadOk, uint8_t stored);

/* Sand på fejlskærmen; GetAcVerdict giver da hvilken (LEFT_MISSING eller WRONG_VOLTAGE). */
bool                AppCore_IsAcFault(void);
AppCore_AcVerdict_t AppCore_GetAcVerdict(void);   /* seneste AC-checks udfald */

/*
 * Kaldes hvert main-loop-gennemløb. På fejlskærmen: LED-blink, gentjek og software-reset ved
 * match. I de vågne tilstande (fejlskærm, STARTING, RUNNING): bootloader-pinnen med debounce, og
 * triggeren udløses højst én gang.
 */
void AppCore_Tick(void);

/* Udløs bootloaderen: trigger + software-reset uden ordnet OFF (§10.7). Returnerer ikke på target. */
void AppCore_TriggerBootloader(void);
