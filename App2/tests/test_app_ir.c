/*
 * test_app_ir.c — TST-08, toggle og hold, gating-rækkefølge og wake-guard (#8)
 *
 * PRD §4.9: FR-702 (nyt tryk, hold på volumen med 200 ms, Helios' power-undtagelser), FR-703
 * (blokerede frames rører ingen tilstand, §9.21), FR-707 (accept-tidsstempel, wake-guard og
 * Auto Standby), §9.25 (hold fra sidste accept, ikke blokerende) og §9.66 (124 går forud for
 * wake-guarden). Tiden styres af
 * mock_drv_time. Testene af D333's app_ir (SW_U3_REBUILD @ fe1787d) er overført, hvor
 * adfærden er den samme.
 */
#include <stdio.h>

#include "unity.h"
#include "app/app_ir.h"
#include "svc/svc_power.h"
#include "mock_drv_time.h"
#include "mock_drv_sysio.h"
#include "mock_drv_ir_rc5.h"
#include "mock_drv_i2c2.h"
#include "mock_drv_i2c3.h"

#define T0_MS  1000u   /* starttid; ≠ 0, så et ændret tidsstempel kan ses */
#define LVL    20u
#define INP    3u

/* Længere end ethvert trin i svc_power, så ét Tick efter et spring fremfører netop ét trin. */
#define SVC_STEP_JUMP_MS  30000u
_Static_assert(SVCPOWER_T_STAB_PHONO_MS < SVC_STEP_JUMP_MS, "springet skal dække det længste trin");

static AppIrcmd_Context_t s_ctx;

void setUp(void)
{
    MockDrvTime_Reset();
    MockDrvSysio_Reset();
    MockDrvIrRc5_Reset();
    MockDrvI2C2_Reset();
    MockDrvI2C3_Reset();
    SvcPower_Init();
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

/* §9.22: 124 er tilladt fra ON4, og undtagelsen fra toggle-kravet gælder også dér. */
void test_AppIr_StartingLate_124AcceptedRegardlessOfToggle(void)
{
    s_ctx.power = APPIRCMD_POWER_STARTING_LATE;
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
    TEST_ASSERT_FALSE(AppIr_HasAccepted());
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

void test_AppIr_HasAccepted_FalseAfterInit(void)
{
    TEST_ASSERT_FALSE(AppIr_HasAccepted());
}

void test_AppIr_HasAccepted_TrueAfterAccept_FalseAgainAfterInit(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_MUTE_TOGGLE, DeliverAt(APPIRCMD_CMD_MUTE, false, T0_MS));
    TEST_ASSERT_TRUE(AppIr_HasAccepted());

    AppIr_Init();
    TEST_ASSERT_FALSE(AppIr_HasAccepted());
}

/* Review-OBS på #8: 0 er et almindeligt tidspunkt (opstart, wrap), ikke "ingen accept". */
void test_AppIr_AcceptAtMsZero_CountsAsActivity(void)
{
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_MUTE_TOGGLE, DeliverAt(APPIRCMD_CMD_MUTE, false, 0u));
    TEST_ASSERT_TRUE(AppIr_HasAccepted());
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

/* §9.66: FR-702's undtagelse går forud for wake-guarden, så 124 med samme toggle slukker. */
void test_AppIr_WakeGuard_124SameToggleStillPowersOff(void)
{
    s_ctx.display = APPIRCMD_DISPLAY_OFF;
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_WAKE_DISPLAY, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS));

    s_ctx.display = APPIRCMD_DISPLAY_ON;
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_OFF, DeliverAt(APPIRCMD_CMD_POWER_OFF, false, T0_MS + 114u));
}

/* ============================ Power fra svc_power (§9.22, beslutning 2026-12-01) ============================ */

/* Fremfør den rigtige svc_power netop ét trin. */
static void SvcStep(void)
{
    MockDrvTime_AdvanceMs(SVC_STEP_JUMP_MS);
    SvcPower_Tick();
}

typedef struct
{
    SvcPower_State_t state;
    uint8_t          step;
    AppIrcmd_Power_t power;
} PowerRow_t;

static void AssertPowerRow(const PowerRow_t* row, unsigned idx)
{
    char msg[48];
    (void)snprintf(msg, sizeof msg, "række %u", idx);
    TEST_ASSERT_EQUAL_MESSAGE(row->state, SvcPower_GetState(), msg);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(row->step, SvcPower_GetStep(), msg);
    TEST_ASSERT_EQUAL_MESSAGE(row->power, AppIr_PowerFromSvc(), msg);
}

