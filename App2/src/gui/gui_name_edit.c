/*
 * gui_name_edit.c — redigering af et inputnavn (se gui_name_edit.h).
 *
 * Layoutet er 1.0's cQwertyTable og ligger i cfg/cfg_name_keyboard (#10), så tastaturet og
 * valideringen af gemte navne i svc_settings bruger samme tabel.
 */
#include "gui_name_edit.h"

#include <stddef.h>

#include "cfg/cfg_name_keyboard.h"   /* compile-time konstant (CONVENTIONS §1, undtagelsen) */


#define GUINAMEEDIT_MIN_INP    1u
#define GUINAMEEDIT_MAX_INP    CFG_SETTINGS_INPUT_COUNT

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
    if ((row >= CFG_NAME_KEYBOARD_ROWS) || (col >= CFG_NAME_KEYBOARD_COLS))
    {
        return GUINAMEEDIT_NONE;
    }
    char c = k_CfgNameKeyboard_Layout[row][col];
    if (c == '\0')
    {
        return GUINAMEEDIT_NONE;
    }
    bool changed = (c == CFG_NAME_KEYBOARD_BACKSPACE) ? Backspace() : Append(c);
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
