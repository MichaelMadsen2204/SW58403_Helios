/*
 * test_app_boot.c — TST-51: boot-beslutningen efter opvågning med noise-guarden på 500 ms
 * (#13, FR-120, §9.6).
 *
 * Kører de rigtige app_link12v, svc_power, svc_system og svc_debounce mod mock_drv_sysio og
 * mock_drv_time. Hvert gennemløb ticker linket før app_boot, som kompositionsroden skal.
 */
#include "unity.h"
#include "app/app_boot.h"
#include "app/app_link12v.h"
#include "svc/svc_power.h"
#include "svc/svc_debounce.h"
#include "mock_drv_time.h"
#include "mock_drv_sysio.h"
#include "mock_drv_ir_rc5.h"
#include "mock_drv_i2c2.h"
#include "mock_drv_i2c3.h"
#include "mock_drv_uart1.h"
#include "app/app_ir.h"

static uint32_t s_t0;   /* tidspunktet for Begin */

void setUp(void)
{
    MockDrvTime_Reset();
    MockDrvSysio_Reset();
    MockDrvIrRc5_Reset();
    MockDrvI2C2_Reset();
    MockDrvI2C3_Reset();
    MockDrvUart1_Reset();
    SvcPower_Init();
    s_t0 = 2000u;
    MockDrvTime_SetMs(s_t0);
    AppLink12v_Init();
    AppBoot_Init();
    AppIr_Init();
}

void tearDown(void) {}

/* Ét gennemløb på s_t0 + ms. */
static void LoopAt(uint32_t ms, bool irPowerOn)
{
    MockDrvTime_SetMs(s_t0 + ms);
    AppLink12v_Tick();
    AppBoot_Tick(irPowerOn);
}

/* Gennemløb hvert ms fra s_t0 + from til og med s_t0 + to, uden IR. */
static void LoopEveryMs(uint32_t from, uint32_t to)
{
    for (uint32_t t = from; t <= to; t++)
    {
        LoopAt(t, false);
    }
}

static void BeginResetAt(uint32_t t0)
{
    s_t0 = t0;
    MockDrvTime_SetMs(t0);
    AppBoot_BeginAfterReset();
}

static void AssertOn(AppBoot_Cause_t cause)
{
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_ON, AppBoot_GetDecision());
    TEST_ASSERT_EQUAL_INT(cause, AppBoot_GetCause());
}

/* ===================== Grundtilstand ===================== */

void test_Boot_AfterInit_NoDecision(void)
{
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_NONE, AppBoot_GetDecision());
    LoopAt(0u, true);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_NONE, AppBoot_GetDecision());
}

/* ===================== Trin 1: linket aktivt ved boot ===================== */

void test_Boot_LinkActiveTwiceAfter50Ms_OnByLink(void)
{
    MockDrvSysio_SetLink12V(true);
    BeginResetAt(2000u);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());

    LoopAt(APPBOOT_LINK_CONFIRM_MS - 1u, false);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());

    LoopAt(APPBOOT_LINK_CONFIRM_MS, false);
    AssertOn(APPBOOT_CAUSE_LINK);
}

/* Trin 1 går forud for vækkekilden: linket tænder også efter første nettilslutning. */
void test_Boot_LinkActiveNotDsInt0_StillOnByLink(void)
{
    MockDrvSysio_SetLink12V(true);
    BeginResetAt(2000u);
    LoopAt(APPBOOT_LINK_CONFIRM_MS, false);
    AssertOn(APPBOOT_CAUSE_LINK);
}

/* 1.0's if/else-if: aktivt i første sample, ikke i andet ⇒ søgning, også uden DSINT0. */
void test_Boot_LinkDropsBeforeSecondSample_SearchesEvenNotDsInt0(void)
{
    MockDrvSysio_SetLink12V(true);
    BeginResetAt(2000u);
    MockDrvSysio_SetLink12V(false);
    LoopAt(APPBOOT_LINK_CONFIRM_MS, false);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());

    /* Guarden måles fra søgningens start (efter 50 ms). */
    LoopAt(APPBOOT_LINK_CONFIRM_MS + APPBOOT_NOISE_GUARD_MS - 1u, false);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());
    LoopAt(APPBOOT_LINK_CONFIRM_MS + APPBOOT_NOISE_GUARD_MS, false);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_SLEEP, AppBoot_GetDecision());
}

/* ===================== Vækkekilden afgør ikke noget ===================== */

