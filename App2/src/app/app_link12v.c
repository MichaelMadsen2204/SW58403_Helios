/*
 * app_link12v.c — politikken for 12V-linket (se app_link12v.h).
 *
 * 1.0 (On_Off_Control.c:113-231) havde to veje: en egen 30 ms-flankedetektor til sluk og 20 ms
 * CORETIMER-delays i wakeUp til tænd. Her er det én svc_debounce-instans med 20 ms op og 30 ms ned.
 * Blokeringen ophæves, når linket er stabilt inaktivt (debounced), ikke på ét råt sample som i 1.0
 * (:225-231), så et prel ikke kan ophæve den.
 */
#include "app_link12v.h"
#include "svc/svc_system.h"
#include "svc/svc_power.h"
#include "svc/svc_debounce.h"
#include "drv/drv_time.h"

static SvcDebounce_t    s_link;
static bool             s_blocked;
/* svc_power's tilstand ved forrige tick: en manuel sluk ses én gang, når STOPPING begynder. */
static SvcPower_State_t s_prevPowerState;

void AppLink12v_Init(void)
{
    SvcDebounce_Init(&s_link, SVCDEBOUNCE_T_LINK12V_RISE_MS, SVCDEBOUNCE_T_LINK12V_FALL_MS,
                     SVCDEBOUNCE_EDGE_BOTH, false, DrvTime_NowMs());
    s_blocked        = false;
    s_prevPowerState = SvcPower_GetState();
}

/* Knap, IR og Auto Standby er manuelle (FR-121, FR-107); link og venstre forsyning er ikke. */
static bool IsManualOff(SvcPower_OffReason_t reason)
{
    return (reason == SVCPOWER_OFF_BUTTON) || (reason == SVCPOWER_OFF_IR)
           || (reason == SVCPOWER_OFF_AUTO_STANDBY);
}

void AppLink12v_Tick(void)
{
    SvcDebounce_Event_t ev = SvcDebounce_Update(&s_link, SvcSystem_IsLink12VActive(), DrvTime_NowMs());

    if (ev == SVCDEBOUNCE_FALLING)
    {
        /* FR-106c: guarden (STARTING og RUNNING) ligger i svc_power; ellers ignoreres den. */
        SvcPower_RequestOff(SVCPOWER_OFF_LINK);
    }

    SvcPower_State_t st = SvcPower_GetState();   /* læst efter RequestOff (CONVENTIONS §3 form 2) */
    if ((st == SVCPOWER_STOPPING) && (s_prevPowerState != SVCPOWER_STOPPING)
        && IsManualOff(SvcPower_GetOffReason()) && SvcDebounce_GetLevel(&s_link))
    {
        s_blocked = true;
    }
    s_prevPowerState = st;

    if (!SvcDebounce_GetLevel(&s_link))
    {
        s_blocked = false;   /* linket har været inaktivt: næste aktive link må tænde */
    }
}

bool AppLink12v_IsActive(void)  { return SvcDebounce_GetLevel(&s_link); }
bool AppLink12v_IsBlocked(void) { return s_blocked; }
bool AppLink12v_WantsOn(void)   { return SvcDebounce_GetLevel(&s_link) && !s_blocked; }
