/*
 * drv_volctl.c — volumen-expanderne U16 og U20 på I2C3 (se drv_volctl.h).
 *
 * Fri for Harmony: al busadgang går gennem drv_i2c3, så filen bygges både til target og i
 * host-testen test_drv_volctl (mod mock_drv_i2c3). Registrene og adresserne er Helios 1.0's
 * (Level_Control.c:10-11, :125), og init-rækkefølgen er [D333] #211.
 *
 * En fejlet skrivning prøves igen her (DRV_VOLCTL_WRITE_ATTEMPTS), så en enkelt fejl ikke afbryder
 * sekvensen og kører relæerne til indeks 0 (CONVENTIONS §6). Det gælder også NACK, modsat [D333]'s
 * drv_volctl (#190). Først når forsøgene er brugt, får svc_volume en fejl, og den tæller i
 * budgettet pr. expander (#14.2).
 */
#include "drv_volctl.h"
#include "drv_i2c3.h"

#include <stdbool.h>
#include <stddef.h>

/* En skrivning på 5 bytes tager ca. 0,1 ms: PLIB'en sætter I2C3BRG = 87, ca. 400 kHz ved 75 MHz
   PBCLK (PBCLK er ikke målt). Samme loft som [D333]. */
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
    const uint8_t    frame[DRV_VOLCTL_FRAME_LEN] = { reg, b1, b2, b3 };
    DrvI2C3_Status_t s = DRVI2C3_ERR_BUSY;

    /* Et nyt forsøg er sikkert, fordi skrivningen er absolut: de samme fire bytes sendes igen fra
       registeradressen, så en delvist modtaget transfer rettes op (D333 #189). Også NACK prøves
       igen: ét NACK kan være et glitch og kan ikke skelnes fra en fraværende chip (§6, 0.47), og
       det koster kun ca. 0,1 ms. Kun et ugyldigt argument opgives straks. Efter en timeout har
       drv_i2c3 nulstillet I2C-modulet. Det er ikke et bus-clear: holder en expander SDA lav,
       fejler alle forsøg. */
    for (uint8_t attempt = 0u; attempt < DRV_VOLCTL_WRITE_ATTEMPTS; attempt++)
    {
        s = DrvI2C3_Write(address, frame, sizeof frame, DRV_VOLCTL_I2C_TIMEOUT_MS);
        if ((s == DRVI2C3_OK) || (s == DRVI2C3_ERR_PARAM))
        {
            break;
        }
    }
    return (s == DRVI2C3_OK) ? DRVVOLCTL_OK : DRVVOLCTL_ERR_I2C;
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
