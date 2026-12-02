/*
 * drv_mbexp.h — mainboardets I/O-expander, Hardware Layer (PRD §3.1, §4.2, FR-201, FR-204).
 *
 * PCAL6524 på 0x23 på I2C2, U26 i Helios' diagram (rollen hedder `drv_u21` i D333). Output-byte 0
 * holder input-relæerne (bit 0–6) og output-mute (bit 7, aktiv lav). Output-byte 2 holder bl.a.
 * −6 dB-relæet (bit 1). Bit-tildelingerne er 1.0's (`MB_IOexp_U26_Control.c:21-23`).
 *
 * Driveren kender ikke inputnumre, mute-sekvensen eller hvilke inputs der har −6 dB; det ejer
 * svc_input og svc_mute (CONVENTIONS §1). Hver Set-funktion ændrer kun sine egne bit og bevarer
 * resten af byten.
 *
 * Shadow-kontrakt (som D333 `drv_u21`): Hver Set-funktion opdaterer driverens shadow-byte FØR
 * skrivningen og ruller den ikke tilbage ved fejl. Næste vellykkede skrivning til samme byte
 * flusher hele shadowen, så hardwaren konvergerer mod den senest ønskede tilstand. Kaldere spejler
 * derfor den ønskede tilstand ubetinget (CONVENTIONS §6, "Driver-shadow og kalder-tilstand").
 *
 * Seam: svc_input kender kun denne header. På host linkes tests/mocks/mock_drv_mbexp.c.
 * Target-implementationen (drv_mbexp.c oven på I2C2) hører til #19 og #20. Headeren må ikke
 * inkludere Harmony. Input-byte 1 (moduler og IO_EXP_INT-kilden), modul-LED'erne og green bias
 * kom med #15.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define DRVMBEXP_ADDR              0x23u   /* U26 */

/* Output-byte 0 (1.0: U26_OUT_INPUT_MASK og U26_OUT_MUTE_MASK). */
#define DRVMBEXP_INPUT_MASK        0x7Fu   /* bit 0–6: input-relæer, bit 6 = DAC-modulets udgang */
#define DRVMBEXP_OUTPUT_UNMUTE_BIT 0x80u   /* bit 7: 1 = unmute, 0 = output-mute */

/* Output-byte 2 (1.0: U26_OUT_MINUS6_MASK, PHONO_REG_LED_OFF, DAC_REG_LED_OFF, U26_OUT_GB_ALL). */
#define DRVMBEXP_MINUS6DB_BIT      0x02u   /* bit 1: −6 dB-relæet er til */
#define DRVMBEXP_PHONO_LED_OFF_BIT 0x04u   /* bit 2: phono-modulets LED, aktiv lav (1 = slukket) */
#define DRVMBEXP_DAC_LED_OFF_BIT   0x08u   /* bit 3: DAC-modulets LED, aktiv lav */
#define DRVMBEXP_GREENBIAS_SHIFT   4u      /* bit 4–6: green bias GB0–GB2 (FR-410) */
#define DRVMBEXP_GREENBIAS_MASK    0x70u
#define DRVMBEXP_GREENBIAS_MAX     0x07u   /* mønstret GB2..GB0 */

/* Input-byte 1 (1.0 `app.h:128-130`; FR-407). */
#define DRVMBEXP_IN_PHONO_BIT      0x01u   /* bit 0: phono-modul monteret */
#define DRVMBEXP_IN_DAC_BIT        0x02u   /* bit 1: DAC-modul monteret (DAC_REGI) */

typedef enum
{
    DRVMBEXP_OK = 0,
    DRVMBEXP_ERR_PARAM,
    DRVMBEXP_ERR_I2C_TRANSIENT,   /* kan forsvinde ved et nyt forsøg (bus optaget, timeout) */
    DRVMBEXP_ERR_I2C_PERMANENT,   /* lykkes ikke ved et nyt forsøg (NACK) */
} DrvMbexp_Status_t;

/* Sæt input-relæerne (bit 0–6 i byte 0). Bit 7 (output-mute) bevares. mask uden for
   DRVMBEXP_INPUT_MASK giver DRVMBEXP_ERR_PARAM uden skrivning. Main-loop only (NFR-003). */
DrvMbexp_Status_t DrvMbexp_SetInputRelay(uint8_t mask);

/* −6 dB-relæet til eller fra (byte 2, bit 1). Main-loop only. */
DrvMbexp_Status_t DrvMbexp_SetMinus6dB(bool on);

/* Output-mute (byte 0, bit 7, aktiv lav): true = mute. Øvrige bit i byte 0 bevares. */
DrvMbexp_Status_t DrvMbexp_SetOutputMute(bool mute);

/* Modul-LED'erne (byte 2, bit 2 og 3, aktiv lav): true = tændt (FR-407). Main-loop only. */
DrvMbexp_Status_t DrvMbexp_SetModuleLeds(bool phonoOn, bool dacOn);

/* Green bias-mønstret GB2..GB0 (byte 2, bit 4–6, FR-410). pattern > DRVMBEXP_GREENBIAS_MAX giver
   DRVMBEXP_ERR_PARAM uden skrivning. Main-loop only. */
DrvMbexp_Status_t DrvMbexp_SetGreenBias(uint8_t pattern);

/* Læs input-byte 1 (register 0x01, én byte uden AI). Hjerteslaget og moduldetektionen (FR-403,
   FR-407). *byte1 røres ikke ved fejl. Main-loop only. */
DrvMbexp_Status_t DrvMbexp_ReadInputs(uint8_t *byte1);
