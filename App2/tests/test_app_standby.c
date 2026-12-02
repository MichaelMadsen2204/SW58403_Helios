/*
 * test_app_standby.c — Auto Standby (#10, TST-58's Auto Standby-del): normalisering, default og
 * fabriksreset = OFF, nedtælling kun i RUNNING, udløb præcis én gang, nulstilling ved betjening,
 * advarslen de sidste 30 s og wrap. PRD FR-107, FR-815, FR-816, TIM-24, TIM-25.
 */
#include "unity.h"
#include "mock_drv_time.h"
#include "mock_drv_eeprom.h"
#include "app/app_standby.h"
#include "cfg/cfg_settings.h"
#include "svc/svc_settings.h"

#define ONE_HOUR_MS  APPSTANDBY_MS_PER_HOUR
#define WARN_MS      APPSTANDBY_WARN_MS

/* Blank EEPROM → defaults indlæst (loaded), som efter første boot. */
static void LoadBlank(void)
{
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
}

/* Spol frem og tick i RUNNING. Returnerer Tick's resultat. */
static bool AdvanceAndTick(uint32_t ms)
{
    MockDrvTime_AdvanceMs(ms);
    return AppStandby_Tick(true);
}

void setUp(void)
{
    MockDrvTime_Reset();
    MockDrvEeprom_Reset();
    CfgSettings_Init();
    AppStandby_Init();
    LoadBlank();
}

void tearDown(void) {}

/* ===== Indstillingen ===== */

void test_AppStandby_DefaultAfterBlankEepromIsOff(void)
{
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AUTOSTBY_OFF, AppStandby_GetTimeoutHours());
}

void test_AppStandby_SetTimeoutHoursNormalizes(void)
{
    AppStandby_SetTimeoutHours(1u);
    TEST_ASSERT_EQUAL_UINT8(1u, AppStandby_GetTimeoutHours());
    AppStandby_SetTimeoutHours(10u);
    TEST_ASSERT_EQUAL_UINT8(10u, AppStandby_GetTimeoutHours());
    AppStandby_SetTimeoutHours(11u);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AUTOSTBY_OFF, AppStandby_GetTimeoutHours());
    AppStandby_SetTimeoutHours(0xFFu);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AUTOSTBY_OFF, AppStandby_GetTimeoutHours());
    AppStandby_SetTimeoutHours(0u);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AUTOSTBY_OFF, AppStandby_GetTimeoutHours());
}

void test_AppStandby_SavePersistsTo0x0E(void)
{
    AppStandby_SetTimeoutHours(3u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, AppStandby_Save());

    uint8_t b = 0u;
    MockDrvEeprom_Peek(0x0Eu, &b, 1u);
    TEST_ASSERT_EQUAL_HEX8(3u, b);
}

void test_AppStandby_SaveBeforeLoadFails(void)
{
    CfgSettings_Init();   /* loaded = false */
    AppStandby_SetTimeoutHours(3u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_NOT_LOADED, AppStandby_Save());
}

/* Review af PR #36: kalderen skal kunne skelne NOT_LOADED fra en EEPROM-fejl (CONVENTIONS §6). */
void test_AppStandby_SavePropagatesEepromError(void)
{
    AppStandby_SetTimeoutHours(3u);
    MockDrvEeprom_FailWriteAtAddrHit(0x00u, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, AppStandby_Save());
}

void test_AppStandby_FactoryResetGivesOff(void)
{
    AppStandby_SetTimeoutHours(5u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, AppStandby_Save());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_FactoryReset());
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AUTOSTBY_OFF, AppStandby_GetTimeoutHours());
}

/* ===== Nedtællingen ===== */

void test_AppStandby_OffNeverExpires(void)
{
    TEST_ASSERT_FALSE(AppStandby_Tick(true));
    TEST_ASSERT_FALSE(AdvanceAndTick(11u * ONE_HOUR_MS));
    TEST_ASSERT_FALSE(AppStandby_IsWarningActive());
}

void test_AppStandby_ExpiresAfterTimeoutInRunning(void)
{
    AppStandby_SetTimeoutHours(1u);
    TEST_ASSERT_FALSE(AppStandby_Tick(true));
    TEST_ASSERT_FALSE(AdvanceAndTick(ONE_HOUR_MS - 1u));
    TEST_ASSERT_TRUE(AdvanceAndTick(1u));
}

void test_AppStandby_ExpiresOnlyOncePerRunningPeriod(void)
{
    AppStandby_SetTimeoutHours(1u);
    (void)AppStandby_Tick(true);
    TEST_ASSERT_TRUE(AdvanceAndTick(ONE_HOUR_MS));
    TEST_ASSERT_FALSE(AdvanceAndTick(1u));
    AppStandby_NoteActivity();
    TEST_ASSERT_FALSE(AdvanceAndTick(2u * ONE_HOUR_MS));
}

