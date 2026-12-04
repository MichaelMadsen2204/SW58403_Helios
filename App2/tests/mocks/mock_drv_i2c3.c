/*
 * mock_drv_i2c3.c — host-implementation af drv/drv_i2c3.h (se mock_drv_i2c3.h).
 */
#include "mock_drv_i2c3.h"
#include <string.h>

static MockDrvI2C3_Transfer_t s_log[MOCK_DRVI2C3_LOG_SIZE];
static uint32_t               s_count;
static DrvI2C3_Status_t       s_returnValue;
static uint32_t               s_failOn;
static uint32_t               s_failFrom;
static DrvI2C3_Status_t       s_failStatus;
static uint8_t                s_readData[MOCK_DRVI2C3_DATA_MAX];
static size_t                 s_readLen;
static uint32_t               s_initCount;
static DrvI2C3_BusGuardFn_t   s_busGuard;

void MockDrvI2C3_Reset(void)
{
    s_initCount   = 0u;
    s_busGuard    = NULL;
    memset(s_log, 0, sizeof s_log);
    memset(s_readData, 0, sizeof s_readData);
    s_count       = 0u;
    s_returnValue = DRVI2C3_OK;
    s_failOn      = 0u;
    s_failFrom    = 0u;
    s_failStatus  = DRVI2C3_OK;
    s_readLen     = 0u;
}

void MockDrvI2C3_SetReturnValue(DrvI2C3_Status_t value) { s_returnValue = value; }

void MockDrvI2C3_FailFromNthCall(uint32_t n, DrvI2C3_Status_t status)
{
    s_failFrom   = n;
    s_failStatus = status;
}

void MockDrvI2C3_FailOnNthCall(uint32_t n, DrvI2C3_Status_t status)
{
    s_failOn     = n;
    s_failStatus = status;
}

void MockDrvI2C3_SetReadData(const uint8_t *data, size_t len)
{
    s_readLen = (len < MOCK_DRVI2C3_DATA_MAX) ? len : MOCK_DRVI2C3_DATA_MAX;
    if ((data != NULL) && (s_readLen > 0u))
    {
        memcpy(s_readData, data, s_readLen);
    }
}

uint32_t MockDrvI2C3_GetInitCount(void) { return s_initCount; }
uint32_t MockDrvI2C3_GetCount(void) { return s_count; }

DrvI2C3_BusGuardFn_t MockDrvI2C3_GetBusGuard(void) { return s_busGuard; }

void DrvI2C3_Init(void) { s_initCount++; }
void DrvI2C3_SetBusGuard(DrvI2C3_BusGuardFn_t guard) { s_busGuard = guard; }

MockDrvI2C3_Transfer_t MockDrvI2C3_Get(uint32_t i)
{
    MockDrvI2C3_Transfer_t empty;
    memset(&empty, 0, sizeof empty);
    return (i < MOCK_DRVI2C3_LOG_SIZE) ? s_log[i] : empty;
}

static DrvI2C3_Status_t Record(uint16_t address, const uint8_t *data, size_t len, size_t rxLen)
{
    if (s_count < MOCK_DRVI2C3_LOG_SIZE)
    {
        MockDrvI2C3_Transfer_t *t = &s_log[s_count];
        t->address = (uint8_t)address;
        t->len     = (uint8_t)((len < MOCK_DRVI2C3_DATA_MAX) ? len : MOCK_DRVI2C3_DATA_MAX);
        memcpy(t->data, data, t->len);
        t->rxLen   = (uint8_t)rxLen;
    }
    s_count++;
    if (((s_failOn != 0u) && (s_count == s_failOn)) || ((s_failFrom != 0u) && (s_count >= s_failFrom)))
    {
        return s_failStatus;
    }
    return s_returnValue;
}

DrvI2C3_Status_t DrvI2C3_Write(uint16_t address, const uint8_t *data, size_t len,
                               uint32_t timeoutMs)
{
    (void)timeoutMs;
    if ((data == NULL) || (len == 0u))
    {
        return DRVI2C3_ERR_PARAM;
    }
    return Record(address, data, len, 0u);
}

DrvI2C3_Status_t DrvI2C3_WriteRead(uint16_t address, const uint8_t *txData, size_t txLen,
                                   uint8_t *rxData, size_t rxLen, uint32_t timeoutMs)
{
    (void)timeoutMs;
    if ((txData == NULL) || (txLen == 0u) || (rxData == NULL) || (rxLen == 0u))
    {
        return DRVI2C3_ERR_PARAM;
    }
    memcpy(rxData, s_readData, (rxLen < s_readLen) ? rxLen : s_readLen);
    return Record(address, txData, txLen, rxLen);
}