/*
 * Svar 2026-12-02 på #13.3: følg 1.0. initAmp kalder wakeUp() ubetinget (On_Off_Control.c:630), så
 * et reset, der ikke er en DSINT0-opvågning (første nettilslutning eller app_core's software-reset
 * ved match på AC-fejlskærmen), søger også efter knap, IR og 12V i NOISE_GUARD_MS. FR-120 rettes.
 * (Vendt fra den midlertidige test, der låste trin 2 "tilbage i sleep uden DSINT0".)
 */
void test_Boot_AfterSoftwareReset_NotDsInt0_ButtonHeld_OnByButton(void)
{
    MockDrvSysio_SetOnOffButton(true);
    BeginResetAt(2000u);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());

    LoopEveryMs(0u, SVCDEBOUNCE_T_BUTTON_MS);
    AssertOn(APPBOOT_CAUSE_BUTTON);
}

void test_Boot_NotDsInt0_IrWithinGuard_OnByIr(void)
{
    BeginResetAt(2000u);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());
    LoopAt(1u, true);
    AssertOn(APPBOOT_CAUSE_IR);
}

void test_Boot_NotDsInt0_NoCause_SleepsAfter500Ms(void)
{
    BeginResetAt(2000u);
    LoopEveryMs(0u, APPBOOT_NOISE_GUARD_MS - 1u);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());
    LoopAt(APPBOOT_NOISE_GUARD_MS, false);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_SLEEP, AppBoot_GetDecision());
}

/* ===================== Trin 3: søgning med noise-guard ===================== */

void test_Boot_NoCause_SleepsAfter500Ms(void)
{
    BeginResetAt(2000u);
    LoopEveryMs(0u, APPBOOT_NOISE_GUARD_MS - 1u);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());

    LoopAt(APPBOOT_NOISE_GUARD_MS, false);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_SLEEP, AppBoot_GetDecision());
}

/* §9.6: guarden udløber på et tick, også uden nye hændelser imellem (ét sent tick er nok). */
void test_Boot_NoCause_SingleLateTick_Sleeps(void)
{
    BeginResetAt(2000u);
    LoopAt(10000u, false);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_SLEEP, AppBoot_GetDecision());
}

void test_Boot_NoCause_GuardAcrossTimeWrap(void)
{
    BeginResetAt(0xFFFFFF00u);
    LoopAt(APPBOOT_NOISE_GUARD_MS - 1u, false);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());
    LoopAt(APPBOOT_NOISE_GUARD_MS, false);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_SLEEP, AppBoot_GetDecision());
}

void test_Boot_IrKeyOnOffWithinGuard_OnByIr(void)
{
    BeginResetAt(2000u);
    LoopEveryMs(0u, 300u);
    LoopAt(301u, true);
    AssertOn(APPBOOT_CAUSE_IR);
}

void test_Boot_ButtonHeld20Ms_OnByButton(void)
{
    BeginResetAt(2000u);
    MockDrvSysio_SetOnOffButton(true);
    LoopEveryMs(0u, SVCDEBOUNCE_T_BUTTON_MS - 1u);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());
    LoopAt(SVCDEBOUNCE_T_BUTTON_MS, false);
    AssertOn(APPBOOT_CAUSE_BUTTON);
}

void test_Boot_ButtonBounceUnder20Ms_NoOn(void)
{
    BeginResetAt(2000u);
    MockDrvSysio_SetOnOffButton(true);
    LoopEveryMs(0u, SVCDEBOUNCE_T_BUTTON_MS - 1u);
    MockDrvSysio_SetOnOffButton(false);
    LoopEveryMs(SVCDEBOUNCE_T_BUTTON_MS, APPBOOT_NOISE_GUARD_MS);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_SLEEP, AppBoot_GetDecision());
}

/* Linket bliver aktivt under søgningen og har været stabilt i 20 ms (via app_link12v). */
void test_Boot_LinkBecomesActiveWithinGuard_OnByLink(void)
{
    BeginResetAt(2000u);
    LoopEveryMs(0u, 99u);
    MockDrvSysio_SetLink12V(true);
    LoopEveryMs(100u, 100u + SVCDEBOUNCE_T_LINK12V_RISE_MS - 1u);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());
    LoopAt(100u + SVCDEBOUNCE_T_LINK12V_RISE_MS, false);
    AssertOn(APPBOOT_CAUSE_LINK);
}

