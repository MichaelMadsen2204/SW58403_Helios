/*
 * test_drv_volctl.c — volumen-expanderne U16/U20 mod mock_drv_i2c3 (#19, FR-300, §9.62,
 * D333 #211).
 */
#include "unity.h"
#include "drv/drv_volctl.h"
#include "mock_drv_i2c3.h"

static MockDrvI2C3_Transfer_t T(uint32_t i)
{
    return MockDrvI2C3_Get(i);
}

static void AssertWrite(uint32_t i, uint8_t address, uint8_t reg, uint8_t b1, uint8_t b2, uint8_t b3)
{
    TEST_ASSERT_EQUAL_HEX8(address, T(i).address);
    TEST_ASSERT_EQUAL_UINT8(4u, T(i).len);
    TEST_ASSERT_EQUAL_HEX8(reg, T(i).data[0]);
    TEST_ASSERT_EQUAL_HEX8(b1, T(i).data[1]);
    TEST_ASSERT_EQUAL_HEX8(b2, T(i).data[2]);
    TEST_ASSERT_EQUAL_HEX8(b3, T(i).data[3]);
    TEST_ASSERT_EQUAL_UINT8(0u, T(i).rxLen);
}

void setUp(void)
{
    MockDrvI2C3_Reset();
}

void tearDown(void) {}

/* ===================== WriteRaw (FR-300) ===================== */

void test_WriteRaw_Left_WritesThreeBytesToU16WithAi(void)
{
    TEST_ASSERT_EQUAL(DRVVOLCTL_OK, DrvVolctl_WriteRaw(DRVVOLCTL_CH_LEFT, 0x11u, 0x22u, 0x33u));

    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvI2C3_GetCount());
    AssertWrite(0u, 0x22u, 0x84u, 0x11u, 0x22u, 0x33u);
}

void test_WriteRaw_Right_WritesToU20(void)
{
    TEST_ASSERT_EQUAL(DRVVOLCTL_OK, DrvVolctl_WriteRaw(DRVVOLCTL_CH_RIGHT, 0xA1u, 0xB2u, 0xC3u));

    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvI2C3_GetCount());
    AssertWrite(0u, 0x23u, 0x84u, 0xA1u, 0xB2u, 0xC3u);
}

/* En enkelt forbigående fejl må ikke afbryde sekvensen, når et nyt forsøg løser den (D333 #190). */
void test_WriteRaw_TransientFailure_IsRetriedAndSucceeds(void)
{
    MockDrvI2C3_FailOnNthCall(1u, DRVI2C3_ERR_TIMEOUT);

    TEST_ASSERT_EQUAL(DRVVOLCTL_OK, DrvVolctl_WriteRaw(DRVVOLCTL_CH_LEFT, 0x11u, 0x22u, 0x33u));
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvI2C3_GetCount());
    AssertWrite(1u, 0x22u, 0x84u, 0x11u, 0x22u, 0x33u);   /* samme absolutte skrivning igen */
}

void test_WriteRaw_PersistentTransientFailure_GivesErrI2cAfterThreeAttempts(void)
{
    MockDrvI2C3_SetReturnValue(DRVI2C3_ERR_BUS);

    TEST_ASSERT_EQUAL(DRVVOLCTL_ERR_I2C, DrvVolctl_WriteRaw(DRVVOLCTL_CH_LEFT, 1u, 2u, 3u));
    TEST_ASSERT_EQUAL_UINT32(DRV_VOLCTL_WRITE_ATTEMPTS, MockDrvI2C3_GetCount());
}

/* Ét NACK kan være et glitch, der forvansker adressen, og kan ikke skelnes fra en fraværende chip
   (CONVENTIONS §6, 0.47). Følgen er failsafe til indeks 0, så også NACK prøves igen. */
