/*
 * drv_es9039.c — DAC-chippen på DAC-modulet (se drv_es9039.h).
 *
 * Registerværdierne er D333's `drv/drv_es9039.c` (@ fe1787d) 1:1.
 */
#include "drv_es9039.h"
#include "drv_i2c2.h"
#include <string.h>

#define DRV_ES9039_I2C_TIMEOUT_MS    10u
#define DRV_ES9039_MAX_BLOCK         16u

/* Init-registre (kun RunInitSequence). */
#define DRV_ES9039_REG_SYS_MODE      1u
#define DRV_ES9039_REG_GPIO12_CFG    37u
#define DRV_ES9039_REG_GPIO_INPUT    42u
#define DRV_ES9039_REG_TDM_BASE      64u
#define DRV_ES9039_REG_VOL_UP_RATE   82u
#define DRV_ES9039_REG_VOL_DN_RATE   83u
#define DRV_ES9039_REG_AUTOMUTE_TIME 125u

#define DRV_ES9039_SPDIF_SEL_IIR_BW  0x04u   /* register 89, bit 0–2: IIR-båndbredde (default) */
#define DRV_ES9039_SPDIF_SEL_SHIFT   4u      /* register 89, bit 4–7: S/PDIF-kilde */
#define DRV_ES9039_SPDIF_SEL_MASK   0x0Fu

/* Registerværdier (D333 DAC_MODUL_HANDOFF §2, CONVENTIONS §5). */
#define DRVES9039_REG86_MUTE_ALL     0xFFu   /* alle otte kanaler mutet */
#define DRVES9039_REG86_UNMUTE       0x00u
#define DRVES9039_REG123_AUTOMUTE_ON 0xFFu   /* automute på alle kanaler */
#define DRVES9039_REG123_AUTOMUTE_OFF 0x00u
#define DRVES9039_REG0_DAC_ON        0x02u   /* datapath til */
#define DRVES9039_REG0_DAC_OFF       0x00u
#define DRVES9039_REG57_KICK_MASTER  0x50u   /* master/slave-kick: først 0x50 */
#define DRVES9039_REG57_KICK_SLAVE   0x40u   /* derefter 0x40 */
#define DRVES9039_REG58_BCK_INVERT   0x41u
#define DRVES9039_REG58_BCK_NORMAL   0x01u
#define DRVES9039_REG42_GPIO_INPUTS  0x38u   /* GPIO4–6 som indgange */
#define DRVES9039_REG1_SYS_MODE      0xBFu   /* alle formater dekodes */
#define DRVES9039_REG37_GPIO12_CFG   0x7Du   /* GPIO1 = shutdown, GPIO2 = lock */
#define DRVES9039_REG82_VOL_UP_RATE  0x01u
#define DRVES9039_REG83_VOL_DN_RATE  0x01u   /* 1.0 `Dac_Control.c:212`, ikke D333's 0xFF: rampen kan høres (svar på #15) */
#define DRVES9039_REG125_AUTOMUTE_TIME 0x00u

/* PCM-filter 1–7 → register 88. 0xBB springes over (1.0 `Dac_Control.c:339-382`). */
static const uint8_t k_pcmFilter[DRV_ES9039_PCM_FILTER_MAX] =
{
    0xB8u, 0xB9u, 0xBAu, 0xBCu, 0xBDu, 0xBEu, 0xBFu
};

static DrvEs9039_Status_t MapI2c(DrvI2C2_Status_t s)
{
    if (s == DRVI2C2_OK)
    {
        return DRVES9039_OK;
    }
    return DrvI2C2_IsTransient(s) ? DRVES9039_ERR_I2C_TRANSIENT : DRVES9039_ERR_I2C_PERMANENT;
}

DrvEs9039_Status_t DrvEs9039_WriteReg(uint8_t reg, uint8_t val)
{
    const uint8_t buf[2] = { reg, val };
    return MapI2c(DrvI2C2_Write(DRV_ES9039_ADDR, buf, sizeof buf, DRV_ES9039_I2C_TIMEOUT_MS));
}

DrvEs9039_Status_t DrvEs9039_WriteRegBlock(uint8_t startReg, const uint8_t *data, size_t len)
{
    if ((data == NULL) || (len == 0u) || (len > DRV_ES9039_MAX_BLOCK))
    {
        return DRVES9039_ERR_PARAM;
    }
    uint8_t buf[1u + DRV_ES9039_MAX_BLOCK];
    buf[0] = startReg;
    memcpy(&buf[1], data, len);
    return MapI2c(DrvI2C2_Write(DRV_ES9039_ADDR, buf, 1u + len, DRV_ES9039_I2C_TIMEOUT_MS));
}

DrvEs9039_Status_t DrvEs9039_SetChannelMute(bool mute)
{
    return DrvEs9039_WriteReg(DRV_ES9039_REG_DAC_MUTE, mute ? DRVES9039_REG86_MUTE_ALL : DRVES9039_REG86_UNMUTE);
}

DrvEs9039_Status_t DrvEs9039_SetAutomute(bool enable)
{
    return DrvEs9039_WriteReg(DRV_ES9039_REG_AUTOMUTE, enable ? DRVES9039_REG123_AUTOMUTE_ON : DRVES9039_REG123_AUTOMUTE_OFF);
}

DrvEs9039_Status_t DrvEs9039_SetFormat(uint8_t fmt)
{
    return DrvEs9039_WriteReg(DRV_ES9039_REG_INPUT_SEL, fmt);
}

