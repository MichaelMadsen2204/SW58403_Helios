/*
 * svc_dac.h — Service Layer: DAC-modulet, den del app_audio_ctrl bruger (PRD §4.6, FR-203,
 * FR-404, §9.13, §9.19).
 *
 * SEAM (#12): Headeren erklærer kun det, inputskiftet og lock-gaten har brug for. svc_dac selv
 * (ES9039, AK4118, DAC-modulets expander, init, filtre, Fs, retry og eskalering) er #15, som
 * implementerer og udvider denne header. På host linkes tests/mocks/mock_svc_dac.c. Navnene er
 * D333's (`svc/svc_dac.h` @ fe1787d), så #15 kan porte uden at ændre App-laget.
 *
 * Kontrakt fra Helios-PRD'en, som afviger fra D333:
 *   - SvcDac_SelectInput efterlader DAC-kanalen MUTET (§9.13). D333's SelectInput unmuter selv
 *     efter S/PDIF-sekvensen; i Helios unmutes kanalen kun af svc_mute via SvcDac_SetChannelMute,
 *     når holdet er udløbet, der ikke er user-mute, og gaten er åben (FR-404).
 *   - Lock-gaten evalueres ikke i svc_dac (D333 SvcDac_ApplyLockGate). App læser status her og
 *     giver svc_mute gaten (SvcMute_Ops_t.dacGate).
 *   - Et fejlet valg huskes og prøves igen af SvcDac_Tick hver 500 ms, højst 10 gange (§9.19).
 *     Mens det venter eller er eskaleret, er gaten lukket, så kanalen ikke unmutes på det gamle
 *     input.
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "cfg/cfg_product.h"

#define SVCDAC_INPUT_USB   CFG_PRODUCT_FIRST_DIGITAL_INP   /* 7 = USB, 8–11 = S/PDIF */

typedef enum
{
    SVCDAC_OK = 0,
    SVCDAC_ERR_PARAM,
    SVCDAC_ERR_DRIVER,          /* en underliggende driver fejlede */
    SVCDAC_ERR_NOT_INSTALLED,   /* intet DAC-modul */
    SVCDAC_ERR_NOT_RESPONDING,  /* DAC-chippene svarer ikke; ingen I²C forsøgt */
} SvcDac_Result_t;

/* DAC-modulets status fra den seneste poll (FR-403). #15 udvider med Fs, DSD m.m. */
typedef struct
{
    bool signalLock;   /* receiveren har lock */
    bool usbPlugged;   /* USB-kablet er tilsluttet */
} SvcDac_Status_t;

/* Vælg digitalt input 7–11 (FR-203). Kanalen står mutet bagefter (§9.13). Ved fejl huskes
   ønsket til gen-forsøg (§9.19). */
SvcDac_Result_t SvcDac_SelectInput(uint8_t inp);

/*
 * DAC-kanalens mute (ES9039 register 86). Kaldes kun af svc_mute via App.
 *
 * Gen-forsøgs-kontrakt (til #15): Returnerer alt andet end SVCDAC_OK, regner kalderen kanalen for
 * uændret. App rapporterer fejlen (AppAudioCtrl_TakeFault), og svc_mute prøver igen tidligst efter
 * SVCMUTE_T_DAC_RETRY_MS (500 ms), så længe gaten kræver en anden tilstand. Funktionen må derfor
 * ikke selv prøve igen i en løkke. Den skal returnere straks uden I²C (SVCDAC_ERR_NOT_RESPONDING),
 * når DAC-modulets helbreds-gate er lukket, og SVCDAC_ERR_NOT_INSTALLED uden DAC-modul.
 */
SvcDac_Result_t SvcDac_SetChannelMute(bool mute);

/* Annullér et ventende eller eskaleret valg uden I²C (skift til et analogt input, NFR-004). */
void SvcDac_CancelSelect(void);

/* Gen-forsøg af et fejlet valg (§9.19). Kaldes fra AppAudioCtrl_Tick, mens audio er klar. */
void SvcDac_Tick(void);

bool SvcDac_IsSelectPending(void);
bool SvcDac_IsSelectEscalated(void);

/* Seneste status (cachet; ingen I²C). Aldrig NULL. */
const SvcDac_Status_t *SvcDac_GetStatus(void);
