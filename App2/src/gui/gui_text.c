/*
 * gui_text.c — tekstdannelse for skærmene (se gui_text.h).
 */
#include "gui_text.h"

#include <stdio.h>

#include "cfg/cfg_product.h"     /* kun compile-time konstanter (CONVENTIONS §1, undtagelsen) */
#include "cfg/cfg_settings.h"

#define GUITEXT_DISPMODE_MASK   CFG_SETTINGS_DISP_MODE_MASK
#define GUITEXT_AUTOSTBY_OFF    CFG_SETTINGS_AUTOSTBY_OFF
#define GUITEXT_AUTOSTBY_MAX_H  CFG_SETTINGS_AUTOSTBY_MAX_H

/* 1.0 ui_globals.c:54-59. Indekseret med 1.0's mode-koder (cfg_product). */
static const char* const k_DispModeText[CFG_PRODUCT_DISPMODE_COUNT] =
{
    [CFG_PRODUCT_DISPMODE_100]      = "100%",
    [CFG_PRODUCT_DISPMODE_75]       = "75%",
    [CFG_PRODUCT_DISPMODE_50]       = "50%",
    [CFG_PRODUCT_DISPMODE_25]       = "25%",
    [CFG_PRODUCT_DISPMODE_AUTO_OFF] = "AUTO OFF",
    [CFG_PRODUCT_DISPMODE_AUTO_DIM] = "AUTO DIM",
};

size_t GuiText_CopyName(char* dst, size_t dstSize, const char* name, size_t nameMax)
{
    if ((dst == NULL) || (dstSize == 0u))
    {
        return 0u;
    }
    size_t n = 0u;
    if (name != NULL)
    {
        while ((n < nameMax) && (n < (dstSize - 1u)) && (name[n] != '\0'))
        {
            dst[n] = name[n];   /* data, aldrig format (§9.28) */
            ++n;
        }
    }
    dst[n] = '\0';
    return n;
}

const char* GuiText_DispMode(uint8_t dispMode)
{
    uint8_t m = (uint8_t)(dispMode & GUITEXT_DISPMODE_MASK);
    if (m >= CFG_PRODUCT_DISPMODE_COUNT)
    {
        m = CFG_PRODUCT_DISPMODE_100;
    }
    return k_DispModeText[m];
}

/* snprintf's resultat som længde: negativ giver 0, og en afkortning giver dstSize − 1. */
static size_t Clip(int rc, size_t dstSize)
{
    if (rc < 0)
    {
        return 0u;
    }
    return ((size_t)rc < dstSize) ? (size_t)rc : (dstSize - 1u);
}

size_t GuiText_AutoStandby(char* dst, size_t dstSize, uint8_t hours)
{
    if ((dst == NULL) || (dstSize == 0u))
    {
        return 0u;
    }
    if ((hours == GUITEXT_AUTOSTBY_OFF) || (hours > GUITEXT_AUTOSTBY_MAX_H))
    {
        return Clip(snprintf(dst, dstSize, "%s", "OFF"), dstSize);
    }
    return Clip(snprintf(dst, dstSize, "%u h", (unsigned)hours), dstSize);
}

size_t GuiText_Seconds(char* dst, size_t dstSize, uint32_t secs)
{
    if ((dst == NULL) || (dstSize == 0u))
    {
        return 0u;
    }
    return Clip(snprintf(dst, dstSize, "%lu", (unsigned long)secs), dstSize);
}
