/*
 * app_boot.c — boot-beslutningen efter opvågning (se app_boot.h).
 *
 * 1.0's initAmp/wakeUp blokerede i CORETIMER_DelayMs (50 ms for linket, 20 ms for knap og link) og
 * så kun noise-guarden, når wakeUp blev kaldt igen (§9.6). Her er hvert trin en tilstand med et
 * tidsstempel, og guarden ses i hvert tick.
 */
#include "app_boot.h"
#include "app_link12v.h"
#include "app_ir.h"
#include "svc/svc_system.h"
#include "svc/svc_debounce.h"
#include "drv/drv_time.h"

typedef enum
{
    APPBOOT_STATE_IDLE = 0,       /* ingen beslutning i gang, eller den er truffet */
    APPBOOT_STATE_LINK_CONFIRM,   /* trin 1: venter på andet link-sample */
    APPBOOT_STATE_SEARCH,         /* trin 2: søger en årsag inden for noise-guarden */
} AppBoot_State_t;

static AppBoot_State_t    s_state;
static AppBoot_Decision_t s_decision;
static AppBoot_Cause_t    s_cause;
static uint32_t           s_sinceMs;   /* start af det aktuelle trin */
static SvcDebounce_t      s_button;

void AppBoot_Init(void)
{
    s_state    = APPBOOT_STATE_IDLE;
    s_decision = APPBOOT_DECISION_NONE;
    s_cause    = APPBOOT_CAUSE_NONE;
    s_sinceMs  = DrvTime_NowMs();
    SvcDebounce_Init(&s_button, SVCDEBOUNCE_T_BUTTON_MS, 0u, SVCDEBOUNCE_EDGE_RISING, false,
                     s_sinceMs);
}

static void Decide(AppBoot_Decision_t decision, AppBoot_Cause_t cause)
{
    s_state    = APPBOOT_STATE_IDLE;
    s_decision = decision;
    s_cause    = cause;
}

static void EnterSearch(uint32_t now)
{
    s_state    = APPBOOT_STATE_SEARCH;
    s_decision = APPBOOT_DECISION_PENDING;
    s_cause    = APPBOOT_CAUSE_NONE;
    s_sinceMs  = now;   /* noise-guarden armeres her (1.0 NoiseGuard_Arm) */
    /* Startniveau ikke trykket: en knap, der allerede holdes ved opvågningen, tæller efter 20 ms. */
    SvcDebounce_Init(&s_button, SVCDEBOUNCE_T_BUTTON_MS, 0u, SVCDEBOUNCE_EDGE_RISING, false, now);
}

void AppBoot_BeginAfterReset(void)
{
    uint32_t now = DrvTime_NowMs();

    if (SvcSystem_IsLink12VActive())
    {
        s_state    = APPBOOT_STATE_LINK_CONFIRM;
        s_decision = APPBOOT_DECISION_PENDING;
        s_cause    = APPBOOT_CAUSE_NONE;
        s_sinceMs  = now;
    }
    else
    {
        EnterSearch(now);   /* også uden DSINT0, efter beslutningen på #13.3 */
    }
}

void AppBoot_BeginAfterIdle(void)
{
    EnterSearch(DrvTime_NowMs());
}

static void TickSearch(bool irPowerOn, uint32_t now)
{
    bool buttonOn = (SvcDebounce_Update(&s_button, SvcSystem_IsOnOffButtonPressed(), now)
                     == SVCDEBOUNCE_RISING);

    /* 1.0's rækkefølge i wakeUp: IR, knap, link. En årsag vinder over guarden i samme tick. */
    if (irPowerOn)
    {
        Decide(APPBOOT_DECISION_ON, APPBOOT_CAUSE_IR);
    }
    else if (buttonOn)
    {
        Decide(APPBOOT_DECISION_ON, APPBOOT_CAUSE_BUTTON);
    }
    else if (AppLink12v_WantsOn())
    {
        Decide(APPBOOT_DECISION_ON, APPBOOT_CAUSE_LINK);
    }
    else if ((uint32_t)(now - s_sinceMs) >= APPBOOT_NOISE_GUARD_MS)
    {
        Decide(APPBOOT_DECISION_SLEEP, APPBOOT_CAUSE_NONE);   /* støjopvågning (§9.6) */
    }
    else
    {
        /* Ingen årsag endnu, og guarden løber stadig. */
    }
}

void AppBoot_Tick(bool irPowerOn)
{
    uint32_t now = DrvTime_NowMs();

    switch (s_state)
    {
        case APPBOOT_STATE_LINK_CONFIRM:
            if ((uint32_t)(now - s_sinceMs) >= APPBOOT_LINK_CONFIRM_MS)
            {
                if (SvcSystem_IsLink12VActive())
                {
                    Decide(APPBOOT_DECISION_ON, APPBOOT_CAUSE_LINK);
                }
                else
                {
                    EnterSearch(now);   /* uanset vækkekilde, efter beslutningen på #13.3 */
                }
            }
            break;

        case APPBOOT_STATE_SEARCH:
            TickSearch(irPowerOn, now);
            break;

        case APPBOOT_STATE_IDLE:
        default:
            break;
    }
}

AppBoot_Decision_t AppBoot_GetDecision(void)
{
    return s_decision;
}

AppBoot_Cause_t AppBoot_GetCause(void)
{
    return s_cause;
}

AppBoot_Standby_t AppBoot_StandbyMode(void)
{
    /* Også et link, der er aktivt på pinnen, men ikke debounced endnu: INT0 er lav i begge tilfælde.
       Var det en glitch, sover søgningen efter noise-guarden (#51 fund 1). */
    if (AppLink12v_WantsOn() || (!AppLink12v_IsBlocked() && SvcSystem_IsLink12VActive()))
    {
        return APPBOOT_STANDBY_AWAKE;
    }
    return (AppLink12v_IsBlocked() && AppLink12v_IsActive()) ? APPBOOT_STANDBY_IDLE
                                                             : APPBOOT_STANDBY_DEEP_SLEEP;
}

void AppBoot_EnterStandby(void)
{
    AppBoot_Standby_t mode = AppBoot_StandbyMode();

    if (mode == APPBOOT_STANDBY_AWAKE)
    {
        /* Ingen sleep: søgningen nedenfor ser linket og tænder (FR-121). */
    }
    else if (mode == APPBOOT_STANDBY_IDLE)
    {
        AppIr_SetReceiverEnabled(true);
        SvcSystem_IdleArm();
        /* #51 fund 2: armeringen rydder flagene, så en flanke før den er tabt. Et vækkende niveau,
           der allerede er der efter armeringen, vækker derfor med det samme. Kun linket: en knap,
           der holdes, skal slippes og trykkes igen, så et langt tryk på sluk ikke tænder igen
           (beslutning 2026-12-04). */
        bool alreadyWaking = !SvcSystem_IsLink12VActive();
        while (!alreadyWaking && !SvcSystem_IdleWoken() && !AppIr_HasPendingFrame())
        {
            // CONVENTION-EXCEPTION: NFR-011, område 2 — selve sleep-kaldet er PRD §4.1's navngivne
            // undtagelse. Løkken ligger kun i IDLE og fortsætter ved et vækkeflag (NFR-010).
            SvcSystem_IdleWait();
        }
        SvcSystem_IdleDisarm();
    }
    else
    {
        AppIr_SetReceiverEnabled(false);
        SvcSystem_EnterDeepSleep();
        /* Kun her, hvis deep sleep ikke blev indtaget: vågen igen, så enheden kan tændes. */
        AppIr_SetReceiverEnabled(true);
    }
    AppBoot_BeginAfterIdle();
}
