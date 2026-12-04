/*
 * drv_eeprom.c — 24LC04B EEPROM-driveren (I²C2) på target (se drv_eeprom.h).
 *
 * Porteret fra [D333] `SW_U3_REBUILD/firmware/src/drv/drv_eeprom.c` @ fe1787d. Afvigelse: læsevejen
 * prøver hver chunk igen (DRV_EEPROM_READ_ATTEMPTS), for i Helios læses indstillingerne én gang ved
 * boot. Layoutet står i headeren og er Helios 1.0's. Driveren kender kun drv_i2c2's blokerende API, ikke Harmony.
 * ACK-pollen (den interne skrivecyklus) er et bundet genforsøg af en tom word-adresse-skrivning.
 *
 * Loft (CONVENTIONS §4): én I²C-transaktion koster højst ca. 49 ms (RecoverIfBusy ca. 12 ms +
 * DRV_EEPROM_I2C_TIMEOUT_MS + BusClear ca. 12 ms). Én side er skrivning + ACK-poll, hvor kun NACK
 * fortsætter, dvs. højst ca. 138 ms. DrvEeprom_Write har ét fælles budget på
 * DRV_EEPROM_WRITE_RETRIES − 1 ekstra forsøg for hele kaldet: loft (sider + 2) × 138 ms.
 * DrvEeprom_Read: højst DRV_EEPROM_READ_ATTEMPTS transaktioner pr. chunk, dvs. ca. 147 ms pr. chunk,
 * når bussen hænger. En EEPROM, der blot NACK'er, svarer straks, så dér er loftet få ms.
 */
#include "drv_eeprom.h"
#include "drv_i2c2.h"

#include <stdbool.h>
#include <string.h>

#define DRV_EEPROM_I2C_TIMEOUT_MS    25u
#define DRV_EEPROM_WRITE_RETRIES     3u    /* forsøg på én side; ekstra forsøg (−1) er ét budget pr. Write-kald */
#define DRV_EEPROM_ACK_POLL_RETRIES  400u  /* dækker skrivecyklussen (ca. 5 ms, højst 15 ms) */

static bool s_ready = false;

static uint8_t DrvEeprom_DevForAddr(uint16_t addr)
{
    return (uint8_t)(DRV_EEPROM_BASE_ADDR7 + ((addr >> 8) & 0x01u));
}

static DrvEeprom_Status_t DrvEeprom_MapI2c(DrvI2C2_Status_t s)
{
    switch (s)
    {
        case DRVI2C2_OK:          return DRVEEPROM_OK;
        case DRVI2C2_ERR_TIMEOUT: return DRVEEPROM_ERR_TIMEOUT;
        case DRVI2C2_ERR_NACK:    return DRVEEPROM_ERR_NACK;
        default:                  return DRVEEPROM_ERR_NACK;
    }
}

/* Største chunk fra addr, der hverken krydser en side- eller en blokgrænse. */
static size_t DrvEeprom_ChunkLen(uint16_t addr, size_t len)
{
    uint16_t pageOff   = (uint16_t)(addr & (DRV_EEPROM_PAGE_SIZE - 1u));
    size_t   pageSpace = (size_t)(DRV_EEPROM_PAGE_SIZE - pageOff);
    size_t   blkSpace  = (size_t)(DRV_EEPROM_BLOCK_SIZE - (addr & 0xFFu));
    size_t   chunk     = pageSpace;
    if (chunk > blkSpace) { chunk = blkSpace; }
    if (chunk > len)      { chunk = len; }
    return chunk;
}

/* Skriv én chunk inden for en side og en blok, og ACK-poll bagefter. */
static DrvEeprom_Status_t DrvEeprom_WritePage(uint16_t addr, const uint8_t *src, size_t len)
{
    uint8_t dev = DrvEeprom_DevForAddr(addr);
    uint8_t buf[1u + DRV_EEPROM_PAGE_SIZE];

    buf[0] = (uint8_t)(addr & 0xFFu);
    memcpy(&buf[1], src, len);

    DrvI2C2_Status_t s = DrvI2C2_Write(dev, buf, (size_t)(1u + len), DRV_EEPROM_I2C_TIMEOUT_MS);
    if (s != DRVI2C2_OK)
    {
        return DrvEeprom_MapI2c(s);
    }

    /* ACK-poll: skriv samme word-adresse igen, til EEPROM'en kvitterer. Kun NACK betyder, at
       skrivecyklussen stadig kører (ca. 0,1 ms pr. forsøg). TIMEOUT, BUSY og BUS er en holdt bus,
       hvor hvert forsøg koster timeout + BusClear, så pollen afbryder ved første (D333 #360). */
    for (uint16_t i = 0u; i < DRV_EEPROM_ACK_POLL_RETRIES; ++i)
    {
        uint8_t wordAddr = buf[0];
        s = DrvI2C2_Write(dev, &wordAddr, 1u, DRV_EEPROM_I2C_TIMEOUT_MS);
        if (s == DRVI2C2_OK)
        {
            return DRVEEPROM_OK;
        }
        if (s != DRVI2C2_ERR_NACK)
        {
            return DrvEeprom_MapI2c(s);
        }
    }
    return DRVEEPROM_ERR_TIMEOUT;
}

