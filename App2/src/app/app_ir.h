/*
 * app_ir.h — Application Layer: IR-frames → accepterede kommandoer (PRD §4.9, FR-702, FR-703,
 * FR-707; TST-08).
 *
 * Mekanismen er D333's app_ir (SW_U3_REBUILD @ fe1787d, bænkbevist i D333 #56, #280 del B):
 * nyt tryk = togglebitten skifter; hold accepteres kun for volumen op/ned, med én forsinkelse på
 * 200 ms fra sidste accept og derefter hver frame (TIM-66, §9.25), aldrig blokerende.
 * Helios-forskelle:
 *   - Kommandoer 64–127 (RC5X) behandles (123/124, FR-706).
 *   - Undtagelse fra toggle-kravet: i standby accepteres 12 og 123 og i ON 124 uanset toggle
 *     (FR-702, som Helios 1.0).
 *   - Gating og handlingen afgøres af app_ircmd ud fra et øjebliksbillede, ikke af
 *     registrerede handlere.
 *   - Wake-guard (FR-707): har en frame kun tændt et slukket display, sluges frames med samme
 *     toggle, indtil der kommer et nyt tryk.
 *
 * app_ir er drv_ir_rc5's eneste forbruger (CONVENTIONS §1, 0.27, som D333): Init starter driveren
 * og wirer dens dekode-suspendering som bus-guard i drv_i2c2 (0.26), og Tick henter frames.
 * Kalderen udfører handlingen. Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "app_ircmd.h"

/* Hold på volumen: første gentagelse tidligst så længe efter sidste accept (TIM-66, §9.25). */
#define APPIR_REPEAT_DELAY_MS   200u

/*
 * Nulstil toggle-, hold- og accept-tilstanden, start drv_ir_rc5 (CN-ISR'en) og wire
 * DrvIrRc5_SuspendDecode som bus-guard i drv_i2c2. Kaldes fra APP_Initialize, hvor interrupts
 * endnu ikke er tændt, så ingen I²C2-transfer kan være i gang, før guarden er wiret.
 * I²C3 (volumenbussen) får samme guard, når drv_i2c3 kommer (gæld: #19).
 */
void AppIr_Init(void);

/*
 * Hent én afkodet frame fra drv_ir_rc5 og behandl den med AppIr_HandleFrame i tilstanden ctx.
 * Returnerer APPIRCMD_ACT_NONE, når der ingen ny frame er. Kaldes hvert main-loop-gennemløb.
 */
AppIrcmd_Action_t AppIr_Tick(const AppIrcmd_Context_t* ctx);

/* IR-modtagerens CN til eller fra (FR-120): fra før deep sleep, til i IDLE og vågen. */
void AppIr_SetReceiverEnabled(bool enabled);

/* Sand, når en afkodet frame venter (vækkekilde i IDLE). Henter den ikke. */
bool AppIr_HasPendingFrame(void);

/*
 * Behandl én afkodet frame (kommando 0–127 og togglebit) i tilstanden ctx.
 * Rækkefølge: gating (FR-703, en blokeret frame rører ingen tilstand) → toggle/hold (FR-702)
 * og wake-guard → handling (app_ircmd). Returnerer handlingen; APPIRCMD_ACT_NONE når framen er
 * blokeret, slugt eller intet skal ske.
 */
AppIrcmd_Action_t AppIr_HandleFrame(uint8_t cmd, bool toggle, const AppIrcmd_Context_t* ctx);

/*
 * Tidsstempel (DrvTime_NowMs) for seneste accepterede frame: aktivitet for T_DIM, T_ACTIONVIEW
 * og Auto Standby (FR-707). Opdateres ved enhver frame accepteret på toggle, også når handlingen
 * er NONE eller kun tænder displayet. Ikke ved blokerede eller slugte frames. Værdien er kun
 * gyldig, når AppIr_HasAccepted() er sand; 0 er et almindeligt tidspunkt (opstart, wrap).
 */
uint32_t AppIr_GetLastAcceptMs(void);

/* Sand, når mindst én frame er accepteret siden Init (se AppIr_GetLastAcceptMs). */
bool AppIr_HasAccepted(void);

/*
 * Power-tilstanden set fra IR, dannet ud fra svc_power (beslutning 2026-12-01 på #7/#8, §9.22).
 * Den eneste mappefunktion: kalderen sætter AppIrcmd_Context_t.power med den før hver frame.
 *   STANDBY               → STANDBY
 *   STARTING ON1–ON3      → STARTING_EARLY
 *   STARTING ON4–ON6      → STARTING_LATE
 *   RUNNING ON7           → STARTING_LATE  (RUNNING begynder i ON7, men brugeren må ikke styre)
 *   IsUserControlAllowed  → ON             (ON8, til OFF starter)
 *   STOPPING              → STOPPING
 * GetState() == RUNNING må ikke bruges som adgangskontrol for brugerkommandoer.
 */
AppIrcmd_Power_t AppIr_PowerFromSvc(void);