/* #17: GUI skelner udløb fra annullering, når advarslen forsvinder (§9.36). */
void test_AppStandby_IsExpiredFromExpiryUntilRunningEnds(void)
{
    AppStandby_SetTimeoutHours(1u);
    (void)AppStandby_Tick(true);
    TEST_ASSERT_FALSE(AdvanceAndTick(ONE_HOUR_MS - 1u));
    TEST_ASSERT_FALSE(AppStandby_IsExpired());
    TEST_ASSERT_TRUE(AdvanceAndTick(1u));
    TEST_ASSERT_TRUE(AppStandby_IsExpired());
    TEST_ASSERT_FALSE(AppStandby_IsWarningActive());
    (void)AdvanceAndTick(1u);
    TEST_ASSERT_TRUE(AppStandby_IsExpired());
    (void)AppStandby_Tick(false);
    TEST_ASSERT_FALSE(AppStandby_IsExpired());
}

/* En annulleret advarsel er ikke et udløb. */
void test_AppStandby_CancelledWarningIsNotExpired(void)
{
    AppStandby_SetTimeoutHours(1u);
    (void)AppStandby_Tick(true);
    (void)AdvanceAndTick(ONE_HOUR_MS - WARN_MS);
    TEST_ASSERT_TRUE(AppStandby_IsWarningActive());
    AppStandby_NoteActivity();
    (void)AdvanceAndTick(1u);
    TEST_ASSERT_FALSE(AppStandby_IsWarningActive());
    TEST_ASSERT_FALSE(AppStandby_IsExpired());
}

void test_AppStandby_NoCountdownOutsideRunning(void)
{
    AppStandby_SetTimeoutHours(1u);
    TEST_ASSERT_FALSE(AppStandby_Tick(false));
    MockDrvTime_AdvanceMs(2u * ONE_HOUR_MS);
    TEST_ASSERT_FALSE(AppStandby_Tick(false));
    TEST_ASSERT_FALSE(AppStandby_IsWarningActive());

    /* Indtræden i RUNNING giver et fuldt vindue fra nu. */
    TEST_ASSERT_FALSE(AppStandby_Tick(true));
    TEST_ASSERT_FALSE(AdvanceAndTick(ONE_HOUR_MS - 1u));
    TEST_ASSERT_TRUE(AdvanceAndTick(1u));
}

void test_AppStandby_NewRunningPeriodRearmsAfterExpiry(void)
{
    AppStandby_SetTimeoutHours(1u);
    (void)AppStandby_Tick(true);
    TEST_ASSERT_TRUE(AdvanceAndTick(ONE_HOUR_MS));
    TEST_ASSERT_FALSE(AppStandby_Tick(false));   /* OFF-sekvens */
    TEST_ASSERT_FALSE(AppStandby_Tick(true));    /* tændt igen */
    TEST_ASSERT_TRUE(AdvanceAndTick(ONE_HOUR_MS));
}

void test_AppStandby_ActivityResetsCountdown(void)
{
    AppStandby_SetTimeoutHours(2u);
    (void)AppStandby_Tick(true);
    TEST_ASSERT_FALSE(AdvanceAndTick(ONE_HOUR_MS));
    AppStandby_NoteActivity();
    TEST_ASSERT_FALSE(AdvanceAndTick(0u));
    TEST_ASSERT_FALSE(AdvanceAndTick(2u * ONE_HOUR_MS - 1u));
    TEST_ASSERT_TRUE(AdvanceAndTick(1u));
}

void test_AppStandby_ActivityOutsideRunningIsDropped(void)
{
    AppStandby_SetTimeoutHours(1u);
    AppStandby_NoteActivity();
    (void)AppStandby_Tick(false);
    TEST_ASSERT_FALSE(AppStandby_Tick(true));
    TEST_ASSERT_TRUE(AdvanceAndTick(ONE_HOUR_MS));
}

/* ===== Advarslen (FR-816, TIM-25) ===== */

void test_AppStandby_WarningActiveOnlyInLast30s(void)
{
    AppStandby_SetTimeoutHours(1u);
    (void)AppStandby_Tick(true);

    TEST_ASSERT_FALSE(AdvanceAndTick(ONE_HOUR_MS - WARN_MS - 1u));
    TEST_ASSERT_FALSE(AppStandby_IsWarningActive());
    TEST_ASSERT_EQUAL_UINT32(0u, AppStandby_GetSecondsRemaining());

    TEST_ASSERT_FALSE(AdvanceAndTick(1u));
    TEST_ASSERT_TRUE(AppStandby_IsWarningActive());
    TEST_ASSERT_EQUAL_UINT32(30u, AppStandby_GetSecondsRemaining());

    TEST_ASSERT_FALSE(AdvanceAndTick(1u));
    TEST_ASSERT_EQUAL_UINT32(30u, AppStandby_GetSecondsRemaining());   /* afrundet op */

    TEST_ASSERT_FALSE(AdvanceAndTick(WARN_MS - 2u));
    TEST_ASSERT_TRUE(AppStandby_IsWarningActive());
    TEST_ASSERT_EQUAL_UINT32(1u, AppStandby_GetSecondsRemaining());

    TEST_ASSERT_TRUE(AdvanceAndTick(1u));
    TEST_ASSERT_FALSE(AppStandby_IsWarningActive());
    TEST_ASSERT_EQUAL_UINT32(0u, AppStandby_GetSecondsRemaining());
}

