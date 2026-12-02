/*
 * svc_iostatus.c — I/O-status (se svc_iostatus.h).
 *
 * Poll-vinduet, StopPolling, prøve-strobet og E13-kørslen er D333's `svc_ampstatus.c` (@ fe1787d).
 */
#include "svc_iostatus.h"
#include "cfg/cfg_health.h"
#include "drv/drv_mbexp.h"
#include "drv/drv_sysio.h"
#include "drv/drv_time.h"
#include <stddef.h>

static bool     s_running;           /* Start uden efterfølgende StopPolling */
static bool     s_windowOpen;        /* en INT har åbnet det hurtige vindue */
static uint32_t s_lastIntMs;
static uint32_t s_lastPollMs;

static bool     s_phono;
static bool     s_dac;
static bool     s_digitalActive;

static uint16_t           s_dacRaw;
static DrvDacexp_Status_t s_dacStatus;
static bool               s_dacFresh;

static bool     s_runActive;         /* en kørsel af fejlede U26-læsninger (E13) */
static uint32_t s_runStartMs;
static uint32_t s_runLastFailMs;
static bool     s_u26Unresponsive;

void SvcIostatus_Init(void)
{
    s_running        = false;
    s_windowOpen     = false;
    s_lastIntMs      = 0u;
    s_lastPollMs     = 0u;
    s_phono          = false;
    s_dac            = false;
    s_digitalActive  = false;
    s_dacRaw         = 0u;
    s_dacStatus      = DRVDACEXP_ERR_I2C_TRANSIENT;   /* "ikke læst endnu" (D333 #319); fresh er værnet */
    s_dacFresh       = false;
    s_runActive      = false;
    s_runStartMs     = 0u;
    s_runLastFailMs  = 0u;
    s_u26Unresponsive = false;
}

/* E13 (D333 #391): en kørsel starter ved første fejl efter en OK og latcher, når en fejl sker
   mindst T_E13 efter starten. Et hul uden fejl over T_E13 starter forfra. */
static void TrackU26Failure(uint32_t now)
{
    if (!s_runActive || ((uint32_t)(now - s_runLastFailMs) > CFG_HEALTH_T_E13_MS))
    {
        s_runActive  = true;
        s_runStartMs = now;
    }
    s_runLastFailMs = now;
    if ((uint32_t)(now - s_runStartMs) >= CFG_HEALTH_T_E13_MS)
    {
        s_u26Unresponsive = true;
    }
}

static bool ReadU26(uint8_t *byte1)
{
    if (DrvMbexp_ReadInputs(byte1) == DRVMBEXP_OK)
    {
        s_runActive = false;
        return true;
    }
    TrackU26Failure(DrvTime_NowMs());
    return false;
}

SvcIostatus_Status_t SvcIostatus_DetectModules(void)
{
    uint8_t byte1 = 0u;
    const bool readOk = ReadU26(&byte1);
    s_phono = readOk && ((byte1 & DRVMBEXP_IN_PHONO_BIT) != 0u);
    s_dac   = readOk && ((byte1 & DRVMBEXP_IN_DAC_BIT) != 0u);

    const bool ledsOk = (DrvMbexp_SetModuleLeds(s_phono, s_dac) == DRVMBEXP_OK);
    return (readOk && ledsOk) ? SVCIOSTATUS_OK : SVCIOSTATUS_ERR_DRIVER;
}

bool SvcIostatus_IsPhonoPresent(void) { return s_phono; }
bool SvcIostatus_IsDacPresent(void)   { return s_dac; }

void SvcIostatus_Start(void)
{
    s_running    = true;
    s_windowOpen = false;
    s_lastPollMs = DrvTime_NowMs();   /* første hjerteslag efter TIM-80; en INT poller straks */
}

void SvcIostatus_StopPolling(void)
{
    /* Kun pollen stoppes; prøven og E13 står (D333 #276). */
    s_running    = false;
    s_windowOpen = false;
}

void SvcIostatus_SetDigitalInputActive(bool active)
{
    s_digitalActive = active;
}

static void DoPoll(uint32_t now)
{
    s_lastPollMs = now;

    uint8_t byte1 = 0u;
    (void)ReadU26(&byte1);   /* ingen-fejlsti: udfaldet ER E13-kørslen; modulerne ændres ikke i drift */

    if (s_dac && s_digitalActive)
    {
        uint16_t raw = 0u;
        const DrvDacexp_Status_t st = DrvDacexp_ReadStatus(&raw);
        if (st == DRVDACEXP_OK)
        {
            s_dacRaw = raw;
        }
        s_dacStatus = st;
        s_dacFresh  = true;
    }
}

void SvcIostatus_Tick(void)
{
    if (!s_running)
    {
        return;
    }
    const uint32_t now = DrvTime_NowMs();

    if (DrvSysio_GetIoExpInt())
    {
        if (!s_windowOpen)
        {
            s_windowOpen = true;
            s_lastIntMs  = now;
            DoPoll(now);     /* hændelsen læses straks */
            return;
        }
        s_lastIntMs = now;
    }
    if (s_windowOpen && ((uint32_t)(now - s_lastIntMs) >= SVCIOSTATUS_T_POLL_IDLE_STOP_MS))
    {
        s_windowOpen = false;
    }

    const uint32_t interval = s_windowOpen ? SVCIOSTATUS_T_POLL_MS : SVCIOSTATUS_T_HEARTBEAT_MS;
    if ((uint32_t)(now - s_lastPollMs) >= interval)
    {
        DoPoll(now);
    }
}

bool SvcIostatus_TakeDacSample(uint16_t *raw, DrvDacexp_Status_t *readStatus)
{
    if (!s_dacFresh)
    {
        return false;
    }
    s_dacFresh = false;
    if (raw != NULL)
    {
        *raw = s_dacRaw;
    }
    if (readStatus != NULL)
    {
        *readStatus = s_dacStatus;
    }
    return true;
}

bool SvcIostatus_IsU26Unresponsive(void) { return s_u26Unresponsive; }
