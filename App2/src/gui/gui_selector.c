/*
 * gui_selector.c — vælgerknapper ud fra modellen (se gui_selector.h).
 */
#include "gui_selector.h"

#include "cfg/cfg_settings.h"   /* kun AV-bitkoderne (compile-time, CONVENTIONS §1) */

static bool IsAvBit(uint8_t bit)
{
    return (bit == CFG_SETTINGS_AV_INP3) || (bit == CFG_SETTINGS_AV_INP4);
}

GuiSelector_Button_t GuiSelector_Exclusive(uint8_t modelValue, uint8_t buttonValue)
{
    GuiSelector_Button_t b;
    b.selected = (modelValue == buttonValue);
    b.enabled  = !b.selected;
    return b;
}

GuiSelector_Button_t GuiSelector_AvInput(uint8_t avMask, uint8_t bit)
{
    GuiSelector_Button_t b;
    b.selected = IsAvBit(bit) && ((avMask & bit) != 0u);
    b.enabled  = true;
    return b;
}

GuiSelector_Button_t GuiSelector_AvNone(uint8_t avMask)
{
    GuiSelector_Button_t b;
    b.selected = ((avMask & CFG_SETTINGS_AV_MASK) == 0u);
    b.enabled  = !b.selected;
    return b;
}

uint8_t GuiSelector_AvToggle(uint8_t avMask, uint8_t bit)
{
    uint8_t m = (uint8_t)(avMask & CFG_SETTINGS_AV_MASK);
    if (IsAvBit(bit))
    {
        m = (uint8_t)(m ^ bit);
    }
    return m;
}
