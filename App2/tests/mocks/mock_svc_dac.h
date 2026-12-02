/*
 * mock_svc_dac.h — host-mock af svc/svc_dac.h (seamen fra #12, indtil svc_dac kommer med #15).
 *
 * Følger kontrakten i svc_dac.h: SelectInput efterlader kanalen mutet (§9.13). Status, ventende
 * valg og eskalering sættes af testen. Kanalens mute-tilstand og kaldene kan læses.
 */
#pragma once

#include "svc/svc_dac.h"
#include <stdint.h>

void MockSvcDac_Reset(void);   /* ingen lock, intet kabel, kanalen mutet, ingen kald */

void MockSvcDac_SetStatus(bool usbPlugged, bool signalLock);
void MockSvcDac_SetSelectPending(bool pending);
void MockSvcDac_SetSelectEscalated(bool escalated);
void MockSvcDac_SetSelectReturn(SvcDac_Result_t rc);
/* Returværdi for SetChannelMute. Ved fejl ændres kanalen ikke (kontrakten i svc_dac.h). */
void MockSvcDac_SetMuteReturn(SvcDac_Result_t rc);

bool     MockSvcDac_IsChannelMuted(void);
uint32_t MockSvcDac_GetSelectCount(void);
uint8_t  MockSvcDac_GetLastSelected(void);
uint32_t MockSvcDac_GetCancelCount(void);
uint32_t MockSvcDac_GetSetMuteCount(void);
uint32_t MockSvcDac_GetTickCount(void);
