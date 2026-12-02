/*
 * mock_svc_dac.h — host-mock af svc/svc_dac.h til App-testene (seamen fra #12; svc_dac selv kom med
 * #15 og testes i test_svc_dac).
 *
 * Følger kontrakten i svc_dac.h: SelectInput efterlader kanalen mutet (§9.13). Status, ventende
 * valg og eskalering sættes af testen. Kanalens mute-tilstand og kaldene kan læses.
 */
#pragma once

#include "svc/svc_dac.h"
#include <stdint.h>

void MockSvcDac_Reset(void);   /* ingen lock, intet kabel, kanalen mutet, ingen kald */

void MockSvcDac_SetStatus(bool usbPlugged, bool signalLock);
/* Hele statusordet (#15, Fs-visningen). */
void MockSvcDac_SetFullStatus(const SvcDac_Status_t *status);
void MockSvcDac_SetSpdifFsCode(uint8_t code);
/* SvcDac_IsInstalled (review af PR #43). Default: installeret. */
void MockSvcDac_SetInstalled(bool installed);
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
/* Seneste UpdateFromRaw (#15): antal kald, rå værdi og læseudfald. */
uint32_t MockSvcDac_GetUpdateCount(void);
uint16_t MockSvcDac_GetLastRaw(void);
DrvDacexp_Status_t MockSvcDac_GetLastReadStatus(void);
