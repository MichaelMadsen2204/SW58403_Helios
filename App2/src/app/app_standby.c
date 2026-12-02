/*
 * app_standby.c — Auto Standby (se app_standby.h).
 *
 * Én tilstandsmaskine (CONVENTIONS §3). Alle varigheder måles som (uint32_t)(nu − start), så de
 * er wrap-sikre (drv_time.h).
 */
#include "app_standby.h"
#include "cfg/cfg_settings.h"
#include "svc/svc_settings.h"
#include "drv/drv_time.h"

_Static_assert(APPSTANDBY_WARN_MS < APPSTANDBY_MS_PER_HOUR,
               "advarslen skal være kortere end den korteste timeout");
_Static_assert(CFG_SETTINGS_AUTOSTBY_MAX_H <= (UINT32_MAX / APPSTANDBY_MS_PER_HOUR),
               "længste timeout i ms skal kunne stå i uint32_t");

typedef enum
{
    APPSTANDBY_STATE_IDLE = 0,   /* uden for RUNNING eller OFF: ingen nedtælling */
    APPSTANDBY_STATE_COUNTING,   /* nedtælling, ingen advarsel */
    APPSTANDBY_STATE_WARNING,    /* de sidste APPSTANDBY_WARN_MS */
    APPSTANDBY_STATE_EXPIRED,    /* sluk er anmodet; venter på at RUNNING ophører */
} AppStandby_State_t;

static AppStandby_State_t s_state;
static uint32_t           s_baselineMs;        /* nedtællingen måles herfra */
static uint32_t           s_secondsRemaining;  /* kun i WARNING */
/* Udskudt anmodning (§3 form 1). Sættes af NoteActivity, forbruges og ryddes i hvert Tick. */
static bool               s_activityPending;

void AppStandby_Init(void)
{
    s_state            = APPSTANDBY_STATE_IDLE;
    s_baselineMs       = 0u;
    s_secondsRemaining = 0u;
    s_activityPending  = false;
}

static uint8_t Normalize(uint8_t hours)
{
    return (hours > CFG_SETTINGS_AUTOSTBY_MAX_H) ? CFG_SETTINGS_AUTOSTBY_OFF : hours;
}

void AppStandby_SetTimeoutHours(uint8_t hours)
{
    CfgSettings_SetAutoStandbyHours(Normalize(hours));
    /* En ændring er selv en betjening og giver et fuldt nyt vindue, uanset kilde (GUI, IR, UART).
       Ellers kunne en kortere timeout end den allerede forløbne tid slukke straks (#10). */
    AppStandby_NoteActivity();
}

uint8_t AppStandby_GetTimeoutHours(void)
{
    return Normalize(CfgSettings_GetAll()->autoStandbyHours);
}

SvcSettings_Status_t AppStandby_Save(void)
{
    return SvcSettings_SavePage0();
}

void AppStandby_NoteActivity(void)
{
    s_activityPending = true;
}

bool AppStandby_Tick(bool isRunning)
{
    const uint32_t now      = DrvTime_NowMs();
    const uint8_t  hours    = AppStandby_GetTimeoutHours();
    const bool     activity = s_activityPending;
    s_activityPending = false;

    if (!isRunning || (hours == CFG_SETTINGS_AUTOSTBY_OFF))
    {
        s_state            = APPSTANDBY_STATE_IDLE;
        s_secondsRemaining = 0u;
        return false;
    }

    if (s_state == APPSTANDBY_STATE_EXPIRED)
    {
        return false;   /* én sluk-anmodning pr. RUNNING-periode, som [D333] */
    }

    /* Indtræden i RUNNING eller ny betjening: fuldt vindue fra nu. */
    if ((s_state == APPSTANDBY_STATE_IDLE) || activity)
    {
        s_baselineMs = now;
        s_state      = APPSTANDBY_STATE_COUNTING;
    }

    const uint32_t elapsed   = (uint32_t)(now - s_baselineMs);
    const uint32_t timeoutMs = (uint32_t)hours * APPSTANDBY_MS_PER_HOUR;

    if (elapsed >= timeoutMs)
    {
        s_state            = APPSTANDBY_STATE_EXPIRED;
        s_secondsRemaining = 0u;
        return true;
    }
    /* timeoutMs ≥ 1 t ≫ APPSTANDBY_WARN_MS, så subtraktionen kan ikke løbe under 0. */
    if (elapsed >= (timeoutMs - APPSTANDBY_WARN_MS))
    {
        const uint32_t remMs = timeoutMs - elapsed;
        s_secondsRemaining   = (remMs + (APPSTANDBY_MS_PER_SEC - 1u)) / APPSTANDBY_MS_PER_SEC;
        s_state              = APPSTANDBY_STATE_WARNING;
    }
    else
    {
        s_secondsRemaining = 0u;
        s_state            = APPSTANDBY_STATE_COUNTING;
    }
    return false;
}

bool AppStandby_IsWarningActive(void)
{
    return s_state == APPSTANDBY_STATE_WARNING;
}

bool AppStandby_IsExpired(void)
{
    return s_state == APPSTANDBY_STATE_EXPIRED;
}

uint32_t AppStandby_GetSecondsRemaining(void)
{
    return s_secondsRemaining;
}
