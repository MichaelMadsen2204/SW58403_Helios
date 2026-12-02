/*
 * gui_action_timeout.c — T_ACTIONVIEW (se gui_action_timeout.h).
 *
 * Ren tilstandsmaskine uden Legato og HW. Tiden måles som (uint32_t)(nu − start), så den er
 * wrap-sikker.
 */
#include "gui_action_timeout.h"

static bool     s_enabled;   /* simple view er slået til */
static bool     s_armed;     /* action vises */
static uint32_t s_lastMs;    /* seneste betjening eller armering */

void GuiActionTimeout_Init(void)
{
    s_enabled = false;
    s_armed   = false;
    s_lastMs  = 0u;
}

void GuiActionTimeout_SetReturnEnabled(bool enabled)
{
    s_enabled = enabled;
}

void GuiActionTimeout_Arm(uint32_t nowMs)
{
    s_armed  = true;
    s_lastMs = nowMs;
}

void GuiActionTimeout_Disarm(void)
{
    s_armed = false;
}

void GuiActionTimeout_NoteActivity(uint32_t nowMs)
{
    if (s_armed)
    {
        s_lastMs = nowMs;
    }
}

bool GuiActionTimeout_IsExpired(uint32_t nowMs)
{
    return s_enabled && s_armed && ((uint32_t)(nowMs - s_lastMs) >= GUIACTIONTIMEOUT_MS);
}
