/*
 * test_app_link12v.c — TST-52: 12V-linket tænder, slukker på faldende flanke og blokeres efter en
 * manuel sluk (#13, FR-121, FR-106c, FR-107).
 *
 * Kører den rigtige svc_power og svc_debounce mod mock_drv_sysio og mock_drv_time. Linket samples
 * hvert ms (LinkFor), så debounce-grænserne kan rammes præcist.
 */
#include "unity.h"
#include "app/app_link12v.h"
#include "svc/svc_power.h"
#include "svc/svc_debounce.h"
#include "mock_drv_time.h"
#include "mock_drv_sysio.h"

static uint32_t s_now;

void setUp(void)
{
    MockDrvTime_Reset();
    MockDrvSysio_Reset();
    SvcPower_Init();
    s_now = 1000u;
    MockDrvTime_SetMs(s_now);
    AppLink12v_Init();
}

void tearDown(void) {}

/* Sæt linket og tick hvert ms i ms millisekunder (første tick på det aktuelle tidspunkt). */
static void LinkFor(bool active, uint32_t ms)
{
    MockDrvSysio_SetLink12V(active);
    for (uint32_t i = 0u; i < ms; i++)
    {
        MockDrvTime_SetMs(s_now);
        AppLink12v_Tick();
        s_now++;
    }
}

/* Et enkelt tick med linket på det aktuelle tidspunkt (uden at flytte tiden). */
static void TickNow(void)
{
    MockDrvTime_SetMs(s_now);
    AppLink12v_Tick();
}

/* Linket stabilt aktivt (debounced). */
static void LinkBecomesActive(void)
{
    LinkFor(true, SVCDEBOUNCE_T_LINK12V_RISE_MS + 1u);
    TEST_ASSERT_TRUE(AppLink12v_IsActive());
}

/* Kør svc_power til RUNNING (ON8) fra det aktuelle tidspunkt; linket samples undervejs. */
static void PowerToRunning(void)
{
    MockDrvTime_SetMs(s_now);
    SvcPower_RequestOn();
    for (uint32_t i = 0u; i < 40u; i++)
    {
        s_now += 1000u;
        MockDrvTime_SetMs(s_now);
        SvcPower_Tick();
        AppLink12v_Tick();
    }
    TEST_ASSERT_TRUE(SvcPower_IsUserControlAllowed());
}

/* Manuel sluk med den givne årsag, set af linket i næste tick. */
static void OffBy(SvcPower_OffReason_t reason)
{
    MockDrvTime_SetMs(s_now);
    SvcPower_RequestOff(reason);
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STOPPING, SvcPower_GetState());
    TickNow();
}

/* ===================== Debounce og ønsket om at tænde ===================== */

void test_Link_AfterInit_InactiveAndUnblocked(void)
{
    TEST_ASSERT_FALSE(AppLink12v_IsActive());
    TEST_ASSERT_FALSE(AppLink12v_IsBlocked());
    TEST_ASSERT_FALSE(AppLink12v_WantsOn());
}

void test_Link_ActiveFor20Ms_WantsOn(void)
{
    LinkFor(true, SVCDEBOUNCE_T_LINK12V_RISE_MS);   /* t0 … t0+19 */
    TEST_ASSERT_FALSE(AppLink12v_WantsOn());
    TickNow();                                      /* t0+20 */
    TEST_ASSERT_TRUE(AppLink12v_IsActive());
    TEST_ASSERT_TRUE(AppLink12v_WantsOn());
}

void test_Link_ShortPulse_DoesNotWantOn(void)
{
    LinkFor(true, SVCDEBOUNCE_T_LINK12V_RISE_MS);
    LinkFor(false, 1u);
    LinkFor(true, SVCDEBOUNCE_T_LINK12V_RISE_MS);
    TEST_ASSERT_FALSE(AppLink12v_WantsOn());
}

/* Linket tænder ikke selv: tændingen går via boot-beslutningen og AC-checket. */
void test_Link_Active_DoesNotRequestOnByItself(void)
{
    LinkFor(true, 100u);
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STANDBY, SvcPower_GetState());
}

