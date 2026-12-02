/*
 * test_app_display.c — baglys-politikken (#17, TST-58): display-modes og PWM, auto-dim og auto-off
 * efter T_DIM = 8 s, vækning, menu- og overlay-hold, skærmskift med T_SCREENSWAP og fade fra tick.
 * PRD FR-811, FR-812, FR-816, FR-880, FR-881, FR-882, TIM-17, TIM-60, TIM-61, §9.31, §9.35.
 *
 * Skabelonen er [D333] tests/test_app_display.c @ fe1787d. Ren App-logik mod cfg (ingen svc/HW).
 */
#include "unity.h"
#include "app/app_display.h"
#include "cfg/cfg_settings.h"
#include "cfg/cfg_product.h"

#define DIM    APPDISPLAY_T_DIM_MS
#define SWAP   APPDISPLAY_T_SCREENSWAP_MS
#define STEP   APPDISPLAY_FADE_STEP_MS

static void SetMode(uint8_t mode)
{
    CfgSettings_t m = *CfgSettings_GetAll();
    m.dispMode = mode;
    CfgSettings_LoadModel(&m);
}

void setUp(void)
{
    CfgSettings_Init();
    AppDisplay_Init();
}

void tearDown(void) {}

/* ===== Konstanter ===== */

/* TIM-17: Helios beholder 1.0's 8 s (app.h:85), ikke D333's 10 s. */
void test_AppDisplay_DimTimeoutIsEightSeconds(void)
{
    TEST_ASSERT_EQUAL_UINT32(8000u, APPDISPLAY_T_DIM_MS);
}

/* TIM-60 og TIM-61. */
void test_AppDisplay_SwapAndFadeTimesAreHelios(void)
{
    TEST_ASSERT_EQUAL_UINT32(300u, APPDISPLAY_T_SCREENSWAP_MS);
    TEST_ASSERT_EQUAL_UINT32(40u, APPDISPLAY_FADE_STEPS);
    TEST_ASSERT_EQUAL_UINT32(50u, APPDISPLAY_FADE_STEP_MS);
}

/* ===== Mode → procent (FR-812) ===== */

void test_AppDisplay_ConstantModesMapToPwm(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_100); AppDisplay_ApplyMode(0u);
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
    SetMode(CFG_PRODUCT_DISPMODE_75);  AppDisplay_ApplyMode(0u);
    TEST_ASSERT_EQUAL_UINT8(60u, AppDisplay_GetPercent());
    SetMode(CFG_PRODUCT_DISPMODE_50);  AppDisplay_ApplyMode(0u);
    TEST_ASSERT_EQUAL_UINT8(40u, AppDisplay_GetPercent());
    SetMode(CFG_PRODUCT_DISPMODE_25);  AppDisplay_ApplyMode(0u);
    TEST_ASSERT_EQUAL_UINT8(15u, AppDisplay_GetPercent());
}

void test_AppDisplay_AutoModesAreFullWhileActive(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_DIM); AppDisplay_ApplyMode(0u);
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
    TEST_ASSERT_FALSE(AppDisplay_IsDimmed());
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_OFF); AppDisplay_ApplyMode(0u);
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
}

/* Default efter fabriksreset er AUTO DIM (FR-1000): 100 % ved aktivitet. */
void test_AppDisplay_DefaultModeIsAutoDim(void)
{
    CfgSettings_t m;
    CfgSettings_BuildDefaults(&m);
    CfgSettings_LoadModel(&m);
    AppDisplay_ApplyMode(0u);
    AppDisplay_Tick(DIM);
    TEST_ASSERT_EQUAL_UINT8(15u, AppDisplay_GetPercent());
}

/* Simple view-bitten i byte 0x04 påvirker ikke moden. */
void test_AppDisplay_SimpleViewBitIsMaskedOff(void)
{
    SetMode((uint8_t)(CFG_PRODUCT_DISPMODE_50 | CFG_SETTINGS_DISP_SIMPLEVIEW_BIT));
    AppDisplay_ApplyMode(0u);
    TEST_ASSERT_EQUAL_UINT8(40u, AppDisplay_GetPercent());
}

