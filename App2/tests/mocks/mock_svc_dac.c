/*
 * mock_svc_dac.c — host-implementation af svc/svc_dac.h (se mock_svc_dac.h).
 */
#include "mock_svc_dac.h"

static SvcDac_Status_t s_status;
static bool            s_pending;
static bool            s_escalated;
static SvcDac_Result_t s_selectReturn;
static SvcDac_Result_t s_muteReturn;
static bool            s_channelMuted;
static uint32_t        s_selectCount;
static uint8_t         s_lastSelected;
static uint32_t        s_cancelCount;
static uint32_t        s_setMuteCount;
static uint32_t        s_tickCount;
static uint32_t        s_updateCount;
static uint8_t         s_spdifFsCode;
static bool            s_installed;
static uint16_t        s_lastRaw;
static DrvDacexp_Status_t s_lastReadStatus;

void MockSvcDac_Reset(void)
{
    s_status.signalLock = false;
    s_status.usbPlugged = false;
    s_pending      = false;
    s_escalated    = false;
    s_selectReturn = SVCDAC_OK;
    s_muteReturn   = SVCDAC_OK;
    s_channelMuted = true;
    s_selectCount  = 0u;
    s_lastSelected = 0u;
    s_cancelCount  = 0u;
    s_setMuteCount = 0u;
    s_tickCount    = 0u;
    s_updateCount  = 0u;
    s_spdifFsCode  = SVCDAC_FS_INVALID;
    s_installed    = true;
    s_status = (SvcDac_Status_t){ 0 };
    s_lastRaw      = 0u;
    s_lastReadStatus = DRVDACEXP_OK;
}

void MockSvcDac_SetStatus(bool usbPlugged, bool signalLock)
{
    s_status.usbPlugged = usbPlugged;
    s_status.signalLock = signalLock;
}

void MockSvcDac_SetFullStatus(const SvcDac_Status_t *status) { s_status = *status; }
void MockSvcDac_SetSpdifFsCode(uint8_t code) { s_spdifFsCode = code; }
void MockSvcDac_SetInstalled(bool installed) { s_installed = installed; }
bool SvcDac_IsInstalled(void) { return s_installed; }

void MockSvcDac_SetSelectPending(bool pending)     { s_pending = pending; }
void MockSvcDac_SetSelectEscalated(bool escalated) { s_escalated = escalated; }
void MockSvcDac_SetSelectReturn(SvcDac_Result_t rc) { s_selectReturn = rc; }
void MockSvcDac_SetMuteReturn(SvcDac_Result_t rc)   { s_muteReturn = rc; }

bool     MockSvcDac_IsChannelMuted(void)   { return s_channelMuted; }
uint32_t MockSvcDac_GetSelectCount(void)   { return s_selectCount; }
uint8_t  MockSvcDac_GetLastSelected(void)  { return s_lastSelected; }
uint32_t MockSvcDac_GetCancelCount(void)   { return s_cancelCount; }
uint32_t MockSvcDac_GetSetMuteCount(void)  { return s_setMuteCount; }
uint32_t MockSvcDac_GetTickCount(void)     { return s_tickCount; }
uint32_t MockSvcDac_GetUpdateCount(void)   { return s_updateCount; }
uint16_t MockSvcDac_GetLastRaw(void)       { return s_lastRaw; }
DrvDacexp_Status_t MockSvcDac_GetLastReadStatus(void) { return s_lastReadStatus; }

SvcDac_Result_t SvcDac_SelectInput(uint8_t inp)
{
    s_selectCount++;
    s_lastSelected = inp;
    s_channelMuted = true;           /* §9.13: valget efterlader kanalen mutet */
    if (s_selectReturn != SVCDAC_OK)
    {
        s_pending = true;            /* §9.19: ønsket huskes til gen-forsøg */
    }
    return s_selectReturn;
}

SvcDac_Result_t SvcDac_SetChannelMute(bool mute)
{
    s_setMuteCount++;
    if (s_muteReturn == SVCDAC_OK)
    {
        s_channelMuted = mute;
    }
    return s_muteReturn;
}

void SvcDac_CancelSelect(void)
{
    s_cancelCount++;
    s_pending   = false;
    s_escalated = false;
}

void SvcDac_Tick(void) { s_tickCount++; }

void SvcDac_UpdateFromRaw(uint16_t raw, DrvDacexp_Status_t readStatus)
{
    s_updateCount++;
    s_lastRaw        = raw;
    s_lastReadStatus = readStatus;
}

bool SvcDac_IsSelectPending(void)   { return s_pending; }
bool SvcDac_IsSelectEscalated(void) { return s_escalated; }

const SvcDac_Status_t *SvcDac_GetStatus(void) { return &s_status; }
uint8_t SvcDac_GetSpdifFsCode(void) { return s_spdifFsCode; }
