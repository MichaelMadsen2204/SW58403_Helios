/*
 * svc_power.c — tænd/sluk-tilstandsmaskine (se svc_power.h, #7).
 *
 * Mekanisme fra D333 SW_U3_REBUILD/firmware/src/svc/svc_power.c @ fe1787d: ét tidsstempel pr.
 * trin, Tick fremfører højst ét trin pr. kald, og alle varigheder måles wrap-sikkert som
 * (uint32_t)(nu - start) med DrvTime_NowMs() (NFR-011, NFR-014). Trin, rækkefølge og tider er
 * Helios 1.0's (PRD §4.1, §5).
 *
 * Afvigelser fra D333's mekanisme (PRD §4.1 "Krav til 2.0", §8, §9):
 *   - Trinene er Helios' ON1–ON8 og OFF1–OFF4, ikke D333's 7 + 4 (FR-100, FR-105). Helios har
 *     ingen lineær/switchmode-skift og intet PWR_DWN_OK-handshake (§4.1 OFF-sekvens).
 *   - RUNNING har to undertrin, 7 (ON7 holder 500 ms) og 8 (ON8). D333 går direkte til RUNNING
 *     med trin 0. RUNNING begynder ved ON7, som FR-107 kræver.
 *   - ON5's ventetid vælges af App via SvcPower_SetPhonoStabilization (FR-101: phono-modul og
 *     VALIDERET input 6, som først kendes efter App's moduldetektion og inputvalidering i ON5).
 *     D333 læste selv modulstatus og cfg i trin 5.
 *   - Ingen indstillings-load/-gem, expander-init eller mute i svc_power: drv_mbexp, svc_settings
 *     og svc_mute findes ikke endnu i App2. App udfører dem ved trin-indgang (se svc_power.h).
 *     Gem ved sluk gates af SvcPower_ShouldSaveOnOff (§9.8). D333's retry af sluk-mute og
 *     sluk-gem (#193, #230) følger derfor med de moduler, ikke med svc_power.
 *   - Ingen WDT-strobe under STOPPING: OFF-sekvensen blokerer ikke længere (legacy gjorde, D333
 *     strobede), og DMT clears af main-loopet (NFR-013).
 *   - Guards pr. sluk-årsag (FR-106, §9.22, FR-107) i stedet for D333's ERRORACK-undtagelse.
 *   - Ingen boot-fejl-/mismatch-display-funktioner endnu: AC-mismatch (FR-108, TIM-58) ejes af
 *     app_core og kommer med det issue.
 */
#include "svc_power.h"
#include "drv/drv_sysio.h"
#include "drv/drv_time.h"

static SvcPower_State_t     s_state;
static uint8_t              s_step;              /* se tabellen i svc_power.h */
static uint32_t             s_stepStartMs;       /* indgangstid for aktuelt trin */
static uint32_t             s_stepDurMs;         /* trinnets ventetid; 0 = intet næste trin */
static SvcPower_OffReason_t s_offReason;
static bool                 s_offFromRunning;    /* §9.8: OFF startede efter opstarten */
static bool                 s_phonoStab;         /* FR-101: ON5 venter T_STAB_PHONO */
static uint32_t             s_lastLogoBlinkMs;   /* TIM-52: seneste logo-skift under STARTING */
static bool                 s_logoOn;

void SvcPower_Init(void)
{
    s_state           = SVCPOWER_STANDBY;
    s_step            = 0u;
    s_stepStartMs     = 0u;
    s_stepDurMs       = 0u;
    s_offReason       = SVCPOWER_OFF_BUTTON;
    s_offFromRunning  = false;
    s_phonoStab       = false;
    s_lastLogoBlinkMs = 0u;
    s_logoOn          = false;
}

static uint32_t StabMs(void)
{
    return s_phonoStab ? SVCPOWER_T_STAB_PHONO_MS : SVCPOWER_T_STAB_MS;
}

static void SetLogo(bool on)
{
    s_logoOn = on;
    DrvSysio_SetGadLogo(on);
}