void test_AppDisplay_InvalidModeFallsBackToFull(void)
{
    SetMode(6u);
    AppDisplay_ApplyMode(0u);
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
}

/* ===== Auto-dim og auto-off (FR-811) ===== */

void test_AppDisplay_BeforeTimeoutStaysFull(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_DIM);
    AppDisplay_ApplyMode(1000u);
    AppDisplay_Tick(1000u + DIM - 1u);
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
    TEST_ASSERT_FALSE(AppDisplay_IsDimmed());
}

void test_AppDisplay_AutoDimGoesTo15AfterEightSeconds(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_DIM);
    AppDisplay_ApplyMode(0u);
    (void)AppDisplay_TakeDirty();
    AppDisplay_Tick(DIM);
    TEST_ASSERT_TRUE(AppDisplay_IsDimmed());
    TEST_ASSERT_EQUAL_UINT8(15u, AppDisplay_GetPercent());
    TEST_ASSERT_TRUE(AppDisplay_TakeDirty());
}

void test_AppDisplay_AutoOffGoesTo0AfterEightSeconds(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_OFF);
    AppDisplay_ApplyMode(0u);
    AppDisplay_Tick(DIM);
    TEST_ASSERT_TRUE(AppDisplay_IsDimmed());
    TEST_ASSERT_EQUAL_UINT8(0u, AppDisplay_GetPercent());
}

/* FR-811, §4.9: kun auto-off tæller som slukket over for IR. */
void test_AppDisplay_OnlyAutoOffCountsAsOff(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_DIM);
    AppDisplay_ApplyMode(0u);
    AppDisplay_Tick(DIM);
    TEST_ASSERT_TRUE(AppDisplay_IsDimmed());
    TEST_ASSERT_FALSE(AppDisplay_IsOff());

    SetMode(CFG_PRODUCT_DISPMODE_AUTO_OFF);
    AppDisplay_ApplyMode(DIM);
    TEST_ASSERT_FALSE(AppDisplay_IsOff());
    AppDisplay_Tick(DIM + DIM);
    TEST_ASSERT_TRUE(AppDisplay_IsOff());
}

void test_AppDisplay_ConstantModeNeverDims(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_100);
    AppDisplay_ApplyMode(0u);
    AppDisplay_Tick(DIM * 10u);
    TEST_ASSERT_FALSE(AppDisplay_IsDimmed());
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
}

void test_AppDisplay_ActivityWakesAndRestartsTimer(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_DIM);
    AppDisplay_ApplyMode(0u);
    AppDisplay_Tick(DIM);
    TEST_ASSERT_TRUE(AppDisplay_IsDimmed());

    AppDisplay_NoteActivity(DIM + 500u);
    TEST_ASSERT_FALSE(AppDisplay_IsDimmed());
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());

    AppDisplay_Tick(DIM + 500u + DIM - 1u);
    TEST_ASSERT_FALSE(AppDisplay_IsDimmed());
    AppDisplay_Tick(DIM + 500u + DIM);
    TEST_ASSERT_TRUE(AppDisplay_IsDimmed());
}

void test_AppDisplay_ModeChangedIsAppliedOnTick(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_100);
    AppDisplay_ApplyMode(0u);
    SetMode(CFG_PRODUCT_DISPMODE_50);
    AppDisplay_NoteModeChanged();
    AppDisplay_Tick(1000u);
    TEST_ASSERT_EQUAL_UINT8(40u, AppDisplay_GetPercent());
}

void test_AppDisplay_TakeDirtyIsOneShot(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_100);
    AppDisplay_ApplyMode(0u);
    TEST_ASSERT_TRUE(AppDisplay_TakeDirty());
    TEST_ASSERT_FALSE(AppDisplay_TakeDirty());
}

void test_AppDisplay_DimTimerIsWrapSafe(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_OFF);
    uint32_t start = 0xFFFFFFFFu - (DIM / 2u);
    AppDisplay_ApplyMode(start);
    AppDisplay_Tick(start + DIM - 1u);
    TEST_ASSERT_FALSE(AppDisplay_IsDimmed());
    AppDisplay_Tick(start + DIM);
    TEST_ASSERT_TRUE(AppDisplay_IsDimmed());
}

