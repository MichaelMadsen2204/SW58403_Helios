/*
 * test_svc_power.c — TST-10: power-tilstandsmaskinen (#7, FR-100–106).
 *
 * Trinenes rækkefølge, guards og tider uden ægte delays. Tiden styres med mock_drv_time, og
 * GPIO-skrivningerne opsamles af mock_drv_sysio. Alle sekvenser køres fra en vilkårlig
 * starttid (s_t0), så en test også kan lægge NowMs()-wrap midt i en sekvens.
 */
#include "unity.h"
#include "svc/svc_power.h"
#include "mock_drv_time.h"
#include "mock_drv_sysio.h"

/* Kumulative trin-grænser i ON-sekvensen, relativt til RequestOn (18 s stabilisering). */
#define BND_ON2   (SVCPOWER_T_ON1_MS)                        /*   500 */
#define BND_ON3   (BND_ON2 + SVCPOWER_T_ON2_MS)              /*  1000 */
#define BND_ON4   (BND_ON3 + SVCPOWER_T_ON3_MS)              /*  2500 */
#define BND_ON5   (BND_ON4 + SVCPOWER_T_ON4_MS)              /*  5500 */
#define BND_ON6   (BND_ON5 + SVCPOWER_T_STAB_MS)             /* 23500 */
#define BND_ON7   (BND_ON6 + SVCPOWER_T_ON6_MS)              /* 24500 */
#define BND_ON8   (BND_ON7 + SVCPOWER_T_ON7_MS)              /* 25000 */

/* Kumulative trin-grænser i OFF-sekvensen, relativt til RequestOff. */
#define BND_OFF2  (SVCPOWER_T_OFF1_MS)                       /*   5 */
#define BND_OFF3  (BND_OFF2 + SVCPOWER_T_OFF2_MS)            /* 705 */
#define BND_OFF4  (BND_OFF3 + SVCPOWER_T_OFF3_MS)            /* 755 */
#define BND_STBY  (BND_OFF4 + SVCPOWER_T_OFF4_MS)            /* 805 */

static uint32_t s_t0;   /* starttid for den aktuelle sekvens */

void setUp(void)
{
    MockDrvTime_Reset();
    MockDrvSysio_Reset();
    SvcPower_Init();
    s_t0 = 0u;
}

void tearDown(void) {}

/* Ét tick på tidspunktet s_t0 + ms (wrapper som target). */
static void TickAt(uint32_t ms)
{
    MockDrvTime_SetMs(s_t0 + ms);
    SvcPower_Tick();
}

/* RequestOn på tidspunktet t0. */
static void StartOnAt(uint32_t t0)
{
    s_t0 = t0;
    MockDrvTime_SetMs(t0);
    SvcPower_RequestOn();
}

/* Kør ON-sekvensen trin for trin fra det aktuelle trin til et givent trin (relativt til s_t0). */
static void RunOnToStep(uint8_t step)
{
    static const uint32_t k_Bnd[] = { 0u, 0u, BND_ON2, BND_ON3, BND_ON4, BND_ON5, BND_ON6,
                                      BND_ON7, BND_ON8 };
    for (uint8_t s = (uint8_t)(SvcPower_GetStep() + 1u); s <= step; s++)
    {
        TickAt(k_Bnd[s]);
    }
}

static void RunToRunning(void)
{
    StartOnAt(0u);
    RunOnToStep(8u);
}

/* RequestOff på tidspunktet t0 (s_t0 flyttes til OFF-starten). */
static void StartOffAt(uint32_t t0, SvcPower_OffReason_t reason)
{
    s_t0 = t0;
    MockDrvTime_SetMs(t0);
    SvcPower_RequestOff(reason);
}

static void AssertEvent(uint32_t idx, MockDrvSysio_Pin_t pin, bool level)
{
    MockDrvSysio_Event_t ev = MockDrvSysio_GetEvent(idx);
    TEST_ASSERT_EQUAL_INT_MESSAGE(pin, ev.pin, "forkert ben i rækkefølgen");
    TEST_ASSERT_EQUAL_MESSAGE(level, ev.level, "forkert niveau");
}

/* ===================== Grundtilstand ===================== */

void test_SvcPower_InitIsStandby(void)
{
    TEST_ASSERT_EQUAL(SVCPOWER_STANDBY, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(0u, SvcPower_GetStep());
    TEST_ASSERT_FALSE(SvcPower_IsStartupActive());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetEventCount());
}

void test_SvcPower_TickInStandbyDoesNothing(void)
{
    TickAt(100000u);
    TEST_ASSERT_EQUAL(SVCPOWER_STANDBY, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetEventCount());
}

