/*
 * test_app_ircmd.c — TST-08, kommando → handling, gating og overlays (#8)
 *
 * PRD §4.9: FR-701 (kommandotabellen og dens betingelser), FR-703 (gating), FR-704 (overlays),
 * FR-706 (power-koderne 12/123/124), FR-707 (slukket og dæmpet display) samt afvigelserne
 * §9.21 (standby), §9.22 (opstart), §9.23 (genvalg gør intet), §9.24 (tryk på overlay genstarter
 * timeren) og §9.26 (kode 21). Modulet er rent: ingen mocks.
 */
#include "unity.h"
#include "app/app_ircmd.h"

#define CMD_SPACE        128u   /* RC5 + RC5X */
#define LVL_SOME         20u
#define INP_ANALOG       3u
#define INP_SPDIF        8u
#define MAXINP_WITH_DAC  11u
#define MAXINP_NO_DAC    6u

static AppIrcmd_Context_t s_ctx;

void setUp(void)
{
    s_ctx.power        = APPIRCMD_POWER_ON;
    s_ctx.screen       = APPIRCMD_SCREEN_ACTION;
    s_ctx.display      = APPIRCMD_DISPLAY_ON;
    s_ctx.curInp       = INP_ANALOG;
    s_ctx.maxInp       = MAXINP_WITH_DAC;
    s_ctx.phonoPresent = true;
    s_ctx.curLvl       = LVL_SOME;
    s_ctx.avInput      = false;
    s_ctx.inputMuted   = false;
    s_ctx.dsdActive    = false;
}

void tearDown(void) {}

static AppIrcmd_Action_t Map(uint8_t cmd) { return AppIrcmd_Map(cmd, &s_ctx); }

static void AssertKind(AppIrcmd_ActionKind_t kind, uint8_t cmd)
{
    TEST_ASSERT_EQUAL_MESSAGE(kind, Map(cmd).kind, "forkert handling");
}

/* Påstå, at netop kommandoerne a og b er tilladt i tilstanden, og at alle andre er blokeret. */
static void AssertOnlyAllowed(uint8_t a, uint8_t b)
{
    for (uint16_t c = 0u; c < CMD_SPACE; ++c)
    {
        bool expected = (c == a) || (c == b);
        TEST_ASSERT_EQUAL_MESSAGE(expected, AppIrcmd_IsAllowed((uint8_t)c, &s_ctx),
                                  "forkert gating");
        if (!expected)
        {
            TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, Map((uint8_t)c).kind);
        }
    }
}

static void AssertNoneAllowed(void)
{
    for (uint16_t c = 0u; c < CMD_SPACE; ++c)
    {
        TEST_ASSERT_FALSE(AppIrcmd_IsAllowed((uint8_t)c, &s_ctx));
        TEST_ASSERT_EQUAL(APPIRCMD_ACT_NONE, Map((uint8_t)c).kind);
    }
}

/* ============================ Gating (FR-703) ============================ */

/* §9.21: i standby tæller kun 12 og 123; alt andet kasseres uden sideeffekter. */
void test_AppIrcmd_Standby_Only12And123Allowed(void)
{
    s_ctx.power = APPIRCMD_POWER_STANDBY;
    AssertOnlyAllowed(APPIRCMD_CMD_ON_OFF, APPIRCMD_CMD_POWER_ON);
}

void test_AppIrcmd_StartingEarly_NothingAllowed(void)
{
    s_ctx.power = APPIRCMD_POWER_STARTING_EARLY;
    AssertNoneAllowed();
}

/* §9.22: fra ON4 til ON7 kun 12 og 124. */
void test_AppIrcmd_StartingLate_Only12And124Allowed(void)
{
    s_ctx.power = APPIRCMD_POWER_STARTING_LATE;
    AssertOnlyAllowed(APPIRCMD_CMD_ON_OFF, APPIRCMD_CMD_POWER_OFF);
}

void test_AppIrcmd_StartingLate_VolumeIgnored_124StartsOff(void)
{
    s_ctx.power = APPIRCMD_POWER_STARTING_LATE;
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_VOL_UP);
    AssertKind(APPIRCMD_ACT_POWER_OFF, APPIRCMD_CMD_POWER_OFF);
    AssertKind(APPIRCMD_ACT_POWER_OFF, APPIRCMD_CMD_ON_OFF);
}

