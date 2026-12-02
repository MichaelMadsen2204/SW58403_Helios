/*
 * gui_selector.h — GUI Layer: vælgerknapper tegnes ud fra modellen (PRD §3.3 GUI-001, §9.39,
 * FR-855).
 *
 * Én teknik for alle vælgerknapper, som [D333] (GUI-001): Knappen er ikke toggleable. Valget vises
 * ved at skifte released-image (valgt eller ikke valgt) ud fra modellens værdi, og det valgte valg
 * i en eksklusiv vælger er disabled. Visningen kalder aldrig setPressed, så OnShow og en ændring
 * udefra kører ingen handler. Kun et tryk ændrer modellen.
 *
 * Modulet beregner knappens tilstand som en ren funktion af modellen. Skærmmodulet (#21) lægger
 * den på widgetet (setReleasedImage og setEnabled), kun når skærmen er aktiv og kun ved ændring
 * (NFR-020).
 *
 * AV-skærmen (FR-855) er ikke eksklusiv: Input 3 og input 4 kan vælges samtidig. Handleren vender
 * bittet i modellen (GuiSelector_AvToggle), og knappen tegnes ud fra modellen. None rydder begge og
 * er deaktiveret, når intet er valgt.
 *
 * Alle funktioner er rene.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef struct
{
    bool selected;   /* vis "valgt"-billedet som released-image */
    bool enabled;    /* knappen kan trykkes */
} GuiSelector_Button_t;

/* Eksklusiv vælger (IR-kilde, display-mode, pickup, green bias, DSD-filter, digital gain, simple
 * view, inputvalg): knappen for buttonValue er valgt og disabled, når modellen har den værdi. */
GuiSelector_Button_t GuiSelector_Exclusive(uint8_t modelValue, uint8_t buttonValue);

/* AV-knappen for input 3 eller 4 (bit = CFG_SETTINGS_AV_INP3 eller _INP4): valgt, når bittet er
 * sat, og altid enabled (et nyt tryk fravælger). */
GuiSelector_Button_t GuiSelector_AvInput(uint8_t avMask, uint8_t bit);

/* None-knappen på AV-skærmen: valgt og disabled, når intet AV-input er valgt. */
GuiSelector_Button_t GuiSelector_AvNone(uint8_t avMask);

/* Handleren for input 3 eller 4: vend bittet. Et andet bit end INP3 eller INP4 ændrer intet.
 * Resultatet har kun AV-bits sat. */
uint8_t GuiSelector_AvToggle(uint8_t avMask, uint8_t bit);
