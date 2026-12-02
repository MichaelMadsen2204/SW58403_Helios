/*
 * gui_text.h — GUI Layer: tekster, som skærmene viser, bygget uden Legato (PRD §3.3, §4.10,
 * NFR-021, GUI-002, §9.28).
 *
 * Ren, host-testbar tekstdannelse. Skærmmodulerne (#21) lægger resultatet i en leFixedString med
 * setFromCStr. Regler:
 *  - §9.28: Et inputnavn er data og aldrig et format. 1.0 brugte navnet som format i sprintf
 *    (Screen_SimpleView.c:51, :92), så et navn med '%' gav udefineret adfærd. Her kopieres navnet
 *    med længdegrænse, og '%' er et almindeligt tegn.
 *  - NFR-021: Kapaciteten til leFixedString_Constructor afledes af bufferen med GUITEXT_CAPACITY
 *    og skrives aldrig som et tal.
 *  - GUI-002: Teksterne her holder sig inden for de fonte, der viser dem. Testen har kildens
 *    tegnsæt og fontens intervaller side om side.
 *  - Tom tekst: Legatos setFromCStr rydder ikke strengen ved længde 0 (_leFixedString_SetFromCStr,
 *    legato_fixedstring.c:190). Kontrakt til #21: Et tomt navn (GuiText_CopyName giver 0) skal
 *    ryddes eksplicit på widgetet, som 1.0's editClear (Screen_Qwerty_Keypad.c, updateQwerty).
 *
 * Alle funktioner er rene og main-loop only.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

/* GUI-002 ([D333] #115): tegnsættet for hver dynamisk tekst. Testen låser, at teksterne holder sig
 * inden for det. Krav til #21: Fonten, der viser teksten, skal have glyffer til alle tegn i sættet,
 * enten via et interval i Composer eller via en designtidsstreng.
 *  - Display-mode: avenir48 (0x20, 0x23–0x5A) dækker sættet.
 *  - Auto Standby: 'h' (0x68) ligger uden for avenir48. Labelens font skal have 'h', ellers
 *    forsvinder det tavst, som i [D333] #115.
 *  - Nedtællingen: kun cifre. */
#define GUITEXT_DISPMODE_CHARSET   "0123456789% AUTOFDIM"
#define GUITEXT_AUTOSTBY_CHARSET   "0123456789OF h"
#define GUITEXT_SECONDS_CHARSET    "0123456789"

/* NFR-021: elementantallet i en buffer (fx leChar buf[9] giver 9). Kun til arrays, ikke pegere. */
#define GUITEXT_CAPACITY(buf)   (sizeof(buf) / sizeof((buf)[0]))

/* Kopiér et inputnavn som data (§9.28). name har højst nameMax bytes og er ikke nødvendigvis
 * NUL-termineret (EEPROM-blokken er 8 bytes uden terminator, cfg_settings). Kopien stopper ved
 * NUL, ved nameMax eller ved dstSize − 1 og er altid NUL-termineret. Returnerer antal kopierede
 * tegn. dst == NULL eller dstSize == 0 giver 0 uden skrivning, og name == NULL giver "". */
size_t GuiText_CopyName(char* dst, size_t dstSize, const char* name, size_t nameMax);

/* Display-modens tekst (1.0 ui_globals.c:54-59): "100%", "75%", "50%", "25%", "AUTO OFF" og
 * "AUTO DIM". Simple view-bitten maskeres væk. En ugyldig mode giver "100%", som app_display
 * også viser. Strengen er statisk. */
const char* GuiText_DispMode(uint8_t dispMode);

/* Auto Standby-indstillingen (FR-815, [D333] gui_auto_standby): "OFF" for 0, ellers "N h" for
 * 1–10. Over 10 er OFF, som i app_standby. Returnerer snprintf's længde (afkortet, hvis dst er
 * for lille). dst == NULL eller dstSize == 0 giver 0. */
size_t GuiText_AutoStandby(char* dst, size_t dstSize, uint8_t hours);

/* Nedtællingen på advarslen (FR-816): sekundtallet uden enhed, fx "30". */
size_t GuiText_Seconds(char* dst, size_t dstSize, uint32_t secs);
