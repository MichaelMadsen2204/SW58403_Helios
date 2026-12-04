/*
 * drv_volctl.c — volumen-expanderne U16 og U20 på I2C3 (se drv_volctl.h).
 *
 * Fri for Harmony: al busadgang går gennem drv_i2c3, så filen bygges både til target og i
 * host-testen test_drv_volctl (mod mock_drv_i2c3). Registrene og adresserne er Helios 1.0's
 * (Level_Control.c:10-11, :125), og init-rækkefølgen er [D333] #211.
 *
 * Driveren prøver ikke igen ved en fejl, modsat [D333]'s drv_volctl. I Helios ligger budgettet
 * pr. expander i svc_volume (#14.2), som selv gentager skrivningen og afgør, hvornår en kanal er
 * død. Et ekstra forsøg her ville forlænge den tid, begge relæsæt står sluttet under
 * make-before-break.
 */
#include "drv_volctl.h"
#include "drv_i2c3.h"

#include <stdbool.h>
#include <stddef.h>

/* En skrivning på 5 bytes ved 100 kHz tager ca. 0,5 ms. Samme loft som [D333]. */
#define DRV_VOLCTL_I2C_TIMEOUT_MS   5u

/* Register og tre databytes. */
#define DRV_VOLCTL_FRAME_LEN        4u

/* false = ugyldig kanal. */
static bool DrvVolctl_Address(DrvVolctl_Channel_t ch, uint16_t *address)
{
    if (ch == DRVVOLCTL_CH_LEFT)
    {
        *address = DRV_VOLCTL_ADDR_LEFT;
        return true;
    }
    if (ch == DRVVOLCTL_CH_RIGHT)
    {
        *address = DRV_VOLCTL_ADDR_RIGHT;
        return true;
    }
    return false;
}

static DrvVolctl_Status_t DrvVolctl_WriteReg(uint16_t address, uint8_t reg, uint8_t b1, uint8_t b2,
                                             uint8_t b3)
{
    const uint8_t frame[DRV_VOLCTL_FRAME_LEN] = { reg, b1, b2, b3 };

    /* Fejlklassen (transient eller permanent) bruges ikke: svc_volume tæller kun, om en
       skrivning lykkedes, og udfaldet på relæerne er ukendt i begge tilfælde. */
    if (DrvI2C3_Write(address, frame, sizeof frame, DRV_VOLCTL_I2C_TIMEOUT_MS) != DRVI2C3_OK)
    {
        return DRVVOLCTL_ERR_I2C;
    }
    return DRVVOLCTL_OK;
}

DrvVolctl_Status_t DrvVolctl_Init(DrvVolctl_Channel_t ch, uint8_t b1, uint8_t b2, uint8_t b3)
{
    uint16_t address;

    if (!DrvVolctl_Address(ch, &address))
    {
        return DRVVOLCTL_ERR_PARAM;
    }

    /* D333 #211: kendt udgangstilstand først, mens benene stadig er høj-Z. */
    DrvVolctl_Status_t s = DrvVolctl_WriteReg(address, DRV_VOLCTL_REG_OUTPUT, b1, b2, b3);
    if (s != DRVVOLCTL_OK)
    {
        /* Udgangstilstanden er ukendt. Benene bliver i høj-Z frem for at drive den ud. */
        return s;
    }
    return DrvVolctl_WriteReg(address, DRV_VOLCTL_REG_CONFIG, 0x00u, 0x00u, 0x00u);
}

DrvVolctl_Status_t DrvVolctl_WriteRaw(DrvVolctl_Channel_t ch, uint8_t b1, uint8_t b2, uint8_t b3)
{
    uint16_t address;

    if (!DrvVolctl_Address(ch, &address))
    {
        return DRVVOLCTL_ERR_PARAM;
    }
    return DrvVolctl_WriteReg(address, DRV_VOLCTL_REG_OUTPUT, b1, b2, b3);
}