/* ===================== ON-sekvens (FR-100) ===================== */

void test_SvcPower_RequestOnEntersOn1WithOutputsInLegacyOrder(void)
{
    StartOnAt(1000u);
    TEST_ASSERT_EQUAL(SVCPOWER_STARTING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(1u, SvcPower_GetStep());
    TEST_ASSERT_TRUE(SvcPower_IsStartupActive());

    /* AC-check-match: LED. ON1: DPS-relæ, touch ud af reset, display, logo (blink starter). */
    TEST_ASSERT_EQUAL_UINT32(5u, MockDrvSysio_GetEventCount());
    AssertEvent(0u, MOCKDRVSYSIO_PIN_ONSTBY_LED, true);
    AssertEvent(1u, MOCKDRVSYSIO_PIN_DPS_RELAY, true);
    AssertEvent(2u, MOCKDRVSYSIO_PIN_TOUCH_RESET, false);
    AssertEvent(3u, MOCKDRVSYSIO_PIN_DISP_ON_STBY, true);
    AssertEvent(4u, MOCKDRVSYSIO_PIN_GAD_LOGO, true);
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_SOFT_START));
}

void test_SvcPower_On1HoldsUntil500ms(void)
{
    StartOnAt(0u);
    TickAt(BND_ON2 - 1u);
    TEST_ASSERT_EQUAL_UINT8(1u, SvcPower_GetStep());
    TickAt(BND_ON2);
    TEST_ASSERT_EQUAL_UINT8(2u, SvcPower_GetStep());
}

void test_SvcPower_On2HoldsUntil1000ms(void)
{
    StartOnAt(0u);
    RunOnToStep(2u);
    TickAt(BND_ON3 - 1u);
    TEST_ASSERT_EQUAL_UINT8(2u, SvcPower_GetStep());
    TickAt(BND_ON3);
    TEST_ASSERT_EQUAL_UINT8(3u, SvcPower_GetStep());
}

void test_SvcPower_On3SwitchesSoftStartOn(void)
{
    StartOnAt(0u);
    RunOnToStep(2u);
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_SOFT_START));
    RunOnToStep(3u);
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_SOFT_START));
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_SOFT_START));
}

void test_SvcPower_SoftStartComesAfterDpsRelay(void)
{
    /* Relæ- og forsyningsrækkefølgen er hardwarebeskyttelse (FR-100). */
    StartOnAt(0u);
    RunOnToStep(3u);
    uint32_t dpsIdx = 0u;
    uint32_t softIdx = 0u;
    for (uint32_t i = 0u; i < MockDrvSysio_GetEventCount(); i++)
    {
        MockDrvSysio_Event_t ev = MockDrvSysio_GetEvent(i);
        if ((ev.pin == MOCKDRVSYSIO_PIN_DPS_RELAY) && ev.level)  { dpsIdx = i; }
        if ((ev.pin == MOCKDRVSYSIO_PIN_SOFT_START) && ev.level) { softIdx = i; }
    }
    TEST_ASSERT_TRUE(softIdx > dpsIdx);
}

void test_SvcPower_On3HoldsUntil2500ms(void)
{
    StartOnAt(0u);
    RunOnToStep(3u);
    TickAt(BND_ON4 - 1u);
    TEST_ASSERT_EQUAL_UINT8(3u, SvcPower_GetStep());
    TickAt(BND_ON4);
    TEST_ASSERT_EQUAL_UINT8(4u, SvcPower_GetStep());
}

void test_SvcPower_On4HoldsUntil5500ms(void)
{
    StartOnAt(0u);
    RunOnToStep(4u);
    TickAt(BND_ON5 - 1u);
    TEST_ASSERT_EQUAL_UINT8(4u, SvcPower_GetStep());
    TickAt(BND_ON5);
    TEST_ASSERT_EQUAL_UINT8(5u, SvcPower_GetStep());
}

void test_SvcPower_On5Stabilizes18sByDefault(void)
{
    StartOnAt(0u);
    RunOnToStep(5u);
    TickAt(BND_ON6 - 1u);
    TEST_ASSERT_EQUAL_UINT8(5u, SvcPower_GetStep());
    TickAt(BND_ON6);
    TEST_ASSERT_EQUAL_UINT8(6u, SvcPower_GetStep());
}

