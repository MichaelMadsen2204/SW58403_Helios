/*
 * test_gui_bridge.c — GUI-broen uden Legato (#17, TST-58, NFR-020, CONVENTIONS §10).
 *
 * UNIT_TEST-seamen erstatter Legatos skærm-API. Testene dækker registrering af refresh-callbacks
 * og dirty-kilder, widget-sikkerheden (kun current screen, aldrig under skift), den dirty-drevne
 * opdatering, valideret skærmskift og politik efter lykkedes skift ([D333] #233). Skabelonen er
 * [D333] tests/test_gui_bridge.c @ fe1787d. Dirty-kilderne er her to falske App-flag, fordi
 * Helios' app_audio_ctrl kommer med #12.
 */
#include "unity.h"
#include "gui/gui_bridge.h"

#define SCREEN_A      1u
#define SCREEN_B      7u
#define SCREEN_NONE   99u

static int s_refreshA;
static int s_refreshB;
static void RefreshA(void) { ++s_refreshA; }
static void RefreshB(void) { ++s_refreshB; }

/* To falske dirty-kilder i Application Layer. */
static bool s_dirty1;
static bool s_dirty2;
static int  s_clear1;
static bool Dirty1Get(void)   { return s_dirty1; }
static void Dirty1Clear(void) { s_dirty1 = false; ++s_clear1; }
static bool Dirty2Get(void)   { return s_dirty2; }
static void Dirty2Clear(void) { s_dirty2 = false; }

/* Politik-stub til ShowScreenThen: tæller kald og husker, om skiftet var udstedt først. */
static int      s_policyCalls;
static uint32_t s_shownWhenPolicyRan;
static void Policy(void)
{
    ++s_policyCalls;
    s_shownWhenPolicyRan = GuiBridge_TestGetLastShown();
}

void setUp(void)
{
    GuiBridge_Init();
    s_refreshA = 0;
    s_refreshB = 0;
    s_dirty1   = false;
    s_dirty2   = false;
    s_clear1   = 0;
    s_policyCalls        = 0;
    s_shownWhenPolicyRan = 0u;
    TEST_ASSERT_EQUAL(GUIBRIDGE_OK, GuiBridge_RegisterDirtySource(Dirty1Get, Dirty1Clear));
}

void tearDown(void) {}

/* ===== Registrering ===== */

void test_GuiBridge_RegisterRejectsNullCallback(void)
{
    TEST_ASSERT_EQUAL(GUIBRIDGE_ERR_PARAM, GuiBridge_RegisterScreen(SCREEN_A, NULL));
}

void test_GuiBridge_RegisterOkThenFullWhenTableExhausted(void)
{
    for (uint32_t id = 0u; id < GUIBRIDGE_MAX_SCREENS; ++id)
    {
        TEST_ASSERT_EQUAL(GUIBRIDGE_OK, GuiBridge_RegisterScreen(id, RefreshA));
    }
    TEST_ASSERT_EQUAL(GUIBRIDGE_ERR_FULL, GuiBridge_RegisterScreen(GUIBRIDGE_MAX_SCREENS, RefreshA));
    /* En kendt skærm kan stadig genregistreres i en fuld tabel. */
    TEST_ASSERT_EQUAL(GUIBRIDGE_OK, GuiBridge_RegisterScreen(0u, RefreshB));
}

/* FR-800: 24 skærme i Helios 2.0 (1.0's 23 − SN_SET + autoStandby + autoStandbyWarning). */
void test_GuiBridge_ScreenTableHoldsHeliosCatalog(void)
{
    TEST_ASSERT_TRUE(GUIBRIDGE_MAX_SCREENS >= 24u);
}

void test_GuiBridge_ReregisterUpdatesWithoutGrowing(void)
{
    TEST_ASSERT_EQUAL(GUIBRIDGE_OK, GuiBridge_RegisterScreen(SCREEN_A, RefreshA));
    TEST_ASSERT_EQUAL(GUIBRIDGE_OK, GuiBridge_RegisterScreen(SCREEN_A, RefreshB));

    GuiBridge_TestSetCurrentScreen(SCREEN_A);
    s_dirty1 = true;
    GuiBridge_Tick();

    TEST_ASSERT_EQUAL_INT(0, s_refreshA);
    TEST_ASSERT_EQUAL_INT(1, s_refreshB);
}

void test_GuiBridge_DirtySourceRejectsNull(void)
{
    TEST_ASSERT_EQUAL(GUIBRIDGE_ERR_PARAM, GuiBridge_RegisterDirtySource(NULL, Dirty1Clear));
    TEST_ASSERT_EQUAL(GUIBRIDGE_ERR_PARAM, GuiBridge_RegisterDirtySource(Dirty1Get, NULL));
}