/* Hele cyklussen STANDBY → ON1..ON8 → OFF1..OFF4 → STANDBY → ON1, ét trin pr. række. */
void test_AppIr_PowerFromSvc_TableOverWholeCycle(void)
{
    static const PowerRow_t k_Rows[] = {
        { SVCPOWER_STANDBY,  0u, APPIRCMD_POWER_STANDBY },
        { SVCPOWER_STARTING, 1u, APPIRCMD_POWER_STARTING_EARLY },   /* ← RequestOn */
        { SVCPOWER_STARTING, 2u, APPIRCMD_POWER_STARTING_EARLY },
        { SVCPOWER_STARTING, 3u, APPIRCMD_POWER_STARTING_EARLY },
        { SVCPOWER_STARTING, 4u, APPIRCMD_POWER_STARTING_LATE },
        { SVCPOWER_STARTING, 5u, APPIRCMD_POWER_STARTING_LATE },
        { SVCPOWER_STARTING, 6u, APPIRCMD_POWER_STARTING_LATE },
        { SVCPOWER_RUNNING,  7u, APPIRCMD_POWER_STARTING_LATE },    /* RUNNING, men ingen brugerkontrol */
        { SVCPOWER_RUNNING,  8u, APPIRCMD_POWER_ON },
        { SVCPOWER_RUNNING,  8u, APPIRCMD_POWER_ON },               /* ON8 holder */
        { SVCPOWER_STOPPING, 1u, APPIRCMD_POWER_STOPPING },         /* ← RequestOff */
        { SVCPOWER_STOPPING, 2u, APPIRCMD_POWER_STOPPING },
        { SVCPOWER_STOPPING, 3u, APPIRCMD_POWER_STOPPING },
        { SVCPOWER_STOPPING, 4u, APPIRCMD_POWER_STOPPING },
        { SVCPOWER_STANDBY,  0u, APPIRCMD_POWER_STANDBY },
        { SVCPOWER_STARTING, 1u, APPIRCMD_POWER_STARTING_EARLY },   /* ← RequestOn igen */
    };
    const unsigned k_OnRow = 1u, k_OffRow = 10u, k_OnAgainRow = 15u;

    for (unsigned i = 0u; i < (sizeof k_Rows / sizeof k_Rows[0]); i++)
    {
        if ((i == k_OnRow) || (i == k_OnAgainRow))
        {
            SvcPower_RequestOn();
        }
        else if (i == k_OffRow)
        {
            SvcPower_RequestOff(SVCPOWER_OFF_BUTTON);
        }
        else if (i > 0u)
        {
            SvcStep();
        }
        AssertPowerRow(&k_Rows[i], i);
    }
}

/* Sluk fra ON4 (tilladt for 124, §9.22) giver STOPPING, ikke STARTING_LATE. */
void test_AppIr_PowerFromSvc_OffDuringStartupIsStopping(void)
{
    SvcPower_RequestOn();
    SvcStep();
    SvcStep();
    SvcStep();
    TEST_ASSERT_EQUAL(APPIRCMD_POWER_STARTING_LATE, AppIr_PowerFromSvc());

    SvcPower_RequestOff(SVCPOWER_OFF_IR);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
    TEST_ASSERT_EQUAL(APPIRCMD_POWER_STOPPING, AppIr_PowerFromSvc());
}

/* Kør den rigtige svc_power til et trin i ON-sekvensen (1..8). */
static void SvcRunOnTo(uint8_t step)
{
    SvcPower_RequestOn();
    while (SvcPower_GetStep() < step)
    {
        SvcStep();
    }
}

/* §9.22: i ON7 er tilstanden RUNNING, men volumen afvises (curLvl røres ikke), mens 124 slukker. */
void test_AppIr_On7_VolumeBlockedButPowerOffAccepted(void)
{
    SvcRunOnTo(7u);
    TEST_ASSERT_EQUAL(SVCPOWER_RUNNING, SvcPower_GetState());   /* fælden: RUNNING ≠ brugerkontrol */
    s_ctx.power = AppIr_PowerFromSvc();

    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS));
    TEST_ASSERT_EQUAL_UINT32(0u, AppIr_GetLastAcceptMs());      /* blokeret: ingen aktivitet */
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_OFF, DeliverAt(APPIRCMD_CMD_POWER_OFF, true, T0_MS + 10u));
}

/* Modstykket: i ON8 virker volumen. */
void test_AppIr_On8_VolumeAccepted(void)
{
    SvcRunOnTo(8u);
    s_ctx.power = AppIr_PowerFromSvc();

    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, DeliverAt(APPIRCMD_CMD_VOL_UP, false, T0_MS));
}

/* ============================ Driver-ejerskab og Tick (#18, §1 0.26/0.27) ============================ */

void test_Init_StartsIrDriverOnce(void)
{
    /* setUp har kaldt AppIr_Init én gang. */
    TEST_ASSERT_EQUAL_UINT8(1u, MockDrvIrRc5_GetInitCount());
}

void test_Init_WiresI2c2BusGuardToIrSuspend(void)
{
    TEST_ASSERT_TRUE(MockDrvI2C2_GetBusGuard() == DrvIrRc5_SuspendDecode);
}

void test_Init_DoesNotTransferOnI2c2(void)
{
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvI2C2_GetCount());
}

