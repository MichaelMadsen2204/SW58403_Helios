/*
 * test_drv_ak4118.c — DIR'ens registre mod mock_drv_i2c2 (TST-55, FR-203, FR-400, §9.15).
 */
#include "unity.h"
#include "drv/drv_ak4118.h"
#include "mock_drv_i2c2.h"

static void AssertWrite(uint32_t i, uint8_t reg, uint8_t val)
{
    const MockDrvI2C2_Transfer_t t = MockDrvI2C2_Get(i);
    TEST_ASSERT_EQUAL_HEX8(DRV_AK4118_ADDR, t.address);
    TEST_ASSERT_EQUAL_UINT8(2u, t.len);
    TEST_ASSERT_EQUAL_UINT8(reg, t.data[0]);
    TEST_ASSERT_EQUAL_HEX8(val, t.data[1]);
}

void setUp(void)
{
    MockDrvI2C2_Reset();
}

void tearDown(void) {}

void test_DrvAk4118_InitWritesFormat5A(void)
{
    TEST_ASSERT_EQUAL(DRVAK4118_OK, DrvAk4118_Init());
    AssertWrite(0u, 0x01u, 0x5Au);
}

void test_DrvAk4118_ResetIs10sDirReset(void)
{
    TEST_ASSERT_EQUAL(DRVAK4118_OK, DrvAk4118_Reset());
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvI2C2_GetCount());
    AssertWrite(0u, 0x00u, 0x00u);
    AssertWrite(1u, 0x00u, 0x03u);
}

void test_DrvAk4118_RxInputIs48PlusChannel(void)
{
    (void)DrvAk4118_SetRxInput(0u);
    (void)DrvAk4118_SetRxInput(3u);
    AssertWrite(0u, 0x03u, 0x48u);   /* input 8: 1.0 0x48 + 8 − 8 */
    AssertWrite(1u, 0x03u, 0x4Bu);   /* input 11 */
}

void test_DrvAk4118_RxInputOutOfRangeIsParamWithoutWrite(void)
{
    TEST_ASSERT_EQUAL(DRVAK4118_ERR_PARAM, DrvAk4118_SetRxInput(4u));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvI2C2_GetCount());
}

void test_DrvAk4118_GetFsReadsUpperNibbleOfReg7(void)
{
    const uint8_t raw = 0xE5u;
    MockDrvI2C2_SetReadData(&raw, 1u);
    uint8_t fs = 0xFFu;

    TEST_ASSERT_EQUAL(DRVAK4118_OK, DrvAk4118_GetFs(&fs));
    TEST_ASSERT_EQUAL_UINT8(0x0Eu, fs);
    const MockDrvI2C2_Transfer_t t = MockDrvI2C2_Get(0u);
    TEST_ASSERT_EQUAL_UINT8(1u, t.len);
    TEST_ASSERT_EQUAL_UINT8(0x07u, t.data[0]);
    TEST_ASSERT_EQUAL_UINT8(1u, t.rxLen);
}

void test_DrvAk4118_GetFsFailureLeavesOutputUntouched(void)
{
    const uint8_t raw = 0x20u;
    MockDrvI2C2_SetReadData(&raw, 1u);
    MockDrvI2C2_SetReturnValue(DRVI2C2_ERR_NACK);
    uint8_t fs = 0xAAu;

    TEST_ASSERT_EQUAL(DRVAK4118_ERR_I2C_PERMANENT, DrvAk4118_GetFs(&fs));
    TEST_ASSERT_EQUAL_HEX8(0xAAu, fs);
}

void test_DrvAk4118_ResetStopsAtFirstFailure(void)
{
    MockDrvI2C2_SetReturnValue(DRVI2C2_ERR_TIMEOUT);
    TEST_ASSERT_EQUAL(DRVAK4118_ERR_I2C_TRANSIENT, DrvAk4118_Reset());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvI2C2_GetCount());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_DrvAk4118_InitWritesFormat5A);
    RUN_TEST(test_DrvAk4118_ResetIs10sDirReset);
    RUN_TEST(test_DrvAk4118_RxInputIs48PlusChannel);
    RUN_TEST(test_DrvAk4118_RxInputOutOfRangeIsParamWithoutWrite);
    RUN_TEST(test_DrvAk4118_GetFsReadsUpperNibbleOfReg7);
    RUN_TEST(test_DrvAk4118_GetFsFailureLeavesOutputUntouched);
    RUN_TEST(test_DrvAk4118_ResetStopsAtFirstFailure);
    return UNITY_END();
}
