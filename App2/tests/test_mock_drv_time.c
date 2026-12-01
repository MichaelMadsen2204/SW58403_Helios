/*
 * test_mock_drv_time.c — tids-mocken og driver-seamen (#6, NFR-014).
 *
 * Beviser at mocken opfører sig som target-tidskilden (inkl. wrap), og viser seam-mønstret:
 * ExampleTimeout_* nedenfor står for et produktionsmodul, der kun kender drv/drv_time.h. På
 * host linkes mock_drv_time.c ind i stedet for drv_time.c, og testen styrer tiden.
 */
#include "unity.h"
#include "mock_drv_time.h"

#include <stdbool.h>

/* --- Eksempel-forbruger (står for et svc_/app_-modul; ligger her, fordi det kun er et mønster) --- */
static uint32_t s_startMs;

static void ExampleTimeout_Start(void) { s_startMs = DrvTime_NowMs(); }

static bool ExampleTimeout_Expired(uint32_t timeoutMs)
{
    return (uint32_t)(DrvTime_NowMs() - s_startMs) >= timeoutMs;
}

void setUp(void)    { MockDrvTime_Reset(); }
void tearDown(void) {}

void test_MockDrvTime_StartsAtZeroAfterReset(void)
{
    MockDrvTime_SetMs(1234u);
    MockDrvTime_Reset();
    TEST_ASSERT_EQUAL_UINT32(0u, DrvTime_NowMs());
}

void test_MockDrvTime_AdvanceAddsToCurrentTime(void)
{
    MockDrvTime_SetMs(100u);
    MockDrvTime_AdvanceMs(250u);
    TEST_ASSERT_EQUAL_UINT32(350u, DrvTime_NowMs());
}

void test_MockDrvTime_WrapsLikeTarget(void)
{
    MockDrvTime_SetMs(0xFFFFFFF0u);
    MockDrvTime_AdvanceMs(0x20u);
    TEST_ASSERT_EQUAL_UINT32(0x10u, DrvTime_NowMs());
}

void test_MockDrvTime_CountsCalls(void)
{
    (void)DrvTime_NowMs();
    (void)DrvTime_NowMs();
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvTime_GetCallCount());
}

void test_ExampleTimeout_NotExpiredBeforeDeadline(void)
{
    MockDrvTime_SetMs(1000u);
    ExampleTimeout_Start();
    MockDrvTime_AdvanceMs(499u);
    TEST_ASSERT_FALSE(ExampleTimeout_Expired(500u));
}

void test_ExampleTimeout_ExpiredAtDeadline(void)
{
    MockDrvTime_SetMs(1000u);
    ExampleTimeout_Start();
    MockDrvTime_AdvanceMs(500u);
    TEST_ASSERT_TRUE(ExampleTimeout_Expired(500u));
}

void test_ExampleTimeout_ExpiresAcrossWrap(void)
{
    MockDrvTime_SetMs(0xFFFFFF00u);
    ExampleTimeout_Start();
    MockDrvTime_AdvanceMs(0x200u);       /* tiden er løbet rundt forbi 0 */
    TEST_ASSERT_TRUE(ExampleTimeout_Expired(0x100u));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_MockDrvTime_StartsAtZeroAfterReset);
    RUN_TEST(test_MockDrvTime_AdvanceAddsToCurrentTime);
    RUN_TEST(test_MockDrvTime_WrapsLikeTarget);
    RUN_TEST(test_MockDrvTime_CountsCalls);
    RUN_TEST(test_ExampleTimeout_NotExpiredBeforeDeadline);
    RUN_TEST(test_ExampleTimeout_ExpiredAtDeadline);
    RUN_TEST(test_ExampleTimeout_ExpiresAcrossWrap);
    return UNITY_END();
}
