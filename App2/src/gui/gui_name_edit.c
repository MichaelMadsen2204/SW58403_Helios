/*
 * gui_name_edit.c — redigering af et inputnavn (se gui_name_edit.h).
 *
 * Layoutet er 1.0's cQwertyTable (Screen_Qwerty_Keypad.c:31-36): 6 rækker (3 alfa og 3 tal og
 * symboler) plus én tom række. 1.0 satte backspace-cellerne [2][10] og [5][10] til 0x08 i
 * initQwerty. Her står de som '\b' i tabellen, så der ikke skal rettes efter init (CONVENTIONS §5).
 * Å, Æ og Ø er Windows-1252 (0xC5, 0xC6, 0xD8) og skrives som hex-escapes, så tabellen ikke
 * afhænger af kildefilens tegnsæt (1.0-filen er Windows-1252, denne er UTF-8, NFR-017).
 */
#include "gui_name_edit.h"

#include <stddef.h>

#include "cfg/cfg_settings.h"   /* kun compile-time konstanter (CONVENTIONS §1, undtagelsen) */

_Static_assert(GUINAMEEDIT_MAX_LEN == CFG_SETTINGS_NAME_LEN,
               "navnegrænsen i editoren skal være EEPROM-blokkens 8 bytes");

#define GUINAMEEDIT_ROWS       7u     /* 6 brugte rækker + 1 tom (1.0: [7][12]) */
#define GUINAMEEDIT_COLS       12u
#define GUINAMEEDIT_BACKSPACE  '\b'   /* 0x08 (1.0 initQwerty) */
#define GUINAMEEDIT_MIN_INP    1u
#define GUINAMEEDIT_MAX_INP    CFG_SETTINGS_INPUT_COUNT

static const char k_Layout[GUINAMEEDIT_ROWS][GUINAMEEDIT_COLS] =
{
    "QWERTYUIOP\xC5",      /* [0][10] = Å */
    "ASDFGHJKL\xC6\xD8",   /* [1][9] = Æ, [1][10] = Ø */
    " ZXCVBNM. \b",        /* [2][10] = backspace */
    "1234567890+",
    "!'#%&/()=?~",         /* [4][3] = '%' (§9.28) */
    "<>$;:,.-_^\b",        /* [5][10] = backspace */
    "",
};

static char    s_buf[GUINAMEEDIT_MAX_LEN + 1u];   /* +1 til NUL */
static uint8_t s_count;
static uint8_t s_target;                          /* 1–11, 0 = ingen session */

void GuiNameEdit_Init(void)
{
    s_buf[0] = '\0';
    s_count  = 0u;
    s_target = 0u;
}

void GuiNameEdit_Begin(uint8_t inp, const char* initial)
{
    s_count = 0u;
    if (initial != NULL)
    {
        while ((s_count < GUINAMEEDIT_MAX_LEN) && (initial[s_count] != '\0'))
        {
            s_buf[s_count] = initial[s_count];
            s_count++;
        }
    }
    s_buf[s_count] = '\0';
    s_target = ((inp >= GUINAMEEDIT_MIN_INP) && (inp <= GUINAMEEDIT_MAX_INP)) ? inp : 0u;
}

uint8_t GuiNameEdit_GetTargetInput(void)
{
    return s_target;
}

static bool Backspace(void)
{
    if (s_count == 0u)
    {
        return false;
    }
    s_count--;
    s_buf[s_count] = '\0';
    return true;
}

static bool Append(char c)
{
    if (s_count >= GUINAMEEDIT_MAX_LEN)
    {
        return false;
    }
    s_buf[s_count] = c;
    s_count++;
    s_buf[s_count] = '\0';
    return true;
}

GuiNameEdit_Result_t GuiNameEdit_Key(uint32_t row, uint32_t col)
{
    if ((row >= GUINAMEEDIT_ROWS) || (col >= GUINAMEEDIT_COLS))
    {
        return GUINAMEEDIT_NONE;
    }
    char c = k_Layout[row][col];
    if (c == '\0')
    {
        return GUINAMEEDIT_NONE;
    }
    bool changed = (c == GUINAMEEDIT_BACKSPACE) ? Backspace() : Append(c);
    return changed ? GUINAMEEDIT_CHANGED : GUINAMEEDIT_NONE;
}

bool GuiNameEdit_Space(void)
{
    return Append(' ');
}

const char* GuiNameEdit_GetText(void)
{
    return s_buf;
}

uint8_t GuiNameEdit_GetCount(void)
{
    return s_count;
}

bool GuiNameEdit_CanCommit(void)
{
    return (s_target != 0u) && (s_count > 0u);
}
