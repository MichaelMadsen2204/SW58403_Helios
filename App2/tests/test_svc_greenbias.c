/*
 * test_svc_greenbias.c — green bias mod mock_drv_mbexp (TST-54; FR-410, §9.18, §10.3).
 *
 * Tærsklerne og mønstrene er 1.0's (`MB_IOexp_U26_Control.c:342-389`).
 */
#include "unity.h"
#include "svc/svc_greenbias.h"
#include "mock_drv_mbexp.h"
#include "mock_drv_time.h"

void setUp(void)
{
    MockDrvTime_Reset();
    MockDrvMbexp_Reset();
    SvcGreenBias_Init();
}

void tearDown(void) {}

void test_SvcGreenBias_Table0Thresholds(void)
{
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_LOW,  SvcGreenBias_PatternFor(0u, false, 0u));
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_LOW,  SvcGreenBias_PatternFor(26u, false, 0u));
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_MID,  SvcGreenBias_PatternFor(27u, false, 0u));
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_MID,  SvcGreenBias_PatternFor(46u, false, 0u));
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_HIGH, SvcGreenBias_PatternFor(47u, false, 0u));
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_HIGH, SvcGreenBias_PatternFor(84u, false, 0u));
}

void test_SvcGreenBias_Table1Thresholds(void)
{
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_LOW,  SvcGreenBias_PatternFor(38u, false, 1u));
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_MID,  SvcGreenBias_PatternFor(39u, false, 1u));
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_MID,  SvcGreenBias_PatternFor(58u, false, 1u));
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_HIGH, SvcGreenBias_PatternFor(59u, false, 1u));
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_HIGH, SvcGreenBias_PatternFor(84u, false, 1u));
}

void test_SvcGreenBias_AvUsesFixedIndex66(void)
{
    /* §9.18: på AV følger bias 66, ikke det skjulte curLvl. */
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_HIGH, SvcGreenBias_PatternFor(0u, true, 0u));
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_HIGH, SvcGreenBias_PatternFor(10u, true, 1u));
}

void test_SvcGreenBias_UnknownSettingOrLevelGivesOff(void)
{
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_OFF, SvcGreenBias_PatternFor(40u, false, 2u));
    TEST_ASSERT_EQUAL_UINT8(SVCGB_PATTERN_OFF, SvcGreenBias_PatternFor(85u, false, 0u));
}

void test_SvcGreenBias_UpdateWritesBits4To6OnlyOnChange(void)
{
    TEST_ASSERT_EQUAL(SVCGB_OK, SvcGreenBias_Update(10u, false, 0u));
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvMbexp_GetCallCount());
    TEST_ASSERT_EQUAL(MOCKDRVMBEXP_OP_GREEN_BIAS, MockDrvMbexp_GetCall(0u).op);
    TEST_ASSERT_EQUAL_HEX8(0x40u, MockDrvMbexp_GetByte2() & DRVMBEXP_GREENBIAS_MASK);

    (void)SvcGreenBias_Update(20u, false, 0u);       /* stadig LOW */
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvMbexp_GetCallCount());

    (void)SvcGreenBias_Update(30u, false, 0u);       /* MID */
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvMbexp_GetCallCount());
    TEST_ASSERT_EQUAL_HEX8(0x20u, MockDrvMbexp_GetByte2() & DRVMBEXP_GREENBIAS_MASK);

    (void)SvcGreenBias_Update(30u, false, 1u);       /* settingen skifter tabel: LOW */
    TEST_ASSERT_EQUAL_HEX8(0x40u, MockDrvMbexp_GetByte2() & DRVMBEXP_GREENBIAS_MASK);
}

void test_SvcGreenBias_SetOffAlwaysWrites001(void)
{
    (void)SvcGreenBias_SetOff();
    (void)SvcGreenBias_SetOff();
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvMbexp_GetCallCount());
    TEST_ASSERT_EQUAL_HEX8(0x10u, MockDrvMbexp_GetByte2() & DRVMBEXP_GREENBIAS_MASK);
}

void test_SvcGreenBias_FailedWriteIsRetriedOnNextUpdate(void)
{
    MockDrvMbexp_SetOpReturn(MOCKDRVMBEXP_OP_GREEN_BIAS, DRVMBEXP_ERR_I2C_TRANSIENT);
    TEST_ASSERT_EQUAL(SVCGB_ERR_DRIVER, SvcGreenBias_Update(60u, false, 0u));
    MockDrvMbexp_SetOpReturn(MOCKDRVMBEXP_OP_GREEN_BIAS, DRVMBEXP_OK);
    TEST_ASSERT_EQUAL(SVCGB_OK, SvcGreenBias_Update(60u, false, 0u));
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvMbexp_GetCallCount());
    (void)SvcGreenBias_Update(60u, false, 0u);
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvMbexp_GetCallCount());
}

void test_SvcGreenBias_UpdateAfterOffWritesAgain(void)
{
    (void)SvcGreenBias_Update(60u, false, 0u);
    (void)SvcGreenBias_SetOff();
    (void)SvcGreenBias_Update(60u, false, 0u);
    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvMbexp_GetCallCount());
    TEST_ASSERT_EQUAL_HEX8(0x00u, MockDrvMbexp_GetByte2() & DRVMBEXP_GREENBIAS_MASK);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_SvcGreenBias_Table0Thresholds);
    RUN_TEST(test_SvcGreenBias_Table1Thresholds);
    RUN_TEST(test_SvcGreenBias_AvUsesFixedIndex66);
    RUN_TEST(test_SvcGreenBias_UnknownSettingOrLevelGivesOff);
    RUN_TEST(test_SvcGreenBias_UpdateWritesBits4To6OnlyOnChange);
    RUN_TEST(test_SvcGreenBias_SetOffAlwaysWrites001);
    RUN_TEST(test_SvcGreenBias_FailedWriteIsRetriedOnNextUpdate);
    RUN_TEST(test_SvcGreenBias_UpdateAfterOffWritesAgain);
    return UNITY_END();
}
