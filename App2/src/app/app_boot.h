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
 * SvcPower_RequestOn(); ved SLEEP kalder kalderen AppBoot_EnterStandby (FR-120). Kalderen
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

/* --- Standby (FR-120, #18 5c) --- */

typedef enum
{
    APPBOOT_STANDBY_DEEP_SLEEP = 0,   /* normalt: INT0 vækker, opvågning er et reset */
    APPBOOT_STANDBY_IDLE,             /* manuel sluk med aktivt link: CN på knap og IR, INT0 på link-slip */
    APPBOOT_STANDBY_AWAKE,            /* linket ønsker ON: ingen sleep, søgningen tænder (#51 fund 1) */
} AppBoot_Standby_t;

/* Hvilken standby FR-120 kræver nu: IDLE, når linket er blokeret af en manuel sluk og stadig er
 * aktivt (1.0 On_Off_Control.c:1155). AWAKE, når linket er aktivt og ikke blokeret: INT0 er
 * allerede lav, så deep sleep ville aldrig vågne på linket (#51 fund 1). Ellers deep sleep. */
AppBoot_Standby_t AppBoot_StandbyMode(void);

/*
 * Gå i standby efter StandbyMode (kaldes, når beslutningen er SLEEP, eller svc_power er gået fra
 * STOPPING til STANDBY).
 *  - Awake: ingen sleep. Søgningen startes straks, og linket tænder i første tick.
 *  - Deep sleep: IR-modtageren slås fra, så et ventende CN-flag ikke forhindrer sleep, og MCU'en går
 *    i deep sleep. På target vender kaldet ikke tilbage. Gør det alligevel, slås IR til igen, og
 *    søgningen startes, så enheden er vågen og kan tændes.
 *  - IDLE: IR-modtageren slås til, og MCU'en ligger i IDLE, indtil INT0, knappens CN eller en
 *    afkodet IR-frame har vækket den. Andre interrupts (systemets timere) giver bare en ny IDLE.
 *    Bagefter startes søgningen (BeginAfterIdle), og en IR-frame ligger klar til app_ir.
 * Blokerer kun i selve sleep-kaldene (PRD §4.1, NFR-011-undtagelsen).
 */
void AppBoot_EnterStandby(void);