void test_WriteRaw_SingleNack_IsRetriedAndSucceeds(void)
{
    MockDrvI2C3_FailOnNthCall(1u, DRVI2C3_ERR_NACK);

    TEST_ASSERT_EQUAL(DRVVOLCTL_OK, DrvVolctl_WriteRaw(DRVVOLCTL_CH_RIGHT, 1u, 2u, 3u));
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvI2C3_GetCount());
}

void test_WriteRaw_PersistentNack_GivesErrI2cAfterThreeAttempts(void)
{
    MockDrvI2C3_SetReturnValue(DRVI2C3_ERR_NACK);

    TEST_ASSERT_EQUAL(DRVVOLCTL_ERR_I2C, DrvVolctl_WriteRaw(DRVVOLCTL_CH_RIGHT, 1u, 2u, 3u));
    TEST_ASSERT_EQUAL_UINT32(DRV_VOLCTL_WRITE_ATTEMPTS, MockDrvI2C3_GetCount());
}

void test_WriteRaw_SingleBusy_IsRetriedAndSucceeds(void)
{
    MockDrvI2C3_FailOnNthCall(1u, DRVI2C3_ERR_BUSY);

    TEST_ASSERT_EQUAL(DRVVOLCTL_OK, DrvVolctl_WriteRaw(DRVVOLCTL_CH_LEFT, 1u, 2u, 3u));
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvI2C3_GetCount());
}

/* Et ugyldigt argument bliver ikke bedre af et nyt forsøg. */
void test_WriteRaw_ParamErrorFromBus_IsNotRetried(void)
{
    MockDrvI2C3_SetReturnValue(DRVI2C3_ERR_PARAM);

    TEST_ASSERT_EQUAL(DRVVOLCTL_ERR_I2C, DrvVolctl_WriteRaw(DRVVOLCTL_CH_LEFT, 1u, 2u, 3u));
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvI2C3_GetCount());
}

void test_WriteRaw_InvalidChannel_GivesErrParamWithoutTransfer(void)
{
    TEST_ASSERT_EQUAL(DRVVOLCTL_ERR_PARAM, DrvVolctl_WriteRaw(DRVVOLCTL_CH_COUNT, 1u, 2u, 3u));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvI2C3_GetCount());
}

/* ===================== Init (D333 #211) ===================== */

/* Output-registret først, mens benene er høj-Z, og derefter portretningen. */
void test_Init_WritesOutputBeforeDirection(void)
{
    TEST_ASSERT_EQUAL(DRVVOLCTL_OK, DrvVolctl_Init(DRVVOLCTL_CH_LEFT, 0x01u, 0x02u, 0x03u));

    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvI2C3_GetCount());
    AssertWrite(0u, 0x22u, 0x84u, 0x01u, 0x02u, 0x03u);
    AssertWrite(1u, 0x22u, 0x8Cu, 0x00u, 0x00u, 0x00u);   /* §9.62: config-port 0 med AI */
}

void test_Init_Right_UsesU20(void)
{
    TEST_ASSERT_EQUAL(DRVVOLCTL_OK, DrvVolctl_Init(DRVVOLCTL_CH_RIGHT, 0x01u, 0x02u, 0x03u));

    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvI2C3_GetCount());
    TEST_ASSERT_EQUAL_HEX8(0x23u, T(0u).address);
    TEST_ASSERT_EQUAL_HEX8(0x23u, T(1u).address);
}

/* Fejler output-skrivningen, er indholdet ukendt, og benene bliver i høj-Z. */
void test_Init_OutputFails_DoesNotMakePinsOutputs(void)
{
    MockDrvI2C3_SetReturnValue(DRVI2C3_ERR_NACK);

    TEST_ASSERT_EQUAL(DRVVOLCTL_ERR_I2C, DrvVolctl_Init(DRVVOLCTL_CH_LEFT, 0x01u, 0x02u, 0x03u));
    TEST_ASSERT_EQUAL_UINT32(DRV_VOLCTL_WRITE_ATTEMPTS, MockDrvI2C3_GetCount());
    for (uint32_t i = 0u; i < DRV_VOLCTL_WRITE_ATTEMPTS; i++)
    {
        TEST_ASSERT_EQUAL_HEX8(0x84u, T(i).data[0]);   /* aldrig portretningen */
    }
}

