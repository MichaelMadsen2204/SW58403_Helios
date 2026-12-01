/*
 * mock_drv_time.c — host-implementation af DrvTime_NowMs() (se mock_drv_time.h).
 */
#include "mock_drv_time.h"

static uint32_t s_nowMs = 0u;
static uint32_t s_callCount = 0u;

void MockDrvTime_Reset(void)
{
    s_nowMs = 0u;
    s_callCount = 0u;
}

void MockDrvTime_SetMs(uint32_t ms)        { s_nowMs = ms; }
void MockDrvTime_AdvanceMs(uint32_t delta) { s_nowMs += delta; }
uint32_t MockDrvTime_GetCallCount(void)    { return s_callCount; }

uint32_t DrvTime_NowMs(void)
{
    s_callCount++;
    return s_nowMs;
}
