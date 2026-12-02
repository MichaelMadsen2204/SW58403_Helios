/*
 * cfg_settings.c — RAM-model af brugerindstillingerne (se cfg_settings.h).
 */
#include "cfg_settings.h"
#include <string.h>

/* Default-navne for input 1–11, som 1.0's defaultInputNames (App/src/ui_globals.c:95). Et navn
   kortere end 8 tegn fyldes op med NUL, som 1.0's memcpy fra char[9] gør. */
static const char k_DefaultNames[CFG_SETTINGS_INPUT_COUNT][CFG_SETTINGS_NAME_LEN + 1u] =
{
    "INPUT1", "INPUT2", "INPUT3", "INPUT4", "INPUT5", "PHONO",
    "USB", "AES/EBU", "S/PDIF1", "S/PDIF2", "TOSLINK",
};

static CfgSettings_t s_model;
static bool          s_loaded;

void CfgSettings_Init(void)
{
    memset(&s_model, 0, sizeof(s_model));
    s_loaded = false;
}

void CfgSettings_BuildDefaults(CfgSettings_t* dst)
{
    if (dst == NULL)
    {
        return;
    }
    memset(dst, 0, sizeof(*dst));
    dst->curInp           = CFG_SETTINGS_DEFAULT_CURINP;
    dst->startLvl         = CFG_SETTINGS_DEFAULT_STARTLVL;
    dst->maxLvl           = CFG_SETTINGS_DEFAULT_MAXLVL;
    dst->balance          = CFG_SETTINGS_DEFAULT_BALANCE;
    dst->dispMode         = CFG_SETTINGS_DEFAULT_DISPMODE;
    dst->simpleView       = CFG_SETTINGS_DEFAULT_SIMPLEVIEW;
    dst->irSource         = CFG_SETTINGS_DEFAULT_IRSOURCE;
    dst->avInp            = CFG_SETTINGS_DEFAULT_AVINP;
    dst->pcmFilter        = CFG_SETTINGS_DEFAULT_PCMFILTER;
    dst->dsdLpFilter      = CFG_SETTINGS_DEFAULT_DSDLPFILTER;
    dst->digiGain         = CFG_SETTINGS_DEFAULT_DIGIGAIN;
    dst->pickupSel        = CFG_SETTINGS_DEFAULT_PICKUPSEL;
    dst->greenBias        = CFG_SETTINGS_DEFAULT_GREENBIAS;
    dst->autoStandbyHours = CFG_SETTINGS_DEFAULT_AUTOSTBY;
    for (uint8_t i = 0u; i < CFG_SETTINGS_LVLMATCH_COUNT; ++i)
    {
        dst->inpLvlMatch[i] = CFG_SETTINGS_DEFAULT_LVLMATCH;
    }
    for (uint8_t i = 0u; i < CFG_SETTINGS_INPUT_COUNT; ++i)
    {
        memcpy(dst->inputNames[i], k_DefaultNames[i], CFG_SETTINGS_NAME_LEN);
    }
}

void CfgSettings_LoadModel(const CfgSettings_t* src)
{
    if (src == NULL)
    {
        return;
    }
    s_model = *src;
}

const CfgSettings_t* CfgSettings_GetAll(void)
{
    return &s_model;
}

bool CfgSettings_IsLoaded(void)
{
    return s_loaded;
}

void CfgSettings_SetLoaded(bool loaded)
{
    s_loaded = loaded;
}

void CfgSettings_SetAutoStandbyHours(uint8_t v)
{
    s_model.autoStandbyHours = v;
}
