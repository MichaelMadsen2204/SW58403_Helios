/*
 * mock_drv_ak4118.h — host-mock af drv/drv_ak4118.h (D333 `tests/mocks/mock_drv_ak4118` @
 * fe1787d), med fælles hændelseslog (mock_dac_log).
 *
 * Fs-koden kan sættes fast eller som en kø, der læses først (til §9.15's runder).
 */
#pragma once

#include "drv/drv_ak4118.h"
#include "mock_dac_log.h"
#include <stdint.h>

#define MOCK_AK4118_FS_QUEUE 32u

void MockDrvAk4118_Reset(void);   /* Fs-kode 1 (intet gyldigt), alt OK */
void MockDrvAk4118_SetReturnValue(DrvAk4118_Status_t value);
void MockDrvAk4118_SetFsCode(uint8_t fsCode);
/* Kø af Fs-koder, der leveres før den faste. */
void MockDrvAk4118_QueueFsCodes(const uint8_t *codes, uint32_t n);
uint8_t MockDrvAk4118_GetLastRxInput(void);
