/*
 * test_app_core.c — TST-53 (AC-kontrol, begge fejlskærme) og TST-57 (bootloader-pinnen) (#13).
 *
 * Kører de rigtige services (svc_system, svc_power, svc_debounce) mod mock_drv_sysio og
 * mock_drv_time, som D333's test_app_core.c (@ fe1787d). Tiden styres absolut med TickAt.
 */
#include "unity.h"
#include "app/app_core.h"
#include "svc/svc_power.h"
#include "svc/svc_system.h"
#include "svc/svc_settings.h"
#include "cfg/cfg_settings.h"
#include "svc/svc_debounce.h"
#include "cfg/cfg_product.h"
#include "drv/drv_eeprom.h"
#include "mock_drv_time.h"
#include "mock_drv_sysio.h"
#include "mock_drv_eeprom.h"

#define AC_LOW   true    /* AC_RESULT-niveau for et LOW-net */
#define AC_HIGH  false

void setUp(void)
{
    MockDrvTime_Reset();
    MockDrvSysio_Reset();
    MockDrvEeprom_Reset();
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    SvcPower_Init();
    AppCore_Init();
}

static uint8_t PeekVoltage(void)
{
    uint8_t v = 0u;
    MockDrvEeprom_Peek(DRV_EEPROM_ADDR_VOLTAGE, &v, 1u);
    return v;
}

void tearDown(void) {}

static void TickAt(uint32_t ms)
{
    MockDrvTime_SetMs(ms);
    AppCore_Tick();
}

/* AC-check på tidspunktet t0 med settingen stored på 0x86 (readOk = false: læsningen fejler). */
static AppCore_AcResult_t CheckAt(uint32_t t0, bool readOk, uint8_t stored)
{
    if (readOk)
    {
        MockDrvEeprom_Seed(DRV_EEPROM_ADDR_VOLTAGE, &stored, 1u);
    }
    else
    {
        MockDrvEeprom_FailReadsAtAddr(DRV_EEPROM_ADDR_VOLTAGE);
    }
    MockDrvTime_SetMs(t0);
    return AppCore_AcCheck();
}

/* Bring app_core på fejlskærmen (forkert spænding) på tidspunktet t0. */
static void EnterWrongVoltageAt(uint32_t t0)
{
    MockDrvSysio_SetAcResult(AC_HIGH);
    AppCore_AcResult_t r = CheckAt(t0, true, CFG_PRODUCT_VOLTAGE_LOW);
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_WRONG_VOLTAGE, r.verdict);
}

/* ===================== AC-checket (FR-108, §9.4, §9.5) ===================== */

void test_AcCheck_StoredLowMeasuredLow_MatchAndRelayOn(void)
{
    MockDrvSysio_SetAcResult(AC_LOW);
    AppCore_AcResult_t r = CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_LOW);

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_MATCH, r.verdict);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, r.measured);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_FALSE(AppCore_IsAcFault());
}

void test_AcCheck_StoredHighMeasuredHigh_MatchAndRelayOff(void)
{
    MockDrvSysio_SetAcResult(AC_HIGH);
    AppCore_AcResult_t r = CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_HIGH);

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_MATCH, r.verdict);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_FALSE(AppCore_IsAcFault());
}

/* §9.5: første boot seeder den målte majoritetsværdi, og SP_RELAY sættes efter den. */
void test_AcCheck_Unprogrammed_SeedsMeasuredLow(void)
{
    MockDrvSysio_SetAcResult(AC_LOW);
    AppCore_AcResult_t r = CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_UNPROGRAMMED);

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_SEED, r.verdict);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, r.measured);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, PeekVoltage());   /* seedet på 0x86 */
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_FALSE(AppCore_IsAcFault());
}

void test_AcCheck_Unprogrammed_SeedsMeasuredHigh(void)
{
    MockDrvSysio_SetAcResult(AC_HIGH);
    AppCore_AcResult_t r = CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_UNPROGRAMMED);

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_SEED, r.verdict);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, r.measured);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, PeekVoltage());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_SP_RELAY));
}

void test_AcCheck_Seed_ReportsSaved(void)
{
    MockDrvSysio_SetAcResult(AC_LOW);
    AppCore_AcResult_t r = CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_UNPROGRAMMED);
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_SEED, r.verdict);
    TEST_ASSERT_TRUE(r.seedSaved);
}

/* En fejlet seeding ændrer ikke denne boots beslutning (D333), men meldes til kalderen. */
void test_AcCheck_SeedWriteFails_SeedNotSavedButRelay(void)
{
    MockDrvSysio_SetAcResult(AC_LOW);
    MockDrvEeprom_FailWriteAtAddrHit(DRV_EEPROM_ADDR_VOLTAGE, 1u);
    AppCore_AcResult_t r = CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_UNPROGRAMMED);

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_SEED, r.verdict);
    TEST_ASSERT_FALSE(r.seedSaved);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_UNPROGRAMMED, PeekVoltage());
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_FALSE(AppCore_IsAcFault());
}

