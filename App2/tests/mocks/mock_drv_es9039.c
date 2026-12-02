/*
 * mock_drv_es9039.c — host-mock af drv/drv_es9039.h (se mock_drv_es9039.h).
 */
#include "mock_drv_es9039.h"
#include <stddef.h>

#define MOCK_ES_REGS 256u

static DrvEs9039_Status_t s_returnValue;
static DrvEs9039_Status_t s_regReturn[MOCK_ES_REGS];
static bool               s_channelMuted;
static uint8_t            s_lastReceiver;
static uint8_t            s_lastPcmFilter;

void MockDrvEs9039_Reset(void)
{
    s_returnValue = DRVES9039_OK;
    for (uint32_t i = 0u; i < MOCK_ES_REGS; i++)
    {
        s_regReturn[i] = DRVES9039_OK;
    }
    s_channelMuted  = false;
    s_lastReceiver  = 0u;
    s_lastPcmFilter = 0u;
}

void MockDrvEs9039_SetReturnValue(DrvEs9039_Status_t value) { s_returnValue = value; }
void MockDrvEs9039_SetRegReturn(uint8_t reg, DrvEs9039_Status_t value) { s_regReturn[reg] = value; }

bool    MockDrvEs9039_GetChannelMuted(void)  { return s_channelMuted; }
uint8_t MockDrvEs9039_GetLastReceiver(void)  { return s_lastReceiver; }
uint8_t MockDrvEs9039_GetLastPcmFilter(void) { return s_lastPcmFilter; }

static DrvEs9039_Status_t Record(uint8_t reg, uint8_t value)
{
    MockDacLog_Add(MOCKDAC_CHIP_ES9039, reg, value);
    return (s_regReturn[reg] != DRVES9039_OK) ? s_regReturn[reg] : s_returnValue;
}

DrvEs9039_Status_t DrvEs9039_WriteReg(uint8_t reg, uint8_t val) { return Record(reg, val); }

DrvEs9039_Status_t DrvEs9039_WriteRegBlock(uint8_t startReg, const uint8_t *data, size_t len)
{
    if ((data == NULL) || (len == 0u))
    {
        return DRVES9039_ERR_PARAM;
    }
    return Record(startReg, data[0]);
}

DrvEs9039_Status_t DrvEs9039_SetChannelMute(bool mute)
{
    s_channelMuted = mute;
    return Record(DRV_ES9039_REG_DAC_MUTE, mute ? 1u : 0u);
}

DrvEs9039_Status_t DrvEs9039_SetAutomute(bool enable)
{
    return Record(DRV_ES9039_REG_AUTOMUTE, enable ? 1u : 0u);
}

DrvEs9039_Status_t DrvEs9039_SetFormat(uint8_t fmt) { return Record(DRV_ES9039_REG_INPUT_SEL, fmt); }

DrvEs9039_Status_t DrvEs9039_SetReceiver(uint8_t recv)
{
    s_lastReceiver = recv;
    return Record(DRV_ES9039_REG_RECEIVER, recv);
}

DrvEs9039_Status_t DrvEs9039_SetSpdifSel(uint8_t sel) { return Record(DRV_ES9039_REG_SPDIF_SEL, sel); }

DrvEs9039_Status_t DrvEs9039_SetPcmFilter(uint8_t filterIdx)
{
    if ((filterIdx < DRV_ES9039_PCM_FILTER_MIN) || (filterIdx > DRV_ES9039_PCM_FILTER_MAX))
    {
        return DRVES9039_ERR_PARAM;
    }
    s_lastPcmFilter = filterIdx;
    return Record(DRV_ES9039_REG_FILTER, filterIdx);
}

DrvEs9039_Status_t DrvEs9039_SetPower(bool on) { return Record(DRV_ES9039_REG_SYSTEM, on ? 1u : 0u); }
DrvEs9039_Status_t DrvEs9039_MasterSlaveKick(void) { return Record(DRV_ES9039_REG_INPUT_SEL, 0x50u); }

DrvEs9039_Status_t DrvEs9039_SetBckInvert(bool invert)
{
    return Record(DRV_ES9039_REG_SERIAL_MAST, invert ? 1u : 0u);
}

DrvEs9039_Status_t DrvEs9039_RunInitSequence(uint8_t pcmFilterIdx, DrvEs9039_SettleFn_t settle)
{
    if ((pcmFilterIdx < DRV_ES9039_PCM_FILTER_MIN) || (pcmFilterIdx > DRV_ES9039_PCM_FILTER_MAX))
    {
        return DRVES9039_ERR_PARAM;
    }
    /* Som driveren: to ventetider efter volume-rate (TIM-75). */
    if (settle != NULL)
    {
        settle(DRV_ES9039_T_VOLRATE_SETTLE_MS);
        settle(DRV_ES9039_T_VOLRATE_SETTLE_MS);
    }
    s_lastPcmFilter = pcmFilterIdx;
    return Record(MOCKDAC_REG_INIT, pcmFilterIdx);
}
