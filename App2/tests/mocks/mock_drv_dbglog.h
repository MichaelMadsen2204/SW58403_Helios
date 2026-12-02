/*
 * mock_drv_dbglog.h — host-mock af fritekst-kontakten (drv/drv_dbglog.h, #11).
 *
 * Samme kontakt-semantik som drv_dbglog (Puts kun når tændt) plus opsamling af teksten, så app-
 * og svc-tests kan påstå på loglinjer. Selve kontakten testes mod den ægte drv_dbglog.c
 * (test_drv_dbglog). Opsamlingen er synligt afkortet: GetDropCount tæller tegn, der ikke kunne
 * gemmes ([D333] #303).
 */
#pragma once

#include "drv/drv_dbglog.h"
#include <stddef.h>

#define MOCK_DBGLOG_CAP   4096u

void        MockDrvDbglog_Reset(void);          /* kontakt TÆNDT, opsamling tømt, tællere 0 */
const char* MockDrvDbglog_GetText(void);        /* alt opsamlet siden Reset (nul-termineret) */
size_t      MockDrvDbglog_GetPutsCount(void);   /* antal Puts-kald, der nåede ud (kontakt tændt) */
size_t      MockDrvDbglog_GetDropCount(void);   /* tegn, der ikke kunne opsamles */