/* Seeding kræver to ens læsninger af 0xFF. */
void test_AcCheck_Unprogrammed_ReadsTwiceBeforeSeeding(void)
{
    MockDrvSysio_SetAcResult(AC_HIGH);
    uint32_t before = MockDrvEeprom_GetReadCallCount();
    AppCore_AcResult_t r = CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_UNPROGRAMMED);
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_SEED, r.verdict);
    TEST_ASSERT_EQUAL_UINT32(before + 2u, MockDrvEeprom_GetReadCallCount());
}

void test_AcCheck_Programmed_ReadsOnce(void)
{
    MockDrvSysio_SetAcResult(AC_HIGH);
    uint32_t before = MockDrvEeprom_GetReadCallCount();
    (void)CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_HIGH);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, MockDrvEeprom_GetReadCallCount());
}

/* Første læsning 0xFF, anden LOW: ulæselig (fejlskærm, #13.4), intet seedes, feltet røres ikke. */
void test_AcCheck_SecondReadDiffers_UnreadableWithoutSeed(void)
{
    MockDrvSysio_SetAcResult(AC_HIGH);
    MockDrvEeprom_SetByteAfterReadHit(DRV_EEPROM_ADDR_VOLTAGE, 1u, CFG_PRODUCT_VOLTAGE_LOW);
    AppCore_AcResult_t r = CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_UNPROGRAMMED);

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_SETTING_UNREADABLE, r.verdict);
    TEST_ASSERT_FALSE(r.seedSaved);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, PeekVoltage());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_TRUE(AppCore_IsAcFault());
}

/* Første boot seeder, og næste tænding (nyt AC-check på samme net) giver MATCH uden skrivning. */
void test_AcCheck_SeedThenNextCheck_Match(void)
{
    MockDrvSysio_SetAcResult(AC_LOW);
    MockDrvTime_SetMs(0u);
    AppCore_AcResult_t r = AppCore_AcCheck();
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_SEED, r.verdict);
    uint32_t updates = MockDrvEeprom_GetUpdateCallCount();

    MockDrvTime_SetMs(100u);
    r = AppCore_AcCheck();
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_MATCH, r.verdict);
    TEST_ASSERT_EQUAL_UINT32(updates, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_FALSE(AppCore_IsAcFault());
}

/* Korrupt byte uden venstre forsyning: venstre-skærmen, intet gemmes; gentjekket forventer HIGH. */
void test_AcCheck_StoredCorruptLeftMissing_LeftScreenRecheckExpectsHigh(void)
{
    MockDrvSysio_SetAcReset(false);
    MockDrvSysio_SetAcResult(AC_LOW);
    AppCore_AcResult_t r = CheckAt(0u, true, 0x42u);
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_LEFT_MISSING, r.verdict);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT8(0x42u, PeekVoltage());

    MockDrvSysio_SetAcReset(true);          /* forsyningen kommer, men nettet er LOW */
    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());

    MockDrvSysio_SetAcResult(AC_HIGH);
    TickAt(2u * APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetSoftwareResetCount());
}

/* Uden SvcSettings_Init kan læsningen lykkes (tom chip), men skrivningen afvises (NOT_READY):
   SEED uden gemning, og tændingen afgøres stadig på den målte værdi. */
void test_AcCheck_WithoutSettingsInit_SeedNotSaved(void)
{
    MockDrvEeprom_Reset();   /* nulstil også Init fra setUp */
    MockDrvSysio_SetAcResult(AC_LOW);
    MockDrvTime_SetMs(0u);
    AppCore_AcResult_t r = AppCore_AcCheck();

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_SEED, r.verdict);
    TEST_ASSERT_FALSE(r.seedSaved);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_UNPROGRAMMED, PeekVoltage());
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_SP_RELAY));
}

/* Svar 2026-12-02 på #13.4: hverken D333's DEGRADED eller 1.0's HIGH. En ulæselig setting giver
   fejlskærmen (wrongAcVoltageScreen), intet relæ, ingen tænding, og intet gemmes. */
void test_AcCheck_ReadError_FaultWithoutRelay(void)
{
    MockDrvSysio_SetAcResult(AC_LOW);
    AppCore_AcResult_t r = CheckAt(0u, false, 0u);

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_SETTING_UNREADABLE, r.verdict);
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_SETTING_UNREADABLE, AppCore_GetAcVerdict());
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, r.measured);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_TRUE(AppCore_IsAcFault());
}