/* Gå ind i ON-trin n (legacy onOffSekvens, On_Off_Control.c:857-1100). */
static void EnterOnStep(uint8_t n)
{
    s_step        = n;
    s_stepStartMs = DrvTime_NowMs();

    switch (n)
    {
        case 1u:  /* ON1 (:857-906): DPS-relæ, touch ud af reset, display, logo-blink starter */
            DrvSysio_SetDpsRelay(true);
            DrvSysio_SetTouchReset(false);
            DrvSysio_SetDispOnStby(true);
            SetLogo(true);
            s_lastLogoBlinkMs = s_stepStartMs;
            s_stepDurMs = SVCPOWER_T_ON1_MS;
            break;

        case 2u:  /* ON2 (:908-915): Legato_Initialize = App */
            s_stepDurMs = SVCPOWER_T_ON2_MS;
            break;

        case 3u:  /* ON3 (:917-926): SOFT_START til; backlight-fade = App */
            DrvSysio_SetSoftStart(true);
            s_stepDurMs = SVCPOWER_T_ON3_MS;
            break;

        case 4u:  /* ON4 (:928-970): indstillinger, IR, expandere, tællere = App */
            s_stepDurMs = SVCPOWER_T_ON4_MS;
            break;

        case SVCPOWER_STEP_STABILIZE:  /* ON5 (:972-1055): moduler, DAC, input = App */
            s_stepDurMs = SVCPOWER_T_STAB_MS;   /* StabMs() læses i Tick, så App kan forlænge */
            break;

        case 6u:  /* ON6 (:1057-1066): backlight fader ud = App */
            s_stepDurMs = SVCPOWER_T_ON6_MS;
            break;

        case SVCPOWER_STEP_RUN_FIRST:  /* ON7 (:1068-1095): opstart slut, logo fast */
            s_state = SVCPOWER_RUNNING;
            SetLogo(true);
            s_stepDurMs = SVCPOWER_T_ON7_MS;
            break;

        default:  /* ON8 (:1096-1100): setDisplayIntensity = App. Sidste trin. */
            s_stepDurMs = 0u;
            break;
    }
}

/* Gå ind i OFF-trin n (legacy handleOffSekvens1, On_Off_Control.c:1101-1190). */
static void EnterOffStep(uint8_t n)
{
    s_step        = n;
    s_stepStartMs = DrvTime_NowMs();

    switch (n)
    {
        case 1u:  /* OFF1: mute, output-mute, gem (§9.8) og backlight 0 = App */
            s_stepDurMs = SVCPOWER_T_OFF1_MS;
            break;

        case 2u:  /* OFF2: forsyninger af, touch i reset, display, LED og logo slukkes */
            DrvSysio_SetSoftStart(false);
            DrvSysio_SetDpsRelay(false);
            DrvSysio_SetTouchReset(true);
            DrvSysio_SetDispOnStby(false);
            DrvSysio_SetOnStbyLed(false);
            SetLogo(false);
            s_stepDurMs = SVCPOWER_T_OFF2_MS;
            break;

        case SVCPOWER_STEP_OFF_STATUS:  /* OFF3: flag ryddes, "#0:00;", USB-kommandotilstand = App */
            s_stepDurMs = SVCPOWER_T_OFF3_MS;
            break;

        case 4u:  /* OFF4: IR fra, INT0-flag ryddes = App */
            s_stepDurMs = SVCPOWER_T_OFF4_MS;
            break;

        default:  /* sleep efter FR-120 = app_core, når den ser STANDBY */
            s_state     = SVCPOWER_STANDBY;
            s_step      = 0u;
            s_stepDurMs = 0u;
            break;
    }
}

void SvcPower_RequestOn(void)
{
    if (s_state != SVCPOWER_STANDBY)
    {
        return;
    }
    s_state     = SVCPOWER_STARTING;
    s_phonoStab = false;
    /* Halen af AC-checket ved match (On_Off_Control.c:1198-1241) er ON/STBY-LED til. Legacy går
     * videre til ON1 uden ventetid, så LED'en sættes her. SP_RELAY sætter app_core (FR-108). */
    DrvSysio_SetOnStbyLed(true);
    EnterOnStep(1u);
}