void test_SvcPower_On5Stabilizes23sWithPhono(void)
{
    StartOnAt(0u);
    RunOnToStep(5u);
    SvcPower_SetPhonoStabilization(true);
    TickAt(BND_ON6);
    TEST_ASSERT_EQUAL_UINT8(5u, SvcPower_GetStep());
    TickAt(BND_ON5 + SVCPOWER_T_STAB_PHONO_MS - 1u);
    TEST_ASSERT_EQUAL_UINT8(5u, SvcPower_GetStep());
    TickAt(BND_ON5 + SVCPOWER_T_STAB_PHONO_MS);
    TEST_ASSERT_EQUAL_UINT8(6u, SvcPower_GetStep());
}

void test_SvcPower_PhonoStabilizationIgnoredBeforeOn5(void)
{
    StartOnAt(0u);
    RunOnToStep(4u);
    SvcPower_SetPhonoStabilization(true);
    RunOnToStep(5u);
    TickAt(BND_ON6);
    TEST_ASSERT_EQUAL_UINT8(6u, SvcPower_GetStep());
}

void test_SvcPower_PhonoStabilizationCanBeWithdrawnInOn5(void)
{
    /* App kan vurdere phono-kravet igen i ON5; det sidste kald gælder. */
    StartOnAt(0u);
    RunOnToStep(5u);
    SvcPower_SetPhonoStabilization(true);
    SvcPower_SetPhonoStabilization(false);
    TickAt(BND_ON6);
    TEST_ASSERT_EQUAL_UINT8(6u, SvcPower_GetStep());
}

void test_SvcPower_PhonoStabilizationResetByNewOnSequence(void)
{
    StartOnAt(0u);
    RunOnToStep(5u);
    SvcPower_SetPhonoStabilization(true);
    StartOffAt(10000u, SVCPOWER_OFF_LINK);
    TickAt(BND_OFF2);
    TickAt(BND_OFF3);
    TickAt(BND_OFF4);
    TickAt(BND_STBY);
    TEST_ASSERT_EQUAL(SVCPOWER_STANDBY, SvcPower_GetState());

    StartOnAt(20000u);
    RunOnToStep(5u);
    TickAt(BND_ON6);
    TEST_ASSERT_EQUAL_UINT8(6u, SvcPower_GetStep());
}

void test_SvcPower_On6EntersRunningAfter1s(void)
{
    StartOnAt(0u);
    RunOnToStep(6u);
    TickAt(BND_ON7 - 1u);
    TEST_ASSERT_EQUAL(SVCPOWER_STARTING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(6u, SvcPower_GetStep());
    TickAt(BND_ON7);
    TEST_ASSERT_EQUAL(SVCPOWER_RUNNING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(SVCPOWER_STEP_RUN_FIRST, SvcPower_GetStep());
    TEST_ASSERT_FALSE(SvcPower_IsStartupActive());
}

void test_SvcPower_On7SetsLogoSolid(void)
{
    StartOnAt(0u);
    RunOnToStep(7u);
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_GAD_LOGO));
    uint32_t writes = MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_GAD_LOGO);
    TickAt(BND_ON7 + SVCPOWER_LOGO_BLINK_MS);
    TickAt(BND_ON7 + (2u * SVCPOWER_LOGO_BLINK_MS));
    TEST_ASSERT_EQUAL_UINT32(writes, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_GAD_LOGO));
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_GAD_LOGO));
}

void test_SvcPower_On7HoldsUntilOn8(void)
{
    StartOnAt(0u);
    RunOnToStep(7u);
    TickAt(BND_ON8 - 1u);
    TEST_ASSERT_EQUAL_UINT8(7u, SvcPower_GetStep());
    TickAt(BND_ON8);
    TEST_ASSERT_EQUAL(SVCPOWER_RUNNING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(8u, SvcPower_GetStep());
}

void test_SvcPower_On8IsFinal(void)
{
    RunToRunning();
    TickAt(BND_ON8 + 1000000u);
    TEST_ASSERT_EQUAL(SVCPOWER_RUNNING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(8u, SvcPower_GetStep());
}

void test_SvcPower_TickAdvancesAtMostOneStep(void)
{
    /* Et sent tick springer ikke trin over: hvert trin holder hele sin tid fra sin indgang. */
    StartOnAt(0u);
    TickAt(100000u);
    TEST_ASSERT_EQUAL_UINT8(2u, SvcPower_GetStep());
    TickAt(100000u + SVCPOWER_T_ON2_MS - 1u);
    TEST_ASSERT_EQUAL_UINT8(2u, SvcPower_GetStep());
    TickAt(100000u + SVCPOWER_T_ON2_MS);
    TEST_ASSERT_EQUAL_UINT8(3u, SvcPower_GetStep());
}

void test_SvcPower_NoOutputsWrittenBetweenOn3AndOn7ExceptLogo(void)
{
    /* ON4–ON6 er App-trin: svc_power skriver kun logo-blinket. */
    StartOnAt(0u);
    RunOnToStep(3u);
    uint32_t before = MockDrvSysio_GetEventCount()
                    - MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_GAD_LOGO);
    RunOnToStep(6u);
    uint32_t after = MockDrvSysio_GetEventCount()
                   - MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_GAD_LOGO);
    TEST_ASSERT_EQUAL_UINT32(before, after);
}