/* Gentjekket læser EEPROM igen hvert 200 ms. Så længe den er ulæselig, sker der intet reset. */
void test_AcFault_Unreadable_RecheckReadsAgainNoResetWhileUnreadable(void)
{
    MockDrvSysio_SetAcResult(AC_LOW);
    (void)CheckAt(0u, false, 0u);
    uint32_t reads = MockDrvEeprom_GetReadCallCount();

    TickAt(APPCORE_AC_FAULT_RECHECK_MS - 1u);
    TEST_ASSERT_EQUAL_UINT32(reads, MockDrvEeprom_GetReadCallCount());
    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(reads + 1u, MockDrvEeprom_GetReadCallCount());
    TickAt(10u * APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());
}

/* EEPROM svarer igen, og settingen matcher nettet: software-reset (ny boot afgør på ny). */
void test_AcFault_Unreadable_ResetWhenReadableAndMatches(void)
{
    MockDrvSysio_SetAcResult(AC_LOW);
    uint8_t low = CFG_PRODUCT_VOLTAGE_LOW;
    MockDrvEeprom_Seed(DRV_EEPROM_ADDR_VOLTAGE, &low, 1u);
    (void)CheckAt(0u, false, 0u);
    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());

    MockDrvEeprom_ClearReadFail();
    TickAt(2u * APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetSoftwareResetCount());
}

/* EEPROM svarer igen, men settingen matcher ikke nettet: fejlskærmen står, intet reset. */
void test_AcFault_Unreadable_NoResetWhenReadableButMismatch(void)
{
    MockDrvSysio_SetAcResult(AC_HIGH);
    uint8_t low = CFG_PRODUCT_VOLTAGE_LOW;
    MockDrvEeprom_Seed(DRV_EEPROM_ADDR_VOLTAGE, &low, 1u);
    (void)CheckAt(0u, false, 0u);
    MockDrvEeprom_ClearReadFail();
    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TickAt(5u * APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());
    TEST_ASSERT_TRUE(AppCore_IsAcFault());
}

/* Review af PR #47, punkt 2: kan settingen læses igen, men matcher den ikke nettet, skifter verdict
   til WRONG_VOLTAGE. Derefter læser gentjekket ikke EEPROM mere og opfører sig som den almindelige
   mismatch-skærm: reset, når nettet matcher den læste setting. */
void test_AcFault_Unreadable_ReadableMismatch_BecomesWrongVoltageAndStopsReading(void)
{
    MockDrvSysio_SetAcResult(AC_HIGH);
    uint8_t low = CFG_PRODUCT_VOLTAGE_LOW;
    MockDrvEeprom_Seed(DRV_EEPROM_ADDR_VOLTAGE, &low, 1u);
    (void)CheckAt(0u, false, 0u);
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_SETTING_UNREADABLE, AppCore_GetAcVerdict());

    MockDrvEeprom_ClearReadFail();
    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_WRONG_VOLTAGE, AppCore_GetAcVerdict());
    TEST_ASSERT_TRUE(AppCore_IsAcFault());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());

    uint32_t reads = MockDrvEeprom_GetReadCallCount();
    TickAt(2u * APPCORE_AC_FAULT_RECHECK_MS);
    TickAt(3u * APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(reads, MockDrvEeprom_GetReadCallCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());

    MockDrvSysio_SetAcResult(AC_LOW);       /* nettet matcher nu den læste setting */
    TickAt(4u * APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetSoftwareResetCount());
    TEST_ASSERT_EQUAL_UINT32(reads, MockDrvEeprom_GetReadCallCount());
}

/* EEPROM svarer igen med et uprogrammeret felt: reset, så næste boot seeder (med to læsninger).
   LOW-net: på et HIGH-net ville 0xFF læst som HIGH også give reset, så 0xFF-grenen var utestet. */
void test_AcFault_Unreadable_ResetWhenReadableAndUnprogrammed(void)
{
    MockDrvSysio_SetAcResult(AC_LOW);
    (void)CheckAt(0u, false, 0u);   /* tom chip: feltet er 0xFF */
    MockDrvEeprom_ClearReadFail();
    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetSoftwareResetCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());   /* gentjekket seeder ikke */
}

/* EEPROM svarer igen med en korrupt byte: den læses som HIGH (1.0), så et HIGH-net giver reset. */
void test_AcFault_Unreadable_ReadableCorrupt_HighNet_Reset(void)
{
    MockDrvSysio_SetAcResult(AC_HIGH);
    uint8_t corrupt = 0x42u;
    MockDrvEeprom_Seed(DRV_EEPROM_ADDR_VOLTAGE, &corrupt, 1u);
    (void)CheckAt(0u, false, 0u);
    MockDrvEeprom_ClearReadFail();
    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetSoftwareResetCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT8(0x42u, PeekVoltage());
}

/* Venstre forsyning mangler og settingen er ulæselig: forsyningen alene er ikke nok til et reset.
   Review af PR #47, punkt 1: når forsyningen kommer, men EEPROM stadig fejler, skifter verdict til
   SETTING_UNREADABLE (wrongAcVoltageScreen). */
