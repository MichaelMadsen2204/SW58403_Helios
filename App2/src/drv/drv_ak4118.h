/*
 * drv_ak4118.h — DIR'en på DAC-modulet, Hardware Layer (PRD §4.6, FR-203, FR-400, FR-406, §9.15).
 *
 * AK4118A på 0x10 på I2C2. Den sidder parallelt med DAC'ens S/PDIF-dekoder og bruges kun til at
 * læse Fs (D333's handoff). Driveren er D333's `drv/drv_ak4118` (@ fe1787d): init (register 1 =
 * 0x5A), valg af RX-kanal (register 3 = 0x48 + rx) og Fs-koden (register 7, bit 4–7).
 *
 * Forskelle fra D333:
 *   - Reset() er 1.0's dirReset (register 0 = 0x00, så 0x03, `Dac_Control.c`). Helios' Fs-
 *     tilstandsmaskine initialiserer DIR'en igen ved lock-flanken (§9.15). D333 rører ikke reg 0.
 *   - Fs-koden slås op i GUI-teksterne af App-laget (FR-406). D333's Hz-tabel er ikke med.
 */
#pragma once

#include <stdint.h>

#define DRV_AK4118_ADDR          0x10u
#define DRV_AK4118_RX_MAX        3u      /* RX-kanal 0–3 = S/PDIF-input 8–11 */

/* Fs-koden 0001 er "intet gyldigt Fs" (1.0's dacFsTabel[1] = "NO SIGNAL"). */
#define DRV_AK4118_FS_INVALID    1u

typedef enum
{
    DRVAK4118_OK = 0,
    DRVAK4118_ERR_PARAM,
    DRVAK4118_ERR_I2C_TRANSIENT,
    DRVAK4118_ERR_I2C_PERMANENT,   /* NACK */
} DrvAk4118_Status_t;

DrvAk4118_Status_t DrvAk4118_Init(void);                    /* register 1 = 0x5A */
DrvAk4118_Status_t DrvAk4118_Reset(void);                   /* register 0 = 0x00, så 0x03 */
DrvAk4118_Status_t DrvAk4118_SetRxInput(uint8_t rxIdx);     /* register 3 = 0x48 | rx (0–3) */
DrvAk4118_Status_t DrvAk4118_GetFs(uint8_t *fsCode);        /* register 7, bit 4–7 → 0–15 */