/* ===================== Logo-blink (TIM-52) ===================== */

void test_SvcPower_LogoBlinksEvery250msDuringStartup(void)
{
    StartOnAt(0u);
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_GAD_LOGO));
    TickAt(SVCPOWER_LOGO_BLINK_MS - 1u);
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_GAD_LOGO));
    TickAt(SVCPOWER_LOGO_BLINK_MS);
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_GAD_LOGO));
    TickAt(2u * SVCPOWER_LOGO_BLINK_MS);
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_GAD_LOGO));
}

/* ===================== Guards for RequestOn ===================== */

void test_SvcPower_RequestOnIgnoredWhileStarting(void)
{
    StartOnAt(0u);
    RunOnToStep(3u);
    uint32_t events = MockDrvSysio_GetEventCount();
    SvcPower_RequestOn();
    TEST_ASSERT_EQUAL_UINT8(3u, SvcPower_GetStep());
    TEST_ASSERT_EQUAL_UINT32(events, MockDrvSysio_GetEventCount());
}

void test_SvcPower_RequestOnIgnoredWhileRunning(void)
{
    RunToRunning();
    SvcPower_RequestOn();
    TEST_ASSERT_EQUAL(SVCPOWER_RUNNING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(8u, SvcPower_GetStep());
}

void test_SvcPower_RequestOnIgnoredWhileStopping(void)
{
    RunToRunning();
    StartOffAt(30000u, SVCPOWER_OFF_BUTTON);
    SvcPower_RequestOn();
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(1u, SvcPower_GetStep());
}

/* ===================== OFF-sekvens (FR-105) ===================== */

void test_SvcPower_RequestOffFromRunningEntersOff1WithoutGpioWrites(void)
{
    RunToRunning();
    uint32_t events = MockDrvSysio_GetEventCount();
    StartOffAt(30000u, SVCPOWER_OFF_BUTTON);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(1u, SvcPower_GetStep());
    TEST_ASSERT_FALSE(SvcPower_IsStartupActive());
    /* OFF1 er mute og gem (App). Forsyningerne holdes 5 ms endnu. */
    TEST_ASSERT_EQUAL_UINT32(events, MockDrvSysio_GetEventCount());
}

void test_SvcPower_Off2SwitchesSuppliesOffAfter5msInLegacyOrder(void)
{
    RunToRunning();
    StartOffAt(30000u, SVCPOWER_OFF_BUTTON);
    TickAt(BND_OFF2 - 1u);
    TEST_ASSERT_EQUAL_UINT8(1u, SvcPower_GetStep());
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_DPS_RELAY));

    uint32_t base = MockDrvSysio_GetEventCount();
    TickAt(BND_OFF2);
    TEST_ASSERT_EQUAL_UINT8(2u, SvcPower_GetStep());
    TEST_ASSERT_EQUAL_UINT32(base + 6u, MockDrvSysio_GetEventCount());
    AssertEvent(base + 0u, MOCKDRVSYSIO_PIN_SOFT_START, false);
    AssertEvent(base + 1u, MOCKDRVSYSIO_PIN_DPS_RELAY, false);
    AssertEvent(base + 2u, MOCKDRVSYSIO_PIN_TOUCH_RESET, true);
    AssertEvent(base + 3u, MOCKDRVSYSIO_PIN_DISP_ON_STBY, false);
    AssertEvent(base + 4u, MOCKDRVSYSIO_PIN_ONSTBY_LED, false);
    AssertEvent(base + 5u, MOCKDRVSYSIO_PIN_GAD_LOGO, false);
}

void test_SvcPower_OffStepsHold700Then50Then50ms(void)
{
    RunToRunning();
    StartOffAt(30000u, SVCPOWER_OFF_BUTTON);
    TickAt(BND_OFF2);

    TickAt(BND_OFF3 - 1u);
    TEST_ASSERT_EQUAL_UINT8(2u, SvcPower_GetStep());
    TickAt(BND_OFF3);
    TEST_ASSERT_EQUAL_UINT8(3u, SvcPower_GetStep());

    TickAt(BND_OFF4 - 1u);
    TEST_ASSERT_EQUAL_UINT8(3u, SvcPower_GetStep());
    TickAt(BND_OFF4);
    TEST_ASSERT_EQUAL_UINT8(4u, SvcPower_GetStep());

    TickAt(BND_STBY - 1u);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
    TickAt(BND_STBY);
    TEST_ASSERT_EQUAL(SVCPOWER_STANDBY, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(0u, SvcPower_GetStep());
}

void test_SvcPower_OffDuringStartupRunsSameSequence(void)
{
    StartOnAt(0u);
    RunOnToStep(2u);
    StartOffAt(700u, SVCPOWER_OFF_LINK);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(1u, SvcPower_GetStep());
    TickAt(BND_OFF2);
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_DPS_RELAY));
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_GAD_LOGO));
}

