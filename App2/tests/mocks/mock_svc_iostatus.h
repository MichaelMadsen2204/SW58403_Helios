/*
 * mock_svc_iostatus.h — host-mock af svc/svc_iostatus.h til App-testene (#15).
 *
 * Modulerne og DAC-prøven sættes af testen. Hvad App har sagt om det digitale input, kan læses.
 */
#pragma once

#include "svc/svc_iostatus.h"
#include <stdbool.h>
#include <stdint.h>

void MockSvcIostatus_Reset(void);   /* ingen moduler, ingen prøve, digitalt input ikke aktivt */
void MockSvcIostatus_SetModules(bool phono, bool dac);
/* Én ny prøve, som næste TakeDacSample udleverer. */
void MockSvcIostatus_PushDacSample(uint16_t raw, DrvDacexp_Status_t readStatus);
void MockSvcIostatus_SetU26Unresponsive(bool unresponsive);
bool MockSvcIostatus_GetDigitalInputActive(void);
