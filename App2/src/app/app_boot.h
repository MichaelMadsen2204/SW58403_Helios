/*
 * app_boot.h — Application Layer: boot-beslutningen efter opvågning (#13, FR-120, §9.6, TST-51).
 *
 * Helios-specifik: D333 har ingen sleep-kode (PRD §4.1, §8). Beslutningen er 1.0's initAmp og
 * wakeUp (On_Off_Control.c:588-630, :696-784), men tick-baseret uden CORETIMER-delays (NFR-011),
 * og noise-guarden evalueres i hvert tick (§9.6):
 *   Efter reset (deep-sleep-opvågning eller første nettilslutning):
 *     1. 12V-linket er aktivt i to samples med 50 ms imellem: ON (LINK).
 *     2. Ellers søges en gyldig årsag inden for NOISE_GUARD_MS = 500 ms, også når linket var aktivt
 *        i første sample, men ikke i andet.
 *     Vækkekilden (DSINT0 eller ej) afgør ikke noget efter beslutningen på #13.3 (2026-12-02;
 *     FR-120 rettes): en holdt knap, en IR-kode eller linket kan tænde inden for de 500 ms også
 *     efter første nettilslutning og efter app_core's software-reset. 1.0 kalder wakeUp() sidst i
 *     initAmp (:630), men tager uden DSINT0 kun et øjebliksbillede, så det er ikke 1.0's adfærd.
 *   Efter opvågning fra IDLE (manuel sluk med aktivt link, FR-120): direkte til søgningen.
 * Søgningen ser i hvert tick, i 1.0's rækkefølge: IR KeyOnOff, knappen (stabilt trykket i 20 ms,
 * TIM-55) og 12V-linket (AppLink12v_WantsOn: debounced og ikke blokeret). Findes en årsag i samme
 * tick, som guarden udløber, vinder årsagen.
 *
 * Ansvarsdeling: app_boot beslutter kun. Ved ON kører kalderen AC-checket (app_core) og derefter
 * SvcPower_RequestOn(); ved SLEEP går kalderen i deep sleep eller IDLE efter FR-120. Kalderen
 * ticker app_link12v før app_boot i samme gennemløb og afgør irPowerOn med app_ir (handlingen
 * APPIRCMD_ACT_POWER_ON i standby).
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define APPBOOT_LINK_CONFIRM_MS  50u    /* to samples af linket ved boot (On_Off_Control.c:591) */
#define APPBOOT_NOISE_GUARD_MS   500u   /* NOISE_GUARD_MS (On_Off_Control.c:16, §9.6) */

typedef enum
{
    APPBOOT_DECISION_NONE = 0,   /* ingen beslutning i gang (før Begin) */
    APPBOOT_DECISION_PENDING,    /* beslutningen er i gang */
    APPBOOT_DECISION_ON,         /* tænd: AC-check og ON-sekvens */
    APPBOOT_DECISION_SLEEP,      /* tilbage i sleep */
} AppBoot_Decision_t;

typedef enum
{
    APPBOOT_CAUSE_NONE = 0,
    APPBOOT_CAUSE_LINK,
    APPBOOT_CAUSE_IR,
    APPBOOT_CAUSE_BUTTON,
} AppBoot_Cause_t;

/* Nulstil: ingen beslutning i gang. */
void AppBoot_Init(void);

/* Start beslutningen efter et reset (trin 1-2). Afgør den aldrig med det samme. */
void AppBoot_BeginAfterReset(void);

/* Start søgningen efter opvågning fra IDLE. */
void AppBoot_BeginAfterIdle(void);

/* Ét tick af beslutningen. irPowerOn: app_ir har accepteret IR KeyOnOff i dette gennemløb. */
void AppBoot_Tick(bool irPowerOn);

AppBoot_Decision_t AppBoot_GetDecision(void);
AppBoot_Cause_t    AppBoot_GetCause(void);   /* gyldig ved APPBOOT_DECISION_ON */