void test_AppStandby_ActivityCancelsWarning(void)
{
    AppStandby_SetTimeoutHours(1u);
    (void)AppStandby_Tick(true);
    (void)AdvanceAndTick(ONE_HOUR_MS - 10000u);
    TEST_ASSERT_TRUE(AppStandby_IsWarningActive());

    AppStandby_NoteActivity();
    TEST_ASSERT_FALSE(AdvanceAndTick(0u));
    TEST_ASSERT_FALSE(AppStandby_IsWarningActive());
    TEST_ASSERT_EQUAL_UINT32(0u, AppStandby_GetSecondsRemaining());
    TEST_ASSERT_FALSE(AdvanceAndTick(ONE_HOUR_MS - 1u));
    TEST_ASSERT_TRUE(AdvanceAndTick(1u));
}

void test_AppStandby_LeavingRunningClearsWarning(void)
{
    AppStandby_SetTimeoutHours(1u);
    (void)AppStandby_Tick(true);
    (void)AdvanceAndTick(ONE_HOUR_MS - 10000u);
    TEST_ASSERT_TRUE(AppStandby_IsWarningActive());

    TEST_ASSERT_FALSE(AppStandby_Tick(false));
    TEST_ASSERT_FALSE(AppStandby_IsWarningActive());
    TEST_ASSERT_EQUAL_UINT32(0u, AppStandby_GetSecondsRemaining());
}

void test_AppStandby_TurningOffInMenuStopsCountdown(void)
{
    AppStandby_SetTimeoutHours(1u);
    (void)AppStandby_Tick(true);
    (void)AdvanceAndTick(ONE_HOUR_MS - 10000u);
    AppStandby_SetTimeoutHours(0u);
    TEST_ASSERT_FALSE(AdvanceAndTick(0u));
    TEST_ASSERT_FALSE(AppStandby_IsWarningActive());
    TEST_ASSERT_FALSE(AdvanceAndTick(ONE_HOUR_MS));
}

/* Review-fund på #10, besluttet 2026-12-01: En ændring af timeouten er selv en betjening og giver
   et fuldt nyt vindue, uanset kilde (GUI, IR eller UART). Ellers ville en kortere timeout end den
   tid, der allerede er gået, slukke apparatet straks. */
void test_AppStandby_SetTimeoutRestartsCountdown(void)
{
    AppStandby_SetTimeoutHours(3u);
    TEST_ASSERT_FALSE(AppStandby_Tick(true));
    TEST_ASSERT_FALSE(AdvanceAndTick(2u * ONE_HOUR_MS));

    AppStandby_SetTimeoutHours(1u);          /* ingen NoteActivity fra kalderen */
    TEST_ASSERT_FALSE(AppStandby_Tick(true));
    TEST_ASSERT_FALSE(AdvanceAndTick(ONE_HOUR_MS - 1u));
    TEST_ASSERT_TRUE(AdvanceAndTick(1u));
}

void test_AppStandby_CountdownSurvivesTimeWrap(void)
{
    MockDrvTime_SetMs(0xFFFFFFFFu - 1000u);
    AppStandby_SetTimeoutHours(1u);
    (void)AppStandby_Tick(true);
    TEST_ASSERT_FALSE(AdvanceAndTick(ONE_HOUR_MS - 1u));
    TEST_ASSERT_TRUE(AdvanceAndTick(1u));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AppStandby_DefaultAfterBlankEepromIsOff);
    RUN_TEST(test_AppStandby_SetTimeoutHoursNormalizes);
    RUN_TEST(test_AppStandby_SavePersistsTo0x0E);
    RUN_TEST(test_AppStandby_SaveBeforeLoadFails);
    RUN_TEST(test_AppStandby_SavePropagatesEepromError);
    RUN_TEST(test_AppStandby_FactoryResetGivesOff);
    RUN_TEST(test_AppStandby_OffNeverExpires);
    RUN_TEST(test_AppStandby_ExpiresAfterTimeoutInRunning);
    RUN_TEST(test_AppStandby_ExpiresOnlyOncePerRunningPeriod);
    RUN_TEST(test_AppStandby_IsExpiredFromExpiryUntilRunningEnds);
    RUN_TEST(test_AppStandby_CancelledWarningIsNotExpired);
    RUN_TEST(test_AppStandby_NoCountdownOutsideRunning);
    RUN_TEST(test_AppStandby_NewRunningPeriodRearmsAfterExpiry);
    RUN_TEST(test_AppStandby_ActivityResetsCountdown);
    RUN_TEST(test_AppStandby_ActivityOutsideRunningIsDropped);
    RUN_TEST(test_AppStandby_WarningActiveOnlyInLast30s);
    RUN_TEST(test_AppStandby_ActivityCancelsWarning);
    RUN_TEST(test_AppStandby_LeavingRunningClearsWarning);
    RUN_TEST(test_AppStandby_TurningOffInMenuStopsCountdown);
    RUN_TEST(test_AppStandby_SetTimeoutRestartsCountdown);
    RUN_TEST(test_AppStandby_CountdownSurvivesTimeWrap);
    return UNITY_END();
}
