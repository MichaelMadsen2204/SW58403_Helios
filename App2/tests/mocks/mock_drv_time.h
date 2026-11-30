/*
 * mock_drv_time.h — host-mock af den monotone tidskilde (drv/drv_time.h, NFR-014).
 *
 * Erstatter DrvTime_NowMs() på host med en testkontrolleret ms-værdi, så tidsafhængige
 * moduler (svc_*, app_*, gui_*) kan testes deterministisk og uden ægte ventetid.
 *
 * Det er også repoets eksempel på en driver-seam (se mocks/README.md): samme interface som den
 * rigtige driver plus kontrolfunktioner (CONVENTIONS §11 "Mock-krav"). Kopieret fra D333
 * SW_U3_REBUILD/tests/mocks/ @ fe1787d og udvidet med en kaldtæller.
 */
#pragma once

#include "drv/drv_time.h"
#include <stdint.h>

void MockDrvTime_Reset(void);               /* ms = 0 og kaldtæller = 0 */
void MockDrvTime_SetMs(uint32_t ms);        /* sæt aktuel ms absolut */
void MockDrvTime_AdvanceMs(uint32_t delta); /* spol ms frem (wrapper som target) */
uint32_t MockDrvTime_GetCallCount(void);    /* antal DrvTime_NowMs()-kald siden Reset */
