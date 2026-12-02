/*
 * mock_drv_dacexp.h — host-mock af drv/drv_dacexp.h (D333 `tests/mocks/mock_drv_u26` @ fe1787d),
 * med fælles hændelseslog (mock_dac_log) for udgangene. Læsningen af statusordet logges ikke,
 * men tælles.
 */
#pragma once

#include "drv/drv_dacexp.h"
#include "mock_dac_log.h"
#include <stdbool.h>
#include <stdint.h>

void MockDrvDacexp_Reset(void);
void MockDrvDacexp_SetReturnValue(DrvDacexp_Status_t value);        /* udgange og Init */
void MockDrvDacexp_SetReadStatus(uint16_t status, DrvDacexp_Status_t rc);
uint32_t MockDrvDacexp_GetReadCount(void);
bool MockDrvDacexp_GetDsdLp(void);
bool MockDrvDacexp_GetMuxUsb(void);
bool MockDrvDacexp_GetAsync(void);