void test_AcFault_LeftMissingUnreadable_RecheckNeedsReadableSetting(void)
{
    MockDrvSysio_SetAcReset(false);
    MockDrvSysio_SetAcResult(AC_LOW);
    uint8_t low = CFG_PRODUCT_VOLTAGE_LOW;
    MockDrvEeprom_Seed(DRV_EEPROM_ADDR_VOLTAGE, &low, 1u);
    AppCore_AcResult_t r = CheckAt(0u, false, 0u);
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_LEFT_MISSING, r.verdict);

    TickAt(APPCORE_AC_FAULT_RECHECK_MS);    /* forsyningen mangler stadig: verdict står */
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_LEFT_MISSING, AppCore_GetAcVerdict());

    MockDrvSysio_SetAcReset(true);
    TickAt(2u * APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_SETTING_UNREADABLE, AppCore_GetAcVerdict());
    TEST_ASSERT_TRUE(AppCore_IsAcFault());

    MockDrvEeprom_ClearReadFail();
    TickAt(3u * APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetSoftwareResetCount());
}

/* 1.0 (voltageSetting.h:26-28): en korrupt byte læses som HIGH. På et HIGH-net: match, intet gemmes. */
void test_AcCheck_StoredCorrupt_HighNet_MatchAsHigh(void)
{
    MockDrvSysio_SetAcResult(AC_HIGH);
    AppCore_AcResult_t r = CheckAt(0u, true, 0x42u);

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_MATCH, r.verdict);
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_EQUAL_UINT8(0x42u, PeekVoltage());
    TEST_ASSERT_FALSE(AppCore_IsAcFault());
}

/* Fail-safe: en korrupt byte på et LOW-net giver mismatch-skærmen, ikke en tænding. */
void test_AcCheck_StoredCorrupt_LowNet_WrongVoltage(void)
{
    MockDrvSysio_SetAcResult(AC_LOW);
    AppCore_AcResult_t r = CheckAt(0u, true, 0x42u);

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_WRONG_VOLTAGE, r.verdict);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_TRUE(AppCore_IsAcFault());
}

/* Gentjekket med en korrupt byte forventer HIGH. */
void test_AcFault_StoredCorrupt_ResetWhenNetIsHigh(void)
{
    MockDrvSysio_SetAcResult(AC_LOW);
    (void)CheckAt(0u, true, 0x42u);
    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());

    MockDrvSysio_SetAcResult(AC_HIGH);
    TickAt(2u * APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetSoftwareResetCount());
}

/* 1.0 On_Off_Control.c:1236: LED'en slukkes ved indgangen, så blinket starter i fase. */
void test_AcFault_EntryTurnsLedOff(void)
{
    SvcSystem_SetStatusLed(true);
    EnterWrongVoltageAt(0u);
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_ONSTBY_LED));
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_ONSTBY_LED));

    TickAt(APPCORE_AC_FAULT_BLINK_MS);
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_ONSTBY_LED));
}

void test_AcCheck_Mismatch_WrongVoltageWithoutRelay(void)
{
    MockDrvSysio_SetAcResult(AC_LOW);
    AppCore_AcResult_t r = CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_HIGH);

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_WRONG_VOLTAGE, r.verdict);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, r.measured);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_TRUE(AppCore_IsAcFault());
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_WRONG_VOLTAGE, AppCore_GetAcVerdict());
}

/* Venstre forsyning afgøres før spændingen (1.0 AC_ReadActualFromPins). */
void test_AcCheck_LeftMissing_LeftScreenEvenWhenVoltageMatches(void)
{
    MockDrvSysio_SetAcReset(false);
    MockDrvSysio_SetAcResult(AC_LOW);
    AppCore_AcResult_t r = CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_LOW);

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_LEFT_MISSING, r.verdict);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_TRUE(AppCore_IsAcFault());
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_LEFT_MISSING, AppCore_GetAcVerdict());
}

/* §9.5: ingen seeding uden venstre forsyning. */
void test_AcCheck_LeftMissingUnprogrammed_NoSeed(void)
{
    MockDrvSysio_SetAcReset(false);
    AppCore_AcResult_t r = CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_UNPROGRAMMED);

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_LEFT_MISSING, r.verdict);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_UNPROGRAMMED, PeekVoltage());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_TRUE(AppCore_IsAcFault());
}

void test_AcCheck_LeftMissingUnreadable_StillLeftScreen(void)
{
    MockDrvSysio_SetAcReset(false);
    AppCore_AcResult_t r = CheckAt(0u, false, 0u);

    TEST_ASSERT_EQUAL_INT(APPCORE_AC_LEFT_MISSING, r.verdict);
    TEST_ASSERT_TRUE(AppCore_IsAcFault());
}

