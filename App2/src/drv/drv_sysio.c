/*
 * drv_sysio.c — system-GPIO'er til power-sekvensen på target (se drv_sysio.h).
 *
 * Target-only: bygges kun i MPLAB-projektet. Host-tests linker tests/mocks/mock_drv_sysio.c.
 * Mønstret er porteret fra [D333] `SW_U3_REBUILD/firmware/src/drv/drv_sysio.c` @ fe1787d, med
 * Helios' pins fra App2's MCC-pintabel (plib_gpio.h).
 *
 * Polariteterne er Helios 1.0's (App/src, tag v1.0):
 *  - DPS_RELAY_ON_OFF, SOFT_START_ON_OFF, GLCD_DISP_ON_STBY, ONSTBY_LED, GAD_LOGO: Set = til.
 *  - DRV_TOUCH_PIN_RESET: aktiv lav. Set slipper touch-controlleren, Clear holder den i reset
 *    (MCC's drv_touch_controller.c: Assert = Clear).
 *  - SP_RELAY: Set = LOW-net (ac_check.c: VoltageLow => SP_RELAY_Set).
 *  - IR_SOURCE: Set = frontpanelets modtager (Screen_IR_Source_Setup.c:19, On_Off_Control.c:625).
 *  - AC_RESULT: 1 = LOW-net (ac_check.h:40-41).
 *  - AC_RESET: aktiv høj, 1 = venstre forsyning til stede (ac_check.h:45).
 *  - ON_OFF_BUTTON: aktiv høj, 1 = trykket (On_Off_Control.c:274).
 *  - LINK_12V: aktiv lav (On_Off_Control.c:110).
 *  - ACTIVATE_BOOTLOADER (RA5) og IO_EXP_INT: aktiv lav.
 */
#include "drv_sysio.h"

#include "definitions.h"   /* Harmony: pin-makroer, CORETIMER_DelayUs, SYSKEY/RSWRST */
#include <sys/kmem.h>      /* KVA0_TO_KVA1 */

/* drv_sysio.h må ikke inkludere Harmony, så RCON-bitsene står der som tal. Her tjekkes de mod DFP'en. */
_Static_assert(DRVSYSIO_RCON_POR      == _RCON_POR_MASK,      "drv_sysio: RCON.POR");
_Static_assert(DRVSYSIO_RCON_BOR      == _RCON_BOR_MASK,      "drv_sysio: RCON.BOR");
_Static_assert(DRVSYSIO_RCON_IDLE     == _RCON_IDLE_MASK,     "drv_sysio: RCON.IDLE");
_Static_assert(DRVSYSIO_RCON_SLEEP    == _RCON_SLEEP_MASK,    "drv_sysio: RCON.SLEEP");
_Static_assert(DRVSYSIO_RCON_WDTO     == _RCON_WDTO_MASK,     "drv_sysio: RCON.WDTO");
_Static_assert(DRVSYSIO_RCON_DMTO     == _RCON_DMTO_MASK,     "drv_sysio: RCON.DMTO");
_Static_assert(DRVSYSIO_RCON_SWR      == _RCON_SWR_MASK,      "drv_sysio: RCON.SWR");
_Static_assert(DRVSYSIO_RCON_EXTR     == _RCON_EXTR_MASK,     "drv_sysio: RCON.EXTR");
_Static_assert(DRVSYSIO_RCON_CMR      == _RCON_CMR_MASK,      "drv_sysio: RCON.CMR");
_Static_assert(DRVSYSIO_RCON_DPSLP    == _RCON_DPSLP_MASK,    "drv_sysio: RCON.DPSLP");
_Static_assert(DRVSYSIO_RCON_VBAT     == _RCON_VBAT_MASK,     "drv_sysio: RCON.VBAT");
_Static_assert(DRVSYSIO_RCON_VBPOR    == _RCON_VBPOR_MASK,    "drv_sysio: RCON.VBPOR");
_Static_assert(DRVSYSIO_RCON_BCFGFAIL == _RCON_BCFGFAIL_MASK, "drv_sysio: RCON.BCFGFAIL");
_Static_assert(DRVSYSIO_RCON_BCFGERR  == _RCON_BCFGERR_MASK,  "drv_sysio: RCON.BCFGERR");
_Static_assert(DRVSYSIO_RCON_HVDCORE  == _RCON_HVDCORE_MASK,  "drv_sysio: RCON.HVDCORE");

static bool     s_resetCaptured;   /* RCON er læst og ryddet i denne boot */
static uint32_t s_resetCauseRaw;   /* RCON, som den stod før rydningen */

/* --- Udgange --- */

void DrvSysio_SetDpsRelay(bool on)
{
    if (on) { DPS_RELAY_ON_OFF_Set(); } else { DPS_RELAY_ON_OFF_Clear(); }
}

void DrvSysio_SetSoftStart(bool on)
{
    if (on) { SOFT_START_ON_OFF_Set(); } else { SOFT_START_ON_OFF_Clear(); }
}

