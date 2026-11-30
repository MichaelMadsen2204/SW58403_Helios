/*
 * drv_sysio.h — system-GPIO'er til power-sekvensen (PRD §3.1 "drv_sysio", §4.1, #7).
 *
 * Rene udgangs-setters for de power-relaterede GPIO'er (PRD §3.1, "GPIO ud (power)"):
 *   DPS_RELAY_ON_OFF (RG8), SOFT_START_ON_OFF (RG7), DRV_TOUCH_PIN_RESET, GLCD_DISP_ON_STBY
 *   (RH10), ONSTBY_LED og GAD_LOGO.
 * SP_RELAY (RB2) hører til AC-checket i app_core (FR-108) og er ikke med her endnu.
 *
 * Seam: Headeren må ikke inkludere Harmony. På target leveres funktionerne af drv_sysio.c
 * (PLIB-GPIO, separat HITL-issue). På host linkes tests/mocks/mock_drv_sysio.c i stedet.
 *
 * En GPIO-skrivning kan ikke fejle, så funktionerne er void (CONVENTIONS §6).
 * Reset-årsagen (PRD §3.1) kommer til senere i samme modul.
 */
#pragma once

#include <stdbool.h>

void DrvSysio_SetDpsRelay(bool on);          /* DPS_RELAY_ON_OFF: true = relæ til */
void DrvSysio_SetSoftStart(bool on);         /* SOFT_START_ON_OFF: true = soft start til */
void DrvSysio_SetTouchReset(bool asserted);  /* DRV_TOUCH_PIN_RESET: true = touch holdes i reset */
void DrvSysio_SetDispOnStby(bool on);        /* GLCD_DISP_ON_STBY: true = display til */
void DrvSysio_SetOnStbyLed(bool on);         /* ONSTBY_LED: true = tændt */
void DrvSysio_SetGadLogo(bool on);           /* GAD_LOGO: true = logo tændt */
