/*
 * drv_volctl.h — volumen-expanderne på I2C3, Hardware Layer (PRD §4.3, FR-300).
 *
 * To PCAL6524-expandere driver volumen-relæerne: U16 på 0x22 (venstre kanal) og U20 på 0x23
 * (højre kanal). Hver kanal har tre output-bytes, som skrives til register 0x84 (output-port 0
 * med autoincrement). Driveren kender ikke volumentabellen eller make-before-break; begge ejes
 * af svc_volume og cfg_volume (CONVENTIONS §1, §7).
 *
 * Seam: svc_volume kender kun denne header. På host linkes tests/mocks/mock_drv_volctl.c.
 * drv_volctl.c ligger oven på drv_i2c3 og er selv fri for Harmony, så den testes på host mod
 * mock_drv_i2c3 (test_drv_volctl). Headeren må ikke inkludere Harmony.
 */
#pragma once

#include <stdint.h>

#define DRV_VOLCTL_ADDR_LEFT   0x22u   /* U16 */
#define DRV_VOLCTL_ADDR_RIGHT  0x23u   /* U20 */
#define DRV_VOLCTL_REG_OUTPUT  0x84u   /* output-port 0 med autoincrement */
#define DRV_VOLCTL_REG_CONFIG  0x8Cu   /* config-port 0 (0 = output) med autoincrement (§9.62) */

/* Forsøg pr. skrivning ved en busfejl (BUSY, TIMEOUT, BUS og NACK; CONVENTIONS §6). Først når
   alle forsøg er brugt, får svc_volume en fejl at tælle i budgettet.
   Loft for blokerende tid: hvert forsøg har en timeout på 5 ms, så én skrivning (WriteRaw)
   blokerer højst 3 × 5 ms = 15 ms, og DrvVolctl_Init med sine to skrivninger højst 30 ms.
   IR-dekodningen er suspenderet af bus-guarden imens. Uden fejl er en skrivning ca. 0,1 ms. */
#define DRV_VOLCTL_WRITE_ATTEMPTS  3u

typedef enum
{
    DRVVOLCTL_CH_LEFT = 0,   /* U16 */
    DRVVOLCTL_CH_RIGHT,      /* U20 */
    DRVVOLCTL_CH_COUNT
} DrvVolctl_Channel_t;

typedef enum
{
    DRVVOLCTL_OK = 0,
    DRVVOLCTL_ERR_I2C,       /* skrivningen fejlede (NACK eller timeout); udfaldet er ukendt */
    DRVVOLCTL_ERR_PARAM,     /* ugyldig kanal; intet er sendt */
} DrvVolctl_Status_t;

/*
 * Sæt en kendt udgangstilstand på én kanal, og gør derefter portene til outputs (D333 #211).
 *
 * PCAL6524 vågner med 0xFF i både output- og config-registrene, så alle 24 ben er høj-Z. Skrives
 * portretningen alene, som 1.0's u16InitIoExp og u20InitIoExp gør, driver benene 0xFF ud, og den
 * kombination findes ikke i volumentabellen. Derfor skrives output-registret først, mens benene
 * er høj-Z, og portretningen bagefter. Begge skrivninger har AI-bitten (§9.62).
 *
 * b1, b2 og b3 vælges af svc_volume, som ejer tabellen (CONVENTIONS §7). Fejler
 * output-skrivningen, gøres benene ikke til outputs, for indholdet er ukendt. Synkron, højst
 * 30 ms (se DRV_VOLCTL_WRITE_ATTEMPTS). Kaldes fra main-loopet, efter at expanderne har fået forsyning (de mister den i standby).
 */
DrvVolctl_Status_t DrvVolctl_Init(DrvVolctl_Channel_t ch, uint8_t b1, uint8_t b2, uint8_t b3);

/*
 * Skriv de tre relæ-bytes for én kanal i én I²C-transaktion. Synkron, højst 15 ms; må kun
 * kaldes fra main-loopet (NFR-003). Ventetiden mellem make-before-break-faserne er ikke
 * driverens: den ligger i svc_volume som tidsstempler (FR-301, TIM-09).
 */
DrvVolctl_Status_t DrvVolctl_WriteRaw(DrvVolctl_Channel_t ch, uint8_t b1, uint8_t b2, uint8_t b3);
