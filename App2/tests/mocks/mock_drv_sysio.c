/*
 * mock_drv_sysio.c — host-implementation af drv/drv_sysio.h (se mock_drv_sysio.h).
 */
#include "mock_drv_sysio.h"

static bool                 s_level[MOCKDRVSYSIO_PIN_COUNT];
static uint32_t             s_writeCount[MOCKDRVSYSIO_PIN_COUNT];
static MockDrvSysio_Event_t s_log[MOCKDRVSYSIO_LOG_SIZE];
static uint32_t             s_eventCount;

static void Record(MockDrvSysio_Pin_t pin, bool level)
{
    s_level[pin] = level;
    s_writeCount[pin]++;
    if (s_eventCount < MOCKDRVSYSIO_LOG_SIZE)
    {
        s_log[s_eventCount].pin   = pin;
        s_log[s_eventCount].level = level;
    }
    s_eventCount++;
}

void MockDrvSysio_Reset(void)
{
    for (uint32_t i = 0u; i < (uint32_t)MOCKDRVSYSIO_PIN_COUNT; i++)
    {
        s_level[i]      = false;
        s_writeCount[i] = 0u;
    }
    s_eventCount = 0u;
}

bool MockDrvSysio_GetLevel(MockDrvSysio_Pin_t pin)          { return s_level[pin]; }
uint32_t MockDrvSysio_GetWriteCount(MockDrvSysio_Pin_t pin) { return s_writeCount[pin]; }
uint32_t MockDrvSysio_GetEventCount(void)                   { return s_eventCount; }

MockDrvSysio_Event_t MockDrvSysio_GetEvent(uint32_t index)
{
    MockDrvSysio_Event_t none = { MOCKDRVSYSIO_PIN_COUNT, false };
    if ((index >= s_eventCount) || (index >= MOCKDRVSYSIO_LOG_SIZE))
    {
        return none;
    }
    return s_log[index];
}

void DrvSysio_SetDpsRelay(bool on)         { Record(MOCKDRVSYSIO_PIN_DPS_RELAY, on); }
void DrvSysio_SetSoftStart(bool on)        { Record(MOCKDRVSYSIO_PIN_SOFT_START, on); }
void DrvSysio_SetTouchReset(bool asserted) { Record(MOCKDRVSYSIO_PIN_TOUCH_RESET, asserted); }
void DrvSysio_SetDispOnStby(bool on)       { Record(MOCKDRVSYSIO_PIN_DISP_ON_STBY, on); }
void DrvSysio_SetOnStbyLed(bool on)        { Record(MOCKDRVSYSIO_PIN_ONSTBY_LED, on); }
void DrvSysio_SetGadLogo(bool on)          { Record(MOCKDRVSYSIO_PIN_GAD_LOGO, on); }
