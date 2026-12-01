/*
 * test_app_ir.c — TST-08, toggle og hold, gating-rækkefølge og wake-guard (#8)
 *
 * PRD §4.9: FR-702 (nyt tryk, hold på volumen med 200 ms, Helios' power-undtagelser), FR-703
 * (blokerede frames rører ingen tilstand, §9.21), FR-707 (accept-tidsstempel, wake-guard og
 * Auto Standby) og §9.25 (hold fra sidste accept, ikke blokerende). Tiden styres af
 * mock_drv_time. Testene af D333's app_ir (SW_U3_REBUILD @ fe1787d) er overført, hvor
 * adfærden er den samme.
 */
#include "unity.h"
#include "app/app_ir.h"
#include "mock_drv_time.h"

#define T0_MS  1000u   /* starttid; ≠ 0, så "ingen accept" (0) kan skelnes */
#define LVL    20u
#define INP    3u

static AppIrcmd_Context_t s_ctx;

void setUp(void)
{
    MockDrvTime_Reset();
    AppIr_Init();

    s_ctx.power        = APPIRCMD_POWER_ON;
    s_ctx.screen       = APPIRCMD_SCREEN_ACTION;
    s_ctx.display      = APPIRCMD_DISPLAY_ON;
    s_ctx.curInp       = INP;
    s_ctx.maxInp       = 11u;
    s_ctx.phonoPresent = true;
    s_ctx.curLvl       = LVL;
    s_ctx.avInput      = false;
    s_ctx.inputMuted   = false;
    s_ctx.dsdActive    = false;
}

void tearDown(void) {}

/* Lever én frame på tidspunkt ms og returnér handlingens art. */
static AppIrcmd_ActionKind_t DeliverAt(uint8_t cmd, bool toggle, uint32_t ms)
{
    MockDrvTime_SetMs(ms);
    return AppIr_HandleFrame(cmd, toggle, &s_ctx).kind;
}

/* ============================ Nyt tryk (FR-702) ============================ */

void test_AppIr_NewPress_Accepted(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_MUTE_TOGGLE, DeliverAt(APPIRCMD_CMD_MUTE, false, T0_MS));
    TEST_ASSERT_EQUAL_UINT32(T0_MS, AppIr_GetLastAcceptMs());
}

void test_AppIr_SameToggleNonVolume_Ignored(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_MUTE_TOGGLE, DeliverAt(APPIRCMD_CMD_MUTE, false, T0_MS));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, DeliverAt(APPIRCMD_CMD_MUTE, false, T0_MS + 500u));
    TEST_ASSERT_EQUAL_UINT32(T0_MS, AppIr_GetLastAcceptMs());   /* slugt: ingen aktivitet */
}

void test_AppIr_NewToggle_AcceptedAgain(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_MUTE_TOGGLE, DeliverAt(APPIRCMD_CMD_MUTE, false, T0_MS));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_MUTE_TOGGLE, DeliverAt(APPIRCMD_CMD_MUTE, true, T0_MS + 10u));
}

/* ============================ Hold på volumen (FR-702, TIM-66, §9.25) ============================ */

void test_AppIr_VolHold_InitialDelayThenEveryFrame(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE,   DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS + 114u));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS + 228u));
    /* Fri løb: hver frame, også under 200 ms efter forrige accept. */
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS + 342u));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS + 456u));
}

void test_AppIr_VolHold_BoundaryIs200Exactly(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_DOWN, DeliverAt(APPIRCMD_CMD_VOL_DOWN, false, T0_MS));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE,
                      DeliverAt(APPIRCMD_CMD_VOL_DOWN, false, T0_MS + APPIR_REPEAT_DELAY_MS - 1u));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_DOWN,
                      DeliverAt(APPIRCMD_CMD_VOL_DOWN, false, T0_MS + APPIR_REPEAT_DELAY_MS));
}

void test_AppIr_VolHold_WindowMeasuredFromAccept(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE,   DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS + 150u));
    /* Frame-relativt ville 250 - 150 = 100 afvise; accept-relativt er 250 ≥ 200. */
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS + 250u));
}

void test_AppIr_VolHold_NewPressRestartsInitialDelay(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS + 200u));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, true,  T0_MS + 250u));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE,   DeliverAt(APPIRCMD_CMD_VOL_UP, true,  T0_MS + 300u));
}

void test_AppIr_VolHold_AcrossTimeWrap(void)
{
    uint32_t start = 0xFFFFFFFFu - 50u;
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, false, start));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE,   DeliverAt(APPIRCMD_CMD_VOL_UP, false, start + 199u));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, false, start + 200u));
}

void test_AppIr_CommandChangeUnderSameToggle_Rejected(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE,   DeliverAt(APPIRCMD_CMD_VOL_DOWN, false, T0_MS + 250u));
}

/* ============================ Helios' power-undtagelser (FR-702) ============================ */

void test_AppIr_Standby_12And123AcceptedRegardlessOfToggle(void)
{
    s_ctx.power = APPIRCMD_POWER_STANDBY;
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_ON, DeliverAt(APPIRCMD_CMD_ON_OFF, false, T0_MS));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_ON, DeliverAt(APPIRCMD_CMD_ON_OFF, false, T0_MS + 114u));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_ON, DeliverAt(APPIRCMD_CMD_POWER_ON, true, T0_MS + 228u));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_ON, DeliverAt(APPIRCMD_CMD_POWER_ON, true, T0_MS + 342u));
}

void test_AppIr_On_124AcceptedRegardlessOfToggle(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_OFF, DeliverAt(APPIRCMD_CMD_POWER_OFF, false, T0_MS));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_OFF, DeliverAt(APPIRCMD_CMD_POWER_OFF, false, T0_MS + 114u));
}