/* Begge init-skrivninger har samme forsøg som WriteRaw. */
void test_Init_TransientFailureOnOutput_IsRetried(void)
{
    MockDrvI2C3_FailOnNthCall(1u, DRVI2C3_ERR_TIMEOUT);

    TEST_ASSERT_EQUAL(DRVVOLCTL_OK, DrvVolctl_Init(DRVVOLCTL_CH_LEFT, 0x01u, 0x02u, 0x03u));
    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvI2C3_GetCount());
    AssertWrite(1u, 0x22u, 0x84u, 0x01u, 0x02u, 0x03u);
    AssertWrite(2u, 0x22u, 0x8Cu, 0x00u, 0x00u, 0x00u);
}

void test_Init_TransientFailureOnDirection_IsRetried(void)
{
    MockDrvI2C3_FailOnNthCall(2u, DRVI2C3_ERR_BUS);

    TEST_ASSERT_EQUAL(DRVVOLCTL_OK, DrvVolctl_Init(DRVVOLCTL_CH_LEFT, 0x01u, 0x02u, 0x03u));
    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvI2C3_GetCount());
    AssertWrite(2u, 0x22u, 0x8Cu, 0x00u, 0x00u, 0x00u);
}

void test_Init_DirectionFails_GivesErrI2c(void)
{
    MockDrvI2C3_FailFromNthCall(2u, DRVI2C3_ERR_NACK);

    TEST_ASSERT_EQUAL(DRVVOLCTL_ERR_I2C, DrvVolctl_Init(DRVVOLCTL_CH_LEFT, 0x01u, 0x02u, 0x03u));
    TEST_ASSERT_EQUAL_UINT32(1u + DRV_VOLCTL_WRITE_ATTEMPTS, MockDrvI2C3_GetCount());
}

void test_Init_InvalidChannel_GivesErrParamWithoutTransfer(void)
{
    TEST_ASSERT_EQUAL(DRVVOLCTL_ERR_PARAM, DrvVolctl_Init(DRVVOLCTL_CH_COUNT, 1u, 2u, 3u));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvI2C3_GetCount());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_WriteRaw_Left_WritesThreeBytesToU16WithAi);
    RUN_TEST(test_WriteRaw_Right_WritesToU20);
    RUN_TEST(test_WriteRaw_TransientFailure_IsRetriedAndSucceeds);
    RUN_TEST(test_WriteRaw_PersistentTransientFailure_GivesErrI2cAfterThreeAttempts);
    RUN_TEST(test_WriteRaw_SingleNack_IsRetriedAndSucceeds);
    RUN_TEST(test_WriteRaw_PersistentNack_GivesErrI2cAfterThreeAttempts);
    RUN_TEST(test_WriteRaw_SingleBusy_IsRetriedAndSucceeds);
    RUN_TEST(test_WriteRaw_ParamErrorFromBus_IsNotRetried);
    RUN_TEST(test_WriteRaw_InvalidChannel_GivesErrParamWithoutTransfer);
    RUN_TEST(test_Init_WritesOutputBeforeDirection);
    RUN_TEST(test_Init_Right_UsesU20);
    RUN_TEST(test_Init_OutputFails_DoesNotMakePinsOutputs);
    RUN_TEST(test_Init_TransientFailureOnOutput_IsRetried);
    RUN_TEST(test_Init_TransientFailureOnDirection_IsRetried);
    RUN_TEST(test_Init_DirectionFails_GivesErrI2c);
    RUN_TEST(test_Init_InvalidChannel_GivesErrParamWithoutTransfer);
    return UNITY_END();
}
