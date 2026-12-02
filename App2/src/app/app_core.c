/*
 * app_core.c — AC-kontrol og bootloader-pinnen (se app_core.h).
 *
 * Ren App-policy over svc_system (indgange, relæ, LED, reset) og svc_power (hvilken tilstand er
 * vågen). 1.0's SYS_TIME-callbacks (ac_check.c:120-121) og CN-ISR'en på RA5 (On_Off_Control.c:
 * 235-239) er erstattet af tidsstempler, der sammenlignes i ticket (NFR-010, NFR-011).
 */
#include "app_core.h"
#include "svc/svc_system.h"
#include "svc/svc_power.h"
#include "svc/svc_debounce.h"
#include "svc/svc_settings.h"
#include "cfg/cfg_product.h"
#include "drv/drv_time.h"

/* Seneste AC-checks udfald og fejltilstanden (fejlskærmen står, til et reset eller et nyt check). */
static AppCore_AcVerdict_t s_acVerdict;
static bool                s_acFault;
/* Den setting, gentjekket skal matche. false = ingen setting (uprogrammeret): så er det nok, at
   venstre forsyning er der. */
static bool                s_haveExpected;
static uint8_t             s_expected;
/* Settingen kunne ikke læses ved checket: gentjekket læser den igen (#13.4). */
static bool                s_settingUnreadable;
static bool                s_ledOn;
static uint32_t            s_blinkSinceMs;
static uint32_t            s_recheckSinceMs;
static bool                s_resetRequested;   /* software-reset er udløst (returnerer på host) */

/* Bootloader-pinnen (FR-1100): debounce i de vågne tilstande, udløst højst én gang. */
static SvcDebounce_t       s_btlPin;
static bool                s_btlTriggered;

static void BtlPinRestart(uint32_t nowMs)
{
    /* Startniveau inaktivt: en pin, der allerede holdes, tæller fra første vågne sample. */
    SvcDebounce_Init(&s_btlPin, SVCDEBOUNCE_T_BTLPIN_MS, 0u, SVCDEBOUNCE_EDGE_RISING, false, nowMs);
}

void AppCore_Init(void)
{
    uint32_t now = DrvTime_NowMs();

    s_acVerdict      = APPCORE_AC_MATCH;
    s_acFault        = false;
    s_haveExpected   = false;
    s_expected       = CFG_PRODUCT_VOLTAGE_UNPROGRAMMED;
    s_settingUnreadable = false;
    s_ledOn          = false;
    s_blinkSinceMs   = now;
    s_recheckSinceMs = now;
    s_resetRequested = false;
    s_btlTriggered   = false;
    BtlPinRestart(now);
}

static void EnterFault(AppCore_AcVerdict_t verdict)
{
    uint32_t now = DrvTime_NowMs();

    s_acVerdict      = verdict;
    s_acFault        = true;
    s_ledOn          = false;
    s_blinkSinceMs   = now;
    s_recheckSinceMs = now;
    s_resetRequested = false;
    SvcSystem_SetStatusLed(false);   /* slukket ved indgangen, så blinket starter i fase (1.0 :1236) */
}

