/*
 * mock_drv_es9039.h — host-mock af drv/drv_es9039.h (D333 `tests/mocks/mock_drv_es9039` @
 * fe1787d), med fælles hændelseslog (mock_dac_log) og fejl pr. register.
 *
 * Hvert semantisk kald logges som (register, værdi): mute 86 (1/0), automute 123 (1/0), format
 * 57, receiver 59, SPDIF_SEL 89 (sel), filter 88 (indeks), BCK-invert 58 (1/0). RunInitSequence
 * logges som MOCKDAC_REG_INIT med filtret.
 */
#pragma once

#include "drv/drv_es9039.h"
#include "mock_dac_log.h"
#include <stdbool.h>
#include <stdint.h>

void MockDrvEs9039_Reset(void);
/* Vedvarende returværdi for alle kald. */
void MockDrvEs9039_SetReturnValue(DrvEs9039_Status_t value);
/* Vedvarende returværdi for ét register (har forrang). MOCKDAC_REG_INIT for RunInitSequence. */
void MockDrvEs9039_SetRegReturn(uint8_t reg, DrvEs9039_Status_t value);

bool    MockDrvEs9039_GetChannelMuted(void);   /* seneste register 86-kald, også ved fejl */
uint8_t MockDrvEs9039_GetLastReceiver(void);
uint8_t MockDrvEs9039_GetLastPcmFilter(void);