void test_AppIrcmd_Stopping_NothingAllowed(void)
{
    s_ctx.power = APPIRCMD_POWER_STOPPING;
    AssertNoneAllowed();
}

void test_AppIrcmd_Menu_Only12And124Allowed(void)
{
    s_ctx.screen = APPIRCMD_SCREEN_MENU;
    AssertOnlyAllowed(APPIRCMD_CMD_ON_OFF, APPIRCMD_CMD_POWER_OFF);
}

/* Mens et IR-overlay vises: inputvalg, volumen, mute og input op/ned ignoreres. */
void test_AppIrcmd_OverlayShown_InputVolumeMuteIgnored(void)
{
    static const AppIrcmd_Screen_t overlays[] = {
        APPIRCMD_SCREEN_OVERLAY_FILTER, APPIRCMD_SCREEN_OVERLAY_DSD_LP,
        APPIRCMD_SCREEN_OVERLAY_GAIN,   APPIRCMD_SCREEN_OVERLAY_DISPLAY,
    };
    static const uint8_t blocked[] = {
        APPIRCMD_CMD_MUTE, APPIRCMD_CMD_VOL_UP, APPIRCMD_CMD_VOL_DOWN,
        APPIRCMD_CMD_INPUT_UP, APPIRCMD_CMD_INPUT_DOWN,
    };

    for (uint8_t o = 0u; o < (uint8_t)(sizeof overlays / sizeof overlays[0]); ++o)
    {
        s_ctx.screen = overlays[o];
        for (uint8_t c = APPIRCMD_CMD_INPUT10; c <= APPIRCMD_CMD_SELECT_MAX; ++c)
        {
            TEST_ASSERT_FALSE(AppIrcmd_IsAllowed(c, &s_ctx));
        }
        for (uint8_t i = 0u; i < (uint8_t)sizeof blocked; ++i)
        {
            TEST_ASSERT_FALSE(AppIrcmd_IsAllowed(blocked[i], &s_ctx));
        }
        TEST_ASSERT_TRUE(AppIrcmd_IsAllowed(APPIRCMD_CMD_ON_OFF, &s_ctx));
        TEST_ASSERT_TRUE(AppIrcmd_IsAllowed(APPIRCMD_CMD_DISP, &s_ctx));
    }
}

/* Eksklusivt overlay: står Filter, DSD-LP eller Gain fremme, ignoreres de to andre. */
void test_AppIrcmd_ExclusiveOverlay_OtherTwoOverlayCommandsIgnored(void)
{
    s_ctx.screen = APPIRCMD_SCREEN_OVERLAY_FILTER;
    TEST_ASSERT_TRUE(AppIrcmd_IsAllowed(APPIRCMD_CMD_FILTER, &s_ctx));
    TEST_ASSERT_FALSE(AppIrcmd_IsAllowed(APPIRCMD_CMD_DSD_LP, &s_ctx));
    TEST_ASSERT_FALSE(AppIrcmd_IsAllowed(APPIRCMD_CMD_GAIN, &s_ctx));

    s_ctx.screen = APPIRCMD_SCREEN_OVERLAY_DSD_LP;
    TEST_ASSERT_FALSE(AppIrcmd_IsAllowed(APPIRCMD_CMD_FILTER, &s_ctx));
    TEST_ASSERT_TRUE(AppIrcmd_IsAllowed(APPIRCMD_CMD_DSD_LP, &s_ctx));
    TEST_ASSERT_FALSE(AppIrcmd_IsAllowed(APPIRCMD_CMD_GAIN, &s_ctx));

    s_ctx.screen = APPIRCMD_SCREEN_OVERLAY_GAIN;
    TEST_ASSERT_FALSE(AppIrcmd_IsAllowed(APPIRCMD_CMD_FILTER, &s_ctx));
    TEST_ASSERT_FALSE(AppIrcmd_IsAllowed(APPIRCMD_CMD_DSD_LP, &s_ctx));
    TEST_ASSERT_TRUE(AppIrcmd_IsAllowed(APPIRCMD_CMD_GAIN, &s_ctx));
}