/* ===== Menu-hold (FR-882) ===== */

void test_AppDisplay_MenuHoldForcesFullAndStopsTimer(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_OFF);
    AppDisplay_ApplyMode(0u);
    AppDisplay_BeginMenuHold();
    TEST_ASSERT_TRUE(AppDisplay_IsMenuHeld());
    AppDisplay_Tick(DIM * 10u);
    TEST_ASSERT_FALSE(AppDisplay_IsDimmed());
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
}

void test_AppDisplay_MenuHoldWakesDimmedDisplay(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_OFF);
    AppDisplay_ApplyMode(0u);
    AppDisplay_Tick(DIM);
    (void)AppDisplay_TakeDirty();
    AppDisplay_BeginMenuHold();
    TEST_ASSERT_TRUE(AppDisplay_TakeDirty());
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
    TEST_ASSERT_FALSE(AppDisplay_IsOff());
}

/* Menu med fast 25 %: baglyset er alligevel 100 % i menuen (FR-882). */
void test_AppDisplay_MenuHoldOverridesConstantMode(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_25);
    AppDisplay_ApplyMode(0u);
    AppDisplay_BeginMenuHold();
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
}

void test_AppDisplay_ModeChangeDuringHoldWaitsForRelease(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_OFF);
    AppDisplay_ApplyMode(0u);
    AppDisplay_BeginMenuHold();
    SetMode(CFG_PRODUCT_DISPMODE_50);
    AppDisplay_NoteModeChanged();
    AppDisplay_Tick(1000u);
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
    AppDisplay_ApplyMode(2000u);                /* driftsskærmen vises igen */
    TEST_ASSERT_EQUAL_UINT8(40u, AppDisplay_GetPercent());
}

/* Menu-exit: action's OnShow (FR-880) udløser holdet efter T_SCREENSWAP og genarmerer T_DIM. */
void test_AppDisplay_MenuExitViaSwapRearmsTimer(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_DIM);
    AppDisplay_ApplyMode(0u);
    AppDisplay_BeginMenuHold();
    AppDisplay_BeginScreenSwap(5000u - SWAP);
    AppDisplay_Tick(5000u);
    TEST_ASSERT_FALSE(AppDisplay_IsMenuHeld());
    AppDisplay_Tick(5000u + DIM - 1u);
    TEST_ASSERT_FALSE(AppDisplay_IsDimmed());
    AppDisplay_Tick(5000u + DIM);
    TEST_ASSERT_TRUE(AppDisplay_IsDimmed());
}

/* ===== Overlay-hold (FR-816, §9.35) ===== */

/* Advarslen vises på 100 %, også når displayet var slukket af AUTO OFF, og T_DIM står stille. */
void test_AppDisplay_OverlayHoldShowsWarningAtFullOnAutoOff(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_OFF);
    AppDisplay_ApplyMode(0u);
    AppDisplay_Tick(DIM);
    TEST_ASSERT_EQUAL_UINT8(0u, AppDisplay_GetPercent());

    AppDisplay_BeginOverlayHold();
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
    AppDisplay_Tick(DIM * 5u);
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
    TEST_ASSERT_FALSE(AppDisplay_IsOff());
}

void test_AppDisplay_OverlayHoldShowsWarningAtFullOnAutoDim(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_DIM);
    AppDisplay_ApplyMode(0u);
    AppDisplay_Tick(DIM);
    AppDisplay_BeginOverlayHold();
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
}

/* Når overlayet forlades, gælder FR-880: action's OnShow holder 300 ms, så kommer moden. */
void test_AppDisplay_OverlayLeftViaSwapReturnsToMode(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_OFF);
    AppDisplay_ApplyMode(0u);
    AppDisplay_BeginOverlayHold();
    AppDisplay_BeginScreenSwap(10000u);
    AppDisplay_Tick(10000u + SWAP);
    TEST_ASSERT_FALSE(AppDisplay_IsMenuHeld());
    AppDisplay_Tick(10000u + SWAP + DIM);
    TEST_ASSERT_TRUE(AppDisplay_IsOff());
}

/* ===== Skærmskift (FR-880) ===== */

