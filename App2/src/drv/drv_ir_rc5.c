/*
 * drv_ir_rc5.c — RC5/RC5X IR-dekoder (se drv_ir_rc5.h).
 *
 * Kernen er D333's DrvIrRc5_DecodeHalfBits 1:1 (bit-ekstraktionen er legacy irDecodeRc5).
 * Sample-skemaet er Helios 1.0's (TIM-23) og ligger her som funktion, så CN-ISR'en nedenfor og
 * host-testens tolerance-simulering bruger samme skema. Target-delen står bag #ifndef UNIT_TEST
 * (CONVENTIONS §11); host-bygget tester kun kernen.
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

/* ===== Target-only: sampling i CN-ISR'en og Harmony-binding (#18) ===================== */
#ifndef UNIT_TEST

#include "definitions.h"   /* Harmony: IR_RC5_*, GPIO_PinInterruptCallbackRegister, CORETIMER_*, SYS_INT_* */

#define DRVIR_US_PER_S          1000000u
/* Efter sidste sample (midt i halvbit 27) går pinnen i hvile senest ved halvbittens slutning,
 * 444 µs senere. 1000 µs giver margin til modtagerens flankeforsinkelse. */
#define DRVIR_TAIL_TIMEOUT_US   1000u
#define DRVIR_SUSPEND_MAX       0xFFu

static volatile bool    s_cmdReady;
static volatile uint8_t s_cmd;
static volatile bool    s_toggle;
static volatile uint8_t s_suspendDepth;   /* > 0: spring afkodningen over (I²C kører, §9.12) */

/*
 * Blokerende sampling af én frame. Kaldes på den faldende flanke midt i S1 (pinnen er lav).
 *
 * // CONVENTION-EXCEPTION: timing-kritisk RC-5-sampling (CONVENTIONS §4, "timing-kritisk synkron
 * sampling"; PRD §9.20). Afbrydelser er slået fra under hele framen, så samplene ikke skrider af
 * preemption. Kravene:
 *   1. Bundet: alle 26 samples ligger på faste tider fra flanken (DrvIrRc5_SampleTimeUs), den
 *      sidste 1333 + 25 × 889 = 23558 µs efter. Halen venter højst DRVIR_TAIL_TIMEOUT_US. I alt
 *      højst ca. 24,6 ms.
 *   2. WDT: 24,6 ms mod DMT-perioden (regnet som 10 s, CONVENTIONS §4) giver en margin > 400×.
 *   3. SYS_INT_Restore på den eneste exit-vej.
 *   4. Wrap-sikker: alle ventetider er usignerede differencer fra t0 på CORETIMER (75 MHz, wrap
 *      efter ca. 57 s), sammenlignet med en grænse langt under wrap.
 *   5. Denne markør.
 * Forskel fra [D333] (re-synk på S2 og kædede 910 µs-delays): skemaet regnes absolut fra flanken
 * med Helios 1.0's tider (TIM-23), så loop-overhead ikke summerer op hen over framen. Tiderne
 * bevises på Helios' modtager (BNK-11, #25).
 */
