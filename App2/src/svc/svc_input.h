/*
 * svc_input.h — Service Layer: Helios' input-relæer, −6 dB og inputregler (PRD §4.2, FR-200,
 * FR-201, FR-204, §9.14; TST-03).
 *
 * Mekanismen er D333's `svc_input` (@ fe1787d, bænkbevist D333 #54). Inputs, relæbits og −6 dB er
 * Helios 1.0's (PRD §1, `MB_IOexp_U26_Control.c:405-484`):
 *   - Analogt input n (1–6) sætter bit n−1 i U26 byte 0. Alle digitale inputs (7–11) deler bit 6,
 *     som er DAC-modulets udgang. Bit 7 (output-mute) røres ikke af relævalget (FR-201).
 *   - −6 dB-relæet er til på input 4 og 5 (FR-204). [D333: input 3 og 4.]
 *   - maxInp er 5, 6 med phono-modul og 11 med DAC-modul. Uden phono, men med DAC, findes input 6
 *     ikke (FR-200, §9.14).
 *
 * Forskel fra D333: I Helios ER input-relæerne muten (§9.11). Derfor lukker SvcInput_Select ikke
 * relæet for det nye input; det gør svc_mute's unmute via SvcInput_CloseRelay, når holdet er
 * udløbet (FR-202). Monitor findes ikke i Helios.
 *
 * svc_input holder ingen "aktuelt input"-tilstand. App-laget (app_audio_ctrl) er eneste kilde
 * (D333 #181). Den digitale DAC-kæde (FR-203) ligger i svc_dac og kaldes ikke herfra (NFR-002).
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "cfg/cfg_product.h"

#define SVCINPUT_FIRST_INP        1u
#define SVCINPUT_DIGITAL_RELAY    0x40u   /* U26 byte 0, bit 6: fælles relæ for de digitale inputs */
#define SVCINPUT_MINUS6DB_INP_A   CFG_PRODUCT_MINUS6DB_INP_A   /* FR-204; én kilde: cfg_product */
#define SVCINPUT_MINUS6DB_INP_B   CFG_PRODUCT_MINUS6DB_INP_B

/* maxInp ud fra modulerne (FR-200, 1.0 `screen_Action.c:473-484`). Én kilde: cfg_product. */
#define SVCINPUT_MAXINP_ANALOG    ((uint8_t)(CFG_PRODUCT_INPUT_PHONO - 1u))   /* 5 */
#define SVCINPUT_MAXINP_PHONO     ((uint8_t)CFG_PRODUCT_INPUT_PHONO)          /* 6 */
#define SVCINPUT_MAXINP_DAC       ((uint8_t)CFG_PRODUCT_INPUT_COUNT)          /* 11 */

typedef enum
{
    SVCINPUT_OK = 0,
    SVCINPUT_ERR_PARAM,   /* input uden for 1–11 */
    SVCINPUT_ERR_I2C,     /* en skrivning til drv_mbexp fejlede */
} SvcInput_Status_t;

/* true for de digitale inputs (7–11). */
bool SvcInput_IsDigital(uint8_t inp);

/* Kræver skiftet den analoge mute-sekvens (FR-202)? Ja, medmindre begge er digitale. Et genvalg
   (from == to) kræver intet (§9.23). */
bool SvcInput_NeedsAnalogMuteSequence(uint8_t fromInp, uint8_t toInp);

/* Højeste valgbare input: 11 med DAC-modul, ellers 6 med phono-modul, ellers 5 (FR-200, §9.14). */
uint8_t SvcInput_GetMaxInp(bool phonoPresent, bool dacPresent);

/* Findes inputtet i denne modul-konfiguration? Input 6 kræver phono, 7–11 kræver DAC (FR-200). */
bool SvcInput_IsAvailable(uint8_t inp, bool phonoPresent, bool dacPresent);

/* Validering ved tænding (FR-200, §9.14): det gemte input, hvis det findes, ellers input 1. */
uint8_t SvcInput_ValidateAtPowerOn(uint8_t inp, bool phonoPresent, bool dacPresent);

/* Relæ-masken for byte 0 (FR-201): bit n−1 for analogt input n, bit 6 for digitale. 0 uden for
   1–11. */
uint8_t SvcInput_RelayMask(uint8_t inp);

/* Er −6 dB-relæet til på dette input (FR-204)? */
bool SvcInput_HasMinus6dB(uint8_t inp);

/*
 * Vælg input på U26: sætter −6 dB efter inputtet (FR-204). Relæet lukkes IKKE her (se ovenfor).
 * Returnerer SVCINPUT_ERR_PARAM uden skrivning uden for 1–11.
 */
SvcInput_Status_t SvcInput_Select(uint8_t inp);

/* Mute (§9.11): åbn alle input-relæer (bit 0–6 = 0). Bit 7 bevares. */
SvcInput_Status_t SvcInput_OpenRelays(void);

/* Unmute (§9.11): luk relæet for inp (og kun det). SVCINPUT_ERR_PARAM uden for 1–11. */
SvcInput_Status_t SvcInput_CloseRelay(uint8_t inp);

/* Mute-låsen (§9.32): træk output-mute på U26 (bit 7). Der findes bevidst ingen modpart her;
   output-mute slippes kun af power-sekvensen efter næste boot. */
SvcInput_Status_t SvcInput_LockOutputMute(void);
