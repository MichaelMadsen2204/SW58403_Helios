/*
 * gui_action_timeout.h — GUI Layer: T_ACTIONVIEW, action → simple view efter inaktivitet (PRD
 * FR-810, TIM-16).
 *
 * Ren, Legato-fri tilstandsmaskine. Er simple view slået til, og har brugeren ikke rørt
 * action-skærmen i T_ACTIONVIEW (6 s), skal GUI vende tilbage til simple view. I menuen er
 * timeouten afarmeret (1.0 screen_Action.c:326-334). Skærmskiftet sker fra GUI-tick, aldrig fra en
 * timer-callback (FR-810, §3.2). gui_action_screen.c (#21) leverer tiden og navigationen på target.
 *
 * Mekanismen er [D333] gui_action_timeout @ fe1787d (1:1, PRD §1).
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

#define GUIACTIONTIMEOUT_MS   6000u   /* TIM-16: T_ACTIONVIEW (1.0 app.h:84) */

/* Nulstil: timeouten er slået fra og afarmeret. */
void GuiActionTimeout_Init(void);

/* Slå timeouten til eller fra (true, når simple view er slået til). */
void GuiActionTimeout_SetReturnEnabled(bool enabled);

/* Armér ved visning af action (nedtællingen starter ved nowMs). */
void GuiActionTimeout_Arm(uint32_t nowMs);

/* Afarmér ved skjul af action, og når et skift til simple view er lykkedes. */
void GuiActionTimeout_Disarm(void);

/* Brugerbetjening: nulstil nedtællingen (kun mens armeret). */
void GuiActionTimeout_NoteActivity(uint32_t nowMs);

/* true, når timeouten er slået til og armeret, og mindst T_ACTIONVIEW er gået siden sidste
 * betjening. Ikke engangs ([D333] #192): den forbliver true, til kalderen kvitterer med Disarm()
 * efter et lykkedes skærmskift, så et BUSY-afvist skift prøves igen næste tick. Wrap-sikker. */
bool GuiActionTimeout_IsExpired(uint32_t nowMs);
