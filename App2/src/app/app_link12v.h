/*
 * app_link12v.h — Application Layer: politikken for 12V-linket (#13, FR-121, FR-106c, TST-52).
 *
 * Helios-specifik: D333 har ikke linket (dér ejer U12 det, PRD §4.1). Adfærden er 1.0's
 * (On_Off_Control.c:100-231), men tick-baseret og med svc_debounce i stedet for millis-tjek:
 *   - Linket er aktivt, når det har været stabilt aktivt i 20 ms (TIM-55), og inaktivt, når det
 *     har været stabilt inaktivt i 30 ms (TIM-56).
 *   - Et aktivt link, der ikke er blokeret, ønsker at tænde (AppLink12v_WantsOn). Tændingen går
 *     via boot-beslutningen (app_boot) og AC-checket (app_core), ikke direkte herfra.
 *   - En faldende flanke slukker i STARTING og RUNNING, uanset hvad der tændte (FR-106c). Guarden
 *     ligger i SvcPower_RequestOff.
 *   - En manuel sluk (knap, IR eller Auto Standby, FR-107) med aktivt link blokerer linket, indtil
 *     det har været inaktivt. Modulet ser selv sluk-årsagen, når svc_power går i STOPPING.
 *     Blokeringen ligger i RAM og overlever IDLE; deep sleep er et reset og rydder den (FR-120).
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>

/* Nulstil ved boot: linket inaktivt (stabilt niveau), ingen blokering. */
void AppLink12v_Init(void);

/* Sample linket, debounce det, slå sluk på faldende flanke, og opdatér blokeringen. Hvert gennemløb. */
void AppLink12v_Tick(void);

bool AppLink12v_IsActive(void);    /* debounced niveau */
bool AppLink12v_IsBlocked(void);   /* blokeret efter en manuel sluk med aktivt link (FR-120: IDLE) */
bool AppLink12v_WantsOn(void);     /* aktivt og ikke blokeret (FR-121) */