/* Er sluk-årsagen gyldig i den aktuelle tilstand? (FR-106, §9.22, FR-107) */
static bool IsOffAllowed(SvcPower_OffReason_t reason)
{
    bool starting  = (s_state == SVCPOWER_STARTING);
    bool running   = (s_state == SVCPOWER_RUNNING);
    /* powerOnFlg sættes i ON4 (§4.1); "i ON" for knap og IR betyder derfor fra ON4 (§9.22). */
    bool powerOn   = running || (starting && (s_step >= SVCPOWER_STEP_POWER_ON));

    switch (reason)
    {
        case SVCPOWER_OFF_BUTTON:
        case SVCPOWER_OFF_IR:
            return powerOn;

        case SVCPOWER_OFF_LINK:
            return starting || running;

        case SVCPOWER_OFF_LEFT_SUPPLY:
            /* Hele STARTING og RUNNING, også ON1-ON3, hvor legacy først poller fra ON4 (PRD §9.7).
             * "Én gang pr. ON-periode" holdes af tilstanden, for efter en accepteret sluk er vi i
             * STOPPING eller STANDBY til næste RequestOn. */
            return starting || running;

        case SVCPOWER_OFF_AUTO_STANDBY:
            return running;

        default:
            return false;
    }
}

void SvcPower_RequestOff(SvcPower_OffReason_t reason)
{
    if (!IsOffAllowed(reason))
    {
        return;
    }
    s_offReason      = reason;
    s_offFromRunning = (s_state == SVCPOWER_RUNNING);
    s_state          = SVCPOWER_STOPPING;
    EnterOffStep(1u);
}

void SvcPower_SetPhonoStabilization(bool phono)
{
    if ((s_state == SVCPOWER_STARTING) && (s_step == SVCPOWER_STEP_STABILIZE))
    {
        s_phonoStab = phono;
    }
}

void SvcPower_Tick(void)
{
    uint32_t now = DrvTime_NowMs();

    /* Logo blinker under hele opstarten, uafhængigt af de langt længere trin-tider (TIM-52). */
    if ((s_state == SVCPOWER_STARTING)
        && ((uint32_t)(now - s_lastLogoBlinkMs) >= SVCPOWER_LOGO_BLINK_MS))
    {
        SetLogo(!s_logoOn);
        s_lastLogoBlinkMs = now;
    }

    if ((s_state == SVCPOWER_STANDBY) || (s_stepDurMs == 0u))
    {
        return;   /* ingen sekvens i gang, eller ON8 er nået */
    }

    uint32_t durMs = (s_step == SVCPOWER_STEP_STABILIZE) && (s_state == SVCPOWER_STARTING)
                   ? StabMs() : s_stepDurMs;
    if ((uint32_t)(now - s_stepStartMs) < durMs)
    {
        return;   /* trinnets tid er ikke udløbet */
    }

    if (s_state == SVCPOWER_STOPPING)
    {
        EnterOffStep((uint8_t)(s_step + 1u));
    }
    else
    {
        EnterOnStep((uint8_t)(s_step + 1u));
    }
}

SvcPower_State_t     SvcPower_GetState(void)        { return s_state; }
uint8_t              SvcPower_GetStep(void)         { return s_step; }
bool                 SvcPower_IsStartupActive(void) { return s_state == SVCPOWER_STARTING; }
SvcPower_OffReason_t SvcPower_GetOffReason(void)    { return s_offReason; }
bool                 SvcPower_ShouldSaveOnOff(void) { return s_offFromRunning; }

bool SvcPower_IsUserControlAllowed(void)
{
    /* ON8 er RUNNINGs sidste trin og varer til sluk; RequestOff skifter straks til STOPPING. */
    return (s_state == SVCPOWER_RUNNING) && (s_step >= SVCPOWER_STEP_USER_CONTROL);
}
