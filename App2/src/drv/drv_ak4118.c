/*
 * drv_ak4118.c — DIR'en på DAC-modulet (se drv_ak4118.h).
 *
 * Registerværdierne er D333's `drv/drv_ak4118.c` (@ fe1787d) og 1.0's dirReset 1:1.
 */
#include "drv_ak4118.h"
#include "drv_i2c2.h"
#include <stddef.h>

#define DRV_AK4118_I2C_TIMEOUT_MS   5u

#define DRV_AK4118_REG_CLK_POWER    0x00u   /* reset og power-down */
#define DRV_AK4118_REG_FORMAT       0x01u
#define DRV_AK4118_REG_IO_CONTROL1  0x03u   /* RX-valg i bit 0–2 */
#define DRV_AK4118_REG_RX_STATUS1   0x07u   /* Fs i bit 4–7 */

#define DRV_AK4118_FORMAT_VALUE     0x5Au   /* 1.0 dirReg1Setting */
#define DRV_AK4118_IO1_BASE         0x48u   /* 1.0 dirReg3Setting */
#define DRV_AK4118_RESET_ASSERT     0x00u   /* 1.0 dirReset: først 0x00 */
#define DRV_AK4118_RESET_RELEASE    0x03u   /* derefter 0x03 */

static DrvAk4118_Status_t MapI2c(DrvI2C2_Status_t s)
{
    if (s == DRVI2C2_OK)
    {
        return DRVAK4118_OK;
    }
    return DrvI2C2_IsTransient(s) ? DRVAK4118_ERR_I2C_TRANSIENT : DRVAK4118_ERR_I2C_PERMANENT;
}

static DrvAk4118_Status_t WriteReg(uint8_t reg, uint8_t val)
{
    const uint8_t buf[2] = { reg, val };
    return MapI2c(DrvI2C2_Write(DRV_AK4118_ADDR, buf, sizeof buf, DRV_AK4118_I2C_TIMEOUT_MS));
}

DrvAk4118_Status_t DrvAk4118_Init(void)
{
    return WriteReg(DRV_AK4118_REG_FORMAT, DRV_AK4118_FORMAT_VALUE);
}

DrvAk4118_Status_t DrvAk4118_Reset(void)
{
    const DrvAk4118_Status_t st = WriteReg(DRV_AK4118_REG_CLK_POWER, DRV_AK4118_RESET_ASSERT);
    if (st != DRVAK4118_OK)
    {
        return st;
    }
    return WriteReg(DRV_AK4118_REG_CLK_POWER, DRV_AK4118_RESET_RELEASE);
}

DrvAk4118_Status_t DrvAk4118_SetRxInput(uint8_t rxIdx)
{
    if (rxIdx > DRV_AK4118_RX_MAX)
    {
        return DRVAK4118_ERR_PARAM;
    }
    return WriteReg(DRV_AK4118_REG_IO_CONTROL1, (uint8_t)(DRV_AK4118_IO1_BASE | rxIdx));
}

DrvAk4118_Status_t DrvAk4118_GetFs(uint8_t *fsCode)
{
    if (fsCode == NULL)
    {
        return DRVAK4118_ERR_PARAM;
    }
    const uint8_t reg = DRV_AK4118_REG_RX_STATUS1;
    uint8_t raw = 0u;
    const DrvI2C2_Status_t s = DrvI2C2_WriteRead(DRV_AK4118_ADDR, &reg, 1u, &raw, 1u,
                                                 DRV_AK4118_I2C_TIMEOUT_MS);
    if (s != DRVI2C2_OK)
    {
        return MapI2c(s);
    }
    *fsCode = (uint8_t)((raw >> 4) & 0x0Fu);
    return DRVAK4118_OK;
}
