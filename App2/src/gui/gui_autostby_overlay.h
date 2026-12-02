/*
 * gui_autostby_overlay.h — GUI Layer: navigationen for Auto Standby-advarslen (PRD FR-816, FR-882,
 * TIM-25, §9.35, §9.36).
 *
 * Ren, Legato-fri beslutningsmodel for overlayet autoStandbyWarning. Skærmmodulet (#21) poller
 * app_standby hvert tick, spørger modellen, hvad der skal ske, udfører det via gui_bridge og
 * kvitterer først, når skiftet er accepteret (GUIBRIDGE_OK). Ved BUSY kvitteres der ikke, og samme
 * handling kommer igen næste tick ([D333] #192).
 *
 * Mekanismen er [D333] gui_auto_timeout_overlay @ fe1787d (stigende kant viser overlayet, faldende
 * kant viser action). Helios-forskelle:
 *  - §9.35: Når overlayet vises, sætter skærmmodulet baglyset til 100 % og stopper T_DIM
 *    (AppDisplay_BeginOverlayHold).
 *  - §9.36: Annulleres advarslen, mens menuen var åben, kører den normale menu-exit (FR-882), før
 *    action vises. Om menuen var åben, huskes, når overlayet vises.
 *  - Udløber nedtællingen i stedet, viser modellen action uden menu-exit som [D333]. Sluk-sekvensen
 *    ejer så skærmen, og en menu-exit ville genskrive niveauet og hæve mute midt i sluk.
 *
 * Modellen spørges kun i normal drift (RUNNING). Uden for normal drift ejer opstart, standby og
 * AC-fejlskærmene skærmen (FR-830). Rækkefølge i skærmmodulets tick (#21):
 *   1. Er svc_power ikke i RUNNING, kaldes GuiAutostbyOverlay_Init, og GetAction spørges ikke.
 *      Så kan en sluk midt i advarslen aldrig give en menu-exit, og ved næste RUNNING starter
 *      modellen uden et gammelt "vist".
 *   2. Ellers GetAction(AppStandby_IsWarningActive(), AppStandby_IsExpired()), udfør via
 *      gui_bridge, og Confirm ved GUIBRIDGE_OK.
 * Ved SHOW kaldes AppDisplay_BeginOverlayHold, og ved EXIT_VIA_MENU AppAudioCtrl_MenuExit før
 * skiftet til action (ShowScreenThen).
 *
 * Nedtællingen skrives kun til widgetet, når sekundtallet ændres (NFR-020):
 * GuiAutostbyOverlay_TakeSecondsChanged.
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
    GUIAUTOSTBYOVL_ACTION_NONE = 0,
    GUIAUTOSTBYOVL_ACTION_SHOW,            /* vis overlayet, og hold baglyset på 100 % */
    GUIAUTOSTBYOVL_ACTION_EXIT_TO_ACTION,  /* vis action */
    GUIAUTOSTBYOVL_ACTION_EXIT_VIA_MENU,   /* kør menu-exit (FR-882), og vis så action */
} GuiAutostbyOverlay_Action_t;

/* Nulstil: overlayet er ikke vist. */
void GuiAutostbyOverlay_Init(void);

/* Hvad skal der ske nu? Ren forespørgsel uden sideeffekt.
 *   warn    = AppStandby_IsWarningActive()
 *   expired = AppStandby_IsExpired() (nedtællingen er udløbet, og sluk er anmodet) */
GuiAutostbyOverlay_Action_t GuiAutostbyOverlay_GetAction(bool warn, bool expired);

/* Kvittér en udført handling (efter GUIBRIDGE_OK). Ved SHOW huskes menuOpen: true, når menuen
 * eller en undermenu var den aktuelle skærm, da overlayet blev vist. NONE ignoreres. */
void GuiAutostbyOverlay_Confirm(GuiAutostbyOverlay_Action_t done, bool menuOpen);

/* true, mens overlayet er vist (efter en kvitteret SHOW og før en kvitteret exit). */
bool GuiAutostbyOverlay_IsShown(void);

/* true netop, når secs afviger fra det sidst viste sekundtal, og så huskes secs. Den første
 * forespørgsel efter en kvitteret SHOW er altid true, så overlayet aldrig viser et tomt felt. */
bool GuiAutostbyOverlay_TakeSecondsChanged(uint32_t secs);