void test_AppDisplay_SwapHoldsPercentFor300ms(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_25);
    AppDisplay_ApplyMode(0u);
    AppDisplay_BeginMenuHold();                 /* menu: 100 % */
    AppDisplay_BeginScreenSwap(1000u);          /* menu-exit → action OnShow */
    TEST_ASSERT_TRUE(AppDisplay_IsSwapPending());

    AppDisplay_Tick(1000u + SWAP - 1u);
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());

    AppDisplay_Tick(1000u + SWAP);
    TEST_ASSERT_EQUAL_UINT8(15u, AppDisplay_GetPercent());
    TEST_ASSERT_FALSE(AppDisplay_IsSwapPending());
    TEST_ASSERT_FALSE(AppDisplay_IsMenuHeld());
}

void test_AppDisplay_SimpleViewTouchBlanksBeforeSwap(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_DIM);
    AppDisplay_ApplyMode(0u);
    (void)AppDisplay_TakeDirty();

    AppDisplay_BlankForSwap(1900u);             /* touch på simple view */
    TEST_ASSERT_EQUAL_UINT8(0u, AppDisplay_GetPercent());
    TEST_ASSERT_TRUE(AppDisplay_TakeDirty());

    AppDisplay_BeginScreenSwap(2000u);          /* action OnShow */
    AppDisplay_Tick(2000u + SWAP - 1u);
    TEST_ASSERT_EQUAL_UINT8(0u, AppDisplay_GetPercent());
    AppDisplay_Tick(2000u + SWAP);
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
}

/* Blank stopper T_DIM: et udløb må ikke tænde 15 % midt i skiftet. */
void test_AppDisplay_BlankIsNotUndoneByDimTimer(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_DIM);
    AppDisplay_ApplyMode(0u);
    AppDisplay_BlankForSwap(DIM - 100u);
    AppDisplay_Tick(DIM);
    TEST_ASSERT_EQUAL_UINT8(0u, AppDisplay_GetPercent());
    TEST_ASSERT_FALSE(AppDisplay_IsDimmed());
}

/* Review af PR #42: afvises skiftet til action (BUSY), kommer der ingen OnShow. Baglyset må ikke
   blive sort: modens intensitet kommer igen T_SCREENSWAP efter blank. */
void test_AppDisplay_BlankWithoutOnShowRestoresAfterSwapTime(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_50);
    AppDisplay_ApplyMode(0u);
    AppDisplay_BlankForSwap(1000u);
    TEST_ASSERT_EQUAL_UINT8(0u, AppDisplay_GetPercent());
    AppDisplay_Tick(1000u + SWAP - 1u);
    TEST_ASSERT_EQUAL_UINT8(0u, AppDisplay_GetPercent());
    AppDisplay_Tick(1000u + SWAP);
    TEST_ASSERT_EQUAL_UINT8(40u, AppDisplay_GetPercent());
}

/* Review af PR #42: tager en anden skærm over efter blank (fx SYSTEM ERROR), genoprettes moden
   også, og T_DIM og IsOff virker igen bagefter. */
void test_AppDisplay_BlankThenOtherScreenRestoresAndRearms(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_OFF);
    AppDisplay_ApplyMode(0u);
    AppDisplay_BlankForSwap(2000u);
    AppDisplay_NoteActivity(2100u);             /* touch på fejlskærmen */
    AppDisplay_Tick(2000u + SWAP);
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
    TEST_ASSERT_FALSE(AppDisplay_IsOff());
    AppDisplay_Tick(2000u + SWAP + DIM);
    TEST_ASSERT_TRUE(AppDisplay_IsOff());
    TEST_ASSERT_EQUAL_UINT8(0u, AppDisplay_GetPercent());
}

/* T_DIM armeres først, når skiftet er færdigt. */
void test_AppDisplay_DimTimerStartsAfterSwap(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_OFF);
    AppDisplay_BeginScreenSwap(0u);
    AppDisplay_Tick(SWAP);
    AppDisplay_Tick(SWAP + DIM - 1u);
    TEST_ASSERT_FALSE(AppDisplay_IsDimmed());
    AppDisplay_Tick(SWAP + DIM);
    TEST_ASSERT_TRUE(AppDisplay_IsDimmed());
}