/* ===================== Faldende flanke slukker (FR-106c) ===================== */

void test_Link_FallingEdgeInRunning_OffAfter30Ms(void)
{
    LinkBecomesActive();
    PowerToRunning();

    LinkFor(false, SVCDEBOUNCE_T_LINK12V_FALL_MS);   /* t0 … t0+29 */
    TEST_ASSERT_EQUAL_INT(SVCPOWER_RUNNING, SvcPower_GetState());
    TickNow();                                       /* t0+30 */
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STOPPING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_INT(SVCPOWER_OFF_LINK, SvcPower_GetOffReason());
}

void test_Link_ShortDropoutInRunning_NoOff(void)
{
    LinkBecomesActive();
    PowerToRunning();

    LinkFor(false, SVCDEBOUNCE_T_LINK12V_FALL_MS);
    LinkFor(true, 5u);
    LinkFor(false, SVCDEBOUNCE_T_LINK12V_FALL_MS);
    TEST_ASSERT_EQUAL_INT(SVCPOWER_RUNNING, SvcPower_GetState());
}

/* Uanset hvad der tændte: også under opstart (ON2) og efter tænding med knappen. */
void test_Link_FallingEdgeDuringStartup_Off(void)
{
    LinkBecomesActive();
    MockDrvTime_SetMs(s_now);
    SvcPower_RequestOn();
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STARTING, SvcPower_GetState());

    LinkFor(false, SVCDEBOUNCE_T_LINK12V_FALL_MS + 1u);
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STOPPING, SvcPower_GetState());
    TEST_ASSERT_EQUAL_INT(SVCPOWER_OFF_LINK, SvcPower_GetOffReason());
}

void test_Link_FallingEdgeInStandby_NothingHappens(void)
{
    LinkBecomesActive();
    LinkFor(false, SVCDEBOUNCE_T_LINK12V_FALL_MS + 1u);
    TEST_ASSERT_FALSE(AppLink12v_IsActive());
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STANDBY, SvcPower_GetState());
}

/* ===================== Blokering efter manuel sluk ===================== */

void test_Link_ButtonOffWhileActive_Blocks(void)
{
    LinkBecomesActive();
    PowerToRunning();
    OffBy(SVCPOWER_OFF_BUTTON);

    TEST_ASSERT_TRUE(AppLink12v_IsBlocked());
    TEST_ASSERT_TRUE(AppLink12v_IsActive());
    TEST_ASSERT_FALSE(AppLink12v_WantsOn());
}

void test_Link_IrOffWhileActive_Blocks(void)
{
    LinkBecomesActive();
    PowerToRunning();
    OffBy(SVCPOWER_OFF_IR);
    TEST_ASSERT_TRUE(AppLink12v_IsBlocked());
}

/* FR-107: Auto Standby med aktivt link er en manuel sluk (beslutning 2026-11-27). */
void test_Link_AutoStandbyWhileActive_Blocks(void)
{
    LinkBecomesActive();
    PowerToRunning();
    OffBy(SVCPOWER_OFF_AUTO_STANDBY);
    TEST_ASSERT_TRUE(AppLink12v_IsBlocked());
}

void test_Link_ManualOffWhileInactive_DoesNotBlock(void)
{
    PowerToRunning();
    OffBy(SVCPOWER_OFF_BUTTON);
    TEST_ASSERT_FALSE(AppLink12v_IsBlocked());
}

/* Venstre forsyning er ingen manuel sluk: linket blokeres ikke. */
void test_Link_LeftSupplyOffWhileActive_DoesNotBlock(void)
{
    LinkBecomesActive();
    PowerToRunning();
    OffBy(SVCPOWER_OFF_LEFT_SUPPLY);
    TEST_ASSERT_FALSE(AppLink12v_IsBlocked());
    TEST_ASSERT_TRUE(AppLink12v_WantsOn());
}

