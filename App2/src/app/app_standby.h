/*
 * app_standby.h — Application Layer: Auto Standby, sluk efter inaktivitet (PRD FR-107, FR-815,
 * FR-816, TIM-24, TIM-25).
 *
 * Mekanismen er [D333] app_standby @ fe1787d (1:1, PRD §1). Nedtællingen løber kun, mens
 * kalderen melder RUNNING (fra ON7 er nået, til en OFF-sekvens starter). Enhver betjening (touch
 * på enhver skærm og enhver gyldig IR-frame, §4.9) nulstiller den. De sidste APPSTANDBY_WARN_MS
 * er advarslen aktiv (FR-816), og ved 0 returnerer Tick true én gang: kalderen anmoder så om den
 * almindelige sluk (SvcPower_RequestOff(SVCPOWER_OFF_AUTO_STANDBY), FR-106e). Er 12V-linket aktivt,
 * behandler kalderen det som en manuel sluk (FR-107, FR-121).
 *
 * Forskel fra [D333]: Modulet kender hverken svc_power, app_ir eller touch_bridge. RUNNING gives
 * som argument til Tick, og aktivitet meldes med AppStandby_NoteActivity (udskudt anmodning,
 * CONVENTIONS §3 form 1). Kompositionsroden (app.c) wirer det, så modulet kan bygges uden de
 * andre moduler. Tiden kommer fra DrvTime_NowMs (NFR-014).
 *
 * Indstillingen (OFF eller 1–10 t) ligger i cfg_settings og på EEPROM 0x0E i Page0. Default og
 * fabriksreset giver OFF, fordi svc_settings indlæser defaults i cfg_settings.
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "svc/svc_settings.h"

#define APPSTANDBY_WARN_MS      30000u    /* TIM-25: advarsel de sidste 30 s */
#define APPSTANDBY_MS_PER_HOUR  3600000u  /* TIM-24: indstillingen er i hele timer */
#define APPSTANDBY_MS_PER_SEC   1000u

/* Init: ingen nedtælling, ingen ventende aktivitet. */
void AppStandby_Init(void);

/* Sæt indstillingen i RAM (cfg_settings). 0 og alt over 10 giver OFF. Gemmes først med
 * AppStandby_Save (FR-1012: ved exit fra menuskærmen). Tæller selv som betjening
 * (AppStandby_NoteActivity), så nedtællingen starter forfra uanset kilde. */
void AppStandby_SetTimeoutHours(uint8_t hours);

/* Aktuel indstilling: 0 = OFF, ellers 1–10. */
uint8_t AppStandby_GetTimeoutHours(void);

/* Gem indstillingen i EEPROM (med Page0). Returnerer svc_settings' status, så kalderen kan skelne
 * SVCSETTINGS_ERR_NOT_LOADED fra SVCSETTINGS_ERR_EEPROM. Fejlhåndteringen ligger hos kalderen
 * (CONVENTIONS §6, persist-fejl er best-effort). */
SvcSettings_Status_t AppStandby_Save(void);

/* Brugerbetjening (touch eller gyldig IR-frame). Nulstiller nedtællingen og annullerer advarslen
 * i næste Tick. Ignoreres uden for RUNNING. */
void AppStandby_NoteActivity(void);

/* Kør ét skridt. isRunning = svc_power er i RUNNING. Returnerer true præcis én gang pr. RUNNING-
 * periode, når nedtællingen udløber: kalderen anmoder så om sluk. */
bool AppStandby_Tick(bool isRunning);

/* true, mens advarslen skal vises (de sidste APPSTANDBY_WARN_MS). */
bool AppStandby_IsWarningActive(void);

/* true, efter nedtællingen er udløbet og sluk er anmodet, til RUNNING ophører. GUI skelner med
 * den et udløb fra en annullering, når advarslen forsvinder (FR-816, §9.36, #17). */
bool AppStandby_IsExpired(void);

/* Sekunder til sluk, afrundet op, mens advarslen er aktiv. Ellers 0. */
uint32_t AppStandby_GetSecondsRemaining(void);
