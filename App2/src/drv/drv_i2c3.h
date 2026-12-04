/*
 * drv_i2c3.h — I2C3, volumenbussen, Hardware Layer (PRD §3.1, §4.3, NFR-003, NFR-012).
 *
 * I2C3 betjener de to volumen-expandere: U16 på 0x22 (venstre) og U20 på 0x23 (højre). Bussen er
 * fysisk adskilt fra I2C2 og har sine egne fejltilstande. Main-loopet er eneste kontekst (NFR-003).
 *
 * Mekanismen er D333's drv_i2c3 (SW_U3_REBUILD @ fe1787d, D333 #190 og #201): en blokerende
 * wrapper om Harmonys interrupt-drevne I2C3-PLIB med timeout, bus-guard og recovery ved abort og
 * re-init. Helios-forskelle:
 *   - DrvI2C3_Init overtager PLIB'ens callback-slot. App2's MCC har en DRV_I2C-instans på I2C3,
 *     som registrerer sin egen handler (MCC-004, samme fælde som på I2C2). 1.0 gør det samme
 *     (On_Off_Control.c:555).
 *   - Recovery rydder hængende sekvensbits efter re-init (I2C-001, D333 #359). Det er bænkbevist
 *     på I2C2 i D333, men ikke på I2C3.
 *   - Der er intet 9-clock bus-clear som på I2C2. D333 har det heller ikke på I2C3.
 *
 * INVARIANT (D333 #276): transfer-funktionerne blokerer, til transferen er færdig eller afbrudt
 * og PLIB'en re-initialiseret. Mellem to kald i main-loopet er I²C3-motoren derfor idle, eller
 * kalderen har fået DRVI2C3_ERR_BUSY.
 *
 * Headeren må ikke inkludere Harmony. drv_i2c3.c bygges kun til target. På host linkes
 * tests/mocks/mock_drv_i2c3.c.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum
{
    DRVI2C3_OK = 0,
    DRVI2C3_ERR_PARAM,     /* NULL-buffer eller længde 0 */
    DRVI2C3_ERR_BUSY,      /* bussen er optaget, transfer ikke startet */
    DRVI2C3_ERR_TIMEOUT,   /* transfer ikke færdig inden timeout (NFR-012) */
    DRVI2C3_ERR_NACK,      /* slaven svarede ikke */
    DRVI2C3_ERR_BUS,       /* buskollision */
} DrvI2C3_Status_t;

/* Transient (kan forsvinde ved et nyt forsøg): BUSY, TIMEOUT og BUS. Permanent: PARAM og NACK.
   Header-only, så target og host klassificerer ens (D333 #190). */
static inline bool DrvI2C3_IsTransient(DrvI2C3_Status_t s)
{
    return (s == DRVI2C3_ERR_BUSY) || (s == DRVI2C3_ERR_TIMEOUT) || (s == DRVI2C3_ERR_BUS);
}

/* Overtag PLIB'ens callback-slot (MCC-004). Kaldes i APP_Initialize før første transfer. */
void DrvI2C3_Init(void);

/* Skriv len bytes til 7-bit-adressen. Blokerer til transferen er færdig eller timeoutMs er gået. */
DrvI2C3_Status_t DrvI2C3_Write(uint16_t address, const uint8_t *data, size_t len,
                               uint32_t timeoutMs);

/* Læs len bytes fra 7-bit-adressen. Som DrvI2C3_Write med hensyn til timeout. */
DrvI2C3_Status_t DrvI2C3_Read(uint16_t address, uint8_t *data, size_t len, uint32_t timeoutMs);

/* Skriv txLen bytes og læs rxLen bytes med repeated start (register ud, data ind). */
DrvI2C3_Status_t DrvI2C3_WriteRead(uint16_t address, const uint8_t *txData, size_t txLen,
                                   uint8_t *rxData, size_t rxLen, uint32_t timeoutMs);

/*
 * Bus-guard (D333 #201, PRD §9.12): kaldes med busy = true lige før al I²C3-hardwareaktivitet
 * (transfer eller recovery) og med busy = false lige efter. Kaldene er balancerede og kan nestes,
 * så hooken skal tælle dybde. app_ir binder den til DrvIrRc5_SuspendDecode, så IR-ISR'en
 * ikke slår interrupts fra midt i en interrupt-drevet transfer.
 */
typedef void (*DrvI2C3_BusGuardFn_t)(bool busy);

/* Registrér hooken (NULL = ingen). Kaldes ved init før første transfer. */
void DrvI2C3_SetBusGuard(DrvI2C3_BusGuardFn_t guard);

/*
 * Bus-recovery (NFR-012): afbryd, re-initialisér og ryd hængende sekvensbits. Giver
 * DRVI2C3_ERR_BUSY, hvis bussen stadig er optaget bagefter, ellers DRVI2C3_OK. Guardes.
 */
DrvI2C3_Status_t DrvI2C3_BusRecover(void);
