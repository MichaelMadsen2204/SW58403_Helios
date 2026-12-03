/*
 * mock_drv_ir_rc5.h — host-mock af RC5-dekoderens API (drv/drv_ir_rc5.h, CONVENTIONS §11).
 *
 * Lader app-tests lægge én afkodet frame i kø, som næste DrvIrRc5_GetCommand leverer én gang.
 * Kernen (DecodeHalfBits, SampleTimeUs) mockes ikke; den testes for sig i test_drv_ir_rc5 og
 * linkes ikke sammen med mocken. Kopieret fra D333 SW_U3_REBUILD/tests/mocks/ @ fe1787d.
 */
#pragma once

#include "drv/drv_ir_rc5.h"
#include <stdbool.h>
#include <stdint.h>

void    MockDrvIrRc5_Reset(void);                             /* tom kø, tællere = 0 */
void    MockDrvIrRc5_QueueCommand(uint8_t cmd, bool toggle);  /* leveres af næste GetCommand */
uint8_t MockDrvIrRc5_GetInitCount(void);                      /* antal DrvIrRc5_Init siden Reset */
bool    MockDrvIrRc5_IsReceiverEnabled(void);                 /* CN-tilstand: Init og SetReceiverEnabled */
