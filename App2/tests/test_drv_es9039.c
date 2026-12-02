/*
 * test_drv_es9039.c — DAC-chippens registre mod mock_drv_i2c2 (TST-55, FR-203, FR-400, FR-401).
 *
 * Init-sekvensen påstås byte for byte mod D333's `drv_es9039` (@ fe1787d), med Helios'
 * ventetider efter volume-rate (TIM-75).
 */
#include "unity.h"
#include "drv/drv_es9039.h"
#include "mock_drv_i2c2.h"

static uint32_t s_settleCount;
static uint32_t s_settleMs[4];
static uint32_t s_settleAfterCall[4];

static void RecordSettle(uint32_t ms)
{
    if (s_settleCount < 4u)
    {
        s_settleMs[s_settleCount]        = ms;
        s_settleAfterCall[s_settleCount] = MockDrvI2C2_GetCount();
    }
    s_settleCount++;
}

static void AssertWrite(uint32_t i, uint8_t reg, uint8_t val)
{
    const MockDrvI2C2_Transfer_t t = MockDrvI2C2_Get(i);
    TEST_ASSERT_EQUAL_HEX8(DRV_ES9039_ADDR, t.address);
    TEST_ASSERT_EQUAL_UINT8(2u, t.len);
    TEST_ASSERT_EQUAL_UINT8(reg, t.data[0]);
    TEST_ASSERT_EQUAL_HEX8(val, t.data[1]);
}

void setUp(void)
{
    MockDrvI2C2_Reset();
    s_settleCount = 0u;
}

void tearDown(void) {}

void test_DrvEs9039_ChannelMuteWritesReg86(void)
{
    TEST_ASSERT_EQUAL(DRVES9039_OK, DrvEs9039_SetChannelMute(true));
    TEST_ASSERT_EQUAL(DRVES9039_OK, DrvEs9039_SetChannelMute(false));
    AssertWrite(0u, 86u, 0xFFu);
    AssertWrite(1u, 86u, 0x00u);
}

void test_DrvEs9039_SpdifSelShiftsSelectorAndKeepsIirBandwidth(void)
{
    (void)DrvEs9039_SetSpdifSel(0u);
    (void)DrvEs9039_SetSpdifSel(6u);
    (void)DrvEs9039_SetSpdifSel(9u);
    AssertWrite(0u, 89u, 0x04u);   /* USB: 1.0 setDacSpdifInput, 0x04 */
    AssertWrite(1u, 89u, 0x64u);   /* input 8: (8 − 2) · 16 + 4 */
    AssertWrite(2u, 89u, 0x94u);   /* input 11 */
}

void test_DrvEs9039_PcmFilterTableSkipsBb(void)
{
    static const uint8_t k_expected[7] = { 0xB8u, 0xB9u, 0xBAu, 0xBCu, 0xBDu, 0xBEu, 0xBFu };
    for (uint8_t f = 1u; f <= 7u; f++)
    {
        TEST_ASSERT_EQUAL(DRVES9039_OK, DrvEs9039_SetPcmFilter(f));
        AssertWrite(f - 1u, 88u, k_expected[f - 1u]);
    }
}

void test_DrvEs9039_PcmFilterOutOfRangeIsParamWithoutWrite(void)
{
    TEST_ASSERT_EQUAL(DRVES9039_ERR_PARAM, DrvEs9039_SetPcmFilter(0u));
    TEST_ASSERT_EQUAL(DRVES9039_ERR_PARAM, DrvEs9039_SetPcmFilter(8u));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvI2C2_GetCount());
}

void test_DrvEs9039_BckInvertWritesReg58(void)
{
    (void)DrvEs9039_SetBckInvert(true);
    (void)DrvEs9039_SetBckInvert(false);
    AssertWrite(0u, 58u, 0x41u);
    AssertWrite(1u, 58u, 0x01u);
}

void test_DrvEs9039_FormatAndReceiver(void)
{
    (void)DrvEs9039_SetFormat(DRV_ES9039_FMT_SPDIF);
    (void)DrvEs9039_SetReceiver(DRV_ES9039_RECV_SPDIF);
    (void)DrvEs9039_SetAutomute(true);
    AssertWrite(0u, 57u, 0x46u);
    AssertWrite(1u, 59u, 0x04u);
    AssertWrite(2u, 123u, 0xFFu);
}

