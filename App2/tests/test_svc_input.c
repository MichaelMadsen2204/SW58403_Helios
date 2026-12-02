/*
 * test_svc_input.c — TST-03 del 1 (svc_input, #12).
 *
 * Dækker Helios' relæbits (FR-201), −6 dB på input 4 og 5 (FR-204), maxInp og inputtenes
 * tilgængelighed ud fra modulerne (FR-200, §9.14), validering ved tænding, reglen for den analoge
 * mute-sekvens (FR-202, §9.23) og skrivningerne til U26 mod mock_drv_mbexp, også ved I²C-fejl.
 * Skabelon: D333 `tests/test_svc_input.c` @ fe1787d.
 */
#include "unity.h"
#include "svc/svc_input.h"
#include "mock_drv_mbexp.h"
#include "mock_drv_time.h"

void setUp(void)
{
    MockDrvTime_Reset();
    MockDrvMbexp_Reset();
}

void tearDown(void) {}

/* ---------------------------------------------------------------- relæbits (FR-201) */

void test_SvcInput_RelayMaskAnalogIsBitNMinus1(void)
{
    for (uint8_t inp = 1u; inp <= 6u; inp++)
    {
        TEST_ASSERT_EQUAL_HEX8((uint8_t)(1u << (inp - 1u)), SvcInput_RelayMask(inp));
    }
}

void test_SvcInput_RelayMaskDigitalSharesBit6(void)
{
    for (uint8_t inp = 7u; inp <= 11u; inp++)
    {
        TEST_ASSERT_EQUAL_HEX8(0x40u, SvcInput_RelayMask(inp));
    }
}

void test_SvcInput_RelayMaskOutOfRangeIsZero(void)
{
    TEST_ASSERT_EQUAL_HEX8(0u, SvcInput_RelayMask(0u));
    TEST_ASSERT_EQUAL_HEX8(0u, SvcInput_RelayMask(12u));
}

void test_SvcInput_DigitalIsInputs7To11(void)
{
    TEST_ASSERT_FALSE(SvcInput_IsDigital(6u));
    TEST_ASSERT_TRUE(SvcInput_IsDigital(7u));
    TEST_ASSERT_TRUE(SvcInput_IsDigital(11u));
}

/* ---------------------------------------------------------------- −6 dB (FR-204) */

void test_SvcInput_Minus6dBOnlyOnInputs4And5(void)
{
    for (uint8_t inp = 1u; inp <= 11u; inp++)
    {
        TEST_ASSERT_EQUAL((inp == 4u) || (inp == 5u), SvcInput_HasMinus6dB(inp));
    }
}

void test_SvcInput_SelectSetsMinus6dBAndLeavesRelaysOpen(void)
{
    TEST_ASSERT_EQUAL(SVCINPUT_OK, SvcInput_Select(4u));

    TEST_ASSERT_EQUAL_HEX8(DRV_MBEXP_MINUS6DB_BIT, MockDrvMbexp_GetByte2());
    TEST_ASSERT_EQUAL_HEX8(DRV_MBEXP_OUTPUT_UNMUTE_BIT, MockDrvMbexp_GetByte0());   /* relæer urørt */
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvMbexp_GetCallCount());
    TEST_ASSERT_EQUAL(MOCKDRVMBEXP_OP_MINUS6DB, MockDrvMbexp_GetCall(0u).op);
}

void test_SvcInput_SelectClearsMinus6dBOnOtherInputs(void)
{
    TEST_ASSERT_EQUAL(SVCINPUT_OK, SvcInput_Select(5u));
    TEST_ASSERT_EQUAL(SVCINPUT_OK, SvcInput_Select(3u));

    TEST_ASSERT_EQUAL_HEX8(0u, MockDrvMbexp_GetByte2());
}

void test_SvcInput_SelectOutOfRangeRejectedWithoutWrite(void)
{
    TEST_ASSERT_EQUAL(SVCINPUT_ERR_PARAM, SvcInput_Select(0u));
    TEST_ASSERT_EQUAL(SVCINPUT_ERR_PARAM, SvcInput_Select(12u));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvMbexp_GetCallCount());
}

void test_SvcInput_SelectI2cErrorIsReported(void)
{
    MockDrvMbexp_SetReturnValue(DRVMBEXP_ERR_I2C_TRANSIENT);

    TEST_ASSERT_EQUAL(SVCINPUT_ERR_I2C, SvcInput_Select(4u));
}

