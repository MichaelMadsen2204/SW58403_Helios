/*
 * drv_es9039.h — DAC-chippen på DAC-modulet, Hardware Layer (PRD §4.6, FR-203, FR-400, FR-401).
 *
 * ES9039MSPRO på 0x48 på I2C2. Helios-koden navngiver ikke chippen; D333's handoff gør, og
 * registrene er de samme (PRD §4.6). Driveren er D333's `drv/drv_es9039` (@ fe1787d, bænkbevist
 * D333 #53): ren registeradgang og semantiske hjælpere med 1:1-værdier. Rækkefølge, ventetider og
 * retry ligger i svc_dac.
 *
 * Forskelle fra D333:
 *   - RunInitSequence tager en ventefunktion, så Helios' 2 × 150 ms efter volume-rate (TIM-75,
 *     `Dac_Control.c:898`, `:907`) ligger i init. D333 venter ikke her.
 *   - BCK-toggle er delt i to skrivninger (SetBckInvert), så svc_dac kan vente 5 ms imellem
 *     (TIM-76, `Dac_Control.c:616-630`). D333's BckResync skriver dem i træk.
 *   - Bænkomdirigeringen (D333 #392) er ikke med.
 *
 * Statuskoderne bevarer skellet transient/permanent fra DrvI2C2_IsTransient (D333 #245), så
 * svc_dac kan vælge politik. NACK er _PERMANENT, men kan være et glitch (D333 #408).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DRV_ES9039_ADDR             0x48u

/* Registre (D333 DAC_MODUL_HANDOFF §2). */
#define DRV_ES9039_REG_SYSTEM       0u     /* datapath til/fra */
#define DRV_ES9039_REG_INPUT_SEL    57u    /* format */
#define DRV_ES9039_REG_SERIAL_MAST  58u    /* BCK-invert */
#define DRV_ES9039_REG_RECEIVER     59u    /* I2S eller S/PDIF */
#define DRV_ES9039_REG_DAC_MUTE     86u
#define DRV_ES9039_REG_FILTER       88u
#define DRV_ES9039_REG_SPDIF_SEL    89u
#define DRV_ES9039_REG_AUTOMUTE     123u

/* Format (register 57). */
#define DRV_ES9039_FMT_I2S_PCM      0x41u
#define DRV_ES9039_FMT_SPDIF        0x46u

/* Receiver (register 59). */
#define DRV_ES9039_RECV_I2S         0x01u
#define DRV_ES9039_RECV_SPDIF       0x04u

/* PCM-filter 1–7 (FR-401). */
#define DRV_ES9039_PCM_FILTER_MIN   1u
#define DRV_ES9039_PCM_FILTER_MAX   7u

/* Ventetid efter hver volume-rate-skrivning i init (TIM-75). */
#define DRV_ES9039_T_VOLRATE_SETTLE_MS  150u

typedef enum
{
    DRVES9039_OK = 0,
    DRVES9039_ERR_PARAM,
    DRVES9039_ERR_I2C_TRANSIENT,   /* bus optaget, timeout eller kollision */
    DRVES9039_ERR_I2C_PERMANENT,   /* NACK: fraværende chip eller et glitch */
} DrvEs9039_Status_t;

/* Ventefunktion til init (FR-400). NULL = ingen ventetid (host). */
typedef void (*DrvEs9039_SettleFn_t)(uint32_t ms);

DrvEs9039_Status_t DrvEs9039_WriteReg(uint8_t reg, uint8_t val);
DrvEs9039_Status_t DrvEs9039_WriteRegBlock(uint8_t startReg, const uint8_t *data, size_t len);

DrvEs9039_Status_t DrvEs9039_SetChannelMute(bool mute);       /* reg 86: 0xFF / 0x00 */
DrvEs9039_Status_t DrvEs9039_SetAutomute(bool enable);        /* reg 123: 0xFF / 0x00 */
DrvEs9039_Status_t DrvEs9039_SetFormat(uint8_t fmt);          /* reg 57 */
DrvEs9039_Status_t DrvEs9039_SetReceiver(uint8_t recv);       /* reg 59 */
DrvEs9039_Status_t DrvEs9039_SetSpdifSel(uint8_t sel);        /* reg 89 = (sel << 4) | 0x04 */
DrvEs9039_Status_t DrvEs9039_SetPcmFilter(uint8_t filterIdx); /* reg 88, filter 1–7 */
DrvEs9039_Status_t DrvEs9039_SetPower(bool on);               /* reg 0: 0x02 / 0x00 */
DrvEs9039_Status_t DrvEs9039_MasterSlaveKick(void);           /* reg 57: 0x50, så 0x40 */
DrvEs9039_Status_t DrvEs9039_SetBckInvert(bool invert);       /* reg 58: 0x41 / 0x01 */

/*
 * Init-sekvensen (dacSetup) til og med power-on og master/slave-kick, og BCK normal (register 58
 * = 0x01, review af PR #43; D333 og 1.0 skriver den ikke i init). Automute efterlades slået
 * fra; svc_dac sætter mux'en på DAC-modulets expander og slår automute til bagefter. settle kaldes
 * med DRV_ES9039_T_VOLRATE_SETTLE_MS efter hver af de to volume-rate-skrivninger.
 */
DrvEs9039_Status_t DrvEs9039_RunInitSequence(uint8_t pcmFilterIdx, DrvEs9039_SettleFn_t settle);