void test_DrvEs9039_InitSequenceIsD333sWith10Reg83AndVolRateSettles(void)
{
    TEST_ASSERT_EQUAL(DRVES9039_OK, DrvEs9039_RunInitSequence(4u, RecordSettle));

    TEST_ASSERT_EQUAL_UINT32(16u, MockDrvI2C2_GetCount());
    AssertWrite(0u, 42u, 0x38u);
    AssertWrite(1u, 1u, 0xBFu);
    AssertWrite(2u, 37u, 0x7Du);
    {
        static const uint8_t k_tdm[9] = { 64u, 0x00u, 0x01u, 0x20u, 0x21u, 0x40u, 0x41u, 0x60u,
                                          0x61u };
        const MockDrvI2C2_Transfer_t t = MockDrvI2C2_Get(3u);
        TEST_ASSERT_EQUAL_UINT8(9u, t.len);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(k_tdm, t.data, 9u);
    }
    AssertWrite(4u, 82u, 0x01u);
    AssertWrite(5u, 83u, 0x01u);   /* 1.0 `Dac_Control.c:212` (svar 2026-12-02 på #15) */
    AssertWrite(6u, 88u, 0xBCu);
    AssertWrite(7u, 59u, 0x01u);
    AssertWrite(8u, 89u, 0x04u);
    AssertWrite(9u, 57u, 0x41u);
    AssertWrite(10u, 123u, 0x00u);
    AssertWrite(11u, 125u, 0x00u);
    AssertWrite(12u, 0u, 0x02u);
    AssertWrite(13u, 57u, 0x50u);
    AssertWrite(14u, 57u, 0x40u);
    AssertWrite(15u, 58u, 0x01u);   /* BCK normal (review af PR #43) */

    /* TIM-75: 150 ms efter hver volume-rate-skrivning. */
    TEST_ASSERT_EQUAL_UINT32(2u, s_settleCount);
    TEST_ASSERT_EQUAL_UINT32(150u, s_settleMs[0]);
    TEST_ASSERT_EQUAL_UINT32(5u, s_settleAfterCall[0]);
    TEST_ASSERT_EQUAL_UINT32(150u, s_settleMs[1]);
    TEST_ASSERT_EQUAL_UINT32(6u, s_settleAfterCall[1]);
}

void test_DrvEs9039_InitStopsAtFirstFailure(void)
{
    MockDrvI2C2_FailOnNthCall(3u, DRVI2C2_ERR_TIMEOUT);
    TEST_ASSERT_EQUAL(DRVES9039_ERR_I2C_TRANSIENT, DrvEs9039_RunInitSequence(4u, NULL));
    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvI2C2_GetCount());
}

void test_DrvEs9039_InitRejectsBadFilterWithoutI2c(void)
{
    TEST_ASSERT_EQUAL(DRVES9039_ERR_PARAM, DrvEs9039_RunInitSequence(0u, NULL));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvI2C2_GetCount());
}

void test_DrvEs9039_KeepsTransientPermanentDistinction(void)
{
    MockDrvI2C2_SetReturnValue(DRVI2C2_ERR_BUSY);
    TEST_ASSERT_EQUAL(DRVES9039_ERR_I2C_TRANSIENT, DrvEs9039_SetChannelMute(true));
    MockDrvI2C2_SetReturnValue(DRVI2C2_ERR_BUS);
    TEST_ASSERT_EQUAL(DRVES9039_ERR_I2C_TRANSIENT, DrvEs9039_SetChannelMute(true));
    MockDrvI2C2_SetReturnValue(DRVI2C2_ERR_NACK);
    TEST_ASSERT_EQUAL(DRVES9039_ERR_I2C_PERMANENT, DrvEs9039_SetChannelMute(true));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_DrvEs9039_ChannelMuteWritesReg86);
    RUN_TEST(test_DrvEs9039_SpdifSelShiftsSelectorAndKeepsIirBandwidth);
    RUN_TEST(test_DrvEs9039_PcmFilterTableSkipsBb);
    RUN_TEST(test_DrvEs9039_PcmFilterOutOfRangeIsParamWithoutWrite);
    RUN_TEST(test_DrvEs9039_BckInvertWritesReg58);
    RUN_TEST(test_DrvEs9039_FormatAndReceiver);
    RUN_TEST(test_DrvEs9039_InitSequenceIsD333sWith10Reg83AndVolRateSettles);
    RUN_TEST(test_DrvEs9039_InitStopsAtFirstFailure);
    RUN_TEST(test_DrvEs9039_InitRejectsBadFilterWithoutI2c);
    RUN_TEST(test_DrvEs9039_KeepsTransientPermanentDistinction);
    return UNITY_END();
}