void DrvSysio_SetTouchReset(bool asserted)
{
    /* Aktiv lav: Clear holder touch-controlleren i reset. */
    if (asserted) { DRV_TOUCH_PIN_RESET_Clear(); } else { DRV_TOUCH_PIN_RESET_Set(); }
}

void DrvSysio_SetDispOnStby(bool on)
{
    if (on) { GLCD_DISP_ON_STBY_Set(); } else { GLCD_DISP_ON_STBY_Clear(); }
}

void DrvSysio_SetOnStbyLed(bool on)
{
    if (on) { ONSTBY_LED_Set(); } else { ONSTBY_LED_Clear(); }
}

void DrvSysio_SetGadLogo(bool on)
{
    if (on) { GAD_LOGO_Set(); } else { GAD_LOGO_Clear(); }
}

void DrvSysio_SetSpRelay(bool on)
{
    if (on) { SP_RELAY_Set(); } else { SP_RELAY_Clear(); }
}

void DrvSysio_SetIrSource(bool front)
{
    if (front) { IR_SOURCE_Set(); } else { IR_SOURCE_Clear(); }
}

/* --- Indgange (logisk niveau) --- */

bool DrvSysio_GetAcResult(void)           { return AC_RESULT_Get() != 0u; }
bool DrvSysio_GetAcReset(void)            { return AC_RESET_Get() != 0u; }
bool DrvSysio_GetLink12V(void)            { return LINK_12V_Get() == 0u; }            /* aktiv lav */
bool DrvSysio_GetOnOffButton(void)        { return ON_OFF_BUTTON_Get() != 0u; }
bool DrvSysio_GetActivateBootloader(void) { return ACTIVATE_BOOTLOADER_Get() == 0u; } /* aktiv lav */
bool DrvSysio_GetIoExpInt(void)           { return IO_EXP_INT_Get() == 0u; }          /* aktiv lav */

void DrvSysio_AcSampleDelayUs(uint32_t us)
{
    /* Blokerende, kun til AC-majoriteten (8 × 100 µs, NFR-011-undtagelse), som D333's svc_system. */
    CORETIMER_DelayUs(us);
}

/* --- Systemhandlinger --- */

#define DRVSYSIO_SYSKEY_LOCK      0x00000000UL
#define DRVSYSIO_SYSKEY_UNLOCK1   0xAA996655UL
#define DRVSYSIO_SYSKEY_UNLOCK2   0x556699AAUL

/* KONTRAKT med BTL 1.0 (PRD §4.13): skal matche BTL/src/config/default/bootloader/
 * bootloader_common.h (BTL_TRIGGER_RAM_START, BTL_TRIGGER_LEN = 16 B og mønstret i sram[0..3]).
 * Et forkert mønster eller en forkert adresse får håndtrykket til at fejle tavst (#22). */
#define DRVSYSIO_BTL_PATTERN      0x5048434DUL
#define DRVSYSIO_BTL_RAM_START    KVA0_TO_KVA1(0x80000000UL)   /* ucachet alias, ingen cache-flush */
#define DRVSYSIO_BTL_WORDS        4u

/* --- Reset-årsag (PRD §4.12, WDT-005) --- */

void DrvSysio_CaptureResetCause(void)
{
    if (s_resetCaptured)
    {
        return;   /* årsagen er allerede ryddet, så en ny læsning ville give 0 */
    }
    s_resetCauseRaw = RCON;
    RCONCLR         = DRVSYSIO_RCON_CAUSE_MASK;   /* ellers slæber bits med ind i næste boot ([D333] §8) */
    s_resetCaptured = true;
}

uint32_t DrvSysio_GetResetCauseRaw(void)
{
    return s_resetCauseRaw;
}

void DrvSysio_SoftwareReset(void)
{
    /* SYSKEY-unlock og RSWRST, som 1.0's APP_SystemReset (App/src/config/default/user.h). */
    SYSKEY = DRVSYSIO_SYSKEY_LOCK;
    SYSKEY = DRVSYSIO_SYSKEY_UNLOCK1;
    SYSKEY = DRVSYSIO_SYSKEY_UNLOCK2;
    RSWRSTSET = _RSWRST_SWRST_MASK;
    (void)RSWRST;   /* læsningen udløser resettet */
    for (;;)
    {
        /* returnerer ikke: resettet kommer inden for få cykler */
    }
}

void DrvSysio_ResetToBootloader(void)
{
    volatile uint32_t* ram = (volatile uint32_t*)DRVSYSIO_BTL_RAM_START;
    for (uint32_t i = 0u; i < DRVSYSIO_BTL_WORDS; ++i)
    {
        ram[i] = DRVSYSIO_BTL_PATTERN;
    }
    DrvSysio_SoftwareReset();
}

/* --- Standby (FR-120) --- */

/* Sat af INT0 eller knappens CN under IDLE. Ryddes kun af IdleArm i main-loopen. */
static volatile bool s_idleWake;

