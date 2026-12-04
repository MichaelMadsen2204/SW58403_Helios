/*
 * cfg_name_keyboard.h — Configuration Layer: qwerty-tastaturet til inputnavne (#10, PRD §4.10
 * omdøbning, §9.28, GUI-002).
 *
 * Kun en konstant (CONVENTIONS §1): tastaturets layout, række og kolonne → tegn. Tabellen er den
 * eneste kilde for tastaturets tegnsæt (beslutning på #10, 2026-12-02):
 *   - gui_name_edit slår tastetryk op i den (compile-time konstant, som GUI må læse),
 *   - svc_settings godtager præcis dens tegn i et gemt navn. Alt andet er korrupt EEPROM.
 * Tegnsættet er A–Z, 0–9, mellemrum, `. + ! ' # % & / ( ) = ? ~ < > $ ; : , - _ ^` og Å Æ Ø.
 *
 * Layoutet er Helios 1.0's cQwertyTable (Screen_Qwerty_Keypad.c:31-36): 6 rækker (3 alfa og 3 tal
 * og symboler) plus én tom række. En celle er et tegn, CFG_NAME_KEYBOARD_BACKSPACE eller '\0'
 * (ingen tast). Å, Æ og Ø er Windows-1252 (0xC5, 0xC6, 0xD8) som i 1.0.
 */
#pragma once

#include <stdint.h>

#define CFG_NAME_KEYBOARD_ROWS       7u     /* 6 brugte rækker + 1 tom (1.0: [7][12]) */
#define CFG_NAME_KEYBOARD_COLS       12u
#define CFG_NAME_KEYBOARD_BACKSPACE  '\b'   /* 0x08 (1.0 initQwerty), cellerne [2][10] og [5][10] */

extern const char k_CfgNameKeyboard_Layout[CFG_NAME_KEYBOARD_ROWS][CFG_NAME_KEYBOARD_COLS];
