/*
 * drv_i2c2.h — I2C2, kontrolbussen, Hardware Layer (PRD §3.1, NFR-003, NFR-012).
 *
 * I2C2 betjener DAC-modulet (ES9039 på 0x48, AK4118 på 0x10, DAC-modulets expander på 0x20),
 * mainboardets expander U26 på 0x23 og EEPROM'en. Main-loopet er eneste kontekst (NFR-003).
 *
 * SEAM (#15): Headeren er den del af D333's `drv/drv_i2c2.h` (@ fe1787d), som DAC-driverne bruger:
 * statuskoderne, klassifikationen transient/permanent og de to transfer-funktioner. Target-
 * implementationen (blokerende med timeout, bus-recovery og tællerne til E11/E12) hører til #19 og
 * #20. På host linkes tests/mocks/mock_drv_i2c2.c. Headeren må ikke inkludere Harmony.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum
{
    DRVI2C2_OK = 0,
    DRVI2C2_ERR_PARAM,     /* NULL-buffer eller længde 0 */
    DRVI2C2_ERR_BUSY,      /* bussen er optaget, transfer ikke startet */
    DRVI2C2_ERR_TIMEOUT,   /* transfer ikke færdig inden timeout (NFR-012) */
    DRVI2C2_ERR_NACK,      /* slaven svarede ikke */
    DRVI2C2_ERR_BUS,       /* buskollision */
} DrvI2C2_Status_t;

/* Transient (kan forsvinde ved et nyt forsøg): BUSY, TIMEOUT og BUS. Permanent: PARAM og NACK.
   Header-only, så target og host klassificerer ens (D333 #198). */
static inline bool DrvI2C2_IsTransient(DrvI2C2_Status_t s)
{
    return (s == DRVI2C2_ERR_BUSY) || (s == DRVI2C2_ERR_TIMEOUT) || (s == DRVI2C2_ERR_BUS);
}

/* Skriv len bytes til 7-bit-adressen. Blokerer til transferen er færdig eller timeoutMs er gået. */
DrvI2C2_Status_t DrvI2C2_Write(uint16_t address, const uint8_t *data, size_t len,
                               uint32_t timeoutMs);

/* Skriv txLen bytes og læs rxLen bytes med repeated start (register ud, data ind). */
DrvI2C2_Status_t DrvI2C2_WriteRead(uint16_t address, const uint8_t *txData, size_t txLen,
                                   uint8_t *rxData, size_t rxLen, uint32_t timeoutMs);
