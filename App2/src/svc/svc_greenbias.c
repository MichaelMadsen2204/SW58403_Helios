/*
 * svc_greenbias.c — green bias på U26 (se svc_greenbias.h).
 */
#include "svc_greenbias.h"
#include "cfg/cfg_product.h"
#include "cfg/cfg_volume.h"
#include "drv/drv_mbexp.h"

static bool    s_written;   /* et mønster er skrevet med succes i denne tænd-cyklus */
static uint8_t s_pattern;   /* det senest skrevne mønster */

uint8_t SvcGreenBias_PatternFor(uint8_t level, bool isAv, uint8_t setting)
{
    const uint8_t lvl = isAv ? (uint8_t)CFG_VOLUME_AV_INDEX : level;
    uint8_t lowMax;
    uint8_t midMax;

    if (setting == 0u)
    {
        lowMax = CFG_PRODUCT_GB0_LOW_MAX;
        midMax = CFG_PRODUCT_GB0_MID_MAX;
    }
    else if (setting == 1u)
    {
        lowMax = CFG_PRODUCT_GB1_LOW_MAX;
        midMax = CFG_PRODUCT_GB1_MID_MAX;
    }
    else
    {
        return SVCGB_PATTERN_OFF;   /* 1.0's failsafe */
    }

    if (lvl <= lowMax)
    {
        return SVCGB_PATTERN_LOW;
    }
    if (lvl <= midMax)
    {
        return SVCGB_PATTERN_MID;
    }
    if (lvl <= CFG_PRODUCT_GB_HIGH_MAX)
    {
        return SVCGB_PATTERN_HIGH;
    }
    return SVCGB_PATTERN_OFF;
}

void SvcGreenBias_Init(void)
{
    s_written = false;
    s_pattern = SVCGB_PATTERN_OFF;
}

static SvcGreenBias_Status_t Write(uint8_t pattern)
{
    if (DrvMbexp_SetGreenBias(pattern) != DRVMBEXP_OK)
    {
        s_written = false;   /* næste Update skriver igen (shadowen i drv_mbexp står allerede) */
        return SVCGB_ERR_DRIVER;
    }
    s_written = true;
    s_pattern = pattern;
    return SVCGB_OK;
}

SvcGreenBias_Status_t SvcGreenBias_Update(uint8_t level, bool isAv, uint8_t setting)
{
    const uint8_t pattern = SvcGreenBias_PatternFor(level, isAv, setting);
    if (s_written && (pattern == s_pattern))
    {
        return SVCGB_OK;
    }
    return Write(pattern);
}

SvcGreenBias_Status_t SvcGreenBias_SetOff(void)
{
    return Write(SVCGB_PATTERN_OFF);
}
