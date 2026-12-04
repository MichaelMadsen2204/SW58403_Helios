/*
 * mock_drv_sysio.c — host-implementation af drv/drv_sysio.h (se mock_drv_sysio.h).
 */
#include "mock_drv_sysio.h"

static bool                 s_level[MOCKDRVSYSIO_PIN_COUNT];
static uint32_t             s_writeCount[MOCKDRVSYSIO_PIN_COUNT];
static MockDrvSysio_Event_t s_log[MOCKDRVSYSIO_LOG_SIZE];
static uint32_t             s_eventCount;

/* En kø af samples for én indgang, foran et fast niveau. */
typedef struct
{
    bool     samples[MOCKDRVSYSIO_SAMPLE_QUEUE_SIZE];
    uint32_t count;
    uint32_t next;
    bool     steady;
    uint32_t reads;
} SampleInput_t;

static SampleInput_t s_acResult;
static SampleInput_t s_acReset;
static bool          s_link12V;
static bool          s_onOffButton;
static bool          s_activateBootloader;
static bool          s_ioExpInt;
static uint32_t      s_acDelayCount;
static uint32_t      s_acDelayLastUs;
static uint32_t      s_softwareResetCount;
static uint32_t      s_bootloaderResetCount;
static uint32_t      s_idleWakeAfter;
static uint32_t      s_deepSleepCount;
static uint32_t      s_idleArmCount;
static uint32_t      s_idleWaitCount;
static uint32_t      s_idleWaitsSinceArm;
static uint32_t      s_idleDisarmCount;
static bool          s_idleArmed;
static bool          s_idleWoken;
static uint32_t      s_resetCauseRaw;
static uint32_t      s_resetCaptureCount;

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

static void SampleReset(SampleInput_t* in, bool steady)
{
    in->count  = 0u;
    in->next   = 0u;
    in->steady = steady;
    in->reads  = 0u;
}

static void SampleQueue(SampleInput_t* in, const bool* samples, uint32_t count)
{
    in->count = 0u;
    in->next  = 0u;
    for (uint32_t i = 0u; (i < count) && (i < MOCKDRVSYSIO_SAMPLE_QUEUE_SIZE); i++)
    {
        in->samples[i] = samples[i];
        in->count++;
    }
}

static bool SampleRead(SampleInput_t* in)
{
    in->reads++;
    if (in->next < in->count)
    {
        return in->samples[in->next++];
    }
    return in->steady;
}