/* Display-overlayet er ikke eksklusivt: alle tre overlay-kommandoer er tilladt dér. */
void test_AppIrcmd_DisplayOverlay_OverlayCommandsAllowed(void)
{
    s_ctx.screen = APPIRCMD_SCREEN_OVERLAY_DISPLAY;
    TEST_ASSERT_TRUE(AppIrcmd_IsAllowed(APPIRCMD_CMD_FILTER, &s_ctx));
    TEST_ASSERT_TRUE(AppIrcmd_IsAllowed(APPIRCMD_CMD_DSD_LP, &s_ctx));
    TEST_ASSERT_TRUE(AppIrcmd_IsAllowed(APPIRCMD_CMD_GAIN, &s_ctx));
}

/* ============================ Power (FR-706) ============================ */

void test_AppIrcmd_Power_12TogglesByState(void)
{
    AssertKind(APPIRCMD_ACT_POWER_OFF, APPIRCMD_CMD_ON_OFF);
    s_ctx.power = APPIRCMD_POWER_STANDBY;
    AssertKind(APPIRCMD_ACT_POWER_ON, APPIRCMD_CMD_ON_OFF);
}

void test_AppIrcmd_Power_123OnlyInStandby_124OnlyInOn(void)
{
    s_ctx.power = APPIRCMD_POWER_STANDBY;
    AssertKind(APPIRCMD_ACT_POWER_ON, APPIRCMD_CMD_POWER_ON);
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_POWER_OFF);

    s_ctx.power = APPIRCMD_POWER_ON;
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_POWER_ON);
    AssertKind(APPIRCMD_ACT_POWER_OFF, APPIRCMD_CMD_POWER_OFF);
}

/* ============================ Direkte inputvalg (FR-701, §9.23) ============================ */

void test_AppIrcmd_DirectSelect_ValidInputSelected(void)
{
    AppIrcmd_Action_t a = Map(5u);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_SELECT_INPUT, a.kind);
    TEST_ASSERT_EQUAL_UINT8(5u, a.param);

    a = Map(APPIRCMD_CMD_SELECT_MAX);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_SELECT_INPUT, a.kind);
    TEST_ASSERT_EQUAL_UINT8(11u, a.param);
}

void test_AppIrcmd_DirectSelect_Code0IsInput10OnlyWithDac(void)
{
    AppIrcmd_Action_t a = Map(APPIRCMD_CMD_INPUT10);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_SELECT_INPUT, a.kind);
    TEST_ASSERT_EQUAL_UINT8(APPIRCMD_INPUT_DIRECT10, a.param);

    s_ctx.maxInp = MAXINP_NO_DAC;
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_INPUT10);
}

void test_AppIrcmd_DirectSelect_AboveMaxInpRejected(void)
{
    s_ctx.maxInp = MAXINP_NO_DAC;
    AssertKind(APPIRCMD_ACT_NONE, 7u);
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_SELECT_MAX);
}

void test_AppIrcmd_DirectSelect_PhonoOnlyWithModule(void)
{
    AssertKind(APPIRCMD_ACT_SELECT_INPUT, CFG_PRODUCT_INPUT_PHONO);
    s_ctx.phonoPresent = false;
    AssertKind(APPIRCMD_ACT_NONE, CFG_PRODUCT_INPUT_PHONO);
}

/* §9.23: et inputvalg, der intet ændrer, gør intet. */
void test_AppIrcmd_DirectSelect_ReselectCurrentDoesNothing(void)
{
    AssertKind(APPIRCMD_ACT_NONE, INP_ANALOG);
}

/* ============================ Mute og volumen (FR-701) ============================ */

void test_AppIrcmd_Mute_OnlyWithLevelOrAv(void)
{
    AssertKind(APPIRCMD_ACT_MUTE_TOGGLE, APPIRCMD_CMD_MUTE);
    s_ctx.curLvl = 0u;
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_MUTE);
    s_ctx.avInput = true;
    AssertKind(APPIRCMD_ACT_MUTE_TOGGLE, APPIRCMD_CMD_MUTE);
}

void test_AppIrcmd_Volume_StepsUpAndDown(void)
{
    AssertKind(APPIRCMD_ACT_VOL_UP, APPIRCMD_CMD_VOL_UP);
    AssertKind(APPIRCMD_ACT_VOL_DOWN, APPIRCMD_CMD_VOL_DOWN);
}

void test_AppIrcmd_Volume_NotUnderInputMuteNorOnAv(void)
{
    s_ctx.inputMuted = true;
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_VOL_UP);
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_VOL_DOWN);

    s_ctx.inputMuted = false;
    s_ctx.avInput    = true;
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_VOL_UP);
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_VOL_DOWN);
}

