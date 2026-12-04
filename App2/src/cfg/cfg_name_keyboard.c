/*
 * cfg_name_keyboard.c — qwerty-tastaturets layout (se cfg_name_keyboard.h).
 *
 * 1.0's cQwertyTable (Screen_Qwerty_Keypad.c:31-36). 1.0 satte backspace-cellerne [2][10] og
 * [5][10] til 0x08 i initQwerty. Her står de i tabellen, så der ikke skal rettes efter init
 * (CONVENTIONS §5). Å, Æ og Ø skrives som hex-escapes, så tabellen ikke afhænger af kildefilens
 * tegnsæt (1.0-filen er Windows-1252, denne er UTF-8, NFR-017).
 */
#include "cfg_name_keyboard.h"

const char k_CfgNameKeyboard_Layout[CFG_NAME_KEYBOARD_ROWS][CFG_NAME_KEYBOARD_COLS] =
{
    "QWERTYUIOP\xC5",      /* [0][10] = Å */
    "ASDFGHJKL\xC6\xD8",   /* [1][9] = Æ, [1][10] = Ø */
    " ZXCVBNM. \b",        /* [2][10] = backspace */
    "1234567890+",
    "!'#%&/()=?~",         /* [4][3] = '%' (§9.28) */
    "<>$;:,.-_^\b",        /* [5][10] = backspace */
    "",
};