/* ---------------------------------------------------------------- relæer (mute, §9.11) */

void test_SvcInput_OpenRelaysClearsBits0To6AndKeepsOutputMuteBit(void)
{
    TEST_ASSERT_EQUAL(SVCINPUT_OK, SvcInput_CloseRelay(3u));
    TEST_ASSERT_EQUAL(SVCINPUT_OK, SvcInput_OpenRelays());

    TEST_ASSERT_EQUAL_HEX8(DRV_MBEXP_OUTPUT_UNMUTE_BIT, MockDrvMbexp_GetByte0());
}

void test_SvcInput_CloseRelayClosesOnlyThatInput(void)
{
    TEST_ASSERT_EQUAL(SVCINPUT_OK, SvcInput_CloseRelay(2u));
    TEST_ASSERT_EQUAL_HEX8(DRV_MBEXP_OUTPUT_UNMUTE_BIT | 0x02u, MockDrvMbexp_GetByte0());

    TEST_ASSERT_EQUAL(SVCINPUT_OK, SvcInput_CloseRelay(9u));
    TEST_ASSERT_EQUAL_HEX8(DRV_MBEXP_OUTPUT_UNMUTE_BIT | 0x40u, MockDrvMbexp_GetByte0());
}

void test_SvcInput_CloseRelayOutOfRangeRejectedWithoutWrite(void)
{
    TEST_ASSERT_EQUAL(SVCINPUT_ERR_PARAM, SvcInput_CloseRelay(0u));
    TEST_ASSERT_EQUAL(SVCINPUT_ERR_PARAM, SvcInput_CloseRelay(12u));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvMbexp_GetCallCount());
}

void test_SvcInput_RelayI2cErrorIsReported(void)
{
    MockDrvMbexp_SetReturnValue(DRVMBEXP_ERR_I2C_PERMANENT);

    TEST_ASSERT_EQUAL(SVCINPUT_ERR_I2C, SvcInput_OpenRelays());
    TEST_ASSERT_EQUAL(SVCINPUT_ERR_I2C, SvcInput_CloseRelay(1u));
}

void test_SvcInput_LockOutputMuteClearsBit7AndKeepsRelays(void)
{
    TEST_ASSERT_EQUAL(SVCINPUT_OK, SvcInput_CloseRelay(1u));
    TEST_ASSERT_EQUAL(SVCINPUT_OK, SvcInput_LockOutputMute());

    TEST_ASSERT_EQUAL_HEX8(0x01u, MockDrvMbexp_GetByte0());
}

/* ---------------------------------------------------------------- maxInp og moduler (FR-200) */

void test_SvcInput_MaxInpFromModules(void)
{
    TEST_ASSERT_EQUAL_UINT8(5u, SvcInput_GetMaxInp(false, false));
    TEST_ASSERT_EQUAL_UINT8(6u, SvcInput_GetMaxInp(true, false));    /* §9.14 */
    TEST_ASSERT_EQUAL_UINT8(11u, SvcInput_GetMaxInp(false, true));
    TEST_ASSERT_EQUAL_UINT8(11u, SvcInput_GetMaxInp(true, true));
}

void test_SvcInput_PhonoInputNeedsPhonoModule(void)
{
    TEST_ASSERT_FALSE(SvcInput_IsAvailable(6u, false, false));
    TEST_ASSERT_FALSE(SvcInput_IsAvailable(6u, false, true));         /* DAC uden phono */
    TEST_ASSERT_TRUE(SvcInput_IsAvailable(6u, true, false));
}

void test_SvcInput_DigitalInputsNeedDacModule(void)
{
    for (uint8_t inp = 7u; inp <= 11u; inp++)
    {
        TEST_ASSERT_FALSE(SvcInput_IsAvailable(inp, true, false));
        TEST_ASSERT_TRUE(SvcInput_IsAvailable(inp, false, true));
    }
}

void test_SvcInput_AnalogInputsAlwaysAvailableAndRangeChecked(void)
{
    for (uint8_t inp = 1u; inp <= 5u; inp++)
    {
        TEST_ASSERT_TRUE(SvcInput_IsAvailable(inp, false, false));
    }
    TEST_ASSERT_FALSE(SvcInput_IsAvailable(0u, true, true));
    TEST_ASSERT_FALSE(SvcInput_IsAvailable(12u, true, true));
}

