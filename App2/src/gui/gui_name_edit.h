/*
 * gui_name_edit.h — GUI Layer: redigering af et inputnavn på qwertyScreen (PRD §4.10 omdøbning,
 * §9.28, GUI-002).
 *
 * Ren, Legato-fri tilstandsmaskine for én redigeringssession: et input (1–11) og en buffer på op
 * til GUINAMEEDIT_MAX_LEN tegn. Modulet slår tastetryk op i tastaturets layout (række og kolonne
 * → tegn, med backspace-cellerne), så opslag, tilføj, slet og grænsen på 8 tegn kan host-testes.
 * gui_qwerty og gui_rename_inputs (#21) leverer Legato-koden (cursor, tekstfelt og navigation).
 *
 * Mekanismen er [D333] gui_name_edit @ fe1787d. Layoutet er Helios 1.0's cQwertyTable
 * (Screen_Qwerty_Keypad.c:31-36), hvor Å, Æ og Ø allerede virker. Det ligger i
 * cfg/cfg_name_keyboard, som også er svc_settings' navnevalidering (#10). '%' er et almindeligt tegn
 * (§9.28): tastaturet er uændret, og navnet bruges aldrig som format (gui_text).
 *
 * Forskel fra [D333]: Helios har 11 input. OK med et tomt navn beholder det gamle navn, som i 1.0
 * (Screen_Qwerty_Keypad.c:118-129) og [D333] gui_qwerty: GuiNameEdit_CanCommit.
 *
 * Kontrakt til #21: Legatos setFromCStr rydder ikke strengen, når teksten er tom
 * (_leFixedString_SetFromCStr, legato_fixedstring.c:190). Når GuiNameEdit_GetCount() er 0 (sidste
 * tegn slettet), skal tekstfeltet derfor ryddes eksplicit, som 1.0 gør med editClear
 * (Screen_Qwerty_Keypad.c, updateQwerty, QWERTY_STATE_KEYPAD_CLICK).
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "cfg/cfg_settings.h"   /* kun compile-time konstanter (CONVENTIONS §1, undtagelsen) */

/* Et navn er EEPROM-blokkens længde (cfg_settings). */
#define GUINAMEEDIT_MAX_LEN   CFG_SETTINGS_NAME_LEN

typedef enum
{
    GUINAMEEDIT_NONE = 0,   /* tom eller ugyldig celle, eller grænsen er nået: bufferen er uændret */
    GUINAMEEDIT_CHANGED,    /* et tegn er tilføjet eller slettet */
} GuiNameEdit_Result_t;

/* Nulstil: ingen session, tom buffer. */
void GuiNameEdit_Init(void);

/* Begynd en session for input inp (1–11) med startnavnet initial. Højst MAX_LEN tegn kopieres, og
 * kopien stopper ved NUL (navnet i cfg_settings er ikke NUL-termineret). Et ugyldigt inp giver
 * target 0 (ingen session). */
void GuiNameEdit_Begin(uint8_t inp, const char* initial);

/* Inputtet, der redigeres (1–11). 0 = ingen session. */
uint8_t GuiNameEdit_GetTargetInput(void);

/* Et tryk på cellen (row, col): en backspace-celle sletter sidste tegn, ellers tilføjes cellens
 * tegn, hvis der er plads. */
GuiNameEdit_Result_t GuiNameEdit_Key(uint32_t row, uint32_t col);

/* Mellemrumsknappen. true, hvis der var plads. */
bool GuiNameEdit_Space(void);

/* Den redigerede tekst (altid NUL-termineret). */
const char* GuiNameEdit_GetText(void);

/* Antal tegn (0–MAX_LEN) = cursorens position. */
uint8_t GuiNameEdit_GetCount(void);

/* true, når OK må gemme navnet: der er en session, og navnet er ikke tomt (1.0). */
bool GuiNameEdit_CanCommit(void);
