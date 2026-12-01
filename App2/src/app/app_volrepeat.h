/*
 * app_volrepeat.h — Application Layer: tryk-hold-gentagelse for volumen-touch (PRD FR-304,
 * FR-303, TIM-15, TIM-62).
 *
 * Ét trin ved tryk, derefter ét trin hver 120 ms efter 400 ms. Gentagelsen stopper efter 84
 * gentagelser, når touch har været uden opdatering i 250 ms, eller når kalderen stopper den
 * (slip, uden for knappen, eller niveauet nåede 0 eller max). Tick-baseret i main-loopet
 * (§9.1), uden SYS_TIME-callback.
 *
 * Modulet ved ikke, hvad et trin er. Kalderen udfører trinnet (fx SvcVolume_RequestStep) og
 * kalder AppVolrepeat_Stop(), hvis trinnet blev afvist ved 0 eller max. Samme modul kan
 * bruges til +/− på volSettingsScreen (FR-303, §9.34).
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define APPVOLREPEAT_T_FIRST_MS      400u   /* TIM-15: første gentagelse */
#define APPVOLREPEAT_T_REPEAT_MS     120u   /* TIM-15: afstand mellem gentagelser */
#define APPVOLREPEAT_T_NO_TOUCH_MS   250u   /* TIM-62: stop uden touch-opdatering */
#define APPVOLREPEAT_MAX_REPEATS     84u    /* TIM-62: maks. antal gentagelser */

void AppVolrepeat_Init(void);

/* Tryk på knappen. Returnerer true: udfør ét trin nu. Et nyt tryk starter forfra. */
bool AppVolrepeat_Press(void);

/* Touch-opdatering inden for knappen (holder gentagelsen i live). */
void AppVolrepeat_Touch(void);

/* Stop gentagelsen (slip, uden for knappen, eller niveauet nåede 0 eller max). */
void AppVolrepeat_Stop(void);

/* Kør ét skridt. Returnerer true: udfør ét trin nu. */
bool AppVolrepeat_Tick(void);

/* true, mens en gentagelse er aktiv. */
bool AppVolrepeat_IsActive(void);