/* §9.26: kode 21 og ukendte koder ignoreres. */
void test_AppIrcmd_MonitorAndUnknownIgnored(void)
{
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_MONITOR);
    AssertKind(APPIRCMD_ACT_NONE, 14u);
    AssertKind(APPIRCMD_ACT_NONE, 99u);
    AssertKind(APPIRCMD_ACT_NONE, 127u);
}

/* ============================ Input op/ned ============================ */

void test_AppIrcmd_InputUpDown_StepsWithoutWrap(void)
{
    AppIrcmd_Action_t a = Map(APPIRCMD_CMD_INPUT_UP);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_SELECT_INPUT, a.kind);
    TEST_ASSERT_EQUAL_UINT8(INP_ANALOG + 1u, a.param);

    s_ctx.curInp = APPIRCMD_INPUT_MIN;
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_INPUT_DOWN);   /* kanten: ingen wrap */
    s_ctx.curInp = MAXINP_WITH_DAC;
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_INPUT_UP);
}

void test_AppIrcmd_NextInput_SkipsAbsentPhono(void)
{
    TEST_ASSERT_EQUAL_UINT8(7u, AppIrcmd_NextInput(5u, MAXINP_WITH_DAC, false, true));
    TEST_ASSERT_EQUAL_UINT8(5u, AppIrcmd_NextInput(7u, MAXINP_WITH_DAC, false, false));
    TEST_ASSERT_EQUAL_UINT8(6u, AppIrcmd_NextInput(5u, MAXINP_WITH_DAC, true, true));
    /* Uden DAC og uden phono er 5 det højeste input: op fra 5 bliver stående. */
    TEST_ASSERT_EQUAL_UINT8(5u, AppIrcmd_NextInput(5u, MAXINP_NO_DAC, false, true));
}

void test_AppIrcmd_IsDirectInputAllowed_Bounds(void)
{
    TEST_ASSERT_FALSE(AppIrcmd_IsDirectInputAllowed(0u, MAXINP_WITH_DAC, true));
    TEST_ASSERT_TRUE(AppIrcmd_IsDirectInputAllowed(1u, MAXINP_WITH_DAC, true));
    TEST_ASSERT_TRUE(AppIrcmd_IsDirectInputAllowed(11u, MAXINP_WITH_DAC, true));
    TEST_ASSERT_FALSE(AppIrcmd_IsDirectInputAllowed(12u, MAXINP_WITH_DAC, true));
    TEST_ASSERT_FALSE(AppIrcmd_IsDirectInputAllowed(6u, MAXINP_WITH_DAC, false));
}

/* ============================ Gain, DSD-LP, Filter (FR-701, FR-704) ============================ */

void test_AppIrcmd_Gain_OnlyOnDigitalInput(void)
{
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_GAIN);
    s_ctx.curInp = CFG_PRODUCT_FIRST_DIGITAL_INP - 1u;   /* grænsen: phono (6) er analog */
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_GAIN);
    s_ctx.curInp = CFG_PRODUCT_FIRST_DIGITAL_INP;
    AssertKind(APPIRCMD_ACT_GAIN_TOGGLE, APPIRCMD_CMD_GAIN);
    s_ctx.curInp = INP_SPDIF;
    AssertKind(APPIRCMD_ACT_GAIN_TOGGLE, APPIRCMD_CMD_GAIN);
}

void test_AppIrcmd_DsdLp_OnlyInput7WithDsd(void)
{
    s_ctx.curInp = CFG_PRODUCT_INPUT_DSD;
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_DSD_LP);
    s_ctx.dsdActive = true;
    AssertKind(APPIRCMD_ACT_DSD_LP_TOGGLE, APPIRCMD_CMD_DSD_LP);
    s_ctx.curInp = INP_SPDIF;
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_DSD_LP);
}

void test_AppIrcmd_Filter_Input7WithoutDsdOrInput8Up(void)
{
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_FILTER);          /* analogt */
    s_ctx.curInp = CFG_PRODUCT_INPUT_DSD;
    AssertKind(APPIRCMD_ACT_FILTER_CYCLE, APPIRCMD_CMD_FILTER);
    s_ctx.dsdActive = true;
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_FILTER);
    s_ctx.curInp = INP_SPDIF;
    AssertKind(APPIRCMD_ACT_FILTER_CYCLE, APPIRCMD_CMD_FILTER);
}

