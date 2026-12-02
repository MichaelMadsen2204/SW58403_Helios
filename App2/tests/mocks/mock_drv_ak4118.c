/*
 * mock_drv_ak4118.c — host-mock af drv/drv_ak4118.h (se mock_drv_ak4118.h).
 */
#include "mock_drv_ak4118.h"
#include <stddef.h>

static DrvAk4118_Status_t s_returnValue;
static uint8_t            s_fsCode;
static uint8_t            s_queue[MOCK_AK4118_FS_QUEUE];
static uint32_t           s_queueLen;
static uint32_t           s_queuePos;
static uint8_t            s_lastRx;

void MockDrvAk4118_Reset(void)
{
    s_returnValue = DRVAK4118_OK;
    s_fsCode      = DRV_AK4118_FS_INVALID;
    s_queueLen    = 0u;
    s_queuePos    = 0u;
    s_lastRx      = 0xFFu;
}

void MockDrvAk4118_SetReturnValue(DrvAk4118_Status_t value) { s_returnValue = value; }
void MockDrvAk4118_SetFsCode(uint8_t fsCode)                { s_fsCode = fsCode; }

void MockDrvAk4118_QueueFsCodes(const uint8_t *codes, uint32_t n)
{
    s_queueLen = (n < MOCK_AK4118_FS_QUEUE) ? n : MOCK_AK4118_FS_QUEUE;
    s_queuePos = 0u;
    for (uint32_t i = 0u; i < s_queueLen; i++)
    {
        s_queue[i] = codes[i];
    }
}

uint8_t MockDrvAk4118_GetLastRxInput(void) { return s_lastRx; }

DrvAk4118_Status_t DrvAk4118_Init(void)
{
    MockDacLog_Add(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_FORMAT, 0x5Au);
    return s_returnValue;
}

DrvAk4118_Status_t DrvAk4118_Reset(void)
{
    MockDacLog_Add(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_RESET, 0u);
    return s_returnValue;
}

DrvAk4118_Status_t DrvAk4118_SetRxInput(uint8_t rxIdx)
{
    if (rxIdx > DRV_AK4118_RX_MAX)
    {
        return DRVAK4118_ERR_PARAM;
    }
    s_lastRx = rxIdx;
    MockDacLog_Add(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_RX, rxIdx);
    return s_returnValue;
}

DrvAk4118_Status_t DrvAk4118_GetFs(uint8_t *fsCode)
{
    if (fsCode == NULL)
    {
        return DRVAK4118_ERR_PARAM;
    }
    const uint8_t code = (s_queuePos < s_queueLen) ? s_queue[s_queuePos++] : s_fsCode;
    MockDacLog_Add(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_GETFS, code);
    if (s_returnValue == DRVAK4118_OK)
    {
        *fsCode = code;
    }
    return s_returnValue;
}
