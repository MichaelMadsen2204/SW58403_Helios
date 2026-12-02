/*
 * mock_drv_mbexp.c — host-implementation af drv/drv_mbexp.h (se mock_drv_mbexp.h).
 */
#include "mock_drv_mbexp.h"
#include "drv/drv_time.h"

static MockDrvMbexp_Call_t s_log[MOCK_DRV_MBEXP_LOG_SIZE];
static uint32_t            s_callCount = 0u;
static DrvMbexp_Status_t   s_returnValue = DRVMBEXP_OK;
static uint32_t            s_failOnCall = 0u;
static DrvMbexp_Status_t   s_failStatus = DRVMBEXP_OK;
static uint8_t             s_byte0 = DRV_MBEXP_OUTPUT_UNMUTE_BIT;
static uint8_t             s_byte2 = 0u;

void MockDrvMbexp_Reset(void)
{
    for (uint32_t i = 0u; i < MOCK_DRV_MBEXP_LOG_SIZE; i++)
    {
        s_log[i].op = MOCKDRVMBEXP_OP_INPUT_RELAY;
        s_log[i].value = 0u;
        s_log[i].atMs = 0u;
    }
    s_callCount = 0u;
    s_returnValue = DRVMBEXP_OK;
    s_failOnCall = 0u;
    s_failStatus = DRVMBEXP_OK;
    s_byte0 = DRV_MBEXP_OUTPUT_UNMUTE_BIT;
    s_byte2 = 0u;
}

void MockDrvMbexp_SetReturnValue(DrvMbexp_Status_t value) { s_returnValue = value; }

void MockDrvMbexp_FailOnNthCall(uint32_t n, DrvMbexp_Status_t status)
{
    s_failOnCall = n;
    s_failStatus = status;
}

uint32_t MockDrvMbexp_GetCallCount(void) { return s_callCount; }

MockDrvMbexp_Call_t MockDrvMbexp_GetCall(uint32_t i)
{
    MockDrvMbexp_Call_t empty = { MOCKDRVMBEXP_OP_INPUT_RELAY, 0u, 0u };
    return (i < MOCK_DRV_MBEXP_LOG_SIZE) ? s_log[i] : empty;
}

uint8_t MockDrvMbexp_GetByte0(void) { return s_byte0; }
uint8_t MockDrvMbexp_GetByte2(void) { return s_byte2; }

/* Optag kaldet og afgør returværdien. Shadowen er allerede opdateret (kontrakten i drv_mbexp.h). */
static DrvMbexp_Status_t Record(MockDrvMbexp_Op_t op, uint8_t value)
{
    if (s_callCount < MOCK_DRV_MBEXP_LOG_SIZE)
    {
        s_log[s_callCount].op = op;
        s_log[s_callCount].value = value;
        s_log[s_callCount].atMs = DrvTime_NowMs();
    }
    s_callCount++;

    if ((s_failOnCall != 0u) && (s_callCount == s_failOnCall))
    {
        return s_failStatus;
    }
    return s_returnValue;
}

DrvMbexp_Status_t DrvMbexp_SetInputRelay(uint8_t mask)
{
    if ((mask & (uint8_t)~DRV_MBEXP_INPUT_MASK) != 0u)
    {
        return DRVMBEXP_ERR_PARAM;
    }
    s_byte0 = (uint8_t)((s_byte0 & DRV_MBEXP_OUTPUT_UNMUTE_BIT) | mask);
    return Record(MOCKDRVMBEXP_OP_INPUT_RELAY, mask);
}

DrvMbexp_Status_t DrvMbexp_SetMinus6dB(bool on)
{
    s_byte2 = on ? (uint8_t)(s_byte2 | DRV_MBEXP_MINUS6DB_BIT)
                 : (uint8_t)(s_byte2 & (uint8_t)~DRV_MBEXP_MINUS6DB_BIT);
    return Record(MOCKDRVMBEXP_OP_MINUS6DB, on ? 1u : 0u);
}

DrvMbexp_Status_t DrvMbexp_SetOutputMute(bool mute)
{
    s_byte0 = mute ? (uint8_t)(s_byte0 & (uint8_t)~DRV_MBEXP_OUTPUT_UNMUTE_BIT)
                   : (uint8_t)(s_byte0 | DRV_MBEXP_OUTPUT_UNMUTE_BIT);
    return Record(MOCKDRVMBEXP_OP_OUTPUT_MUTE, mute ? 1u : 0u);
}