void MockDrvSysio_Reset(void)
{
    s_idleWakeAfter     = 0u;
    s_deepSleepCount    = 0u;
    s_idleArmCount      = 0u;
    s_idleWaitCount     = 0u;
    s_idleWaitsSinceArm = 0u;
    s_idleDisarmCount   = 0u;
    s_idleArmed         = false;
    s_idleWoken         = false;
    for (uint32_t i = 0u; i < (uint32_t)MOCKDRVSYSIO_PIN_COUNT; i++)
    {
        s_level[i]      = false;
        s_writeCount[i] = 0u;
    }
    s_eventCount = 0u;

    SampleReset(&s_acResult, false);   /* HIGH-net */
    SampleReset(&s_acReset, true);     /* venstre forsyning til stede */
    s_link12V              = false;
    s_onOffButton          = false;
    s_activateBootloader   = false;
    s_ioExpInt             = false;
    s_acDelayCount         = 0u;
    s_acDelayLastUs        = 0u;
    s_softwareResetCount   = 0u;
    s_bootloaderResetCount = 0u;
    s_resetCauseRaw        = 0u;
    s_resetCaptureCount    = 0u;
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

void MockDrvSysio_SetAcResult(bool level)             { s_acResult.steady = level; }
void MockDrvSysio_SetAcReset(bool level)              { s_acReset.steady = level; }
void MockDrvSysio_SetLink12V(bool active)             { s_link12V = active; }
void MockDrvSysio_SetOnOffButton(bool pressed)        { s_onOffButton = pressed; }
void MockDrvSysio_SetActivateBootloader(bool active)  { s_activateBootloader = active; }
void MockDrvSysio_SetIoExpInt(bool active)            { s_ioExpInt = active; }

void MockDrvSysio_QueueAcResult(const bool* samples, uint32_t count) { SampleQueue(&s_acResult, samples, count); }
void MockDrvSysio_QueueAcReset(const bool* samples, uint32_t count)  { SampleQueue(&s_acReset, samples, count); }

uint32_t MockDrvSysio_GetAcResultReadCount(void)      { return s_acResult.reads; }
uint32_t MockDrvSysio_GetAcResetReadCount(void)       { return s_acReset.reads; }
uint32_t MockDrvSysio_GetAcSampleDelayCount(void)     { return s_acDelayCount; }
uint32_t MockDrvSysio_GetAcSampleDelayLastUs(void)    { return s_acDelayLastUs; }
uint32_t MockDrvSysio_GetSoftwareResetCount(void)     { return s_softwareResetCount; }
uint32_t MockDrvSysio_GetBootloaderResetCount(void)   { return s_bootloaderResetCount; }

/* --- drv_sysio.h --- */
void DrvSysio_SetDpsRelay(bool on)         { Record(MOCKDRVSYSIO_PIN_DPS_RELAY, on); }
void DrvSysio_SetSoftStart(bool on)        { Record(MOCKDRVSYSIO_PIN_SOFT_START, on); }
void DrvSysio_SetTouchReset(bool asserted) { Record(MOCKDRVSYSIO_PIN_TOUCH_RESET, asserted); }
void DrvSysio_SetDispOnStby(bool on)       { Record(MOCKDRVSYSIO_PIN_DISP_ON_STBY, on); }
void DrvSysio_SetOnStbyLed(bool on)        { Record(MOCKDRVSYSIO_PIN_ONSTBY_LED, on); }
void DrvSysio_SetGadLogo(bool on)          { Record(MOCKDRVSYSIO_PIN_GAD_LOGO, on); }
void DrvSysio_SetSpRelay(bool on)          { Record(MOCKDRVSYSIO_PIN_SP_RELAY, on); }
void DrvSysio_SetIrSource(bool front)      { Record(MOCKDRVSYSIO_PIN_IR_SOURCE, front); }

bool DrvSysio_GetAcResult(void)            { return SampleRead(&s_acResult); }
bool DrvSysio_GetAcReset(void)             { return SampleRead(&s_acReset); }
bool DrvSysio_GetLink12V(void)             { return s_link12V; }
bool DrvSysio_GetOnOffButton(void)         { return s_onOffButton; }
bool DrvSysio_GetActivateBootloader(void)  { return s_activateBootloader; }
bool DrvSysio_GetIoExpInt(void)            { return s_ioExpInt; }

void DrvSysio_AcSampleDelayUs(uint32_t us)
{
    s_acDelayCount++;
    s_acDelayLastUs = us;
}

void DrvSysio_SoftwareReset(void)          { s_softwareResetCount++; }
void DrvSysio_ResetToBootloader(void)      { s_bootloaderResetCount++; }

void     MockDrvSysio_SetResetCauseRaw(uint32_t rcon) { s_resetCauseRaw = rcon; }
uint32_t MockDrvSysio_GetResetCaptureCount(void)      { return s_resetCaptureCount; }
void     DrvSysio_CaptureResetCause(void)             { s_resetCaptureCount++; }
uint32_t DrvSysio_GetResetCauseRaw(void)              { return s_resetCauseRaw; }

void     MockDrvSysio_SetIdleWakeAfterWaits(uint32_t n) { s_idleWakeAfter = n; }
uint32_t MockDrvSysio_GetDeepSleepCount(void)   { return s_deepSleepCount; }
uint32_t MockDrvSysio_GetIdleArmCount(void)     { return s_idleArmCount; }
uint32_t MockDrvSysio_GetIdleWaitCount(void)    { return s_idleWaitCount; }
uint32_t MockDrvSysio_GetIdleDisarmCount(void)  { return s_idleDisarmCount; }
bool     MockDrvSysio_IsIdleArmed(void)         { return s_idleArmed; }

void DrvSysio_EnterDeepSleep(void)   { s_deepSleepCount++; }   /* på target et reset; her vender den tilbage */

void DrvSysio_IdleArm(void)
{
    s_idleArmCount++;
    s_idleArmed         = true;
    s_idleWoken         = false;
    s_idleWaitsSinceArm = 0u;
}

void DrvSysio_IdleWait(void)
{
    s_idleWaitCount++;
    s_idleWaitsSinceArm++;
    if ((s_idleWakeAfter != 0u) && (s_idleWaitsSinceArm >= s_idleWakeAfter))
    {
        s_idleWoken = true;
    }
}

bool DrvSysio_IdleWoken(void)        { return s_idleWoken; }

void DrvSysio_IdleDisarm(void)
{
    s_idleDisarmCount++;
    s_idleArmed = false;
}
