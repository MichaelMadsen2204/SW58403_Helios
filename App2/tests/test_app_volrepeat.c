/*
 * test_app_volrepeat.c — TST-02's repeat-del (app_volrepeat, FR-304, TIM-15, TIM-62, #9).
 *
 * Tick-baseret tryk-hold-gentagelse mod mock_drv_time: ét trin ved tryk, første gentagelse
 * efter 400 ms, derefter hver 120 ms, og stop efter 84 gentagelser, uden touch i 250 ms eller
 * ved Stop (slip, uden for knappen, 0 eller max).
 */
#include "unity.h"
#include "app/app_volrepeat.h"
#include "mock_drv_time.h"

/* Spol `ms` frem 1 ms ad gangen med touch-opdatering hver 10 ms; returnér antal trin. */
static uint32_t HoldFor(uint32_t ms)
{
    uint32_t steps = 0u;
    for (uint32_t t = 0u; t < ms; t++)
    {
        MockDrvTime_AdvanceMs(1u);
        if ((t % 10u) == 0u)
        {
            AppVolrepeat_Touch();
        }
        if (AppVolrepeat_Tick())
        {
            steps++;
        }
    }
    return steps;
}

void setUp(void)
{
    MockDrvTime_Reset();
    MockDrvTime_SetMs(5000u);
    AppVolrepeat_Init();
}

void tearDown(void) {}

void test_AppVolrepeat_PressGivesOneStepImmediately(void)
{
    TEST_ASSERT_TRUE(AppVolrepeat_Press());
    TEST_ASSERT_TRUE(AppVolrepeat_IsActive());
    TEST_ASSERT_FALSE(AppVolrepeat_Tick());               /* ikke to trin på samme tryk */
}

void test_AppVolrepeat_FirstRepeatAfter400Ms(void)
{
    AppVolrepeat_Press();
    TEST_ASSERT_EQUAL_UINT32(0u, HoldFor(APPVOLREPEAT_T_FIRST_MS - 1u));
    TEST_ASSERT_EQUAL_UINT32(1u, HoldFor(1u));
}

void test_AppVolrepeat_RepeatsEvery120MsAfterFirst(void)
{
    AppVolrepeat_Press();
    TEST_ASSERT_EQUAL_UINT32(1u, HoldFor(APPVOLREPEAT_T_FIRST_MS));
    TEST_ASSERT_EQUAL_UINT32(0u, HoldFor(APPVOLREPEAT_T_REPEAT_MS - 1u));
    TEST_ASSERT_EQUAL_UINT32(1u, HoldFor(1u));
    TEST_ASSERT_EQUAL_UINT32(10u, HoldFor(10u * APPVOLREPEAT_T_REPEAT_MS));
}

void test_AppVolrepeat_StopsAfter84Repeats(void)
{
    AppVolrepeat_Press();
    uint32_t steps = HoldFor(APPVOLREPEAT_T_FIRST_MS + 100u * APPVOLREPEAT_T_REPEAT_MS);
    TEST_ASSERT_EQUAL_UINT32(APPVOLREPEAT_MAX_REPEATS, steps);
    TEST_ASSERT_FALSE(AppVolrepeat_IsActive());
}

void test_AppVolrepeat_StopsWithoutTouchFor250Ms(void)
{
    AppVolrepeat_Press();
    MockDrvTime_AdvanceMs(APPVOLREPEAT_T_NO_TOUCH_MS - 1u);
    TEST_ASSERT_FALSE(AppVolrepeat_Tick());
    TEST_ASSERT_TRUE(AppVolrepeat_IsActive());
    MockDrvTime_AdvanceMs(1u);
    TEST_ASSERT_FALSE(AppVolrepeat_Tick());
    TEST_ASSERT_FALSE(AppVolrepeat_IsActive());
    TEST_ASSERT_EQUAL_UINT32(0u, HoldFor(APPVOLREPEAT_T_FIRST_MS));
}

void test_AppVolrepeat_StopEndsRepeat(void)
{
    AppVolrepeat_Press();
    TEST_ASSERT_EQUAL_UINT32(1u, HoldFor(APPVOLREPEAT_T_FIRST_MS));
    AppVolrepeat_Stop();                                  /* slip, 0 eller max */
    TEST_ASSERT_FALSE(AppVolrepeat_IsActive());
    TEST_ASSERT_EQUAL_UINT32(0u, HoldFor(10u * APPVOLREPEAT_T_REPEAT_MS));
}

void test_AppVolrepeat_TickWithoutPressDoesNothing(void)
{
    TEST_ASSERT_EQUAL_UINT32(0u, HoldFor(APPVOLREPEAT_T_FIRST_MS * 2u));
    TEST_ASSERT_FALSE(AppVolrepeat_IsActive());
}

void test_AppVolrepeat_NewPressRestartsTiming(void)
{
    AppVolrepeat_Press();
    TEST_ASSERT_EQUAL_UINT32(0u, HoldFor(300u));
    TEST_ASSERT_TRUE(AppVolrepeat_Press());
    TEST_ASSERT_EQUAL_UINT32(0u, HoldFor(APPVOLREPEAT_T_FIRST_MS - 1u));
    TEST_ASSERT_EQUAL_UINT32(1u, HoldFor(1u));
}

/* Tidsstemplerne er uint32 ms og wrapper efter ca. 49 dage. Trykket ligger lige før wrap, så
   første gentagelse og no-touch-grænsen falder hen over det (review af #9). */
void test_AppVolrepeat_TimingSurvivesTimeWrap(void)
{
    MockDrvTime_SetMs(UINT32_MAX - 100u);
    AppVolrepeat_Press();
    TEST_ASSERT_EQUAL_UINT32(0u, HoldFor(APPVOLREPEAT_T_FIRST_MS - 1u));
    TEST_ASSERT_EQUAL_UINT32(1u, HoldFor(1u));
    TEST_ASSERT_EQUAL_UINT32(1u, HoldFor(APPVOLREPEAT_T_REPEAT_MS));

    MockDrvTime_SetMs(UINT32_MAX - 10u);                   /* ny start lige før wrap */
    AppVolrepeat_Press();
    MockDrvTime_AdvanceMs(APPVOLREPEAT_T_NO_TOUCH_MS - 1u);
    TEST_ASSERT_FALSE(AppVolrepeat_Tick());
    TEST_ASSERT_TRUE(AppVolrepeat_IsActive());
    MockDrvTime_AdvanceMs(1u);
    TEST_ASSERT_FALSE(AppVolrepeat_Tick());
    TEST_ASSERT_FALSE(AppVolrepeat_IsActive());            /* no-touch virker hen over wrap */
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AppVolrepeat_PressGivesOneStepImmediately);
    RUN_TEST(test_AppVolrepeat_FirstRepeatAfter400Ms);
    RUN_TEST(test_AppVolrepeat_RepeatsEvery120MsAfterFirst);
    RUN_TEST(test_AppVolrepeat_StopsAfter84Repeats);
    RUN_TEST(test_AppVolrepeat_StopsWithoutTouchFor250Ms);
    RUN_TEST(test_AppVolrepeat_StopEndsRepeat);
    RUN_TEST(test_AppVolrepeat_TickWithoutPressDoesNothing);
    RUN_TEST(test_AppVolrepeat_NewPressRestartsTiming);
    RUN_TEST(test_AppVolrepeat_TimingSurvivesTimeWrap);
    return UNITY_END();
}