void test_AppIrcmd_NextPcmFilter_CyclesSevenToOne(void)
{
    TEST_ASSERT_EQUAL_UINT8(2u, AppIrcmd_NextPcmFilter(APPIRCMD_PCM_FILTER_MIN));
    TEST_ASSERT_EQUAL_UINT8(APPIRCMD_PCM_FILTER_MAX, AppIrcmd_NextPcmFilter(6u));
    TEST_ASSERT_EQUAL_UINT8(APPIRCMD_PCM_FILTER_MIN, AppIrcmd_NextPcmFilter(APPIRCMD_PCM_FILTER_MAX));
}

/* FR-704: på simple view viser første tryk kun overlayet; intet ændres. */
void test_AppIrcmd_SimpleView_FirstPressOnlyShowsOverlay(void)
{
    s_ctx.screen = APPIRCMD_SCREEN_SIMPLE;
    s_ctx.curInp = INP_SPDIF;

    AppIrcmd_Action_t a = Map(APPIRCMD_CMD_FILTER);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_SHOW_OVERLAY, a.kind);
    TEST_ASSERT_EQUAL_UINT8(APPIRCMD_SCREEN_OVERLAY_FILTER, a.param);

    a = Map(APPIRCMD_CMD_GAIN);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_SHOW_OVERLAY, a.kind);
    TEST_ASSERT_EQUAL_UINT8(APPIRCMD_SCREEN_OVERLAY_GAIN, a.param);

    s_ctx.curInp    = CFG_PRODUCT_INPUT_DSD;
    s_ctx.dsdActive = true;
    a = Map(APPIRCMD_CMD_DSD_LP);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_SHOW_OVERLAY, a.kind);
    TEST_ASSERT_EQUAL_UINT8(APPIRCMD_SCREEN_OVERLAY_DSD_LP, a.param);
}

/* Overlayet vises kun, når kommandoen gælder for inputtet. */
void test_AppIrcmd_SimpleView_NotApplicableShowsNothing(void)
{
    s_ctx.screen = APPIRCMD_SCREEN_SIMPLE;
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_GAIN);   /* analogt input */
}

/* §9.24: tryk på overlayet udfører handlingen og genstarter timeren. */
void test_AppIrcmd_OnOwnOverlay_ExecutesAndRestartsTimer(void)
{
    s_ctx.curInp = INP_SPDIF;
    s_ctx.screen = APPIRCMD_SCREEN_OVERLAY_FILTER;
    AppIrcmd_Action_t a = Map(APPIRCMD_CMD_FILTER);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_FILTER_CYCLE, a.kind);
    TEST_ASSERT_TRUE(a.restartViewTimer);

    s_ctx.screen = APPIRCMD_SCREEN_OVERLAY_GAIN;
    a = Map(APPIRCMD_CMD_GAIN);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_GAIN_TOGGLE, a.kind);
    TEST_ASSERT_TRUE(a.restartViewTimer);

    s_ctx.curInp    = CFG_PRODUCT_INPUT_DSD;
    s_ctx.dsdActive = true;
    s_ctx.screen    = APPIRCMD_SCREEN_OVERLAY_DSD_LP;
    a = Map(APPIRCMD_CMD_DSD_LP);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_DSD_LP_TOGGLE, a.kind);
    TEST_ASSERT_TRUE(a.restartViewTimer);
}

/* FR-704: på action-skærmen udføres handlingen direkte, uden overlay-timer. */
void test_AppIrcmd_ActionScreen_ExecutesDirectly(void)
{
    s_ctx.curInp = INP_SPDIF;
    AppIrcmd_Action_t a = Map(APPIRCMD_CMD_FILTER);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_FILTER_CYCLE, a.kind);
    TEST_ASSERT_FALSE(a.restartViewTimer);
}

/* ============================ Display (15, FR-704) ============================ */

void test_AppIrcmd_Disp_FromActionOrSimpleShowsDisplayView(void)
{
    AssertKind(APPIRCMD_ACT_SHOW_DISPLAY_VIEW, APPIRCMD_CMD_DISP);
    s_ctx.screen = APPIRCMD_SCREEN_SIMPLE;
    AssertKind(APPIRCMD_ACT_SHOW_DISPLAY_VIEW, APPIRCMD_CMD_DISP);
}