void test_SvcInput_ValidateAtPowerOnFallsBackToInput1(void)
{
    TEST_ASSERT_EQUAL_UINT8(1u, SvcInput_ValidateAtPowerOn(9u, true, false));   /* DAC mangler */
    TEST_ASSERT_EQUAL_UINT8(1u, SvcInput_ValidateAtPowerOn(6u, false, true));   /* phono mangler */
    TEST_ASSERT_EQUAL_UINT8(1u, SvcInput_ValidateAtPowerOn(0u, true, true));    /* ugyldig byte */
    TEST_ASSERT_EQUAL_UINT8(3u, SvcInput_ValidateAtPowerOn(3u, false, false));
}

void test_SvcInput_PhonoRestoredWithoutDacModule(void)
{
    /* §9.14: 1.0 gjorde et gemt input 6 til input 1, når DAC-modulet manglede. */
    TEST_ASSERT_EQUAL_UINT8(6u, SvcInput_ValidateAtPowerOn(6u, true, false));
}

/* ---------------------------------------------------------------- analog mute-sekvens (FR-202) */

void test_SvcInput_AnalogMuteSequenceUnlessBothDigital(void)
{
    TEST_ASSERT_TRUE(SvcInput_NeedsAnalogMuteSequence(1u, 2u));    /* analog → analog */
    TEST_ASSERT_TRUE(SvcInput_NeedsAnalogMuteSequence(3u, 7u));    /* analog → digital */
    TEST_ASSERT_TRUE(SvcInput_NeedsAnalogMuteSequence(8u, 6u));    /* digital → analog */
    TEST_ASSERT_FALSE(SvcInput_NeedsAnalogMuteSequence(7u, 8u));   /* digital → digital */
}

void test_SvcInput_ReselectNeedsNoSequence(void)
{
    TEST_ASSERT_FALSE(SvcInput_NeedsAnalogMuteSequence(2u, 2u));   /* §9.23 */
    TEST_ASSERT_FALSE(SvcInput_NeedsAnalogMuteSequence(9u, 9u));
}

int main(void)
{
    UNITY_BEGIN();
    /* relæbits */
    RUN_TEST(test_SvcInput_RelayMaskAnalogIsBitNMinus1);
    RUN_TEST(test_SvcInput_RelayMaskDigitalSharesBit6);
    RUN_TEST(test_SvcInput_RelayMaskOutOfRangeIsZero);
    RUN_TEST(test_SvcInput_DigitalIsInputs7To11);
    /* −6 dB */
    RUN_TEST(test_SvcInput_Minus6dBOnlyOnInputs4And5);
    RUN_TEST(test_SvcInput_SelectSetsMinus6dBAndLeavesRelaysOpen);
    RUN_TEST(test_SvcInput_SelectClearsMinus6dBOnOtherInputs);
    RUN_TEST(test_SvcInput_SelectOutOfRangeRejectedWithoutWrite);
    RUN_TEST(test_SvcInput_SelectI2cErrorIsReported);
    /* relæer */
    RUN_TEST(test_SvcInput_OpenRelaysClearsBits0To6AndKeepsOutputMuteBit);
    RUN_TEST(test_SvcInput_CloseRelayClosesOnlyThatInput);
    RUN_TEST(test_SvcInput_CloseRelayOutOfRangeRejectedWithoutWrite);
    RUN_TEST(test_SvcInput_RelayI2cErrorIsReported);
    RUN_TEST(test_SvcInput_LockOutputMuteClearsBit7AndKeepsRelays);
    /* maxInp og moduler */
    RUN_TEST(test_SvcInput_MaxInpFromModules);
    RUN_TEST(test_SvcInput_PhonoInputNeedsPhonoModule);
    RUN_TEST(test_SvcInput_DigitalInputsNeedDacModule);
    RUN_TEST(test_SvcInput_AnalogInputsAlwaysAvailableAndRangeChecked);
    RUN_TEST(test_SvcInput_ValidateAtPowerOnFallsBackToInput1);
    RUN_TEST(test_SvcInput_PhonoRestoredWithoutDacModule);
    /* analog mute-sekvens */
    RUN_TEST(test_SvcInput_AnalogMuteSequenceUnlessBothDigital);
    RUN_TEST(test_SvcInput_ReselectNeedsNoSequence);
    return UNITY_END();
}