/* Samme kilde to gange giver én post: flaget ryddes én gang pr. tick. */
void test_GuiBridge_DirtySourceSameGetRegistersOnce(void)
{
    TEST_ASSERT_EQUAL(GUIBRIDGE_OK, GuiBridge_RegisterDirtySource(Dirty1Get, Dirty1Clear));
    s_dirty1 = true;

    GuiBridge_Tick();

    TEST_ASSERT_EQUAL_INT(1, s_clear1);
}

/* ===== Widget-sikkerhed (§10) ===== */

void test_GuiBridge_IsScreenActiveOnlyWhenCurrentAndNotChanging(void)
{
    GuiBridge_TestSetCurrentScreen(SCREEN_A);
    GuiBridge_TestSetChanging(false);
    TEST_ASSERT_TRUE(GuiBridge_IsScreenActive(SCREEN_A));
    TEST_ASSERT_FALSE(GuiBridge_IsScreenActive(SCREEN_B));

    GuiBridge_TestSetChanging(true);
    TEST_ASSERT_FALSE(GuiBridge_IsScreenActive(SCREEN_A));
}

/* ===== Dirty-drevet opdatering ===== */

void test_GuiBridge_TickRefreshesActiveScreenWhenDirty(void)
{
    (void)GuiBridge_RegisterScreen(SCREEN_A, RefreshA);
    GuiBridge_TestSetCurrentScreen(SCREEN_A);
    s_dirty1 = true;

    GuiBridge_Tick();

    TEST_ASSERT_EQUAL_INT(1, s_refreshA);
    TEST_ASSERT_FALSE(s_dirty1);
}

void test_GuiBridge_TickOnlyRefreshesActiveScreen(void)
{
    (void)GuiBridge_RegisterScreen(SCREEN_A, RefreshA);
    (void)GuiBridge_RegisterScreen(SCREEN_B, RefreshB);
    GuiBridge_TestSetCurrentScreen(SCREEN_B);
    s_dirty1 = true;

    GuiBridge_Tick();

    TEST_ASSERT_EQUAL_INT(0, s_refreshA);
    TEST_ASSERT_EQUAL_INT(1, s_refreshB);
}

void test_GuiBridge_TickDoesNothingWhenNotDirty(void)
{
    (void)GuiBridge_RegisterScreen(SCREEN_A, RefreshA);
    GuiBridge_TestSetCurrentScreen(SCREEN_A);

    GuiBridge_Tick();

    TEST_ASSERT_EQUAL_INT(0, s_refreshA);
    TEST_ASSERT_EQUAL_INT(0, s_clear1);
}

void test_GuiBridge_TickSkipsAllWorkWhileChanging(void)
{
    (void)GuiBridge_RegisterScreen(SCREEN_A, RefreshA);
    GuiBridge_TestSetCurrentScreen(SCREEN_A);
    GuiBridge_TestSetChanging(true);
    s_dirty1 = true;

    GuiBridge_Tick();

    TEST_ASSERT_EQUAL_INT(0, s_refreshA);
    TEST_ASSERT_TRUE(s_dirty1);   /* bevaret, til skiftet er sat */
}

void test_GuiBridge_TickClearsDirtyEvenWithoutRegisteredScreen(void)
{
    GuiBridge_TestSetCurrentScreen(SCREEN_NONE);
    s_dirty1 = true;

    GuiBridge_Tick();

    TEST_ASSERT_FALSE(s_dirty1);
}

/* Én kilde må ikke skygge for en anden: begge ryddes, og skærmen opdateres én gang. */
void test_GuiBridge_TickAnySourceRefreshesOnceAndClearsAll(void)
{
    TEST_ASSERT_EQUAL(GUIBRIDGE_OK, GuiBridge_RegisterDirtySource(Dirty2Get, Dirty2Clear));
    (void)GuiBridge_RegisterScreen(SCREEN_A, RefreshA);
    GuiBridge_TestSetCurrentScreen(SCREEN_A);
    s_dirty1 = true;
    s_dirty2 = true;

    GuiBridge_Tick();

    TEST_ASSERT_EQUAL_INT(1, s_refreshA);
    TEST_ASSERT_FALSE(s_dirty1);
    TEST_ASSERT_FALSE(s_dirty2);

    s_dirty2 = true;   /* kun den anden kilde */
    GuiBridge_Tick();
    TEST_ASSERT_EQUAL_INT(2, s_refreshA);
}

/* ===== Valideret skærmskift ===== */