/* #51 fund 3: et vækkende interrupt, der bliver færdigt mellem løkkens tjek og WAIT, sætter sit
 * flag, men intet nyt interrupt vækker bagefter. IPL kan ikke lukke vinduet, for et interrupt med
 * prioritet <= CPU'ens vækker ikke fra IDLE (PIC32 FRM DS61130F §10.4.1). En periodisk SYS_TIME-
 * callback vækker i stedet, så løkken tjekker flagene igen. Det giver racen et loft på denne
 * periode (før: SYS_TIME's halve periode, ca. 28,6 s). Kun i IDLE, aldrig i deep sleep. */
#define DRV_SYSIO_IDLE_RECHECK_MS  (10U)

static SYS_TIME_HANDLE s_idleRecheckTimer = SYS_TIME_HANDLE_INVALID;

static void DrvSysio_IdleRecheckCb(uintptr_t context)
{
    (void)context;   /* NFR-010: intet arbejde. Interruptet i sig selv er vækningen */
}

static void DrvSysio_Int0Isr(EXTERNAL_INT_PIN pin, uintptr_t context)
{
    (void)pin;
    (void)context;
    s_idleWake = true;   /* NFR-010: kun et flag. plib'en har ryddet INT0IF */
}

static void DrvSysio_ButtonCnIsr(GPIO_PIN pin, uintptr_t context)
{
    (void)pin;
    (void)context;
    s_idleWake = true;   /* NFR-010: kun et flag. plib'en har læst porten og ryddet CNJIF */
}

/* INT0 på den valgte flanke med et ryddet flag, så en gammel flanke ikke vækker med det samme. */
static void DrvSysio_ArmInt0(bool risingEdge)
{
    EVIC_ExternalInterruptDisable(EXTERNAL_INT_0);
    (void)EVIC_ExternalInterruptCallbackRegister(EXTERNAL_INT_0, DrvSysio_Int0Isr, (uintptr_t)0);   /* ingen-fejlsti: false kun ved ugyldig pin, og INT0 er MCC's egen */
    if (risingEdge) { INTCONSET = _INTCON_INT0EP_MASK; } else { INTCONCLR = _INTCON_INT0EP_MASK; }
    EVIC_SourceStatusClear(INT_SOURCE_EXTERNAL_0);
    EVIC_ExternalInterruptEnable(EXTERNAL_INT_0);
}

void DrvSysio_EnterDeepSleep(void)
{
    DrvSysio_ArmInt0(false);   /* faldende: knap, IR eller link bliver aktiv (1.0 On_Off_Control.c:1175) */
    // CONVENTION-EXCEPTION: NFR-011, område 2 — selve sleep-kaldet er PRD §4.1's navngivne
    // undtagelse. Opvågning fra deep sleep er et reset, så kaldet vender normalt ikke tilbage.
    POWER_LowPowerModeEnter(LOW_POWER_DEEP_SLEEP_MODE);
}

void DrvSysio_IdleArm(void)
{
    s_idleWake = false;
    DrvSysio_ArmInt0(true);    /* stigende: linket slippes (beslutning 2026-12-03, #18 5c) */
    (void)GPIO_PinInterruptCallbackRegister(ON_OFF_BUTTON_PIN, DrvSysio_ButtonCnIsr, (uintptr_t)0);   /* ingen-fejlsti: false kun ved ugyldig pin, og pinnen er MCC's egen */
    (void)ON_OFF_BUTTON_Get();  /* CN kører i mismatch-tilstand: læs porten, så kun en ny flanke tæller */
    EVIC_SourceStatusClear(INT_SOURCE_CHANGE_NOTICE_J);
    ON_OFF_BUTTON_InterruptEnable();
    /* Fejler registreringen (ingen ledig SYS_TIME-plads), gælder det gamle loft. Løkken er korrekt
       uden den, kun langsommere i racen. */
    s_idleRecheckTimer = SYS_TIME_CallbackRegisterMS(DrvSysio_IdleRecheckCb, (uintptr_t)0,
                                                     DRV_SYSIO_IDLE_RECHECK_MS, SYS_TIME_PERIODIC);
}

void DrvSysio_IdleWait(void)
{
    // CONVENTION-EXCEPTION: NFR-011, område 2 — selve sleep-kaldet er PRD §4.1's navngivne
    // undtagelse. IDLE vender tilbage ved det næste interrupt.
    POWER_LowPowerModeEnter(LOW_POWER_IDLE_MODE);
}

bool DrvSysio_IdleWoken(void)
{
    return s_idleWake;   /* én bool-læsning er atomar */
}

void DrvSysio_IdleDisarm(void)
{
    if (s_idleRecheckTimer != SYS_TIME_HANDLE_INVALID)
    {
        (void)SYS_TIME_TimerDestroy(s_idleRecheckTimer);   /* ingen-fejlsti: fejler kun ved ugyldigt handle, som er udelukket her */
        s_idleRecheckTimer = SYS_TIME_HANDLE_INVALID;
    }
    ON_OFF_BUTTON_InterruptDisable();
    EVIC_ExternalInterruptDisable(EXTERNAL_INT_0);
    INTCONCLR = _INTCON_INT0EP_MASK;
}