AppCore_AcResult_t AppCore_AcCheck(void)
{
    AppCore_AcResult_t r = { APPCORE_AC_MATCH, CFG_PRODUCT_VOLTAGE_HIGH, false };
    uint8_t stored     = CFG_PRODUCT_VOLTAGE_UNPROGRAMMED;
    bool storedReadOk  = (SvcSettings_LoadVoltageSetting(&stored) == SVCSETTINGS_OK);
    bool unprogrammed  = storedReadOk && (stored == CFG_PRODUCT_VOLTAGE_UNPROGRAMMED);

    if (unprogrammed)
    {
        /* Seeding kræver to ens læsninger af 0xFF: en enkelt fejllæsning må aldrig overskrive et
           programmeret felt. Afviger anden læsning, er settingen ulæselig. */
        uint8_t again = 0u;
        if ((SvcSettings_LoadVoltageSetting(&again) != SVCSETTINGS_OK)
            || (again != CFG_PRODUCT_VOLTAGE_UNPROGRAMMED))
        {
            storedReadOk = false;
            unprogrammed = false;
        }
    }

    if (storedReadOk && !unprogrammed && (stored != CFG_PRODUCT_VOLTAGE_LOW))
    {
        stored = CFG_PRODUCT_VOLTAGE_HIGH;   /* HIGH, eller korrupt byte læst som HIGH (1.0) */
    }
    bool settingValid = storedReadOk && !unprogrammed;

    s_acFault           = false;
    s_haveExpected      = settingValid;
    s_expected          = stored;
    s_settingUnreadable = !storedReadOk;

    bool leftPresent = SvcSystem_MeasureLeftSupplyPresent();
    r.measured       = SvcSystem_MeasureAcVariant();

    if (!leftPresent)
    {
        /* Venstre forsyning først (1.0 AC_ReadActualFromPins), og ingen seeding uden (§9.5). */
        r.verdict = APPCORE_AC_LEFT_MISSING;
        EnterFault(r.verdict);
        return r;
    }

    if (settingValid)
    {
        if (r.measured != stored)
        {
            r.verdict = APPCORE_AC_WRONG_VOLTAGE;   /* intet relæ, ingen tænding (FR-108) */
            EnterFault(r.verdict);
            return r;
        }
        r.verdict = APPCORE_AC_MATCH;
    }
    else if (unprogrammed)
    {
        /* §9.5-seedingen. Fejler skrivningen, står feltet stadig som uprogrammeret, og næste boot
           seeder igen; denne boot er afgjort på den målte værdi (D333). Fejlen meldes i seedSaved. */
        r.seedSaved = (SvcSettings_SaveVoltageSetting(r.measured) == SVCSETTINGS_OK);
        r.verdict   = APPCORE_AC_SEED;
    }
    else
    {
        /* Ulæselig setting (EEPROM-fejl): fejlskærm, intet relæ, ingen tænding, intet gemmes
           (svar 2026-12-02 på #13.4, hverken D333's DEGRADED eller 1.0's HIGH). En transient
           fejl slipper via gentjekket, som læser settingen igen. */
        r.verdict = APPCORE_AC_SETTING_UNREADABLE;
        EnterFault(r.verdict);
        return r;
    }

    SvcSystem_ApplyVoltageRelay(r.measured);
    s_acVerdict = r.verdict;
    return r;
}

bool AppCore_IsAcFault(void)
{
    return s_acFault;
}

AppCore_AcVerdict_t AppCore_GetAcVerdict(void)
{
    return s_acVerdict;
}

/* Gentjek på fejlskærmen: matcher nettet nu? (1.0 ac_check.c:156-171) */
static bool AcRecheckMatches(void)
{
    if (!SvcSystem_MeasureLeftSupplyPresent())
    {
        return false;
    }
    if (s_settingUnreadable)
    {
        /* Læs settingen igen (#13.4). Uprogrammeret giver reset, så næste boot seeder med sine
           to læsninger; en korrupt byte læses som HIGH, som i checket. */
        uint8_t stored = CFG_PRODUCT_VOLTAGE_UNPROGRAMMED;
        if (SvcSettings_LoadVoltageSetting(&stored) != SVCSETTINGS_OK)
        {
            /* Forsyningen er der, så fejlen er settingen (review af PR #47, punkt 1). */
            s_acVerdict = APPCORE_AC_SETTING_UNREADABLE;
            return false;
        }
        if (stored == CFG_PRODUCT_VOLTAGE_UNPROGRAMMED)
        {
            return true;
        }
        if (stored != CFG_PRODUCT_VOLTAGE_LOW)
        {
            stored = CFG_PRODUCT_VOLTAGE_HIGH;
        }
        /* Læsbar igen: herfra er det den almindelige mismatch-skærm, og gentjekket læser ikke
           EEPROM mere (review af PR #47, punkt 2). */
        s_settingUnreadable = false;
        s_haveExpected      = true;
        s_expected          = stored;
        if (SvcSystem_MeasureAcVariant() != stored)
        {
            s_acVerdict = APPCORE_AC_WRONG_VOLTAGE;
            return false;
        }
        return true;
    }
    return !s_haveExpected || (SvcSystem_MeasureAcVariant() == s_expected);
}