void test_GuiBridge_ShowScreenPerformsWhenIdle(void)
{
    TEST_ASSERT_EQUAL(GUIBRIDGE_OK, GuiBridge_ShowScreen(SCREEN_B));
    TEST_ASSERT_EQUAL_UINT32(SCREEN_B, GuiBridge_TestGetLastShown());
    TEST_ASSERT_EQUAL_UINT32(1u, GuiBridge_TestGetShowCount());
}

void test_GuiBridge_ShowScreenRejectedWhileChanging(void)
{
    GuiBridge_TestSetChanging(true);
    TEST_ASSERT_EQUAL(GUIBRIDGE_BUSY, GuiBridge_ShowScreen(SCREEN_B));
    TEST_ASSERT_EQUAL_UINT32(0u, GuiBridge_TestGetShowCount());
}

/* ===== Politik efter lykkedes skift ([D333] #233) ===== */

void test_GuiBridge_ShowScreenThenRunsPolicyOnceAfterAcceptedSwitch(void)
{
    TEST_ASSERT_EQUAL(GUIBRIDGE_OK, GuiBridge_ShowScreenThen(SCREEN_B, Policy));
    TEST_ASSERT_EQUAL_INT(1, s_policyCalls);
    TEST_ASSERT_EQUAL_UINT32(SCREEN_B, s_shownWhenPolicyRan);
}

void test_GuiBridge_ShowScreenThenSkipsPolicyWhenBusy(void)
{
    GuiBridge_TestSetChanging(true);
    TEST_ASSERT_EQUAL(GUIBRIDGE_BUSY, GuiBridge_ShowScreenThen(SCREEN_B, Policy));
    TEST_ASSERT_EQUAL_INT(0, s_policyCalls);
    TEST_ASSERT_EQUAL_UINT32(0u, GuiBridge_TestGetShowCount());
}

void test_GuiBridge_ShowScreenThenRejectsNullPolicyWithoutSwitching(void)
{
    TEST_ASSERT_EQUAL(GUIBRIDGE_ERR_PARAM, GuiBridge_ShowScreenThen(SCREEN_B, NULL));
    TEST_ASSERT_EQUAL_UINT32(0u, GuiBridge_TestGetShowCount());
}

/* ===== RedrawAll ===== */

/* Går ubetinget til seamen, også under skift og uden registreret skærm. */
void test_GuiBridge_RedrawAllHitsSeamRegardlessOfScreenState(void)
{
    uint32_t before = GuiBridge_TestGetRedrawAllCount();
    GuiBridge_TestSetCurrentScreen(SCREEN_NONE);
    GuiBridge_TestSetChanging(true);
    GuiBridge_RedrawAll();
    TEST_ASSERT_EQUAL_UINT32(before + 1u, GuiBridge_TestGetRedrawAllCount());
    GuiBridge_TestSetChanging(false);
    GuiBridge_RedrawAll();
    TEST_ASSERT_EQUAL_UINT32(before + 2u, GuiBridge_TestGetRedrawAllCount());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_GuiBridge_RegisterRejectsNullCallback);
    RUN_TEST(test_GuiBridge_RegisterOkThenFullWhenTableExhausted);
    RUN_TEST(test_GuiBridge_ScreenTableHoldsHeliosCatalog);
    RUN_TEST(test_GuiBridge_ReregisterUpdatesWithoutGrowing);
    RUN_TEST(test_GuiBridge_DirtySourceRejectsNull);
    RUN_TEST(test_GuiBridge_DirtySourceSameGetRegistersOnce);
    RUN_TEST(test_GuiBridge_IsScreenActiveOnlyWhenCurrentAndNotChanging);
    RUN_TEST(test_GuiBridge_TickRefreshesActiveScreenWhenDirty);
    RUN_TEST(test_GuiBridge_TickOnlyRefreshesActiveScreen);
    RUN_TEST(test_GuiBridge_TickDoesNothingWhenNotDirty);
    RUN_TEST(test_GuiBridge_TickSkipsAllWorkWhileChanging);
    RUN_TEST(test_GuiBridge_TickClearsDirtyEvenWithoutRegisteredScreen);
    RUN_TEST(test_GuiBridge_TickAnySourceRefreshesOnceAndClearsAll);
    RUN_TEST(test_GuiBridge_ShowScreenPerformsWhenIdle);
    RUN_TEST(test_GuiBridge_ShowScreenRejectedWhileChanging);
    RUN_TEST(test_GuiBridge_ShowScreenThenRunsPolicyOnceAfterAcceptedSwitch);
    RUN_TEST(test_GuiBridge_ShowScreenThenSkipsPolicyWhenBusy);
    RUN_TEST(test_GuiBridge_ShowScreenThenRejectsNullPolicyWithoutSwitching);
    RUN_TEST(test_GuiBridge_RedrawAllHitsSeamRegardlessOfScreenState);
    return UNITY_END();
}
