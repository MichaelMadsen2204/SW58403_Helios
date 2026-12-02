/*
 * app_dacview.h — Application Layer: Fs-visningen for de digitale inputs (PRD §4.6, FR-406,
 * §9.15, §9.16, §9.19; TST-55).
 *
 * Teksten, GUI'en viser i Fs-feltet, ud fra svc_dac's status. Teksterne og holdet er 1.0's
 * (`ui_globals.c:61-93`, `screen_Action.c:1015-1076`), uden 1.0's fyld-mellemrum:
 *   - USB: Fs-indekset fra statusordet slås op i USB-tabellen (32–384 kHz og DSD64–512), når der
 *     er kabel, lock og ingen DAC-mute. Er kablet ikke tilsluttet, vises "USB UNPLUGGED". Med
 *     kabel, men uden lock, er feltet tomt som i 1.0. Teksten holdes TIM-63 (350 ms) efter hver
 *     ændring af DSD, Fs eller tilstanden.
 *   - S/PDIF: Fs fra svc_dac's tilstandsmaskine (§9.15) i DIR-tabellen. Uden lock vises "NO
 *     SIGNAL". Intet hold, som 1.0.
 *   - En kode uden en indgang i tabellen vises som "NA" (§9.16).
 *   - Mens et valg venter på retry eller er eskaleret (§9.19), vises "NO SIGNAL".
 *   - Analogt input: tomt felt.
 *
 * Modulet læser kun cachet status (ingen I²C). Main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define APPDACVIEW_T_HOLD_MS    350u   /* TIM-63 */

/* Ny tænd-cyklus: tomt felt, intet hold. */
void AppDacView_Init(void);

/* Genberegn teksten for det aktuelle input. Kaldes hvert tick. */
void AppDacView_Tick(uint8_t curInp);

/* Den viste tekst. Aldrig NULL. */
const char *AppDacView_GetFsText(void);

/* Dirty-flag til GUI: teksten er skiftet. */
bool AppDacView_GetDirtyFlag(void);
void AppDacView_ClearDirtyFlag(void);