void test_AppIr_On_12RequiresNewPress(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_OFF, DeliverAt(APPIRCMD_CMD_ON_OFF, false, T0_MS));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE,      DeliverAt(APPIRCMD_CMD_ON_OFF, false, T0_MS + 114u));
}

/* Holdt 12 fra standby må ikke slukke igen under opstarten: 12 kræver nyt tryk uden for standby. */
void test_AppIr_12HeldFromStandby_DoesNotPowerOffDuringStartup(void)
{
    s_ctx.power = APPIRCMD_POWER_STANDBY;
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_ON, DeliverAt(APPIRCMD_CMD_ON_OFF, true, T0_MS));

    s_ctx.power = APPIRCMD_POWER_STARTING_LATE;
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, DeliverAt(APPIRCMD_CMD_ON_OFF, true, T0_MS + 4000u));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_OFF, DeliverAt(APPIRCMD_CMD_ON_OFF, false, T0_MS + 5000u));
}

/* ============================ Gating før toggle (FR-703, §9.21) ============================ */

void test_AppIr_Standby_OtherFramesDiscardedWithoutSideEffects(void)
{
    s_ctx.power = APPIRCMD_POWER_STANDBY;
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, DeliverAt(APPIRCMD_CMD_VOL_UP, true, T0_MS));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, DeliverAt(5u, false, T0_MS + 10u));
    TEST_ASSERT_EQUAL_UINT32(0u, AppIr_GetLastAcceptMs());
}

void test_AppIr_BlockedFrame_DoesNotTouchToggleState(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_MUTE_TOGGLE, DeliverAt(APPIRCMD_CMD_MUTE, false, T0_MS));

    s_ctx.screen = APPIRCMD_SCREEN_MENU;
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, DeliverAt(APPIRCMD_CMD_MUTE, true, T0_MS + 100u));
    TEST_ASSERT_EQUAL_UINT32(T0_MS, AppIr_GetLastAcceptMs());

    /* Hvis den blokerede frame havde husket toggle = 1, ville dette ikke være et nyt tryk. */
    s_ctx.screen = APPIRCMD_SCREEN_ACTION;
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_MUTE_TOGGLE, DeliverAt(APPIRCMD_CMD_MUTE, true, T0_MS + 200u));
}

/* ============================ Accept-tidsstempel (FR-707) ============================ */

void test_AppIr_GetLastAcceptMs_ZeroAfterInit(void)
{
    TEST_ASSERT_EQUAL_UINT32(0u, AppIr_GetLastAcceptMs());
}

/* "Accepteret" = gyldig frame accepteret på toggle, uanset om handlingen intet ændrer (§9.23). */
void test_AppIr_AcceptedWithoutAction_StillCountsAsActivity(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, DeliverAt(INP, false, T0_MS));   /* genvalg */
    TEST_ASSERT_EQUAL_UINT32(T0_MS, AppIr_GetLastAcceptMs());

    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, DeliverAt(APPIRCMD_CMD_MONITOR, true, T0_MS + 300u));
    TEST_ASSERT_EQUAL_UINT32(T0_MS + 300u, AppIr_GetLastAcceptMs());
}

/* ============================ Wake-guard (FR-707) ============================ */

void test_AppIr_DisplayOff_WakeOnlyThenSameToggleSwallowed(void)
{
    s_ctx.display = APPIRCMD_DISPLAY_OFF;
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_WAKE_DISPLAY, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS));
    /* Auto Standby: en frame, der kun tænder displayet, er aktivitet. */
    TEST_ASSERT_EQUAL_UINT32(T0_MS, AppIr_GetLastAcceptMs());

    /* Displayet er nu tændt; holdet ville ellers give trin efter 200 ms. */
    s_ctx.display = APPIRCMD_DISPLAY_ON;
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS + 228u));
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS + 342u));
    /* Slugte frames nulstiller ikke Auto Standby. */
    TEST_ASSERT_EQUAL_UINT32(T0_MS, AppIr_GetLastAcceptMs());

    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, true, T0_MS + 500u));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AppIr_NewPress_Accepted);
    RUN_TEST(test_AppIr_SameToggleNonVolume_Ignored);
    RUN_TEST(test_AppIr_NewToggle_AcceptedAgain);
    RUN_TEST(test_AppIr_VolHold_InitialDelayThenEveryFrame);
    RUN_TEST(test_AppIr_VolHold_BoundaryIs200Exactly);
    RUN_TEST(test_AppIr_VolHold_WindowMeasuredFromAccept);
    RUN_TEST(test_AppIr_VolHold_NewPressRestartsInitialDelay);
    RUN_TEST(test_AppIr_VolHold_AcrossTimeWrap);
    RUN_TEST(test_AppIr_CommandChangeUnderSameToggle_Rejected);
    RUN_TEST(test_AppIr_Standby_12And123AcceptedRegardlessOfToggle);
    RUN_TEST(test_AppIr_On_124AcceptedRegardlessOfToggle);
    RUN_TEST(test_AppIr_On_12RequiresNewPress);
    RUN_TEST(test_AppIr_12HeldFromStandby_DoesNotPowerOffDuringStartup);
    RUN_TEST(test_AppIr_Standby_OtherFramesDiscardedWithoutSideEffects);
    RUN_TEST(test_AppIr_BlockedFrame_DoesNotTouchToggleState);
    RUN_TEST(test_AppIr_GetLastAcceptMs_ZeroAfterInit);
    RUN_TEST(test_AppIr_AcceptedWithoutAction_StillCountsAsActivity);
    RUN_TEST(test_AppIr_DisplayOff_WakeOnlyThenSameToggleSwallowed);
    return UNITY_END();
}