/* En årsag i samme tick, som guarden udløber, vinder. */
void test_Boot_CauseOnGuardExpiryTick_On(void)
{
    BeginResetAt(2000u);
    LoopAt(APPBOOT_NOISE_GUARD_MS, true);
    AssertOn(APPBOOT_CAUSE_IR);
}

/* 1.0's rækkefølge: IR før knap. */
void test_Boot_IrAndButtonSameTick_IrWins(void)
{
    BeginResetAt(2000u);
    MockDrvSysio_SetOnOffButton(true);
    LoopEveryMs(0u, SVCDEBOUNCE_T_BUTTON_MS - 1u);
    LoopAt(SVCDEBOUNCE_T_BUTTON_MS, true);
    AssertOn(APPBOOT_CAUSE_IR);
}

void test_Boot_DecisionOn_IsFinal(void)
{
    BeginResetAt(2000u);
    LoopAt(10u, true);
    AssertOn(APPBOOT_CAUSE_IR);
    LoopAt(10000u, false);
    AssertOn(APPBOOT_CAUSE_IR);
}

/* Beslutningen tænder ikke selv: AC-checket og RequestOn ligger hos kalderen. */
void test_Boot_DecisionOn_DoesNotStartPower(void)
{
    BeginResetAt(2000u);
    LoopAt(10u, true);
    AssertOn(APPBOOT_CAUSE_IR);
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STANDBY, SvcPower_GetState());
}

/* ===================== Opvågning fra IDLE ===================== */

static void BeginIdleAt(uint32_t t0)
{
    s_t0 = t0;
    MockDrvTime_SetMs(t0);
    AppBoot_BeginAfterIdle();
}

/* Bring linket i blokeret tilstand: aktivt, tændt, manuel sluk med knappen. */
static void BlockLinkByManualOff(void)
{
    MockDrvSysio_SetLink12V(true);
    for (uint32_t t = 0u; t <= SVCDEBOUNCE_T_LINK12V_RISE_MS; t++)
    {
        MockDrvTime_SetMs(t);
        AppLink12v_Tick();
    }
    SvcPower_RequestOn();
    for (uint32_t t = 1000u; t <= 40000u; t += 1000u)
    {
        MockDrvTime_SetMs(t);
        SvcPower_Tick();
        AppLink12v_Tick();
    }
    TEST_ASSERT_TRUE(SvcPower_IsUserControlAllowed());
    SvcPower_RequestOff(SVCPOWER_OFF_BUTTON);
    AppLink12v_Tick();
    for (uint32_t t = 40000u; t <= 42000u; t += 100u)
    {
        MockDrvTime_SetMs(t);
        SvcPower_Tick();
        AppLink12v_Tick();
    }
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STANDBY, SvcPower_GetState());
    TEST_ASSERT_TRUE(AppLink12v_IsBlocked());
}

void test_BootIdle_BlockedLink_DoesNotTurnOn(void)
{
    BlockLinkByManualOff();
    BeginIdleAt(50000u);
    LoopEveryMs(0u, APPBOOT_NOISE_GUARD_MS);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_SLEEP, AppBoot_GetDecision());
}

/* IDLE springer vækkekilden over (ingen DSINT0 i IDLE) og søger direkte. */
void test_BootIdle_ButtonHeld_OnByButton(void)
{
    BlockLinkByManualOff();
    BeginIdleAt(50000u);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());
    MockDrvSysio_SetOnOffButton(true);
    LoopEveryMs(0u, SVCDEBOUNCE_T_BUTTON_MS);
    AssertOn(APPBOOT_CAUSE_BUTTON);
}

void test_BootIdle_LinkUnblockedAndActiveAgain_OnByLink(void)
{
    BlockLinkByManualOff();
    BeginIdleAt(50000u);
    MockDrvSysio_SetLink12V(false);
    LoopEveryMs(0u, SVCDEBOUNCE_T_LINK12V_FALL_MS);
    TEST_ASSERT_FALSE(AppLink12v_IsBlocked());
    MockDrvSysio_SetLink12V(true);
    LoopEveryMs(SVCDEBOUNCE_T_LINK12V_FALL_MS + 1u,
                SVCDEBOUNCE_T_LINK12V_FALL_MS + 1u + SVCDEBOUNCE_T_LINK12V_RISE_MS);
    AssertOn(APPBOOT_CAUSE_LINK);
}

