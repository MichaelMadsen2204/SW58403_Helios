/*
 * gui_autostby_overlay.c — navigation for Auto Standby-advarslen (se gui_autostby_overlay.h).
 *
 * Ren tilstand uden Legato: om overlayet er vist, om menuen var åben, da det blev vist, og det
 * sidst viste sekundtal.
 */
#include "gui_autostby_overlay.h"

static bool     s_shown;
static bool     s_menuWasOpen;
static bool     s_secsValid;   /* false: næste TakeSecondsChanged er altid true */
static uint32_t s_lastSecs;

void GuiAutostbyOverlay_Init(void)
{
    s_shown       = false;
    s_menuWasOpen = false;
    s_secsValid   = false;
    s_lastSecs    = 0u;
}

GuiAutostbyOverlay_Action_t GuiAutostbyOverlay_GetAction(bool warn, bool expired)
{
    if (warn && !s_shown)
    {
        return GUIAUTOSTBYOVL_ACTION_SHOW;
    }
    if (!warn && s_shown)
    {
        /* Udløb: sluk ejer skærmen, så ingen menu-exit. Annullering: §9.36. */
        if (!expired && s_menuWasOpen)
        {
            return GUIAUTOSTBYOVL_ACTION_EXIT_VIA_MENU;
        }
        return GUIAUTOSTBYOVL_ACTION_EXIT_TO_ACTION;
    }
    return GUIAUTOSTBYOVL_ACTION_NONE;
}

void GuiAutostbyOverlay_Confirm(GuiAutostbyOverlay_Action_t done, bool menuOpen)
{
    switch (done)
    {
        case GUIAUTOSTBYOVL_ACTION_SHOW:
            s_shown       = true;
            s_menuWasOpen = menuOpen;
            s_secsValid   = false;
            break;
        case GUIAUTOSTBYOVL_ACTION_EXIT_TO_ACTION:
        case GUIAUTOSTBYOVL_ACTION_EXIT_VIA_MENU:
            s_shown       = false;
            s_menuWasOpen = false;
            break;
        case GUIAUTOSTBYOVL_ACTION_NONE:
        default:
            break;
    }
}

bool GuiAutostbyOverlay_IsShown(void)
{
    return s_shown;
}

bool GuiAutostbyOverlay_TakeSecondsChanged(uint32_t secs)
{
    if (s_secsValid && (secs == s_lastSecs))
    {
        return false;
    }
    s_secsValid = true;
    s_lastSecs  = secs;
    return true;
}