void test_SvcPower_NoLogoBlinkWhileStopping(void)
{
    StartOnAt(0u);
    RunOnToStep(2u);
    StartOffAt(700u, SVCPOWER_OFF_LINK);
    TickAt(BND_OFF2);
    uint32_t writes = MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_GAD_LOGO);
    TickAt(BND_OFF2 + SVCPOWER_LOGO_BLINK_MS);
    TickAt(BND_OFF3);
    TEST_ASSERT_EQUAL_UINT32(writes, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_GAD_LOGO));
}

void test_SvcPower_FullCycleCanBeRepeated(void)
{
    RunToRunning();
    StartOffAt(30000u, SVCPOWER_OFF_BUTTON);
    TickAt(BND_OFF2);
    TickAt(BND_OFF3);
    TickAt(BND_OFF4);
    TickAt(BND_STBY);
    TEST_ASSERT_EQUAL(SVCPOWER_STANDBY, SvcPower_GetState());

    StartOnAt(40000u);
    TEST_ASSERT_EQUAL(SVCPOWER_STARTING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(1u, SvcPower_GetStep());
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_DPS_RELAY));
    RunOnToStep(8u);
    TEST_ASSERT_EQUAL(SVCPOWER_RUNNING, SvcPower_GetState());
}

/* ===================== Guards for RequestOff (FR-106, §9.22, FR-107) ===================== */

void test_SvcPower_AllOffReasonsIgnoredInStandby(void)
{
    SvcPower_RequestOff(SVCPOWER_OFF_BUTTON);
    SvcPower_RequestOff(SVCPOWER_OFF_IR);
    SvcPower_RequestOff(SVCPOWER_OFF_LINK);
    SvcPower_RequestOff(SVCPOWER_OFF_LEFT_SUPPLY);
    SvcPower_RequestOff(SVCPOWER_OFF_AUTO_STANDBY);
    TEST_ASSERT_EQUAL(SVCPOWER_STANDBY, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetEventCount());
}