/* En ny beslutning starter forfra: ny guard og ny knap-debounce. */
void test_Boot_NewBegin_RestartsGuard(void)
{
    BeginResetAt(2000u);
    LoopAt(APPBOOT_NOISE_GUARD_MS, false);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_SLEEP, AppBoot_GetDecision());

    BeginIdleAt(20000u);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());
    LoopAt(APPBOOT_NOISE_GUARD_MS - 1u, false);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());
    LoopAt(APPBOOT_NOISE_GUARD_MS, false);
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_SLEEP, AppBoot_GetDecision());
}

/* ===================== Standby (FR-120, #18 5c) ===================== */

void test_StandbyMode_Default_IsDeepSleep(void)
{
    TEST_ASSERT_EQUAL_INT(APPBOOT_STANDBY_DEEP_SLEEP, AppBoot_StandbyMode());
}

void test_StandbyMode_ActiveUnblockedLink_IsAwake(void)
{
    MockDrvSysio_SetLink12V(true);
    LoopEveryMs(0u, SVCDEBOUNCE_T_LINK12V_RISE_MS + 1u);
    TEST_ASSERT_TRUE(AppLink12v_IsActive());
    TEST_ASSERT_EQUAL_INT(APPBOOT_STANDBY_AWAKE, AppBoot_StandbyMode());
}

void test_StandbyMode_BlockedActiveLink_IsIdle(void)
{
    BlockLinkByManualOff();
    TEST_ASSERT_EQUAL_INT(APPBOOT_STANDBY_IDLE, AppBoot_StandbyMode());
}

void test_EnterStandby_DeepSleep_SleepsWithIrOff_NoIdle(void)
{
    AppBoot_EnterStandby();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetDeepSleepCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetIdleArmCount());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUart1_GetDrainCount());
}

void test_EnterStandby_ActiveUnblockedLink_NoSleepAndOnByLink(void)
{
    /* #51 fund 1: INT0 er allerede lav, så deep sleep ville aldrig vågne på linket. Linket ønsker
       ON (FR-121), så der søges i stedet, og søgningen tænder på linket. */
    MockDrvSysio_SetLink12V(true);
    LoopEveryMs(0u, SVCDEBOUNCE_T_LINK12V_RISE_MS + 1u);

    AppBoot_EnterStandby();

    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetDeepSleepCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetIdleArmCount());
    LoopAt(SVCDEBOUNCE_T_LINK12V_RISE_MS + 2u, false);
    AssertOn(APPBOOT_CAUSE_LINK);
}

void test_EnterStandby_LinkActiveOnPinNotYetDebounced_NoDeepSleep(void)
{
    /* #51 fund 1, anden halvdel: linket er netop blevet aktivt, men er ikke debounced endnu. INT0
       er allerede lav, så deep sleep ville aldrig vågne. Der søges i stedet. */
    MockDrvSysio_SetLink12V(true);
    TEST_ASSERT_FALSE(AppLink12v_IsActive());

    AppBoot_EnterStandby();

    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetDeepSleepCount());
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());
}

void test_EnterStandby_DeepSleepReturns_AwakeAndSearching(void)
{
    /* Mocken vender tilbage fra deep sleep, som target kun gør, hvis sleep ikke blev indtaget. */
    AppBoot_EnterStandby();
    TEST_ASSERT_TRUE(MockDrvIrRc5_IsReceiverEnabled());
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());
}

void test_EnterStandby_Idle_WaitsUntilWokenThenSearches(void)
{
    BlockLinkByManualOff();
    MockDrvSysio_SetIdleWakeAfterWaits(3u);

    AppBoot_EnterStandby();

    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetDeepSleepCount());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetIdleArmCount());
    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvSysio_GetIdleWaitCount());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetIdleDisarmCount());
    TEST_ASSERT_FALSE(MockDrvSysio_IsIdleArmed());
    TEST_ASSERT_TRUE(MockDrvIrRc5_IsReceiverEnabled());
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());
}

void test_EnterStandby_Idle_LinkAlreadyReleasedAtArm_DoesNotWait(void)
{
    /* #51 fund 2: linket slippes efter det debouncede "aktivt", men før armeringen. Flanken er
       væk, så niveauet skal læses efter armeringen. */
    BlockLinkByManualOff();
    MockDrvSysio_SetLink12V(false);
    MockDrvSysio_SetIdleWakeAfterWaits(5u);   /* sikkerhedsnet, så en fejl ikke hænger testen */

    AppBoot_EnterStandby();

    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetIdleArmCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetIdleWaitCount());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetIdleDisarmCount());
    TEST_ASSERT_EQUAL_INT(APPBOOT_DECISION_PENDING, AppBoot_GetDecision());
}