/* §9.4: ét fejl-sample på AC_RESET eller AC_RESULT vipper ikke beslutningen. */
void test_AcCheck_SingleGlitchOnBothPins_StillMatch(void)
{
    static const bool k_Reset[SVCSYSTEM_AC_SAMPLE_COUNT]  = { true, true, false, true, true,
                                                              true, true, true, true };
    static const bool k_Result[SVCSYSTEM_AC_SAMPLE_COUNT] = { AC_LOW, AC_LOW, AC_LOW, AC_HIGH,
                                                              AC_LOW, AC_LOW, AC_LOW, AC_LOW, AC_LOW };
    MockDrvSysio_QueueAcReset(k_Reset, SVCSYSTEM_AC_SAMPLE_COUNT);
    MockDrvSysio_QueueAcResult(k_Result, SVCSYSTEM_AC_SAMPLE_COUNT);
    MockDrvSysio_SetAcResult(AC_LOW);

    AppCore_AcResult_t r = CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_LOW);
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_MATCH, r.verdict);
}

/* Et nyt AC-check (ny tænding efter reset) forlader fejltilstanden ved match. */
void test_AcCheck_MatchAfterFault_ClearsFault(void)
{
    EnterWrongVoltageAt(0u);
    MockDrvSysio_SetAcResult(AC_LOW);
    AppCore_AcResult_t r = CheckAt(10u, true, CFG_PRODUCT_VOLTAGE_LOW);
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_MATCH, r.verdict);
    TEST_ASSERT_FALSE(AppCore_IsAcFault());
}

/* ===================== Fejlskærmen: blink og gentjek ===================== */

void test_AcFault_LedTogglesEvery1000Ms(void)
{
    EnterWrongVoltageAt(5000u);
    uint32_t writes = MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_ONSTBY_LED);

    TickAt(5000u + APPCORE_AC_FAULT_BLINK_MS - 1u);
    TEST_ASSERT_EQUAL_UINT32(writes, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_ONSTBY_LED));

    TickAt(5000u + APPCORE_AC_FAULT_BLINK_MS);
    TEST_ASSERT_EQUAL_UINT32(writes + 1u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_ONSTBY_LED));
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_ONSTBY_LED));

    TickAt(5000u + (2u * APPCORE_AC_FAULT_BLINK_MS) - 1u);
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_ONSTBY_LED));

    TickAt(5000u + (2u * APPCORE_AC_FAULT_BLINK_MS));
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_ONSTBY_LED));
    TEST_ASSERT_EQUAL_UINT32(writes + 2u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_ONSTBY_LED));
}

/* Et forsinket tick må ikke give flere skift i træk (intervallet måles fra seneste skift). */
void test_AcFault_LateTick_TogglesOnlyOnce(void)
{
    EnterWrongVoltageAt(0u);
    uint32_t writes = MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_ONSTBY_LED);

    TickAt(3500u);
    TEST_ASSERT_EQUAL_UINT32(writes + 1u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_ONSTBY_LED));
    TickAt(3501u);
    TEST_ASSERT_EQUAL_UINT32(writes + 1u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_ONSTBY_LED));
}

void test_AcFault_RechecksEvery200Ms(void)
{
    EnterWrongVoltageAt(0u);
    uint32_t reads = MockDrvSysio_GetAcResultReadCount();

    TickAt(APPCORE_AC_FAULT_RECHECK_MS - 1u);
    TEST_ASSERT_EQUAL_UINT32(reads, MockDrvSysio_GetAcResultReadCount());

    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(reads + SVCSYSTEM_AC_SAMPLE_COUNT, MockDrvSysio_GetAcResultReadCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());

    TickAt((2u * APPCORE_AC_FAULT_RECHECK_MS) - 1u);
    TEST_ASSERT_EQUAL_UINT32(reads + SVCSYSTEM_AC_SAMPLE_COUNT, MockDrvSysio_GetAcResultReadCount());
    TickAt(2u * APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(reads + (2u * SVCSYSTEM_AC_SAMPLE_COUNT),
                             MockDrvSysio_GetAcResultReadCount());
    TEST_ASSERT_TRUE(AppCore_IsAcFault());
}

void test_AcFault_WrongVoltageThenMatch_SoftwareResetOnce(void)
{
    EnterWrongVoltageAt(0u);
    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());

    MockDrvSysio_SetAcResult(AC_LOW);   /* nettet matcher nu settingen */
    TickAt(2u * APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetSoftwareResetCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_SP_RELAY));

    /* Host: resettet returnerer; der må ikke komme flere. */
    TickAt(3u * APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetSoftwareResetCount());
}