static void ServiceAcFault(uint32_t now)
{
    if ((uint32_t)(now - s_blinkSinceMs) >= APPCORE_AC_FAULT_BLINK_MS)
    {
        s_ledOn        = !s_ledOn;
        s_blinkSinceMs = now;
        SvcSystem_SetStatusLed(s_ledOn);
    }

    if (!s_resetRequested && ((uint32_t)(now - s_recheckSinceMs) >= APPCORE_AC_FAULT_RECHECK_MS))
    {
        s_recheckSinceMs = now;
        if (AcRecheckMatches())
        {
            /* Software-reset ved match (FR-108, 1.0 ac_check.c:156-171). Om enheden derefter tænder,
               afgøres af boot-beslutningen: app_boot søger efter knap, IR og 12V i 500 ms, også
               uden DSINT0, efter beslutningen på #13.3 (2026-12-02,
               test_Boot_AfterSoftwareReset_NotDsInt0_ButtonHeld_OnByButton). */
            s_resetRequested = true;
            SvcSystem_SoftwareReset();   /* returnerer ikke på target */
        }
    }
}

/* De vågne tilstande, hvor bootloader-pinnen polles (§9.59): fejlskærmen, boot-stien fra
   AC-checket til ON7 (STARTING) og RUNNING. Ikke OFF-sekvensen og standby. */
static bool IsBootloaderPollState(void)
{
    if (s_acFault)
    {
        return true;
    }
    SvcPower_State_t st = SvcPower_GetState();
    return (st == SVCPOWER_STARTING) || (st == SVCPOWER_RUNNING);
}

static void ServiceBootloaderPin(uint32_t now)
{
    if (s_btlTriggered)
    {
        return;
    }
    if (!IsBootloaderPollState())
    {
        BtlPinRestart(now);   /* et tryk før den vågne tilstand tæller ikke med */
        return;
    }
    if (SvcDebounce_Update(&s_btlPin, SvcSystem_IsBootloaderRequested(), now) == SVCDEBOUNCE_RISING)
    {
        AppCore_TriggerBootloader();
    }
}

void AppCore_Tick(void)
{
    uint32_t now = DrvTime_NowMs();

    ServiceBootloaderPin(now);   /* først: bootloaderen er udvejen også fra fejlskærmen */

    if (s_acFault)
    {
        ServiceAcFault(now);
    }
}

void AppCore_TriggerBootloader(void)
{
    /* Ingen mute og ingen OFF-sekvens før resettet (§10.7, D333 app_core.c:156-160). */
    s_btlTriggered = true;
    SvcSystem_ResetToBootloader();   /* returnerer ikke på target */
}

AppCore_Status_t AppCore_IncrementBootCount(void)
{
    uint16_t count = 0u;
    if (SvcSettings_LoadBootCount(&count) != SVCSETTINGS_OK)
    {
        /* Ulæselig (transient I²C2): skriv ikke, for en gættet værdi ville overskrive den rigtige. */
        return APPCORE_ERR_PERSIST;
    }
    if (count >= SVCSETTINGS_BOOTCOUNT_MAX)
    {
        return APPCORE_OK;   /* mættet: ingen skrivning, intet overløb til 0 eller til "tom" */
    }
    if (SvcSettings_SaveBootCount((uint16_t)(count + 1u)) != SVCSETTINGS_OK)
    {
        return APPCORE_ERR_PERSIST;
    }
    return APPCORE_OK;
}
