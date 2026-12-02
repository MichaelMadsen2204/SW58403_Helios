/*
 * app_display.h — Application Layer: baglys-politik for displayet (PRD FR-811, FR-812, FR-816,
 * FR-880, FR-881, FR-882, TIM-17, TIM-60, TIM-61).
 *
 * Ren tilstandsmaskine, der kun beregner mål-procenten for baglyset og et dirty-flag. Den rører
 * hverken HW eller services: kompositionsroden henter procenten med AppDisplay_TakeDirty og
 * AppDisplay_GetPercent og anvender den via en service (App→Svc→HW, CONVENTIONS §1). Tiden gives
 * som argument, så modulet er host-testbart uden tids-mock.
 *
 * Mekanismen er [D333] app_display @ fe1787d (PRD §1): mode → procent, auto-dim og auto-off efter
 * inaktivitet, vækning, NoteModeChanged og menu-hold. Helios-forskelle:
 *  - T_DIM er 8 s (TIM-17), ikke D333's 10 s.
 *  - Overlay-hold (FR-816, §9.35): Auto Standby-advarslen vises på 100 %, og T_DIM står stille,
 *    som i menuen. Det er samme hold som menuens.
 *  - Skærmskift (FR-880): Efter OnShow på action eller simple view holdes baglyset uændret i
 *    T_SCREENSWAP (300 ms). Først derefter anvendes modens intensitet. Touch på simple view
 *    slukker baglyset før skiftet (AppDisplay_BlankForSwap).
 *  - Fade (FR-881, §9.31): 40 trin à 50 ms fra tick i stedet for 1.0's blokerende løkke. Ind giver
 *    0, 1, …, 39 %, og ud giver 40, 39, …, 1 % og til sidst 0 % (1.0 Display_Backlight.c:4-24 og
 *    On_Off_Control.c:1059-1060).
 *  - Kun auto-off tæller som slukket display over for IR (FR-811, §4.9): AppDisplay_IsOff.
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

#define APPDISPLAY_T_DIM_MS         8000u   /* TIM-17: dim/off efter 8 s uden aktivitet */
#define APPDISPLAY_T_SCREENSWAP_MS  300u    /* TIM-60: baglyset holdes efter OnShow */
#define APPDISPLAY_FADE_STEPS       40u     /* TIM-61: 40 trin … */
#define APPDISPLAY_FADE_STEP_MS     50u     /* … à 50 ms */

/* Nulstil: 0 %, ingen mode anvendt, intet hold, ingen fade og intet skift. */
void AppDisplay_Init(void);

/* Anvend den gemte mode ved fuld lysstyrke (dim/off-modes) eller fast procent, og (gen)armér
 * T_DIM fra nowMs. Udløser et menu- eller overlay-hold og afbryder et ventende skift og en fade. */
void AppDisplay_ApplyMode(uint32_t nowMs);

/* Brugeraktivitet: vækker et dæmpet display til 100 % og genstarter T_DIM. */
void AppDisplay_NoteActivity(uint32_t nowMs);

/* Modens cfg-værdi er ændret uden for en driftsskærm (fx IR DISP). Næste Tick anvender den. */
void AppDisplay_NoteModeChanged(void);

/* Menu-hold (FR-882): 100 %, og T_DIM står stille, til holdet udløses. Det sker, når en
 * driftsskærm vises igen: OnShow kalder BeginScreenSwap, og efter T_SCREENSWAP anvender Tick moden
 * (FR-880, §9.35). Der er derfor ingen EndMenuHold. Idempotent. */
void AppDisplay_BeginMenuHold(void);

/* Overlay-hold (FR-816, §9.35): samme hold som menuens, mens Auto Standby-advarslen vises. */
void AppDisplay_BeginOverlayHold(void);

/* true, mens et menu- eller overlay-hold er aktivt. */
bool AppDisplay_IsMenuHeld(void);

/* FR-880: Kaldes fra OnShow på action og simple view. Procenten holdes uændret i
 * APPDISPLAY_T_SCREENSWAP_MS, og så anvender Tick modens intensitet (ApplyMode). */
void AppDisplay_BeginScreenSwap(uint32_t nowMs);

/* FR-880: Touch på simple view slukker baglyset (0 %) før skiftet til action. T_DIM afbrydes.
 * Blank starter selv T_SCREENSWAP fra nowMs, så modens intensitet altid kommer igen: action's
 * OnShow (BeginScreenSwap) starter ventetiden forfra, og uden OnShow (BUSY, eller en anden skærm
 * som SYSTEM ERROR tager over) anvender Tick moden, når T_SCREENSWAP er gået. */
void AppDisplay_BlankForSwap(uint32_t nowMs);

/* true, mens et skift venter på T_SCREENSWAP. */
bool AppDisplay_IsSwapPending(void);

/* FR-881: start fade ind (0–39 %) eller ud (40–1 %, så 0 %). Én trinændring pr. 50 ms fra Tick. */
void AppDisplay_StartFadeIn(uint32_t nowMs);
void AppDisplay_StartFadeOut(uint32_t nowMs);

/* true, mens en fade kører. */
bool AppDisplay_IsFading(void);

/* Periodisk: fade-trin, skift efter T_SCREENSWAP, ventende mode og dim/off efter T_DIM.
 * Wrap-sikker. */
void AppDisplay_Tick(uint32_t nowMs);

/* Aktuel mål-procent (0–100). */
uint8_t AppDisplay_GetPercent(void);

/* true netop én gang, når mål-procenten har ændret sig. */
bool AppDisplay_TakeDirty(void);

/* true, når displayet er auto-dæmpet eller auto-slukket (actionScreen viser dispOn-knappen). */
bool AppDisplay_IsDimmed(void);

/* true, når displayet er auto-slukket (AUTO OFF efter T_DIM). Kun det tæller som slukket display
 * over for IR (FR-811, §4.9). Auto-dim gør ikke. */
bool AppDisplay_IsOff(void);