void test_AcFault_LeftMissingThenPresentAndMatch_SoftwareReset(void)
{
    MockDrvSysio_SetAcReset(false);
    MockDrvSysio_SetAcResult(AC_HIGH);
    (void)CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_HIGH);

    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());

    MockDrvSysio_SetAcReset(true);
    TickAt(2u * APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetSoftwareResetCount());
}

/* Venstre forsyning kommer, men spændingen afviger: intet reset (næste boot ville vise fejl). */
void test_AcFault_LeftMissingThenPresentButMismatch_NoReset(void)
{
    MockDrvSysio_SetAcReset(false);
    MockDrvSysio_SetAcResult(AC_HIGH);
    (void)CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_LOW);

    MockDrvSysio_SetAcReset(true);
    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());
    TEST_ASSERT_TRUE(AppCore_IsAcFault());
}

/* Uprogrammeret setting uden venstre forsyning: reset, så snart forsyningen er der (seedes ved
   næste boot, §9.5). */
void test_AcFault_LeftMissingUnprogrammed_ResetWhenPresent(void)
{
    MockDrvSysio_SetAcReset(false);
    (void)CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_UNPROGRAMMED);

    MockDrvSysio_SetAcReset(true);
    MockDrvSysio_SetAcResult(AC_LOW);
    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetSoftwareResetCount());
}

/* Spændingen matcher, men venstre forsyning falder ud under gentjekket: intet reset. */
void test_AcFault_MatchButLeftDropped_NoReset(void)
{
    EnterWrongVoltageAt(0u);
    MockDrvSysio_SetAcResult(AC_LOW);
    MockDrvSysio_SetAcReset(false);
    TickAt(APPCORE_AC_FAULT_RECHECK_MS);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());
}

void test_NoFault_TickNeitherBlinksNorRechecks(void)
{
    MockDrvSysio_SetAcResult(AC_LOW);
    (void)CheckAt(0u, true, CFG_PRODUCT_VOLTAGE_LOW);
    uint32_t reads = MockDrvSysio_GetAcResultReadCount();

    TickAt(10000u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_ONSTBY_LED));
    TEST_ASSERT_EQUAL_UINT32(reads, MockDrvSysio_GetAcResultReadCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());
}

/* ===================== Bootloader-pinnen (FR-1100, §9.59, TIM-22) ===================== */

/* Hold pinnen aktiv fra t0 og tick hvert ms til og med t0 + ms. */
static void HoldPinFor(uint32_t t0, uint32_t ms)
{
    MockDrvSysio_SetActivateBootloader(true);
    for (uint32_t t = 0u; t <= ms; t++)
    {
        TickAt(t0 + t);
    }
}

static void StartOnAt(uint32_t t0)
{
    MockDrvTime_SetMs(t0);
    SvcPower_RequestOn();
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STARTING, SvcPower_GetState());
}

void test_BtlPin_DuringStartup_TriggersAfterDebounce(void)
{
    StartOnAt(100u);
    HoldPinFor(100u, SVCDEBOUNCE_T_BTLPIN_MS - 1u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetBootloaderResetCount());

    TickAt(100u + SVCDEBOUNCE_T_BTLPIN_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetBootloaderResetCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());
}

void test_BtlPin_HeldLonger_TriggersOnlyOnce(void)
{
    StartOnAt(0u);
    HoldPinFor(0u, 200u);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetBootloaderResetCount());
}

/* Et prel under 20 ms udløser ikke, og et nyt tryk kræver igen 20 ms (§9.59). */
void test_BtlPin_ShortPulse_DoesNotTrigger(void)
{
    StartOnAt(0u);
    HoldPinFor(0u, SVCDEBOUNCE_T_BTLPIN_MS - 1u);
    MockDrvSysio_SetActivateBootloader(false);
    TickAt(SVCDEBOUNCE_T_BTLPIN_MS);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetBootloaderResetCount());

    HoldPinFor(50u, SVCDEBOUNCE_T_BTLPIN_MS - 1u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetBootloaderResetCount());
    TickAt(50u + SVCDEBOUNCE_T_BTLPIN_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetBootloaderResetCount());
}

void test_BtlPin_InRunning_Triggers(void)
{
    StartOnAt(0u);
    for (uint32_t t = 0u; t <= 30000u; t += 100u)
    {
        MockDrvTime_SetMs(t);
        SvcPower_Tick();
    }
    TEST_ASSERT_EQUAL_INT(SVCPOWER_RUNNING, SvcPower_GetState());

    HoldPinFor(40000u, SVCDEBOUNCE_T_BTLPIN_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetBootloaderResetCount());
}

void test_BtlPin_OnAcFaultScreen_Triggers(void)
{
    EnterWrongVoltageAt(0u);
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STANDBY, SvcPower_GetState());
    HoldPinFor(10u, SVCDEBOUNCE_T_BTLPIN_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetBootloaderResetCount());
}

