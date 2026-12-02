/*
 * svc_input.c — Helios' input-relæer, −6 dB og inputregler (se svc_input.h).
 *
 * Relæbit-logikken er 1.0's (`MB_IOexp_U26_Control.c:405-433`): analogt input n = bit n−1,
 * digitale = bit 6. −6 dB på input 4 og 5 (`:477`). Den digitale DAC-kæde (FR-203) er svc_dac's.
 */
#include "svc_input.h"
#include "drv/drv_mbexp.h"

static bool InRange(uint8_t inp)
{
    return (inp >= SVCINPUT_FIRST_INP) && (inp <= SVCINPUT_MAXINP_DAC);
}

static SvcInput_Status_t FromDrv(DrvMbexp_Status_t st)
{
    return (st == DRVMBEXP_OK) ? SVCINPUT_OK : SVCINPUT_ERR_I2C;
}

bool SvcInput_IsDigital(uint8_t inp)
{
    return inp >= CFG_PRODUCT_FIRST_DIGITAL_INP;
}

bool SvcInput_NeedsAnalogMuteSequence(uint8_t fromInp, uint8_t toInp)
{
    if (fromInp == toInp)
    {
        return false;                  /* genvalg gør intet (§9.23) */
    }
    /* Kun digital → digital springer den analoge sekvens over (FR-202). */
    return !(SvcInput_IsDigital(fromInp) && SvcInput_IsDigital(toInp));
}

uint8_t SvcInput_GetMaxInp(bool phonoPresent, bool dacPresent)
{
    if (dacPresent)
    {
        return SVCINPUT_MAXINP_DAC;
    }
    return phonoPresent ? SVCINPUT_MAXINP_PHONO : SVCINPUT_MAXINP_ANALOG;
}

bool SvcInput_IsAvailable(uint8_t inp, bool phonoPresent, bool dacPresent)
{
    if (!InRange(inp))
    {
        return false;
    }
    if (inp == CFG_PRODUCT_INPUT_PHONO)
    {
        return phonoPresent;
    }
    if (SvcInput_IsDigital(inp))
    {
        return dacPresent;
    }
    return true;
}

uint8_t SvcInput_ValidateAtPowerOn(uint8_t inp, bool phonoPresent, bool dacPresent)
{
    return SvcInput_IsAvailable(inp, phonoPresent, dacPresent) ? inp : SVCINPUT_FIRST_INP;
}

uint8_t SvcInput_RelayMask(uint8_t inp)
{
    if (!InRange(inp))
    {
        return 0u;
    }
    return SvcInput_IsDigital(inp) ? (uint8_t)SVCINPUT_DIGITAL_RELAY
                                   : (uint8_t)(1u << (inp - 1u));
}

bool SvcInput_HasMinus6dB(uint8_t inp)
{
    return (inp == SVCINPUT_MINUS6DB_INP_A) || (inp == SVCINPUT_MINUS6DB_INP_B);
}

SvcInput_Status_t SvcInput_Select(uint8_t inp)
{
    if (!InRange(inp))
    {
        return SVCINPUT_ERR_PARAM;
    }
    return FromDrv(DrvMbexp_SetMinus6dB(SvcInput_HasMinus6dB(inp)));
}

SvcInput_Status_t SvcInput_OpenRelays(void)
{
    return FromDrv(DrvMbexp_SetInputRelay(0u));
}

SvcInput_Status_t SvcInput_CloseRelay(uint8_t inp)
{
    if (!InRange(inp))
    {
        return SVCINPUT_ERR_PARAM;
    }
    return FromDrv(DrvMbexp_SetInputRelay(SvcInput_RelayMask(inp)));
}

SvcInput_Status_t SvcInput_LockOutputMute(void)
{
    return FromDrv(DrvMbexp_SetOutputMute(true));
}
