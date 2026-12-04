/*
 * test_drv_eeprom.c — EEPROM-driverens læsevej mod mock_drv_i2c2 (#19).
 *
 * En enkelt fejlet læsning må ikke få følger, når et nyt forsøg løser den: indstillingerne læses
 * én gang ved boot, og en fejl dér ville ellers gælde hele tænd-cyklussen. Skrivevejen er [D333]'s
 * og bænkbevist dér. Den testes ikke her.
 */
#include "unity.h"
#include "drv/drv_eeprom.h"
#include "mock_drv_i2c2.h"

static MockDrvI2C2_Transfer_t T(uint32_t i)
{
    return MockDrvI2C2_Get(i);
}

void setUp(void)
{
    MockDrvI2C2_Reset();
}

void tearDown(void) {}

void test_Read_Ok_IsOneTransferWithWordAddress(void)
{
    const uint8_t rx[4] = { 0xA1u, 0xB2u, 0xC3u, 0xD4u };
    uint8_t buf[4] = { 0u, 0u, 0u, 0u };
    MockDrvI2C2_SetReadData(rx, sizeof rx);

    TEST_ASSERT_EQUAL(DRVEEPROM_OK, DrvEeprom_Read(0x010u, buf, sizeof buf));

    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvI2C2_GetCount());
    TEST_ASSERT_EQUAL_HEX8(DRV_EEPROM_BASE_ADDR7, T(0u).address);
    TEST_ASSERT_EQUAL_UINT8(1u, T(0u).len);
    TEST_ASSERT_EQUAL_HEX8(0x10u, T(0u).data[0]);
    TEST_ASSERT_EQUAL_UINT8(4u, T(0u).rxLen);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(rx, buf, sizeof rx);
}

void test_Read_SingleTimeout_IsRetriedAndSucceeds(void)
{
    const uint8_t rx[2] = { 0x12u, 0x34u };
    uint8_t buf[2] = { 0u, 0u };
    MockDrvI2C2_SetReadData(rx, sizeof rx);
    MockDrvI2C2_FailOnNthCall(1u, DRVI2C2_ERR_TIMEOUT);

    TEST_ASSERT_EQUAL(DRVEEPROM_OK, DrvEeprom_Read(0x000u, buf, sizeof buf));

    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvI2C2_GetCount());
    TEST_ASSERT_EQUAL_HEX8(T(0u).data[0], T(1u).data[0]);   /* samme chunk igen */
    TEST_ASSERT_EQUAL_HEX8_ARRAY(rx, buf, sizeof rx);
}

/* EEPROM'en NACK'er under sin interne skrivecyklus, så også NACK prøves igen (som skrivevejen). */
void test_Read_SingleNack_IsRetriedAndSucceeds(void)
{
    uint8_t buf[2] = { 0u, 0u };
    MockDrvI2C2_FailOnNthCall(1u, DRVI2C2_ERR_NACK);

    TEST_ASSERT_EQUAL(DRVEEPROM_OK, DrvEeprom_Read(0x000u, buf, sizeof buf));
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvI2C2_GetCount());
}

void test_Read_PersistentFailure_GivesErrorAfterBoundedAttempts(void)
{
    uint8_t buf[2] = { 0u, 0u };

    MockDrvI2C2_SetReturnValue(DRVI2C2_ERR_TIMEOUT);
    TEST_ASSERT_EQUAL(DRVEEPROM_ERR_TIMEOUT, DrvEeprom_Read(0x000u, buf, sizeof buf));
    TEST_ASSERT_EQUAL_UINT32(DRV_EEPROM_READ_ATTEMPTS, MockDrvI2C2_GetCount());

    MockDrvI2C2_Reset();
    MockDrvI2C2_SetReturnValue(DRVI2C2_ERR_NACK);
    TEST_ASSERT_EQUAL(DRVEEPROM_ERR_NACK, DrvEeprom_Read(0x000u, buf, sizeof buf));
    TEST_ASSERT_EQUAL_UINT32(DRV_EEPROM_READ_ATTEMPTS, MockDrvI2C2_GetCount());
}

/* Forsøgene er pr. chunk: en læsning over blokgrænsen har to chunks med hver sit budget. */
void test_Read_AcrossBlockBoundary_RetriesOnlyTheFailedChunk(void)
{
    uint8_t buf[4] = { 0u, 0u, 0u, 0u };
    MockDrvI2C2_FailOnNthCall(2u, DRVI2C2_ERR_TIMEOUT);

    TEST_ASSERT_EQUAL(DRVEEPROM_OK, DrvEeprom_Read(0x0FEu, buf, sizeof buf));

    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvI2C2_GetCount());
    TEST_ASSERT_EQUAL_HEX8(DRV_EEPROM_BASE_ADDR7, T(0u).address);
    TEST_ASSERT_EQUAL_HEX8(DRV_EEPROM_BASE_ADDR7 + 1u, T(1u).address);
    TEST_ASSERT_EQUAL_HEX8(DRV_EEPROM_BASE_ADDR7 + 1u, T(2u).address);
    TEST_ASSERT_EQUAL_HEX8(0x00u, T(2u).data[0]);
}

void test_Read_InvalidArgument_GivesErrParamWithoutTransfer(void)
{
    uint8_t buf[1] = { 0u };

    TEST_ASSERT_EQUAL(DRVEEPROM_ERR_PARAM, DrvEeprom_Read(0x000u, NULL, 1u));
    TEST_ASSERT_EQUAL(DRVEEPROM_ERR_PARAM, DrvEeprom_Read(0x000u, buf, 0u));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvI2C2_GetCount());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_Read_Ok_IsOneTransferWithWordAddress);
    RUN_TEST(test_Read_SingleTimeout_IsRetriedAndSucceeds);
    RUN_TEST(test_Read_SingleNack_IsRetriedAndSucceeds);
    RUN_TEST(test_Read_PersistentFailure_GivesErrorAfterBoundedAttempts);
    RUN_TEST(test_Read_AcrossBlockBoundary_RetriesOnlyTheFailedChunk);
    RUN_TEST(test_Read_InvalidArgument_GivesErrParamWithoutTransfer);
    return UNITY_END();
}