/* Standby er ikke en vågen tilstand: BTL 1.0 læser selv RA5 ved næste reset (§9.59). */
void test_BtlPin_InStandby_Ignored(void)
{
    HoldPinFor(0u, 500u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetBootloaderResetCount());
}

void test_BtlPin_InOffSequence_Ignored(void)
{
    StartOnAt(0u);
    MockDrvTime_SetMs(3000u);
    SvcPower_Tick();
    SvcPower_Tick();
    SvcPower_Tick();
    SvcPower_RequestOff(SVCPOWER_OFF_LINK);
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STOPPING, SvcPower_GetState());

    HoldPinFor(3000u, 100u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetBootloaderResetCount());
}

/* En pin holdt fra standby tæller først fra den vågne tilstand: 20 ms efter ON1, ikke straks. */
void test_BtlPin_HeldFromStandby_CountsFromStartup(void)
{
    HoldPinFor(0u, 1000u);
    StartOnAt(1000u);
    TickAt(1000u);
    TickAt(1000u + SVCDEBOUNCE_T_BTLPIN_MS - 1u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetBootloaderResetCount());
    TickAt(1000u + SVCDEBOUNCE_T_BTLPIN_MS);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetBootloaderResetCount());
}

void test_TriggerBootloader_ResetsToBootloaderWithoutOff(void)
{
    StartOnAt(0u);
    AppCore_TriggerBootloader();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetBootloaderResetCount());
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STARTING, SvcPower_GetState());   /* ingen ordnet OFF (§10.7) */
}

static void SeedBootCount(uint16_t n)
{
    const uint8_t raw[2] = { (uint8_t)n, (uint8_t)(n >> 8) };
    MockDrvEeprom_Seed(DRV_EEPROM_ADDR_BOOTCOUNT, raw, sizeof raw);
}

static uint16_t PeekBootCount(void)
{
    uint8_t raw[2] = { 0u, 0u };
    MockDrvEeprom_Peek(DRV_EEPROM_ADDR_BOOTCOUNT, raw, sizeof raw);
    return (uint16_t)((uint16_t)raw[0] | ((uint16_t)raw[1] << 8));
}

/* ===================== Boot-tælleren (FR-1303, §9.40, #16) ===================== */

void test_IncrementBootCount_TomTaellerBliver1(void)
{
    TEST_ASSERT_EQUAL(APPCORE_OK, AppCore_IncrementBootCount());
    TEST_ASSERT_EQUAL_UINT16(1u, PeekBootCount());
}

void test_IncrementBootCount_TaellerEnOp(void)
{
    SeedBootCount(0x01FFu);
    TEST_ASSERT_EQUAL(APPCORE_OK, AppCore_IncrementBootCount());
    TEST_ASSERT_EQUAL_UINT16(0x0200u, PeekBootCount());
}

void test_IncrementBootCount_MaetterPaa0xFFFE(void)
{
    SeedBootCount(0xFFFEu);
    TEST_ASSERT_EQUAL(APPCORE_OK, AppCore_IncrementBootCount());
    TEST_ASSERT_EQUAL_UINT16(0xFFFEu, PeekBootCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetWriteCallCount());
}

void test_IncrementBootCount_UlaeseligSkriverIkke(void)
{
    SeedBootCount(9u);
    MockDrvEeprom_FailReadsAtAddr(DRV_EEPROM_ADDR_BOOTCOUNT);
    TEST_ASSERT_EQUAL(APPCORE_ERR_PERSIST, AppCore_IncrementBootCount());
    TEST_ASSERT_EQUAL_UINT16(9u, PeekBootCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetWriteCallCount());
}

void test_IncrementBootCount_SkrivefejlMeldes(void)
{
    SeedBootCount(9u);
    MockDrvEeprom_FailWriteAtAddrHit(DRV_EEPROM_ADDR_BOOTCOUNT, 1u);
    TEST_ASSERT_EQUAL(APPCORE_ERR_PERSIST, AppCore_IncrementBootCount());
    TEST_ASSERT_EQUAL_UINT16(9u, PeekBootCount());
}

