/*
 * app_volrepeat.c — tryk-hold-gentagelse for volumen (se app_volrepeat.h).
 *
 * To tilstande: IDLE og HOLD. I HOLD udsendes et trin, når der er gået APPVOLREPEAT_T_FIRST_MS
 * (første gang) eller APPVOLREPEAT_T_REPEAT_MS (derefter) siden sidste trin. Legacy kørte det i
 * en SYS_TIME-callback (`screen_Action.c:197-293`); her er det tick-baseret (§9.1).
 */
#include "app_volrepeat.h"
#include "drv/drv_time.h"

typedef enum
{
    APPVOLREPEAT_STATE_IDLE = 0,
    APPVOLREPEAT_STATE_HOLD
} AppVolrepeat_State_t;

static AppVolrepeat_State_t s_state;
static uint32_t             s_lastStepMs;
static uint32_t             s_lastTouchMs;
static uint8_t              s_repeats;

void AppVolrepeat_Init(void)
{
    s_state = APPVOLREPEAT_STATE_IDLE;
    s_lastStepMs = 0u;
    s_lastTouchMs = 0u;
    s_repeats = 0u;
}

bool AppVolrepeat_Press(void)
{
    const uint32_t now = DrvTime_NowMs();
    s_state = APPVOLREPEAT_STATE_HOLD;
    s_lastStepMs = now;
    s_lastTouchMs = now;
    s_repeats = 0u;
    return true;                       /* ét trin ved tryk */
}

void AppVolrepeat_Touch(void)
{
    if (s_state == APPVOLREPEAT_STATE_HOLD)
    {
        s_lastTouchMs = DrvTime_NowMs();
    }
}

void AppVolrepeat_Stop(void) { s_state = APPVOLREPEAT_STATE_IDLE; }

bool AppVolrepeat_Tick(void)
{
    if (s_state != APPVOLREPEAT_STATE_HOLD)
    {
        return false;
    }

    const uint32_t now = DrvTime_NowMs();
    if ((uint32_t)(now - s_lastTouchMs) >= APPVOLREPEAT_T_NO_TOUCH_MS)
    {
        s_state = APPVOLREPEAT_STATE_IDLE;
        return false;
    }

    const uint32_t interval = (s_repeats == 0u) ? APPVOLREPEAT_T_FIRST_MS : APPVOLREPEAT_T_REPEAT_MS;
    if ((uint32_t)(now - s_lastStepMs) < interval)
    {
        return false;
    }

    s_lastStepMs = now;
    s_repeats++;
    if (s_repeats >= APPVOLREPEAT_MAX_REPEATS)
    {
        s_state = APPVOLREPEAT_STATE_IDLE;
    }
    return true;
}

bool AppVolrepeat_IsActive(void) { return s_state == APPVOLREPEAT_STATE_HOLD; }