DrvEs9039_Status_t DrvEs9039_SetReceiver(uint8_t recv)
{
    return DrvEs9039_WriteReg(DRV_ES9039_REG_RECEIVER, recv);
}

DrvEs9039_Status_t DrvEs9039_SetSpdifSel(uint8_t sel)
{
    const uint8_t val = (uint8_t)(((sel & DRV_ES9039_SPDIF_SEL_MASK) << DRV_ES9039_SPDIF_SEL_SHIFT)
                                  | DRV_ES9039_SPDIF_SEL_IIR_BW);
    return DrvEs9039_WriteReg(DRV_ES9039_REG_SPDIF_SEL, val);
}

DrvEs9039_Status_t DrvEs9039_SetPcmFilter(uint8_t filterIdx)
{
    if ((filterIdx < DRV_ES9039_PCM_FILTER_MIN) || (filterIdx > DRV_ES9039_PCM_FILTER_MAX))
    {
        return DRVES9039_ERR_PARAM;
    }
    return DrvEs9039_WriteReg(DRV_ES9039_REG_FILTER, k_pcmFilter[filterIdx - 1u]);
}

DrvEs9039_Status_t DrvEs9039_SetPower(bool on)
{
    return DrvEs9039_WriteReg(DRV_ES9039_REG_SYSTEM, on ? DRVES9039_REG0_DAC_ON : DRVES9039_REG0_DAC_OFF);
}

DrvEs9039_Status_t DrvEs9039_MasterSlaveKick(void)
{
    const DrvEs9039_Status_t st = DrvEs9039_WriteReg(DRV_ES9039_REG_INPUT_SEL, DRVES9039_REG57_KICK_MASTER);
    if (st != DRVES9039_OK)
    {
        return st;
    }
    return DrvEs9039_WriteReg(DRV_ES9039_REG_INPUT_SEL, DRVES9039_REG57_KICK_SLAVE);
}

DrvEs9039_Status_t DrvEs9039_SetBckInvert(bool invert)
{
    return DrvEs9039_WriteReg(DRV_ES9039_REG_SERIAL_MAST, invert ? DRVES9039_REG58_BCK_INVERT : DRVES9039_REG58_BCK_NORMAL);
}

static void Settle(DrvEs9039_SettleFn_t settle, uint32_t ms)
{
    if (settle != NULL)
    {
        settle(ms);
    }
}

DrvEs9039_Status_t DrvEs9039_RunInitSequence(uint8_t pcmFilterIdx, DrvEs9039_SettleFn_t settle)
{
    static const uint8_t k_tdm[8] = { 0x00u, 0x01u, 0x20u, 0x21u, 0x40u, 0x41u, 0x60u, 0x61u };
    DrvEs9039_Status_t st;

    if ((pcmFilterIdx < DRV_ES9039_PCM_FILTER_MIN) || (pcmFilterIdx > DRV_ES9039_PCM_FILTER_MAX))
    {
        return DRVES9039_ERR_PARAM;
    }
    if ((st = DrvEs9039_WriteReg(DRV_ES9039_REG_GPIO_INPUT, DRVES9039_REG42_GPIO_INPUTS)) != DRVES9039_OK) { return st; }
    if ((st = DrvEs9039_WriteReg(DRV_ES9039_REG_SYS_MODE, DRVES9039_REG1_SYS_MODE)) != DRVES9039_OK) { return st; }
    if ((st = DrvEs9039_WriteReg(DRV_ES9039_REG_GPIO12_CFG, DRVES9039_REG37_GPIO12_CFG)) != DRVES9039_OK) { return st; }
    if ((st = DrvEs9039_WriteRegBlock(DRV_ES9039_REG_TDM_BASE, k_tdm, sizeof k_tdm)) != DRVES9039_OK)
    {
        return st;
    }
    if ((st = DrvEs9039_WriteReg(DRV_ES9039_REG_VOL_UP_RATE, DRVES9039_REG82_VOL_UP_RATE)) != DRVES9039_OK) { return st; }
    Settle(settle, DRV_ES9039_T_VOLRATE_SETTLE_MS);
    if ((st = DrvEs9039_WriteReg(DRV_ES9039_REG_VOL_DN_RATE, DRVES9039_REG83_VOL_DN_RATE)) != DRVES9039_OK) { return st; }
    Settle(settle, DRV_ES9039_T_VOLRATE_SETTLE_MS);
    if ((st = DrvEs9039_SetPcmFilter(pcmFilterIdx)) != DRVES9039_OK) { return st; }
    if ((st = DrvEs9039_SetReceiver(DRV_ES9039_RECV_I2S)) != DRVES9039_OK) { return st; }
    if ((st = DrvEs9039_SetSpdifSel(0u)) != DRVES9039_OK) { return st; }
    if ((st = DrvEs9039_SetFormat(DRV_ES9039_FMT_I2S_PCM)) != DRVES9039_OK) { return st; }
    if ((st = DrvEs9039_SetAutomute(false)) != DRVES9039_OK) { return st; }
    if ((st = DrvEs9039_WriteReg(DRV_ES9039_REG_AUTOMUTE_TIME, DRVES9039_REG125_AUTOMUTE_TIME)) != DRVES9039_OK) { return st; }
    if ((st = DrvEs9039_SetPower(true)) != DRVES9039_OK) { return st; }
    if ((st = DrvEs9039_MasterSlaveKick()) != DRVES9039_OK) { return st; }
    /* BCK normal eksplicit (review af PR #43): ingen afhængighed af chippens reset-værdi. */
    return DrvEs9039_SetBckInvert(false);
}