void test_EnterStandby_Idle_ButtonHeldAtArm_StillWaits(void)
{
    /* #51 fund 2, beslutning 2026-12-04: en knap, der holdes ved armeringen, vækker ikke. Ellers
       tænder et langt tryk på sluk enheden igen. Den skal slippes og trykkes igen (CN-flanker). */
    BlockLinkByManualOff();
    MockDrvSysio_SetOnOffButton(true);
    MockDrvSysio_SetIdleWakeAfterWaits(5u);   /* CN ved slip og nyt tryk */

    AppBoot_EnterStandby();

    TEST_ASSERT_EQUAL_UINT32(5u, MockDrvSysio_GetIdleWaitCount());
}

void test_EnterStandby_Idle_PendingIrFrameWakes(void)
{
    BlockLinkByManualOff();
    MockDrvIrRc5_QueueCommand(12u, false);   /* KeyOnOff afkodet i CN-ISR'en */

    AppBoot_EnterStandby();

    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetIdleWaitCount());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetIdleDisarmCount());
    TEST_ASSERT_TRUE(AppIr_HasPendingFrame());   /* framen ligger klar til app_ir */
}
int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_Boot_AfterInit_NoDecision);
    RUN_TEST(test_Boot_LinkActiveTwiceAfter50Ms_OnByLink);
    RUN_TEST(test_Boot_LinkActiveNotDsInt0_StillOnByLink);
    RUN_TEST(test_Boot_LinkDropsBeforeSecondSample_SearchesEvenNotDsInt0);
    RUN_TEST(test_Boot_AfterSoftwareReset_NotDsInt0_ButtonHeld_OnByButton);
    RUN_TEST(test_Boot_NotDsInt0_IrWithinGuard_OnByIr);
    RUN_TEST(test_Boot_NotDsInt0_NoCause_SleepsAfter500Ms);
    RUN_TEST(test_Boot_NoCause_SleepsAfter500Ms);
    RUN_TEST(test_Boot_NoCause_SingleLateTick_Sleeps);
    RUN_TEST(test_Boot_NoCause_GuardAcrossTimeWrap);
    RUN_TEST(test_Boot_IrKeyOnOffWithinGuard_OnByIr);
    RUN_TEST(test_Boot_ButtonHeld20Ms_OnByButton);
    RUN_TEST(test_Boot_ButtonBounceUnder20Ms_NoOn);
    RUN_TEST(test_Boot_LinkBecomesActiveWithinGuard_OnByLink);
    RUN_TEST(test_Boot_CauseOnGuardExpiryTick_On);
    RUN_TEST(test_Boot_IrAndButtonSameTick_IrWins);
    RUN_TEST(test_Boot_DecisionOn_IsFinal);
    RUN_TEST(test_Boot_DecisionOn_DoesNotStartPower);
    RUN_TEST(test_BootIdle_BlockedLink_DoesNotTurnOn);
    RUN_TEST(test_BootIdle_ButtonHeld_OnByButton);
    RUN_TEST(test_BootIdle_LinkUnblockedAndActiveAgain_OnByLink);
    RUN_TEST(test_Boot_NewBegin_RestartsGuard);
    RUN_TEST(test_StandbyMode_Default_IsDeepSleep);
    RUN_TEST(test_StandbyMode_ActiveUnblockedLink_IsAwake);
    RUN_TEST(test_StandbyMode_BlockedActiveLink_IsIdle);
    RUN_TEST(test_EnterStandby_DeepSleep_SleepsWithIrOff_NoIdle);
    RUN_TEST(test_EnterStandby_ActiveUnblockedLink_NoSleepAndOnByLink);
    RUN_TEST(test_EnterStandby_LinkActiveOnPinNotYetDebounced_NoDeepSleep);
    RUN_TEST(test_EnterStandby_DeepSleepReturns_AwakeAndSearching);
    RUN_TEST(test_EnterStandby_Idle_WaitsUntilWokenThenSearches);
    RUN_TEST(test_EnterStandby_Idle_LinkAlreadyReleasedAtArm_DoesNotWait);
    RUN_TEST(test_EnterStandby_Idle_ButtonHeldAtArm_StillWaits);
    RUN_TEST(test_EnterStandby_Idle_PendingIrFrameWakes);
    return UNITY_END();
}
