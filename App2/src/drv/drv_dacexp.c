/*
 * drv_dacexp.c — DAC-modulets I/O-expander (se drv_dacexp.h).
 *
 * Init-værdierne er D333's `drv/drv_u26.c` (@ fe1787d) 1:1, med AI-bitten på multi-byte-adgange
 * (§9.62). Output-byten har en shadow, fordi mux, async og DSD-lavpas deler register 0x06.
 */
#include "drv_dacexp.h"
#include "drv_i2c2.h"
#include <stddef.h>

#define DRV_DACEXP_I2C_TIMEOUT_MS   5u

#define DRV_DACEXP_REG_INPUT        0x00u   /* input-port 0 og 1 */
#define DRV_DACEXP_REG_OUTPUT       0x06u   /* output-port 2 */
#define DRV_DACEXP_REG_CONFIG       0x0Eu   /* konfiguration port 2: 0 = udgang */
#define DRV_DACEXP_REG_INT_MASK     0x54u   /* interrupt-maske port 0 og 1 */

/* Init-værdier (1.0 dacU26InitIoExp og D333 drv_u26, CONVENTIONS §5). */
#define DRV_DACEXP_OUT_ALL_OFF      0x00u   /* mux USB, sync, DSD-lavpas fra */
#define DRV_DACEXP_CFG_ALL_OUTPUTS  0x00u   /* port 2: alle ben er udgange */
#define DRV_DACEXP_INT_MASK_PORT0   0xF0u   /* interrupt fra bit 0–3 (USB-Fs) */
#define DRV_DACEXP_INT_MASK_PORT1   0x86u   /* interrupt fra bit 8, 11–14 (lock, USB, DSD, mute) */

static uint8_t s_outByte;   /* shadow af register 0x06 */

static DrvDacexp_Status_t MapI2c(DrvI2C2_Status_t s)
{
    if (s == DRVI2C2_OK)
    {
        return DRVDACEXP_OK;
    }
    return DrvI2C2_IsTransient(s) ? DRVDACEXP_ERR_I2C_TRANSIENT : DRVDACEXP_ERR_I2C_PERMANENT;
}

static DrvDacexp_Status_t Write(const uint8_t *buf, size_t len)
{
    return MapI2c(DrvI2C2_Write(DRV_DACEXP_ADDR, buf, len, DRV_DACEXP_I2C_TIMEOUT_MS));
}

static DrvDacexp_Status_t WriteOutput(void)
{
    const uint8_t buf[2] = { DRV_DACEXP_REG_OUTPUT, s_outByte };
    return Write(buf, sizeof buf);
}

DrvDacexp_Status_t DrvDacexp_Init(void)
{
    const uint8_t cfgOut[2]  = { DRV_DACEXP_REG_OUTPUT, DRV_DACEXP_OUT_ALL_OFF };
    const uint8_t cfgDir[2]  = { DRV_DACEXP_REG_CONFIG, DRV_DACEXP_CFG_ALL_OUTPUTS };
    const uint8_t intMask[3] = { (uint8_t)(DRV_DACEXP_REG_INT_MASK | DRV_DACEXP_CMD_AI),
                                 DRV_DACEXP_INT_MASK_PORT0, DRV_DACEXP_INT_MASK_PORT1 };
    DrvDacexp_Status_t st;

    s_outByte = DRV_DACEXP_OUT_ALL_OFF;
    if ((st = Write(cfgOut, sizeof cfgOut)) != DRVDACEXP_OK)
    {
        return st;
    }
    if ((st = Write(cfgDir, sizeof cfgDir)) != DRVDACEXP_OK)
    {
        return st;
    }
    return Write(intMask, sizeof intMask);
}

DrvDacexp_Status_t DrvDacexp_ReadStatus(uint16_t *status)
{
    if (status == NULL)
    {
        return DRVDACEXP_ERR_PARAM;
    }
    const uint8_t cmd = (uint8_t)(DRV_DACEXP_REG_INPUT | DRV_DACEXP_CMD_AI);
    uint8_t rx[2] = { 0u, 0u };
    const DrvI2C2_Status_t s = DrvI2C2_WriteRead(DRV_DACEXP_ADDR, &cmd, 1u, rx, sizeof rx,
                                                 DRV_DACEXP_I2C_TIMEOUT_MS);
    if (s != DRVI2C2_OK)
    {
        return MapI2c(s);
    }
    *status = (uint16_t)(((uint16_t)rx[1] << 8) | rx[0]);
    return DRVDACEXP_OK;
}

static DrvDacexp_Status_t SetOutBit(uint8_t bit, bool on)
{
    s_outByte = on ? (uint8_t)(s_outByte | bit) : (uint8_t)(s_outByte & (uint8_t)~bit);
    return WriteOutput();
}

DrvDacexp_Status_t DrvDacexp_SetI2sMux(bool usb)
{
    return SetOutBit(DRV_DACEXP_OUT_I2S_DIR_BIT, !usb);
}

DrvDacexp_Status_t DrvDacexp_SetAsyncMode(bool async)
{
    return SetOutBit(DRV_DACEXP_OUT_ASYNC_BIT, async);
}

DrvDacexp_Status_t DrvDacexp_SetDsdLpFilter(bool on)
{
    return SetOutBit(DRV_DACEXP_OUT_DSD_LP_BIT, on);
}
