/*
 * svc_system.c — system-indgange, AC-måling og systemhandlinger (se svc_system.h).
 *
 * Majoriteten er D333's SvcSystem_MeasureAcVariant (svc_system.c:68-113 @ fe1787d): spacing
 * mellem samples, ikke efter det sidste, og ét fejl-sample kan aldrig vippe beslutningen.
 * Mapping: AC_RESULT = true ⇒ LOW-net (1.0 ac_check.h:43-49).
 */
#include "svc_system.h"
#include "drv/drv_sysio.h"
#include "drv/drv_i2c2.h"
#include "drv/drv_i2c3.h"
#include "drv/drv_uart1.h"
#include "cfg/cfg_product.h"

/* Bit 30-31 af RCON bærer ingen information (§4.12, WDT-004, WDT-005). */
#define SVCSYSTEM_RCON_INFO_MASK   0x3FFFFFFFu

/* Antal sande samples ud af SVCSYSTEM_AC_SAMPLE_COUNT fra en AC-indgang. */
static uint8_t CountTrueSamples(bool (*read)(void))
{
    uint8_t votes = 0u;

    for (uint8_t i = 0u; i < SVCSYSTEM_AC_SAMPLE_COUNT; ++i)
    {
        if (read())
        {
            ++votes;
        }
        if ((i + 1u) < SVCSYSTEM_AC_SAMPLE_COUNT)
        {
            // CONVENTION-EXCEPTION: NFR-011, område 2 — AC-målingen (FR-108) venter blokerende
            // mellem samples, i alt (SAMPLE_COUNT − 1) × SPACING ≈ 800 µs pr. måling. Den kører
            // før ON1 og i gentjekket på fejlskærmen, ikke i normal drift (svar 2026-12-02 på #13.2).
            // PRD's NFR-011/område 2 er endnu ikke rettet til at nævne den (PRD-listen i DAYLOG).
            DrvSysio_AcSampleDelayUs(SVCSYSTEM_AC_SAMPLE_SPACING_US);
        }
    }
    return votes;
}

static bool IsMajority(uint8_t votes)
{
    return ((uint32_t)votes * 2u) > SVCSYSTEM_AC_SAMPLE_COUNT;
}

uint8_t SvcSystem_MeasureAcVariant(void)
{
    return IsMajority(CountTrueSamples(DrvSysio_GetAcResult)) ? CFG_PRODUCT_VOLTAGE_LOW
                                                               : CFG_PRODUCT_VOLTAGE_HIGH;
}

bool SvcSystem_MeasureLeftSupplyPresent(void)
{
    return IsMajority(CountTrueSamples(DrvSysio_GetAcReset));
}

void SvcSystem_ApplyVoltageRelay(uint8_t variant)
{
    DrvSysio_SetSpRelay(variant == CFG_PRODUCT_VOLTAGE_LOW);
}

void SvcSystem_SetStatusLed(bool on)        { DrvSysio_SetOnStbyLed(on); }

bool SvcSystem_IsLink12VActive(void)        { return DrvSysio_GetLink12V(); }
bool SvcSystem_IsOnOffButtonPressed(void)   { return DrvSysio_GetOnOffButton(); }
bool SvcSystem_IsBootloaderRequested(void)  { return DrvSysio_GetActivateBootloader(); }
void SvcSystem_SetIrSource(bool front)      { DrvSysio_SetIrSource(front); }
void SvcSystem_InitControlBus(void)         { DrvI2C2_Init(); }
void SvcSystem_InitVolumeBus(void)          { DrvI2C3_Init(); }
void SvcSystem_SoftwareReset(void)          { DrvSysio_SoftwareReset(); }

void SvcSystem_EnterDeepSleep(void)
{
    /* accepteret-tab: en død TX giver timeout, og sleep går alligevel i gang. Linjen er diagnostik,
       og standby må ikke afhænge af UART'en. */
    (void)DrvUart1_DrainTx();
    DrvSysio_EnterDeepSleep();
}

void SvcSystem_IdleArm(void)
{
    /* accepteret-tab: som ved deep sleep. */
    (void)DrvUart1_DrainTx();
    DrvSysio_IdleArm();
}

void SvcSystem_IdleWait(void)               { DrvSysio_IdleWait(); }
bool SvcSystem_IdleWoken(void)              { return DrvSysio_IdleWoken(); }
void SvcSystem_IdleDisarm(void)             { DrvSysio_IdleDisarm(); }
void SvcSystem_ResetToBootloader(void)      { DrvSysio_ResetToBootloader(); }

void SvcSystem_CaptureResetCause(void)      { DrvSysio_CaptureResetCause(); }

uint32_t SvcSystem_GetResetRcon(void)
{
    return DrvSysio_GetResetCauseRaw() & SVCSYSTEM_RCON_INFO_MASK;
}

SvcSystem_ResetCause_t SvcSystem_GetResetCause(void)
{
    return SvcSystem_ClassifyReset(SvcSystem_GetResetRcon());
}

SvcSystem_ResetCause_t SvcSystem_ClassifyReset(uint32_t rcon)
{
    if ((rcon & (DRVSYSIO_RCON_DMTO | DRVSYSIO_RCON_WDTO)) != 0u)
    {
        return SVCSYSTEM_RESET_WATCHDOG;
    }
    if ((rcon & DRVSYSIO_RCON_DPSLP) != 0u)
    {
        return SVCSYSTEM_RESET_DEEP_SLEEP;   /* før POR: opvågningen kan også sætte POR (BNK-04) */
    }
    if ((rcon & (DRVSYSIO_RCON_POR | DRVSYSIO_RCON_BOR)) != 0u)
    {
        return SVCSYSTEM_RESET_POWER_ON;
    }
    if ((rcon & DRVSYSIO_RCON_EXTR) != 0u)
    {
        return SVCSYSTEM_RESET_MCLR;
    }
    if ((rcon & DRVSYSIO_RCON_SWR) != 0u)
    {
        return SVCSYSTEM_RESET_SOFTWARE;
    }
    return SVCSYSTEM_RESET_UNKNOWN;
}