DrvEeprom_Status_t DrvEeprom_Init(void)
{
    s_ready = true;
    return DRVEEPROM_OK;
}

DrvEeprom_Status_t DrvEeprom_Read(uint16_t addr, void *dst, size_t len)
{
    if ((dst == NULL) || (len == 0u))
    {
        return DRVEEPROM_ERR_PARAM;
    }

    uint8_t *out = (uint8_t *)dst;
    while (len > 0u)
    {
        uint8_t  dev      = DrvEeprom_DevForAddr(addr);
        uint16_t toBound  = (uint16_t)(DRV_EEPROM_BLOCK_SIZE - (addr & 0xFFu));
        size_t   chunk    = (len < toBound) ? len : (size_t)toBound;
        uint8_t  wordAddr = (uint8_t)(addr & 0xFFu);

        /* Læsningen er absolut (word-adressen sendes hver gang), så et nyt forsøg er sikkert.
           Også NACK prøves igen: EEPROM'en NACK'er under sin interne skrivecyklus. */
        DrvI2C2_Status_t s = DRVI2C2_ERR_BUSY;
        for (uint8_t attempt = 0u; attempt < DRV_EEPROM_READ_ATTEMPTS; attempt++)
        {
            s = DrvI2C2_WriteRead(dev, &wordAddr, 1u, out, chunk, DRV_EEPROM_I2C_TIMEOUT_MS);
            if ((s == DRVI2C2_OK) || (s == DRVI2C2_ERR_PARAM))
            {
                break;
            }
        }
        if (s != DRVI2C2_OK)
        {
            return DrvEeprom_MapI2c(s);
        }

        addr += (uint16_t)chunk;
        out  += chunk;
        len  -= chunk;
    }
    return DRVEEPROM_OK;
}

DrvEeprom_Status_t DrvEeprom_Write(uint16_t addr, const void *src, size_t len)
{
    if ((src == NULL) || (len == 0u))
    {
        return DRVEEPROM_ERR_PARAM;
    }
    if (!s_ready)
    {
        return DRVEEPROM_ERR_NOT_READY;
    }

    /* Ekstra forsøg deles af hele kaldet, ikke pr. side, så en fler-side-skrivning ($E, 32 sider)
       holder sig under DMT-perioden (CONVENTIONS §4). */
    uint8_t retriesLeft = (uint8_t)(DRV_EEPROM_WRITE_RETRIES - 1u);

    const uint8_t *p = (const uint8_t *)src;
    while (len > 0u)
    {
        size_t chunk = DrvEeprom_ChunkLen(addr, len);

        DrvEeprom_Status_t st = DrvEeprom_WritePage(addr, p, chunk);
        while (((st == DRVEEPROM_ERR_NACK) || (st == DRVEEPROM_ERR_TIMEOUT)) && (retriesLeft > 0u))
        {
            --retriesLeft;
            st = DrvEeprom_WritePage(addr, p, chunk);
        }
        if (st != DRVEEPROM_OK)
        {
            return st;
        }

        addr += (uint16_t)chunk;
        p    += chunk;
        len  -= chunk;
    }
    return DRVEEPROM_OK;
}

DrvEeprom_Status_t DrvEeprom_Update(uint16_t addr, const void *src, size_t len)
{
    if ((src == NULL) || (len == 0u))
    {
        return DRVEEPROM_ERR_PARAM;
    }
    if (!s_ready)
    {
        return DRVEEPROM_ERR_NOT_READY;
    }

    const uint8_t *p = (const uint8_t *)src;
    uint8_t cmp[DRV_EEPROM_PAGE_SIZE];

    while (len > 0u)
    {
        size_t chunk = DrvEeprom_ChunkLen(addr, len);

        DrvEeprom_Status_t st = DrvEeprom_Read(addr, cmp, chunk);
        if (st != DRVEEPROM_OK)
        {
            return st;
        }

        if (memcmp(cmp, p, chunk) != 0)
        {
            st = DrvEeprom_WritePage(addr, p, chunk);
            if (st != DRVEEPROM_OK)
            {
                return st;
            }
        }

        addr += (uint16_t)chunk;
        p    += chunk;
        len  -= chunk;
    }
    return DRVEEPROM_OK;
}