void test_IncrementBootCount_KraeverIkkeIndlaesteSettings(void)
{
    /* Selvstændigt felt uden persist-guard ([D333]): tællingen sker før/uden SvcSettings_Load. */
    CfgSettings_Init();
    TEST_ASSERT_FALSE(CfgSettings_IsLoaded());
    TEST_ASSERT_EQUAL(APPCORE_OK, AppCore_IncrementBootCount());
    TEST_ASSERT_EQUAL_UINT16(1u, PeekBootCount());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AcCheck_StoredLowMeasuredLow_MatchAndRelayOn);
    RUN_TEST(test_AcCheck_StoredHighMeasuredHigh_MatchAndRelayOff);
    RUN_TEST(test_AcCheck_Unprogrammed_SeedsMeasuredLow);
    RUN_TEST(test_AcCheck_Unprogrammed_SeedsMeasuredHigh);
    RUN_TEST(test_AcCheck_Seed_ReportsSaved);
    RUN_TEST(test_AcCheck_SeedWriteFails_SeedNotSavedButRelay);
    RUN_TEST(test_AcCheck_Unprogrammed_ReadsTwiceBeforeSeeding);
    RUN_TEST(test_AcCheck_Programmed_ReadsOnce);
    RUN_TEST(test_AcCheck_SecondReadDiffers_UnreadableWithoutSeed);
    RUN_TEST(test_AcCheck_SeedThenNextCheck_Match);
    RUN_TEST(test_AcCheck_StoredCorruptLeftMissing_LeftScreenRecheckExpectsHigh);
    RUN_TEST(test_AcCheck_WithoutSettingsInit_SeedNotSaved);
    RUN_TEST(test_AcCheck_ReadError_FaultWithoutRelay);
    RUN_TEST(test_AcFault_Unreadable_RecheckReadsAgainNoResetWhileUnreadable);
    RUN_TEST(test_AcFault_Unreadable_ResetWhenReadableAndMatches);
    RUN_TEST(test_AcFault_Unreadable_NoResetWhenReadableButMismatch);
    RUN_TEST(test_AcFault_Unreadable_ReadableMismatch_BecomesWrongVoltageAndStopsReading);
    RUN_TEST(test_AcFault_Unreadable_ResetWhenReadableAndUnprogrammed);
    RUN_TEST(test_AcFault_Unreadable_ReadableCorrupt_HighNet_Reset);
    RUN_TEST(test_AcFault_LeftMissingUnreadable_RecheckNeedsReadableSetting);
    RUN_TEST(test_AcCheck_StoredCorrupt_HighNet_MatchAsHigh);
    RUN_TEST(test_AcCheck_StoredCorrupt_LowNet_WrongVoltage);
    RUN_TEST(test_AcFault_StoredCorrupt_ResetWhenNetIsHigh);
    RUN_TEST(test_AcFault_EntryTurnsLedOff);
    RUN_TEST(test_AcCheck_Mismatch_WrongVoltageWithoutRelay);
    RUN_TEST(test_AcCheck_LeftMissing_LeftScreenEvenWhenVoltageMatches);
    RUN_TEST(test_AcCheck_LeftMissingUnprogrammed_NoSeed);
    RUN_TEST(test_AcCheck_LeftMissingUnreadable_StillLeftScreen);
    RUN_TEST(test_AcCheck_SingleGlitchOnBothPins_StillMatch);
    RUN_TEST(test_AcCheck_MatchAfterFault_ClearsFault);
    RUN_TEST(test_AcFault_LedTogglesEvery1000Ms);
    RUN_TEST(test_AcFault_LateTick_TogglesOnlyOnce);
    RUN_TEST(test_AcFault_RechecksEvery200Ms);
    RUN_TEST(test_AcFault_WrongVoltageThenMatch_SoftwareResetOnce);
    RUN_TEST(test_AcFault_LeftMissingThenPresentAndMatch_SoftwareReset);
    RUN_TEST(test_AcFault_LeftMissingThenPresentButMismatch_NoReset);
    RUN_TEST(test_AcFault_LeftMissingUnprogrammed_ResetWhenPresent);
    RUN_TEST(test_AcFault_MatchButLeftDropped_NoReset);
    RUN_TEST(test_NoFault_TickNeitherBlinksNorRechecks);
    RUN_TEST(test_BtlPin_DuringStartup_TriggersAfterDebounce);
    RUN_TEST(test_BtlPin_HeldLonger_TriggersOnlyOnce);
    RUN_TEST(test_BtlPin_ShortPulse_DoesNotTrigger);
    RUN_TEST(test_BtlPin_InRunning_Triggers);
    RUN_TEST(test_BtlPin_OnAcFaultScreen_Triggers);
    RUN_TEST(test_BtlPin_InStandby_Ignored);
    RUN_TEST(test_BtlPin_InOffSequence_Ignored);
    RUN_TEST(test_BtlPin_HeldFromStandby_CountsFromStartup);
    RUN_TEST(test_TriggerBootloader_ResetsToBootloaderWithoutOff);
    RUN_TEST(test_IncrementBootCount_TomTaellerBliver1);
    RUN_TEST(test_IncrementBootCount_TaellerEnOp);
    RUN_TEST(test_IncrementBootCount_MaetterPaa0xFFFE);
    RUN_TEST(test_IncrementBootCount_UlaeseligSkriverIkke);
    RUN_TEST(test_IncrementBootCount_SkrivefejlMeldes);
    RUN_TEST(test_IncrementBootCount_KraeverIkkeIndlaesteSettings);
    return UNITY_END();
}