/* En menu, der åbnes inden for de 300 ms, må ikke få sit hold udløst af det gamle skift. */
void test_AppDisplay_MenuHoldCancelsPendingSwap(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_25);
    AppDisplay_BeginScreenSwap(0u);
    AppDisplay_BeginMenuHold();
    AppDisplay_Tick(SWAP * 2u);
    TEST_ASSERT_TRUE(AppDisplay_IsMenuHeld());
    TEST_ASSERT_EQUAL_UINT8(100u, AppDisplay_GetPercent());
}

void test_AppDisplay_SwapIsWrapSafe(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_50);
    uint32_t start = 0xFFFFFFFFu - 100u;
    AppDisplay_BeginScreenSwap(start);
    AppDisplay_Tick(start + SWAP - 1u);
    TEST_ASSERT_TRUE(AppDisplay_IsSwapPending());
    AppDisplay_Tick(start + SWAP);
    TEST_ASSERT_EQUAL_UINT8(40u, AppDisplay_GetPercent());
}

/* ===== Fade fra tick (FR-881, §9.31) ===== */

void test_AppDisplay_FadeInStepsZeroTo39Every50ms(void)
{
    AppDisplay_StartFadeIn(1000u);
    TEST_ASSERT_TRUE(AppDisplay_IsFading());
    TEST_ASSERT_EQUAL_UINT8(0u, AppDisplay_GetPercent());

    AppDisplay_Tick(1000u + STEP - 1u);
    TEST_ASSERT_EQUAL_UINT8(0u, AppDisplay_GetPercent());
    AppDisplay_Tick(1000u + STEP);
    TEST_ASSERT_EQUAL_UINT8(1u, AppDisplay_GetPercent());
    AppDisplay_Tick(1000u + 39u * STEP);
    TEST_ASSERT_EQUAL_UINT8(39u, AppDisplay_GetPercent());
    TEST_ASSERT_TRUE(AppDisplay_IsFading());

    AppDisplay_Tick(1000u + 40u * STEP);        /* 40 × 50 ms = 2 s */
    TEST_ASSERT_FALSE(AppDisplay_IsFading());
    TEST_ASSERT_EQUAL_UINT8(39u, AppDisplay_GetPercent());
}

void test_AppDisplay_FadeOutSteps40To1ThenZero(void)
{
    AppDisplay_StartFadeOut(0u);
    TEST_ASSERT_EQUAL_UINT8(40u, AppDisplay_GetPercent());
    AppDisplay_Tick(STEP);
    TEST_ASSERT_EQUAL_UINT8(39u, AppDisplay_GetPercent());
    AppDisplay_Tick(39u * STEP);
    TEST_ASSERT_EQUAL_UINT8(1u, AppDisplay_GetPercent());
    TEST_ASSERT_TRUE(AppDisplay_IsFading());
    AppDisplay_Tick(40u * STEP);
    TEST_ASSERT_FALSE(AppDisplay_IsFading());
    TEST_ASSERT_EQUAL_UINT8(0u, AppDisplay_GetPercent());
}

/* Fade'en blokerer ikke: hvert Tick returnerer, og et trin ad gangen giver dirty. */
void test_AppDisplay_FadeMarksDirtyPerStep(void)
{
    AppDisplay_StartFadeIn(0u);
    (void)AppDisplay_TakeDirty();
    AppDisplay_Tick(STEP / 2u);
    TEST_ASSERT_FALSE(AppDisplay_TakeDirty());
    AppDisplay_Tick(STEP);
    TEST_ASSERT_TRUE(AppDisplay_TakeDirty());
}

/* Under fade'en ejer den procenten: T_DIM og aktivitet ændrer intet. */
void test_AppDisplay_FadeIgnoresDimAndActivity(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_AUTO_OFF);
    AppDisplay_StartFadeIn(0u);
    AppDisplay_NoteActivity(10u);
    AppDisplay_Tick(10u * STEP);
    TEST_ASSERT_EQUAL_UINT8(10u, AppDisplay_GetPercent());
}