void test_AppIrcmd_Disp_OnDisplayViewCyclesModeAndRestartsTimer(void)
{
    s_ctx.screen = APPIRCMD_SCREEN_OVERLAY_DISPLAY;
    AppIrcmd_Action_t a = Map(APPIRCMD_CMD_DISP);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_DISPLAY_MODE_CYCLE, a.kind);
    TEST_ASSERT_TRUE(a.restartViewTimer);
}

/* ============================ Slukket og dæmpet display (FR-707) ============================ */

void test_AppIrcmd_DisplayOff_PowerOffWithoutBacklight(void)
{
    s_ctx.display = APPIRCMD_DISPLAY_OFF;
    AppIrcmd_Action_t a = Map(APPIRCMD_CMD_ON_OFF);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_OFF, a.kind);
    TEST_ASSERT_FALSE(a.wakeDisplay);

    a = Map(APPIRCMD_CMD_POWER_OFF);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_POWER_OFF, a.kind);
    TEST_ASSERT_FALSE(a.wakeDisplay);
}

void test_AppIrcmd_DisplayOff_OverlayCommandOnSimpleHandledAndWakes(void)
{
    s_ctx.display = APPIRCMD_DISPLAY_OFF;
    s_ctx.screen  = APPIRCMD_SCREEN_SIMPLE;
    s_ctx.curInp  = INP_SPDIF;

    AppIrcmd_Action_t a = Map(APPIRCMD_CMD_FILTER);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_SHOW_OVERLAY, a.kind);
    TEST_ASSERT_TRUE(a.wakeDisplay);
}

void test_AppIrcmd_DisplayOff_OtherCommandsOnlyWakeDisplay(void)
{
    s_ctx.display = APPIRCMD_DISPLAY_OFF;
    AssertKind(APPIRCMD_ACT_WAKE_DISPLAY, APPIRCMD_CMD_VOL_UP);
    AssertKind(APPIRCMD_ACT_WAKE_DISPLAY, APPIRCMD_CMD_MUTE);
    AssertKind(APPIRCMD_ACT_WAKE_DISPLAY, 5u);
    AssertKind(APPIRCMD_ACT_WAKE_DISPLAY, APPIRCMD_CMD_DISP);

    s_ctx.curInp = INP_SPDIF;   /* overlay-kommando, men ikke på en simple-lignende skærm */
    AssertKind(APPIRCMD_ACT_WAKE_DISPLAY, APPIRCMD_CMD_FILTER);
}

/* FR-707 som legacy (IR_control.c:747-767, beslutning 2026-12-01 på #8): enhver tilladt kode
 * uden egen funktion tænder også displayet, også 21 (§9.26), ukendte koder og 123 i ON. */
void test_AppIrcmd_DisplayOff_CodesWithoutFunctionAlsoWake(void)
{
    s_ctx.display = APPIRCMD_DISPLAY_OFF;
    AssertKind(APPIRCMD_ACT_WAKE_DISPLAY, APPIRCMD_CMD_MONITOR);
    AssertKind(APPIRCMD_ACT_WAKE_DISPLAY, 14u);    /* ukendt RC5-kode */
    AssertKind(APPIRCMD_ACT_WAKE_DISPLAY, 100u);   /* ukendt RC5X-kode */
    AssertKind(APPIRCMD_ACT_WAKE_DISPLAY, APPIRCMD_CMD_POWER_ON);
}

/* Modstykket: med tændt display gør de samme koder intet (FR-701, §9.26). */
void test_AppIrcmd_DisplayOn_CodesWithoutFunctionDoNothing(void)
{
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_MONITOR);
    AssertKind(APPIRCMD_ACT_NONE, 14u);
    AssertKind(APPIRCMD_ACT_NONE, 100u);
    AssertKind(APPIRCMD_ACT_NONE, APPIRCMD_CMD_POWER_ON);
}

void test_AppIrcmd_DisplayDim_WakesAndExecutes(void)
{
    s_ctx.display = APPIRCMD_DISPLAY_DIM;
    AppIrcmd_Action_t a = Map(APPIRCMD_CMD_VOL_UP);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, a.kind);
    TEST_ASSERT_TRUE(a.wakeDisplay);
}

