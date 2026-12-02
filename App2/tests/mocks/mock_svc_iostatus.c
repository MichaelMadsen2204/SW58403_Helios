/*
 * mock_svc_iostatus.c — host-mock af svc/svc_iostatus.h (se mock_svc_iostatus.h).
 */
#include "mock_svc_iostatus.h"
#include <stddef.h>

static bool               s_phono;
static bool               s_dac;
static bool               s_digitalActive;
static bool               s_fresh;
static uint16_t           s_raw;
static DrvDacexp_Status_t s_readStatus;
static bool               s_u26Unresponsive;

void MockSvcIostatus_Reset(void)
{
    s_phono           = false;
    s_dac             = false;
    s_digitalActive   = false;
    s_fresh           = false;
    s_raw             = 0u;
    s_readStatus      = DRVDACEXP_OK;
    s_u26Unresponsive = false;
}

void MockSvcIostatus_SetModules(bool phono, bool dac)
{
    s_phono = phono;
    s_dac   = dac;
}

void MockSvcIostatus_PushDacSample(uint16_t raw, DrvDacexp_Status_t readStatus)
{
    s_raw        = raw;
    s_readStatus = readStatus;
    s_fresh      = true;
}

void MockSvcIostatus_SetU26Unresponsive(bool unresponsive) { s_u26Unresponsive = unresponsive; }
bool MockSvcIostatus_GetDigitalInputActive(void)          { return s_digitalActive; }

void SvcIostatus_Init(void) { MockSvcIostatus_Reset(); }
SvcIostatus_Status_t SvcIostatus_DetectModules(void) { return SVCIOSTATUS_OK; }
bool SvcIostatus_IsPhonoPresent(void) { return s_phono; }
bool SvcIostatus_IsDacPresent(void)   { return s_dac; }
void SvcIostatus_Start(void) {}
void SvcIostatus_StopPolling(void) {}
void SvcIostatus_SetDigitalInputActive(bool active) { s_digitalActive = active; }
void SvcIostatus_Tick(void) {}

bool SvcIostatus_TakeDacSample(uint16_t *raw, DrvDacexp_Status_t *readStatus)
{
    if (!s_fresh)
    {
        return false;
    }
    s_fresh = false;
    if (raw != NULL)
    {
        *raw = s_raw;
    }
    if (readStatus != NULL)
    {
        *readStatus = s_readStatus;
    }
    return true;
}

bool SvcIostatus_IsU26Unresponsive(void) { return s_u26Unresponsive; }
