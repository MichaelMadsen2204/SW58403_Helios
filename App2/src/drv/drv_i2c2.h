/*
 * drv_i2c2.h — I2C2, kontrolbussen, Hardware Layer (PRD §3.1, NFR-003, NFR-012).
 *
 * I2C2 betjener DAC-modulet (ES9039 på 0x48, AK4118 på 0x10, DAC-modulets expander på 0x20),
 * mainboardets expander U26 på 0x23 og EEPROM'en. Main-loopet er eneste kontekst (NFR-003).
 *
 * Mekanismen er D333's drv_i2c2 (SW_U3_REBUILD @ fe1787d, bænkbevist i D333 #97, #284, #291,
 * #359): en blokerende wrapper om Harmonys interrupt-drevne I2C2-PLIB med timeout, 9-clock
 * bus-clear og bus-guard. Helios-forskelle:
 *   - DrvI2C2_Init overtager PLIB'ens callback-slot. App2's MCC har en DRV_I2C-instans på I2C2,
 *     som registrerer sin egen handler, og den læser en NULL-transfer, når en PLIB-transfer
 *     afsluttes uden om DRV_I2C (MCC-004). 1.0 gør det samme (On_Off_Control.c:554).
 *   - Bus-tællerne og registerdumpet (E11/E12, $I:02;) er ikke med endnu. De hører til #19.
 *
 * INVARIANT (D333 #276): transfer-funktionerne blokerer, til transferen er færdig eller afbrudt
 * og PLIB'en re-initialiseret. Mellem to kald i main-loopet er I²C2-motoren derfor idle, eller
 * kalderen har fået DRVI2C2_ERR_BUSY. Gøres driveren asynkron, skal OFF-sekvensen have en bundet
 * idle-vent.
 *
 * Headeren må ikke inkludere Harmony. drv_i2c2.c bygges kun til target. På host linkes
 * tests/mocks/mock_drv_i2c2.c.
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

/* Overtag PLIB'ens callback-slot (MCC-004). Kaldes i APP_Initialize før første transfer. */
void DrvI2C2_Init(void);

/* Skriv len bytes til 7-bit-adressen. Blokerer til transferen er færdig eller timeoutMs er gået. */
DrvI2C2_Status_t DrvI2C2_Write(uint16_t address, const uint8_t *data, size_t len,
                               uint32_t timeoutMs);

/* Læs len bytes fra 7-bit-adressen. Som DrvI2C2_Write med hensyn til timeout. */
DrvI2C2_Status_t DrvI2C2_Read(uint16_t address, uint8_t *data, size_t len, uint32_t timeoutMs);

/* Skriv txLen bytes og læs rxLen bytes med repeated start (register ud, data ind). */
DrvI2C2_Status_t DrvI2C2_WriteRead(uint16_t address, const uint8_t *txData, size_t txLen,
                                   uint8_t *rxData, size_t rxLen, uint32_t timeoutMs);

/*
 * Bus-guard (D333 #97, PRD §9.12): kaldes med busy = true lige før al I²C2-hardwareaktivitet
 * (transfer eller recovery) og med busy = false lige efter. Kaldene er balancerede og kan nestes,
 * så hooken skal tælle dybde. Kompositionsroden binder den til DrvIrRc5_SuspendDecode, så IR-ISR'en
 * ikke slår interrupts fra midt i en interrupt-drevet transfer.
 */
typedef void (*DrvI2C2_BusGuardFn_t)(bool busy);

/* Registrér hooken (NULL = ingen). Kaldes ved init før første transfer. */
void DrvI2C2_SetBusGuard(DrvI2C2_BusGuardFn_t guard);

/* Udfaldet af et 9-clock bus-clear. En bus-tilstand, ikke en transfer-status. */
typedef enum
{
    DRVI2C2_BUSCLEAR_IDLE = 0,     /* SDA og SCL var høje, intet klokket */
    DRVI2C2_BUSCLEAR_RECOVERED,    /* SDA var holdt lav og slap efter 1..PULSES_MAX pulser + STOP */
    DRVI2C2_BUSCLEAR_STUCK_SDA,    /* SDA stadig lav efter PULSES_MAX pulser: kun netafbrud hjælper */
    DRVI2C2_BUSCLEAR_STUCK_SCL,    /* SCL holdt lav, der blev ikke klokket */
} DrvI2C2_BusClear_t;

/* Højst én byte + ACK-bit: en slave midt i en byte har højst 9 bit tilbage. */
#define DRVI2C2_BUSCLEAR_PULSES_MAX   9u

/*
 * 9-clock bus-clear (D333 #284, #291): klok en slave fri, der holder SDA lav, fordi den blev
 * afbrudt midt i en byte (sluk, reset eller timeout-abort). Modulet slås fra, og SCL2/SDA2 (RA2/RA3)
 * styres som open drain med TRIS. Der klokkes kun ved et stabilt hold. Derefter STOP, re-init og
 * rydning af hængende sekvensbits (D333 #359, I2C-001). Blokerende og bundet, ca. 12 ms i værste
 * fald. Det er en fejlsti, ikke main-flow (NFR-011). pulses (må være NULL) får antallet af
 * SCL-pulser. Guardes.
 */
DrvI2C2_BusClear_t DrvI2C2_BusClear(uint8_t *pulses);

/*
 * Bus-recovery (NFR-012): afbryd, klok fri (DrvI2C2_BusClear) og re-initialisér. Giver
 * DRVI2C2_ERR_BUSY, hvis bussen stadig er optaget bagefter, ellers DRVI2C2_OK.
 */
DrvI2C2_Status_t DrvI2C2_BusRecover(void);