/* Blokeringen holder, så længe linket er aktivt, også hen over OFF-sekvensen og standby (IDLE). */
void test_Link_Blocked_StaysBlockedWhileActive(void)
{
    LinkBecomesActive();
    PowerToRunning();
    OffBy(SVCPOWER_OFF_BUTTON);

    for (uint32_t i = 0u; i < 20u; i++)
    {
        s_now += 100u;
        MockDrvTime_SetMs(s_now);
        SvcPower_Tick();
        AppLink12v_Tick();
    }
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STANDBY, SvcPower_GetState());
    TEST_ASSERT_TRUE(AppLink12v_IsBlocked());
    TEST_ASSERT_FALSE(AppLink12v_WantsOn());
}

/* Et prel under 30 ms er ikke "har været inaktivt". */
void test_Link_Blocked_ShortDropout_StaysBlocked(void)
{
    LinkBecomesActive();
    PowerToRunning();
    OffBy(SVCPOWER_OFF_BUTTON);

    LinkFor(false, SVCDEBOUNCE_T_LINK12V_FALL_MS);
    LinkFor(true, SVCDEBOUNCE_T_LINK12V_RISE_MS + 1u);
    TEST_ASSERT_TRUE(AppLink12v_IsBlocked());
    TEST_ASSERT_FALSE(AppLink12v_WantsOn());
}

void test_Link_Blocked_InactiveThenActive_WantsOnAgain(void)
{
    LinkBecomesActive();
    PowerToRunning();
    OffBy(SVCPOWER_OFF_BUTTON);

    LinkFor(false, SVCDEBOUNCE_T_LINK12V_FALL_MS + 1u);
    TEST_ASSERT_FALSE(AppLink12v_IsBlocked());
    TEST_ASSERT_FALSE(AppLink12v_WantsOn());

    LinkFor(true, SVCDEBOUNCE_T_LINK12V_RISE_MS + 1u);
    TEST_ASSERT_TRUE(AppLink12v_WantsOn());
}

/* Blokeringen sættes én gang pr. sluk: når den er ophævet, genopstår den ikke af den gamle sluk. */
void test_Link_UnblockedDuringStopping_NotReblocked(void)
{
    LinkBecomesActive();
    PowerToRunning();
    OffBy(SVCPOWER_OFF_BUTTON);

    LinkFor(false, SVCDEBOUNCE_T_LINK12V_FALL_MS + 1u);
    LinkFor(true, SVCDEBOUNCE_T_LINK12V_RISE_MS + 1u);
    TEST_ASSERT_EQUAL_INT(SVCPOWER_STOPPING, SvcPower_GetState());
    TEST_ASSERT_FALSE(AppLink12v_IsBlocked());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_Link_AfterInit_InactiveAndUnblocked);
    RUN_TEST(test_Link_ActiveFor20Ms_WantsOn);
    RUN_TEST(test_Link_ShortPulse_DoesNotWantOn);
    RUN_TEST(test_Link_Active_DoesNotRequestOnByItself);
    RUN_TEST(test_Link_FallingEdgeInRunning_OffAfter30Ms);
    RUN_TEST(test_Link_ShortDropoutInRunning_NoOff);
    RUN_TEST(test_Link_FallingEdgeDuringStartup_Off);
    RUN_TEST(test_Link_FallingEdgeInStandby_NothingHappens);
    RUN_TEST(test_Link_ButtonOffWhileActive_Blocks);
    RUN_TEST(test_Link_IrOffWhileActive_Blocks);
    RUN_TEST(test_Link_AutoStandbyWhileActive_Blocks);
    RUN_TEST(test_Link_ManualOffWhileInactive_DoesNotBlock);
    RUN_TEST(test_Link_LeftSupplyOffWhileActive_DoesNotBlock);
    RUN_TEST(test_Link_Blocked_StaysBlockedWhileActive);
    RUN_TEST(test_Link_Blocked_ShortDropout_StaysBlocked);
    RUN_TEST(test_Link_Blocked_InactiveThenActive_WantsOnAgain);
    RUN_TEST(test_Link_UnblockedDuringStopping_NotReblocked);
    return UNITY_END();
}