void test_AppDisplay_FadeIsWrapSafe(void)
{
    uint32_t start = 0xFFFFFFFFu - 10u;
    AppDisplay_StartFadeOut(start);
    AppDisplay_Tick(start + 2u * STEP);
    TEST_ASSERT_EQUAL_UINT8(38u, AppDisplay_GetPercent());
}

/* ApplyMode efter fade'en (ON7) overtager. */
void test_AppDisplay_ApplyModeEndsFade(void)
{
    SetMode(CFG_PRODUCT_DISPMODE_50);
    AppDisplay_StartFadeIn(0u);
    AppDisplay_ApplyMode(STEP);
    TEST_ASSERT_FALSE(AppDisplay_IsFading());
    TEST_ASSERT_EQUAL_UINT8(40u, AppDisplay_GetPercent());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AppDisplay_DimTimeoutIsEightSeconds);
    RUN_TEST(test_AppDisplay_SwapAndFadeTimesAreHelios);
    RUN_TEST(test_AppDisplay_ConstantModesMapToPwm);
    RUN_TEST(test_AppDisplay_AutoModesAreFullWhileActive);
    RUN_TEST(test_AppDisplay_DefaultModeIsAutoDim);
    RUN_TEST(test_AppDisplay_SimpleViewBitIsMaskedOff);
    RUN_TEST(test_AppDisplay_InvalidModeFallsBackToFull);
    RUN_TEST(test_AppDisplay_BeforeTimeoutStaysFull);
    RUN_TEST(test_AppDisplay_AutoDimGoesTo15AfterEightSeconds);
    RUN_TEST(test_AppDisplay_AutoOffGoesTo0AfterEightSeconds);
    RUN_TEST(test_AppDisplay_OnlyAutoOffCountsAsOff);
    RUN_TEST(test_AppDisplay_ConstantModeNeverDims);
    RUN_TEST(test_AppDisplay_ActivityWakesAndRestartsTimer);
    RUN_TEST(test_AppDisplay_ModeChangedIsAppliedOnTick);
    RUN_TEST(test_AppDisplay_TakeDirtyIsOneShot);
    RUN_TEST(test_AppDisplay_DimTimerIsWrapSafe);
    RUN_TEST(test_AppDisplay_MenuHoldForcesFullAndStopsTimer);
    RUN_TEST(test_AppDisplay_MenuHoldWakesDimmedDisplay);
    RUN_TEST(test_AppDisplay_MenuHoldOverridesConstantMode);
    RUN_TEST(test_AppDisplay_ModeChangeDuringHoldWaitsForRelease);
    RUN_TEST(test_AppDisplay_MenuExitViaSwapRearmsTimer);
    RUN_TEST(test_AppDisplay_OverlayHoldShowsWarningAtFullOnAutoOff);
    RUN_TEST(test_AppDisplay_OverlayHoldShowsWarningAtFullOnAutoDim);
    RUN_TEST(test_AppDisplay_OverlayLeftViaSwapReturnsToMode);
    RUN_TEST(test_AppDisplay_SwapHoldsPercentFor300ms);
    RUN_TEST(test_AppDisplay_SimpleViewTouchBlanksBeforeSwap);
    RUN_TEST(test_AppDisplay_BlankIsNotUndoneByDimTimer);
    RUN_TEST(test_AppDisplay_BlankWithoutOnShowRestoresAfterSwapTime);
    RUN_TEST(test_AppDisplay_BlankThenOtherScreenRestoresAndRearms);
    RUN_TEST(test_AppDisplay_DimTimerStartsAfterSwap);
    RUN_TEST(test_AppDisplay_MenuHoldCancelsPendingSwap);
    RUN_TEST(test_AppDisplay_SwapIsWrapSafe);
    RUN_TEST(test_AppDisplay_FadeInStepsZeroTo39Every50ms);
    RUN_TEST(test_AppDisplay_FadeOutSteps40To1ThenZero);
    RUN_TEST(test_AppDisplay_FadeMarksDirtyPerStep);
    RUN_TEST(test_AppDisplay_FadeIgnoresDimAndActivity);
    RUN_TEST(test_AppDisplay_FadeIsWrapSafe);
    RUN_TEST(test_AppDisplay_ApplyModeEndsFade);
    return UNITY_END();
}