void test_SvcPower_ButtonIgnoredBeforeOn4(void)
{
    StartOnAt(0u);
    RunOnToStep(3u);
    SvcPower_RequestOff(SVCPOWER_OFF_BUTTON);
    TEST_ASSERT_EQUAL(SVCPOWER_STARTING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(3u, SvcPower_GetStep());
}

void test_SvcPower_ButtonAcceptedFromOn4(void)
{
    StartOnAt(0u);
    RunOnToStep(4u);
    SvcPower_RequestOff(SVCPOWER_OFF_BUTTON);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
    TEST_ASSERT_EQUAL(SVCPOWER_OFF_BUTTON, SvcPower_GetOffReason());
}

void test_SvcPower_IrIgnoredBeforeOn4(void)
{
    StartOnAt(0u);
    RunOnToStep(3u);
    SvcPower_RequestOff(SVCPOWER_OFF_IR);
    TEST_ASSERT_EQUAL(SVCPOWER_STARTING, SvcPower_GetState());
}

void test_SvcPower_IrAcceptedInOn5(void)
{
    /* §9.22: 124 i ON5 skal starte OFF-sekvensen. */
    StartOnAt(0u);
    RunOnToStep(5u);
    SvcPower_RequestOff(SVCPOWER_OFF_IR);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
    TEST_ASSERT_EQUAL(SVCPOWER_OFF_IR, SvcPower_GetOffReason());
}

void test_SvcPower_IrAcceptedWhileRunning(void)
{
    RunToRunning();
    SvcPower_RequestOff(SVCPOWER_OFF_IR);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
}

void test_SvcPower_LinkAcceptedInOn1(void)
{
    StartOnAt(0u);
    SvcPower_RequestOff(SVCPOWER_OFF_LINK);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
    TEST_ASSERT_EQUAL(SVCPOWER_OFF_LINK, SvcPower_GetOffReason());
}

void test_SvcPower_LinkAcceptedWhileRunning(void)
{
    RunToRunning();
    SvcPower_RequestOff(SVCPOWER_OFF_LINK);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
}

void test_SvcPower_LeftSupplyAcceptedDuringStartupAndRunning(void)
{
    StartOnAt(0u);
    SvcPower_RequestOff(SVCPOWER_OFF_LEFT_SUPPLY);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
    TEST_ASSERT_EQUAL(SVCPOWER_OFF_LEFT_SUPPLY, SvcPower_GetOffReason());

    SvcPower_Init();
    RunToRunning();
    SvcPower_RequestOff(SVCPOWER_OFF_LEFT_SUPPLY);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
}

void test_SvcPower_AutoStandbyIgnoredDuringStartup(void)
{
    StartOnAt(0u);
    RunOnToStep(6u);
    SvcPower_RequestOff(SVCPOWER_OFF_AUTO_STANDBY);
    TEST_ASSERT_EQUAL(SVCPOWER_STARTING, SvcPower_GetState());
}

void test_SvcPower_AutoStandbyAcceptedWhileRunning(void)
{
    RunToRunning();
    SvcPower_RequestOff(SVCPOWER_OFF_AUTO_STANDBY);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
    TEST_ASSERT_EQUAL(SVCPOWER_OFF_AUTO_STANDBY, SvcPower_GetOffReason());
}

void test_SvcPower_AutoStandbyAcceptedInOn7(void)
{
    /* FR-107: RUNNING begynder, når ON7 er nået. */
    StartOnAt(0u);
    RunOnToStep(7u);
    SvcPower_RequestOff(SVCPOWER_OFF_AUTO_STANDBY);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
}

void test_SvcPower_SecondOffRequestWhileStoppingIsIgnored(void)
{
    RunToRunning();
    StartOffAt(30000u, SVCPOWER_OFF_BUTTON);
    TickAt(BND_OFF2);
    TickAt(BND_OFF2 + 100u);
    SvcPower_RequestOff(SVCPOWER_OFF_LINK);
    TEST_ASSERT_EQUAL(SVCPOWER_STOPPING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_UINT8(2u, SvcPower_GetStep());
    TEST_ASSERT_EQUAL(SVCPOWER_OFF_BUTTON, SvcPower_GetOffReason());
    /* Sekvensen genstartes ikke: OFF3 kommer stadig 700 ms efter OFF2's indgang. */
    TickAt(BND_OFF3);
    TEST_ASSERT_EQUAL_UINT8(3u, SvcPower_GetStep());
}

/* ===================== Gem ved sluk (§9.8) ===================== */

void test_SvcPower_ShouldSaveOnOffWhenOffFromRunning(void)
{
    RunToRunning();
    SvcPower_RequestOff(SVCPOWER_OFF_BUTTON);
    TEST_ASSERT_TRUE(SvcPower_ShouldSaveOnOff());
}

void test_SvcPower_ShouldNotSaveOnOffDuringStartup(void)
{
    StartOnAt(0u);
    RunOnToStep(5u);
    SvcPower_RequestOff(SVCPOWER_OFF_IR);
    TEST_ASSERT_FALSE(SvcPower_ShouldSaveOnOff());
}

/* ===================== Brugerkontrol fra ON8 (§9.22, beslutning 2026-12-01) ===================== */

void test_SvcPower_UserControlNotAllowedInStandby(void)
{
    TEST_ASSERT_FALSE(SvcPower_IsUserControlAllowed());
}

void test_SvcPower_UserControlNotAllowedFromOn1ToOn7(void)
{
    /* Tabel over hele opstarten, også ON7, hvor RUNNING allerede er begyndt. */
    StartOnAt(0u);
    for (uint8_t step = 1u; step < SVCPOWER_STEP_USER_CONTROL; step++)
    {
        RunOnToStep(step);
        TEST_ASSERT_EQUAL_UINT8(step, SvcPower_GetStep());
        TEST_ASSERT_FALSE_MESSAGE(SvcPower_IsUserControlAllowed(), "brugerkontrol før ON8");
    }
    TEST_ASSERT_EQUAL(SVCPOWER_RUNNING, SvcPower_GetState());
}

void test_SvcPower_UserControlAllowedFromOn8(void)
{
    RunToRunning();
    TEST_ASSERT_EQUAL_UINT8(SVCPOWER_STEP_USER_CONTROL, SvcPower_GetStep());
    TEST_ASSERT_TRUE(SvcPower_IsUserControlAllowed());
}

void test_SvcPower_UserControlRevokedWhenOffStarts(void)
{
    RunToRunning();
    StartOffAt(BND_ON8 + 1000u, SVCPOWER_OFF_BUTTON);
    TEST_ASSERT_FALSE(SvcPower_IsUserControlAllowed());
    TickAt(BND_OFF2);
    TickAt(BND_OFF3);
    TickAt(BND_OFF4);
    TEST_ASSERT_EQUAL_UINT8(4u, SvcPower_GetStep());
    TEST_ASSERT_FALSE(SvcPower_IsUserControlAllowed());
    TickAt(BND_STBY);
    TEST_ASSERT_EQUAL(SVCPOWER_STANDBY, SvcPower_GetState());
    TEST_ASSERT_FALSE(SvcPower_IsUserControlAllowed());
}

void test_SvcPower_UserControlReturnsAtOn8OfNextOnSequence(void)
{
    RunToRunning();
    StartOffAt(BND_ON8 + 1000u, SVCPOWER_OFF_BUTTON);
    TickAt(BND_OFF2);
    TickAt(BND_OFF3);
    TickAt(BND_OFF4);
    TickAt(BND_STBY);

    StartOnAt(100000u);
    RunOnToStep(7u);
    TEST_ASSERT_FALSE(SvcPower_IsUserControlAllowed());
    RunOnToStep(8u);
    TEST_ASSERT_TRUE(SvcPower_IsUserControlAllowed());
}

/* ===================== NowMs()-wrap midt i en sekvens ===================== */

void test_SvcPower_OnSequenceTimingHoldsAcrossNowMsWrap(void)
{
    /* Wrap ligger i ON5 (RequestOn 10 s før 2^32): alle grænser skal stadig holde præcist. */
    StartOnAt(0xFFFFFFFFu - 10000u + 1u);
    RunOnToStep(5u);
    TickAt(BND_ON6 - 1u);
    TEST_ASSERT_EQUAL_UINT8(5u, SvcPower_GetStep());
    TickAt(BND_ON6);
    TEST_ASSERT_EQUAL_UINT8(6u, SvcPower_GetStep());
    TickAt(BND_ON7 - 1u);
    TEST_ASSERT_EQUAL(SVCPOWER_STARTING, SvcPower_GetState());
    TickAt(BND_ON7);
    TEST_ASSERT_EQUAL(SVCPOWER_RUNNING, SvcPower_GetState());
    TickAt(BND_ON8);
    TEST_ASSERT_EQUAL_UINT8(8u, SvcPower_GetStep());
}

void test_SvcPower_StepDoesNotAdvanceEarlyWhenWrapFallsInsideStep(void)
{
    /* ON1 starter 100 ms før wrap. En naiv sammenligning (nu >= start + tid) ville skifte straks,
       fordi start + tid allerede er wrappet til 400. */
    StartOnAt(0xFFFFFFFFu - 100u + 1u);
    TickAt(50u);      /* NowMs er 50 før wrap */
    TEST_ASSERT_EQUAL_UINT8(1u, SvcPower_GetStep());
    TickAt(200u);     /* NowMs er 100 efter wrap */
    TEST_ASSERT_EQUAL_UINT8(1u, SvcPower_GetStep());
    TickAt(BND_ON2);
    TEST_ASSERT_EQUAL_UINT8(2u, SvcPower_GetStep());
}

void test_SvcPower_OffSequenceTimingHoldsAcrossNowMsWrap(void)
{
    RunToRunning();
    StartOffAt(0xFFFFFFFFu - 300u + 1u, SVCPOWER_OFF_BUTTON);   /* wrap i OFF2 */
    TickAt(BND_OFF2);
    TEST_ASSERT_EQUAL_UINT8(2u, SvcPower_GetStep());
    TickAt(BND_OFF3 - 1u);
    TEST_ASSERT_EQUAL_UINT8(2u, SvcPower_GetStep());
    TickAt(BND_OFF3);
    TEST_ASSERT_EQUAL_UINT8(3u, SvcPower_GetStep());
    TickAt(BND_OFF4);
    TickAt(BND_STBY);
    TEST_ASSERT_EQUAL(SVCPOWER_STANDBY, SvcPower_GetState());
}

void test_SvcPower_LogoBlinkKeepsPeriodAcrossNowMsWrap(void)
{
    StartOnAt(0xFFFFFFFFu - 100u + 1u);
    TickAt(SVCPOWER_LOGO_BLINK_MS - 1u);
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_GAD_LOGO));
    TickAt(SVCPOWER_LOGO_BLINK_MS);
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_GAD_LOGO));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_SvcPower_InitIsStandby);
    RUN_TEST(test_SvcPower_TickInStandbyDoesNothing);

    RUN_TEST(test_SvcPower_RequestOnEntersOn1WithOutputsInLegacyOrder);
    RUN_TEST(test_SvcPower_On1HoldsUntil500ms);
    RUN_TEST(test_SvcPower_On2HoldsUntil1000ms);
    RUN_TEST(test_SvcPower_On3SwitchesSoftStartOn);
    RUN_TEST(test_SvcPower_SoftStartComesAfterDpsRelay);
    RUN_TEST(test_SvcPower_On3HoldsUntil2500ms);
    RUN_TEST(test_SvcPower_On4HoldsUntil5500ms);
    RUN_TEST(test_SvcPower_On5Stabilizes18sByDefault);
    RUN_TEST(test_SvcPower_On5Stabilizes23sWithPhono);
    RUN_TEST(test_SvcPower_PhonoStabilizationIgnoredBeforeOn5);
    RUN_TEST(test_SvcPower_PhonoStabilizationCanBeWithdrawnInOn5);
    RUN_TEST(test_SvcPower_PhonoStabilizationResetByNewOnSequence);
    RUN_TEST(test_SvcPower_On6EntersRunningAfter1s);
    RUN_TEST(test_SvcPower_On7SetsLogoSolid);
    RUN_TEST(test_SvcPower_On7HoldsUntilOn8);
    RUN_TEST(test_SvcPower_On8IsFinal);
    RUN_TEST(test_SvcPower_TickAdvancesAtMostOneStep);
    RUN_TEST(test_SvcPower_NoOutputsWrittenBetweenOn3AndOn7ExceptLogo);

    RUN_TEST(test_SvcPower_LogoBlinksEvery250msDuringStartup);

    RUN_TEST(test_SvcPower_RequestOnIgnoredWhileStarting);
    RUN_TEST(test_SvcPower_RequestOnIgnoredWhileRunning);
    RUN_TEST(test_SvcPower_RequestOnIgnoredWhileStopping);

    RUN_TEST(test_SvcPower_RequestOffFromRunningEntersOff1WithoutGpioWrites);
    RUN_TEST(test_SvcPower_Off2SwitchesSuppliesOffAfter5msInLegacyOrder);
    RUN_TEST(test_SvcPower_OffStepsHold700Then50Then50ms);
    RUN_TEST(test_SvcPower_OffDuringStartupRunsSameSequence);
    RUN_TEST(test_SvcPower_NoLogoBlinkWhileStopping);
    RUN_TEST(test_SvcPower_FullCycleCanBeRepeated);

    RUN_TEST(test_SvcPower_AllOffReasonsIgnoredInStandby);
    RUN_TEST(test_SvcPower_ButtonIgnoredBeforeOn4);
    RUN_TEST(test_SvcPower_ButtonAcceptedFromOn4);
    RUN_TEST(test_SvcPower_IrIgnoredBeforeOn4);
    RUN_TEST(test_SvcPower_IrAcceptedInOn5);
    RUN_TEST(test_SvcPower_IrAcceptedWhileRunning);
    RUN_TEST(test_SvcPower_LinkAcceptedInOn1);
    RUN_TEST(test_SvcPower_LinkAcceptedWhileRunning);
    RUN_TEST(test_SvcPower_LeftSupplyAcceptedDuringStartupAndRunning);
    RUN_TEST(test_SvcPower_AutoStandbyIgnoredDuringStartup);
    RUN_TEST(test_SvcPower_AutoStandbyAcceptedWhileRunning);
    RUN_TEST(test_SvcPower_AutoStandbyAcceptedInOn7);
    RUN_TEST(test_SvcPower_SecondOffRequestWhileStoppingIsIgnored);

    RUN_TEST(test_SvcPower_ShouldSaveOnOffWhenOffFromRunning);
    RUN_TEST(test_SvcPower_ShouldNotSaveOnOffDuringStartup);

    RUN_TEST(test_SvcPower_UserControlNotAllowedInStandby);
    RUN_TEST(test_SvcPower_UserControlNotAllowedFromOn1ToOn7);
    RUN_TEST(test_SvcPower_UserControlAllowedFromOn8);
    RUN_TEST(test_SvcPower_UserControlRevokedWhenOffStarts);
    RUN_TEST(test_SvcPower_UserControlReturnsAtOn8OfNextOnSequence);

    RUN_TEST(test_SvcPower_OnSequenceTimingHoldsAcrossNowMsWrap);
    RUN_TEST(test_SvcPower_StepDoesNotAdvanceEarlyWhenWrapFallsInsideStep);
    RUN_TEST(test_SvcPower_OffSequenceTimingHoldsAcrossNowMsWrap);
    RUN_TEST(test_SvcPower_LogoBlinkKeepsPeriodAcrossNowMsWrap);
    return UNITY_END();
}
