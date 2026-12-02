/*
 * test_drv_dacexp.c — DAC-modulets expander mod mock_drv_i2c2 (TST-55, FR-400, FR-402, FR-403,
 * §9.62).
 */
#include "unity.h"
#include "drv/drv_dacexp.h"
#include "mock_drv_i2c2.h"

static MockDrvI2C2_Transfer_t T(uint32_t i)
{
    return MockDrvI2C2_Get(i);
}

void setUp(void)
{
    MockDrvI2C2_Reset();
    (void)DrvDacexp_Init();
    MockDrvI2C2_Reset();
}

void tearDown(void) {}

void test_DrvDacexp_InitIsD333sWithAiOnIntMask(void)
{
    TEST_ASSERT_EQUAL(DRVDACEXP_OK, DrvDacexp_Init());

    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvI2C2_GetCount());
    TEST_ASSERT_EQUAL_HEX8(DRV_DACEXP_ADDR, T(0u).address);
    TEST_ASSERT_EQUAL_UINT8(2u, T(0u).len);
    TEST_ASSERT_EQUAL_HEX8(0x06u, T(0u).data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00u, T(0u).data[1]);
    TEST_ASSERT_EQUAL_HEX8(0x0Eu, T(1u).data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00u, T(1u).data[1]);
    /* §9.62: tre bytes til 0x54 med AI-bitten. */
    TEST_ASSERT_EQUAL_UINT8(3u, T(2u).len);
    TEST_ASSERT_EQUAL_HEX8(0xD4u, T(2u).data[0]);
    TEST_ASSERT_EQUAL_HEX8(0xF0u, T(2u).data[1]);
    TEST_ASSERT_EQUAL_HEX8(0x86u, T(2u).data[2]);
}

void test_DrvDacexp_ReadStatusUsesAiAndAssemblesLittleEndian(void)
{
    const uint8_t rx[2] = { 0x05u, 0x21u };
    MockDrvI2C2_SetReadData(rx, 2u);
    uint16_t status = 0u;

    TEST_ASSERT_EQUAL(DRVDACEXP_OK, DrvDacexp_ReadStatus(&status));
    TEST_ASSERT_EQUAL_HEX16(0x2105u, status);
    TEST_ASSERT_EQUAL_HEX8(DRV_DACEXP_ADDR, T(0u).address);
    TEST_ASSERT_EQUAL_UINT8(1u, T(0u).len);
    TEST_ASSERT_EQUAL_HEX8(0x80u, T(0u).data[0]);   /* §9.62: register 0x00 med AI */
    TEST_ASSERT_EQUAL_UINT8(2u, T(0u).rxLen);
}

void test_DrvDacexp_ReadStatusKeepsFailureClass(void)
{
    uint16_t status = 0x1234u;
    MockDrvI2C2_SetReturnValue(DRVI2C2_ERR_TIMEOUT);
    TEST_ASSERT_EQUAL(DRVDACEXP_ERR_I2C_TRANSIENT, DrvDacexp_ReadStatus(&status));
    MockDrvI2C2_SetReturnValue(DRVI2C2_ERR_NACK);
    TEST_ASSERT_EQUAL(DRVDACEXP_ERR_I2C_PERMANENT, DrvDacexp_ReadStatus(&status));
    TEST_ASSERT_EQUAL_HEX16(0x1234u, status);
    TEST_ASSERT_EQUAL(DRVDACEXP_ERR_PARAM, DrvDacexp_ReadStatus(NULL));
}

void test_DrvDacexp_OutputBitsShareShadow(void)
{
    (void)DrvDacexp_SetAsyncMode(true);
    (void)DrvDacexp_SetI2sMux(false);      /* DIR */
    (void)DrvDacexp_SetDsdLpFilter(true);
    (void)DrvDacexp_SetI2sMux(true);       /* USB */

    TEST_ASSERT_EQUAL_UINT32(4u, MockDrvI2C2_GetCount());
    TEST_ASSERT_EQUAL_HEX8(0x06u, T(0u).data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x02u, T(0u).data[1]);
    TEST_ASSERT_EQUAL_HEX8(0x03u, T(1u).data[1]);
    TEST_ASSERT_EQUAL_HEX8(0x07u, T(2u).data[1]);
    TEST_ASSERT_EQUAL_HEX8(0x06u, T(3u).data[1]);
    TEST_ASSERT_EQUAL_UINT8(2u, T(3u).len);        /* én byte: ingen AI */
}

void test_DrvDacexp_InitClearsShadow(void)
{
    (void)DrvDacexp_SetAsyncMode(true);
    (void)DrvDacexp_Init();
    MockDrvI2C2_Reset();
    (void)DrvDacexp_SetDsdLpFilter(true);
    TEST_ASSERT_EQUAL_HEX8(0x04u, T(0u).data[1]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_DrvDacexp_InitIsD333sWithAiOnIntMask);
    RUN_TEST(test_DrvDacexp_ReadStatusUsesAiAndAssemblesLittleEndian);
    RUN_TEST(test_DrvDacexp_ReadStatusKeepsFailureClass);
    RUN_TEST(test_DrvDacexp_OutputBitsShareShadow);
    RUN_TEST(test_DrvDacexp_InitClearsShadow);
    return UNITY_END();
}