static void DrvIrRc5_SampleAndDecode(void)
{
    uint8_t hb[DRV_IR_RC5_HALFBITS];
    hb[0] = (uint8_t)DRV_IR_RC5_IDLE_LEVEL;            /* S1, første halvbit: hvile */
    hb[1] = (uint8_t)(DRV_IR_RC5_IDLE_LEVEL ^ 1u);     /* S1, anden halvbit: den lave, vi ramte */

    bool     intState   = SYS_INT_Disable();
    uint32_t t0         = CORETIMER_CounterGet();
    uint32_t ticksPerUs = CORETIMER_FrequencyGet() / DRVIR_US_PER_S;

    for (uint8_t k = DRV_IR_RC5_FIRST_SAMPLED_HALFBIT; k < DRV_IR_RC5_HALFBITS; ++k)
    {
        uint32_t due = DrvIrRc5_SampleTimeUs(k) * ticksPerUs;
        while ((uint32_t)(CORETIMER_CounterGet() - t0) < due)
        {
            /* vent til sample-tidspunktet */
        }
        hb[k] = (uint8_t)((IR_RC5_Get() != 0u) ? 1u : 0u);
    }

    /* Hale: vent på hvile, så framens sidste flanke falder, mens afbrydelser er slået fra. Det
     * CN-interrupt, den efterlader, ser derefter en høj pin og afkoder ikke en falsk frame. */
    uint32_t tailStart = CORETIMER_CounterGet();
    uint32_t tailLim   = DRVIR_TAIL_TIMEOUT_US * ticksPerUs;
    while ((IR_RC5_Get() != DRV_IR_RC5_IDLE_LEVEL) &&
           ((uint32_t)(CORETIMER_CounterGet() - tailStart) < tailLim))
    {
        /* vent på hvile, bundet */
    }

    SYS_INT_Restore(intState);

    uint8_t c = 0u;
    bool    t = false;
    if (DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &c, &t))
    {
        s_cmd      = c;
        s_toggle   = t;
        s_cmdReady = true;
    }
}

/* CN-interrupt på IR_RC5 (RH3). CN fyrer på begge flanker; kun den faldende (pinnen er lav)
 * starter en afkodning, og kun når ingen I²C-transfer har suspenderet den (§9.12). Gatingen
 * (FR-703) sker i app_ir på de afkodede kommandoer. */
static void DrvIrRc5_EdgeIsr(GPIO_PIN pin, uintptr_t context)
{
    (void)pin;
    (void)context;

    if ((s_suspendDepth == 0u) && (IR_RC5_Get() != DRV_IR_RC5_IDLE_LEVEL))
    {
        DrvIrRc5_SampleAndDecode();
    }
}

void DrvIrRc5_Init(void)
{
    s_cmdReady     = false;
    s_suspendDepth = 0u;
    (void)GPIO_PinInterruptCallbackRegister(IR_RC5_PIN, DrvIrRc5_EdgeIsr, (uintptr_t)0);   /* ingen-fejlsti: false kun ved ugyldig pin, og pinnen er MCC's egen */
    IR_RC5_InterruptEnable();
}

void DrvIrRc5_SuspendDecode(bool suspend)
{
    /* Kun fra main-loop-kontekst (bus-guarden). ISR'en læser kun s_suspendDepth, og en
     * uint8_t-læsning er atomar. Dybden tæller, så nestede kald er balancerede. */
    if (suspend)
    {
        if (s_suspendDepth < DRVIR_SUSPEND_MAX) { s_suspendDepth++; }
    }
    else if (s_suspendDepth > 0u)
    {
        s_suspendDepth--;
    }
}

bool DrvIrRc5_GetCommand(uint8_t* cmd, bool* toggle)
{
    if ((cmd == NULL) || (toggle == NULL))
    {
        return false;
    }

    /* Kritisk sektion: ISR'en kan skrive en ny frame mellem læsningen af flaget og af cmd/toggle,
     * og så hører kommando og toggle til hver sin frame (CONVENTIONS §4, tjeklisten). */
    bool ready    = false;
    bool intState = SYS_INT_Disable();
    if (s_cmdReady)
    {
        *cmd       = s_cmd;
        *toggle    = s_toggle;
        s_cmdReady = false;
        ready      = true;
    }
    SYS_INT_Restore(intState);
    return ready;
}

bool DrvIrRc5_HasCommand(void)
{
    return s_cmdReady;   /* én bool-læsning er atomar */
}

void DrvIrRc5_SetReceiverEnabled(bool enabled)
{
    if (enabled)
    {
        (void)IR_RC5_Get();   /* CN kører i mismatch-tilstand: læs porten, så kun en ny flanke tæller */
        IR_RC5_InterruptEnable();
    }
    else
    {
        IR_RC5_InterruptDisable();
    }
}

#endif /* UNIT_TEST */
