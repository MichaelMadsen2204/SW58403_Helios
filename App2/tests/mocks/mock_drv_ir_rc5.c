/*
 * mock_drv_ir_rc5.c — host-mock af RC5-dekoderens API (se mock_drv_ir_rc5.h).
 */
#include "mock_drv_ir_rc5.h"

#include <stddef.h>

static bool    s_pending;
static uint8_t s_cmd;
static bool    s_toggle;
static uint8_t s_initCount;
static bool    s_receiverEnabled;

void MockDrvIrRc5_Reset(void)
{
    s_pending   = false;
    s_cmd       = 0u;
    s_toggle    = false;
    s_initCount = 0u;
    s_receiverEnabled = false;
}

void MockDrvIrRc5_QueueCommand(uint8_t cmd, bool toggle)
{
    s_cmd     = cmd;
    s_toggle  = toggle;
    s_pending = true;
}

uint8_t MockDrvIrRc5_GetInitCount(void)
{
    return s_initCount;
}

bool MockDrvIrRc5_IsReceiverEnabled(void)
{
    return s_receiverEnabled;
}

/* --- Mockede driver-funktioner --- */

void DrvIrRc5_Init(void)
{
    ++s_initCount;
    s_receiverEnabled = true;   /* som target: Init tænder CN */
}

bool DrvIrRc5_GetCommand(uint8_t* cmd, bool* toggle)
{
    if ((cmd == NULL) || (toggle == NULL) || !s_pending)
    {
        return false;
    }
    *cmd      = s_cmd;
    *toggle   = s_toggle;
    s_pending = false;
    return true;
}

void DrvIrRc5_SuspendDecode(bool suspend)
{
    (void)suspend;
}

bool DrvIrRc5_HasCommand(void)
{
    return s_pending;
}

void DrvIrRc5_SetReceiverEnabled(bool enabled)
{
    s_receiverEnabled = enabled;
}