void test_AppIrcmd_DisplayOn_NoWakeFlag(void)
{
    AppIrcmd_Action_t a = Map(APPIRCMD_CMD_VOL_UP);
    TEST_ASSERT_EQUAL(APPIRCMD_ACT_VOL_UP, a.kind);
    TEST_ASSERT_FALSE(a.wakeDisplay);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AppIrcmd_Standby_Only12And123Allowed);
    RUN_TEST(test_AppIrcmd_StartingEarly_NothingAllowed);
    RUN_TEST(test_AppIrcmd_StartingLate_Only12And124Allowed);
    RUN_TEST(test_AppIrcmd_StartingLate_VolumeIgnored_124StartsOff);
    RUN_TEST(test_AppIrcmd_Stopping_NothingAllowed);
    RUN_TEST(test_AppIrcmd_Menu_Only12And124Allowed);
    RUN_TEST(test_AppIrcmd_OverlayShown_InputVolumeMuteIgnored);
    RUN_TEST(test_AppIrcmd_ExclusiveOverlay_OtherTwoOverlayCommandsIgnored);
    RUN_TEST(test_AppIrcmd_DisplayOverlay_OverlayCommandsAllowed);
    RUN_TEST(test_AppIrcmd_Power_12TogglesByState);
    RUN_TEST(test_AppIrcmd_Power_123OnlyInStandby_124OnlyInOn);
    RUN_TEST(test_AppIrcmd_DirectSelect_ValidInputSelected);
    RUN_TEST(test_AppIrcmd_DirectSelect_Code0IsInput10OnlyWithDac);
    RUN_TEST(test_AppIrcmd_DirectSelect_AboveMaxInpRejected);
    RUN_TEST(test_AppIrcmd_DirectSelect_PhonoOnlyWithModule);
    RUN_TEST(test_AppIrcmd_DirectSelect_ReselectCurrentDoesNothing);
    RUN_TEST(test_AppIrcmd_Mute_OnlyWithLevelOrAv);
    RUN_TEST(test_AppIrcmd_Volume_StepsUpAndDown);
    RUN_TEST(test_AppIrcmd_Volume_NotUnderInputMuteNorOnAv);
    RUN_TEST(test_AppIrcmd_MonitorAndUnknownIgnored);
    RUN_TEST(test_AppIrcmd_InputUpDown_StepsWithoutWrap);
    RUN_TEST(test_AppIrcmd_NextInput_SkipsAbsentPhono);
    RUN_TEST(test_AppIrcmd_IsDirectInputAllowed_Bounds);
    RUN_TEST(test_AppIrcmd_Gain_OnlyOnDigitalInput);
    RUN_TEST(test_AppIrcmd_DsdLp_OnlyInput7WithDsd);
    RUN_TEST(test_AppIrcmd_Filter_Input7WithoutDsdOrInput8Up);
    RUN_TEST(test_AppIrcmd_NextPcmFilter_CyclesSevenToOne);
    RUN_TEST(test_AppIrcmd_SimpleView_FirstPressOnlyShowsOverlay);
    RUN_TEST(test_AppIrcmd_SimpleView_NotApplicableShowsNothing);
    RUN_TEST(test_AppIrcmd_OnOwnOverlay_ExecutesAndRestartsTimer);
    RUN_TEST(test_AppIrcmd_ActionScreen_ExecutesDirectly);
    RUN_TEST(test_AppIrcmd_Disp_FromActionOrSimpleShowsDisplayView);
    RUN_TEST(test_AppIrcmd_Disp_OnDisplayViewCyclesModeAndRestartsTimer);
    RUN_TEST(test_AppIrcmd_DisplayOff_PowerOffWithoutBacklight);
    RUN_TEST(test_AppIrcmd_DisplayOff_OverlayCommandOnSimpleHandledAndWakes);
    RUN_TEST(test_AppIrcmd_DisplayOff_OtherCommandsOnlyWakeDisplay);
    RUN_TEST(test_AppIrcmd_DisplayOff_CodesWithoutFunctionAlsoWake);
    RUN_TEST(test_AppIrcmd_DisplayOn_CodesWithoutFunctionDoNothing);
    RUN_TEST(test_AppIrcmd_DisplayDim_WakesAndExecutes);
    RUN_TEST(test_AppIrcmd_DisplayOn_NoWakeFlag);
    return UNITY_END();
}