/* D333 #201: volumenbussen får samme guard som kontrolbussen. */
void test_Init_WiresI2c3BusGuardToIrSuspend(void)
{
    TEST_ASSERT_TRUE(MockDrvI2C3_GetBusGuard() == DrvIrRc5_SuspendDecode);
}

void test_Init_DoesNotTransferOnI2c3(void)
{
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvI2C3_GetCount());
}

void test_Tick_NoFrame_ReturnsNoneAndTouchesNothing(void)
{
    MockDrvTime_SetMs(T0_MS);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, AppIr_Tick(&s_ctx).kind);
    TEST_ASSERT_FALSE(AppIr_HasAccepted());
}

void test_Tick_Frame_IsHandledLikeHandleFrame(void)
{
    MockDrvTime_SetMs(T0_MS);
    MockDrvIrRc5_QueueCommand(APPIRCMD_CMD_MUTE, false);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_MUTE_TOGGLE, AppIr_Tick(&s_ctx).kind);
    TEST_ASSERT_EQUAL_UINT32(T0_MS, AppIr_GetLastAcceptMs());

    /* Framen er hentet: næste Tick har ingen. */
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, AppIr_Tick(&s_ctx).kind);
}

void test_Tick_StandbyOnOff_GivesPowerOn(void)
{
    s_ctx.power = APPIRCMD_POWER_STANDBY;
    MockDrvTime_SetMs(T0_MS);
    MockDrvIrRc5_QueueCommand(APPIRCMD_CMD_ON_OFF, false);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_ON, AppIr_Tick(&s_ctx).kind);
}

void test_SetReceiverEnabled_PassesToDriver(void)
{
    TEST_ASSERT_TRUE(MockDrvIrRc5_IsReceiverEnabled());   /* Init tænder den */
    AppIr_SetReceiverEnabled(false);
    TEST_ASSERT_FALSE(MockDrvIrRc5_IsReceiverEnabled());
    AppIr_SetReceiverEnabled(true);
    TEST_ASSERT_TRUE(MockDrvIrRc5_IsReceiverEnabled());
}

void test_HasPendingFrame_PeeksWithoutTaking(void)
{
    TEST_ASSERT_FALSE(AppIr_HasPendingFrame());
    MockDrvIrRc5_QueueCommand(APPIRCMD_CMD_MUTE, false);
    TEST_ASSERT_TRUE(AppIr_HasPendingFrame());
    TEST_ASSERT_TRUE(AppIr_HasPendingFrame());   /* stadig der */
    MockDrvTime_SetMs(T0_MS);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_MUTE_TOGGLE, AppIr_Tick(&s_ctx).kind);
    TEST_ASSERT_FALSE(AppIr_HasPendingFrame());
}

int main(void){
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
    RUN_TEST(test_AppIr_StartingLate_124AcceptedRegardlessOfToggle);
    RUN_TEST(test_AppIr_On_12RequiresNewPress);
    RUN_TEST(test_AppIr_12HeldFromStandby_DoesNotPowerOffDuringStartup);
    RUN_TEST(test_AppIr_Standby_OtherFramesDiscardedWithoutSideEffects);
    RUN_TEST(test_AppIr_BlockedFrame_DoesNotTouchToggleState);
    RUN_TEST(test_AppIr_HasAccepted_FalseAfterInit);
    RUN_TEST(test_AppIr_HasAccepted_TrueAfterAccept_FalseAgainAfterInit);
    RUN_TEST(test_AppIr_AcceptAtMsZero_CountsAsActivity);
    RUN_TEST(test_AppIr_AcceptedWithoutAction_StillCountsAsActivity);
    RUN_TEST(test_AppIr_DisplayOff_WakeOnlyThenSameToggleSwallowed);
    RUN_TEST(test_AppIr_WakeGuard_124SameToggleStillPowersOff);
    RUN_TEST(test_AppIr_PowerFromSvc_TableOverWholeCycle);
    RUN_TEST(test_AppIr_PowerFromSvc_OffDuringStartupIsStopping);
    RUN_TEST(test_AppIr_On7_VolumeBlockedButPowerOffAccepted);
    RUN_TEST(test_AppIr_On8_VolumeAccepted);
    RUN_TEST(test_Init_StartsIrDriverOnce);
    RUN_TEST(test_Init_WiresI2c2BusGuardToIrSuspend);
    RUN_TEST(test_Init_DoesNotTransferOnI2c2);
    RUN_TEST(test_Init_WiresI2c3BusGuardToIrSuspend);
    RUN_TEST(test_Init_DoesNotTransferOnI2c3);
    RUN_TEST(test_Tick_NoFrame_ReturnsNoneAndTouchesNothing);
    RUN_TEST(test_Tick_Frame_IsHandledLikeHandleFrame);
    RUN_TEST(test_Tick_StandbyOnOff_GivesPowerOn);
    RUN_TEST(test_SetReceiverEnabled_PassesToDriver);
    RUN_TEST(test_HasPendingFrame_PeeksWithoutTaking);
    return UNITY_END();
}
