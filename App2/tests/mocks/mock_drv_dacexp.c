/*
 * mock_drv_dacexp.c — host-mock af drv/drv_dacexp.h (se mock_drv_dacexp.h).
 */
#include "mock_drv_dacexp.h"
#include <stddef.h>

static DrvDacexp_Status_t s_returnValue;
static uint16_t           s_readStatus;
static DrvDacexp_Status_t s_readRc;
static uint32_t           s_readCount;
static bool               s_dsdLp;
static bool               s_muxUsb;
static bool               s_async;

void MockDrvDacexp_Reset(void)
{
    s_returnValue = DRVDACEXP_OK;
    s_readStatus  = 0u;
    s_readRc      = DRVDACEXP_OK;
    s_readCount   = 0u;
    s_dsdLp       = false;
    s_muxUsb      = true;
    s_async       = false;
}

void MockDrvDacexp_SetReturnValue(DrvDacexp_Status_t value) { s_returnValue = value; }

void MockDrvDacexp_SetReadStatus(uint16_t status, DrvDacexp_Status_t rc)
{
    s_readStatus = status;
    s_readRc     = rc;
}

uint32_t MockDrvDacexp_GetReadCount(void) { return s_readCount; }
bool     MockDrvDacexp_GetDsdLp(void)     { return s_dsdLp; }
bool     MockDrvDacexp_GetMuxUsb(void)    { return s_muxUsb; }
bool     MockDrvDacexp_GetAsync(void)     { return s_async; }

DrvDacexp_Status_t DrvDacexp_Init(void)
{
    MockDacLog_Add(MOCKDAC_CHIP_DACEXP, MOCKDAC_REG_INIT, 0u);
    return s_returnValue;
}

DrvDacexp_Status_t DrvDacexp_ReadStatus(uint16_t *status)
{
    if (status == NULL)
    {
        return DRVDACEXP_ERR_PARAM;
    }
    s_readCount++;
    if (s_readRc == DRVDACEXP_OK)
    {
        *status = s_readStatus;
    }
    return s_readRc;
}

DrvDacexp_Status_t DrvDacexp_SetI2sMux(bool usb)
{
    s_muxUsb = usb;
    MockDacLog_Add(MOCKDAC_CHIP_DACEXP, MOCKDAC_EXP_MUX_USB, usb ? 1u : 0u);
    return s_returnValue;
}

DrvDacexp_Status_t DrvDacexp_SetAsyncMode(bool async)
{
    s_async = async;
    MockDacLog_Add(MOCKDAC_CHIP_DACEXP, MOCKDAC_EXP_ASYNC, async ? 1u : 0u);
    return s_returnValue;
}

DrvDacexp_Status_t DrvDacexp_SetDsdLpFilter(bool on)
{
    s_dsdLp = on;
    MockDacLog_Add(MOCKDAC_CHIP_DACEXP, MOCKDAC_EXP_DSD_LP, on ? 1u : 0u);
    return s_returnValue;
}
