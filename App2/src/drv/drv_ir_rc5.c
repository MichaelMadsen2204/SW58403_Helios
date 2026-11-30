/*
 * drv_ir_rc5.c — RC5/RC5X IR-dekoder (se drv_ir_rc5.h).
 *
 * Kernen er D333's DrvIrRc5_DecodeHalfBits 1:1 (bit-ekstraktionen er legacy irDecodeRc5).
 * Sample-skemaet er Helios 1.0's (TIM-23) og ligger her som funktion, så target-ISR'en (#18)
 * og host-testens tolerance-simulering bruger samme skema.
 */
#include "drv_ir_rc5.h"

/* Felter i 14-bit-ordet efter Manchester-afkodningen (bit 13 = S1, først modtaget). */
#define DRVIR_TOGGLE_MASK     0x0800u   /* bit 11 */
#define DRVIR_CMD_BITS        6u        /* bit 5..0 */
#define DRVIR_CMD_TOP_BIT     0x20u     /* bit 5 i en 6-bit kommando */
#define DRVIR_CMD6_MASK       0x3Fu
#define DRVIR_RC5X_CMD_BIT    0x40u     /* kommando-bit 6 = inverteret S2 (RC5X) */
#define DRVIR_S2_AFTER_CMD    0x40u     /* S2 efter at kommandoen er skiftet ud: ord-bit 12 >> 6 */
#define DRVIR_SYS_BITS        5u        /* bit 10..6 */
#define DRVIR_SYS_TOP_BIT     0x10u

bool DrvIrRc5_DecodeHalfBits(const uint8_t* halfBits, uint8_t halfCount,
                             uint8_t* cmd, bool* toggle)
{
    if ((halfBits == NULL) || (cmd == NULL) || (toggle == NULL) ||
        (halfCount < DRV_IR_RC5_HALFBITS))
    {
        return false;
    }

    /* Manchester → 14 bit. (1,0) → 1, (0,1) → 0, ellers fejl (legacy irDecodeRc5). */
    uint16_t word = 0u;
    for (uint8_t i = 0u; i < DRV_IR_RC5_BITS; ++i)
    {
        uint8_t a = halfBits[2u * i];
        uint8_t b = halfBits[(2u * i) + 1u];

        word = (uint16_t)(word << 1);
        if ((a != 0u) && (b == 0u))      { word |= 1u; }
        else if ((a == 0u) && (b != 0u)) { /* bit = 0 */ }
        else                             { return false; }
    }

    bool tg = (word & DRVIR_TOGGLE_MASK) != 0u;

    /* Kommandoen er de 6 nederste bit; ordet skiftes, så systemet står nederst bagefter. */
    uint16_t work = word;
    uint8_t command = 0u;
    for (uint8_t i = 0u; i < DRVIR_CMD_BITS; ++i)
    {
        command = (uint8_t)(command >> 1);
        if ((work & 1u) != 0u) { command |= DRVIR_CMD_TOP_BIT; }
        work >>= 1;
    }
    /* RC5X: S2 er den inverterede kommando-bit 6. S2 = 1 er klassisk RC5 (0–63). */
    if ((work & DRVIR_S2_AFTER_CMD) != 0u) { command &= DRVIR_CMD6_MASK; }
    else                                   { command |= DRVIR_RC5X_CMD_BIT; }

    uint8_t system = 0u;
    for (uint8_t i = 0u; i < DRVIR_SYS_BITS; ++i)
    {
        system = (uint8_t)(system >> 1);
        if ((work & 1u) != 0u) { system |= DRVIR_SYS_TOP_BIT; }
        work >>= 1;
    }

    if (system != DRV_IR_RC5_SYSTEM_ADDR)
    {
        return false;
    }

    *cmd    = command;
    *toggle = tg;
    return true;
}

uint32_t DrvIrRc5_SampleTimeUs(uint8_t halfBit)
{
    if ((halfBit < DRV_IR_RC5_FIRST_SAMPLED_HALFBIT) || (halfBit >= DRV_IR_RC5_HALFBITS))
    {
        return 0u;   /* programmeringsfejl hos kalderen; kernen returnerer stille (CONVENTIONS §7) */
    }
    return DRV_IR_RC5_T_OFFSET_US +
           ((uint32_t)(halfBit - DRV_IR_RC5_FIRST_SAMPLED_HALFBIT) * DRV_IR_RC5_T_HALFBIT_US);
}
