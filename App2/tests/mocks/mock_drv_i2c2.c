/*
 * mock_drv_i2c2.c — host-implementation af drv/drv_i2c2.h (se mock_drv_i2c2.h).
 */
#include "mock_drv_i2c2.h"
#include <string.h>

static MockDrvI2C2_Transfer_t s_log[MOCK_DRVI2C2_LOG_SIZE];
static uint32_t               s_count;
static DrvI2C2_Status_t       s_returnValue;
static uint32_t               s_failOn;
static DrvI2C2_Status_t       s_failStatus;
static uint8_t                s_readData[MOCK_DRVI2C2_DATA_MAX];
static size_t                 s_readLen;
static uint32_t               s_initCount;
static DrvI2C2_BusGuardFn_t   s_busGuard;

void MockDrvI2C2_Reset(void)
{
    s_initCount   = 0u;
    s_busGuard    = NULL;
    memset(s_log, 0, sizeof s_log);
    memset(s_readData, 0, sizeof s_readData);
    s_count       = 0u;
    s_returnValue = DRVI2C2_OK;
    s_failOn      = 0u;
    s_failStatus  = DRVI2C2_OK;
    s_readLen     = 0u;
}

void MockDrvI2C2_SetReturnValue(DrvI2C2_Status_t value) { s_returnValue = value; }

void MockDrvI2C2_FailOnNthCall(uint32_t n, DrvI2C2_Status_t status)
{
    s_failOn     = n;
    s_failStatus = status;
}

void MockDrvI2C2_SetReadData(const uint8_t *data, size_t len)
{
    s_readLen = (len < MOCK_DRVI2C2_DATA_MAX) ? len : MOCK_DRVI2C2_DATA_MAX;
    if ((data != NULL) && (s_readLen > 0u))
    {
        memcpy(s_readData, data, s_readLen);
    }
}

uint32_t MockDrvI2C2_GetInitCount(void) { return s_initCount; }
uint32_t MockDrvI2C2_GetCount(void) { return s_count; }

DrvI2C2_BusGuardFn_t MockDrvI2C2_GetBusGuard(void) { return s_busGuard; }

void DrvI2C2_Init(void) { s_initCount++; }
void DrvI2C2_SetBusGuard(DrvI2C2_BusGuardFn_t guard) { s_busGuard = guard; }

MockDrvI2C2_Transfer_t MockDrvI2C2_Get(uint32_t i)
{
    MockDrvI2C2_Transfer_t empty;
    memset(&empty, 0, sizeof empty);
    return (i < MOCK_DRVI2C2_LOG_SIZE) ? s_log[i] : empty;
}

static DrvI2C2_Status_t Record(uint16_t address, const uint8_t *data, size_t len, size_t rxLen)
{
    if (s_count < MOCK_DRVI2C2_LOG_SIZE)
    {
        MockDrvI2C2_Transfer_t *t = &s_log[s_count];
        t->address = (uint8_t)address;
        t->len     = (uint8_t)((len < MOCK_DRVI2C2_DATA_MAX) ? len : MOCK_DRVI2C2_DATA_MAX);
        memcpy(t->data, data, t->len);
        t->rxLen   = (uint8_t)rxLen;
    }
    s_count++;
    if ((s_failOn != 0u) && (s_count == s_failOn))
    {
        return s_failStatus;
    }
    return s_returnValue;
}

DrvI2C2_Status_t DrvI2C2_Write(uint16_t address, const uint8_t *data, size_t len,
                               uint32_t timeoutMs)
{
    (void)timeoutMs;
    if ((data == NULL) || (len == 0u))
    {
        return DRVI2C2_ERR_PARAM;
    }
    return Record(address, data, len, 0u);
}

DrvI2C2_Status_t DrvI2C2_WriteRead(uint16_t address, const uint8_t *txData, size_t txLen,
                                   uint8_t *rxData, size_t rxLen, uint32_t timeoutMs)
{
    (void)timeoutMs;
    if ((txData == NULL) || (txLen == 0u) || (rxData == NULL) || (rxLen == 0u))
    {
        return DRVI2C2_ERR_PARAM;
    }
    memcpy(rxData, s_readData, (rxLen < s_readLen) ? rxLen : s_readLen);
    return Record(address, txData, txLen, rxLen);
}
