/*
 * mock_drv_dbglog.c — host-mock af fritekst-kontakten (se mock_drv_dbglog.h).
 */
#include "mock_drv_dbglog.h"

#include <stdio.h>
#include <string.h>

static bool   s_enabled;
static char   s_text[MOCK_DBGLOG_CAP];
static size_t s_len;
static size_t s_putsCount;
static size_t s_dropped;

void MockDrvDbglog_Reset(void)
{
    s_enabled   = true;
    s_len       = 0u;
    s_text[0]   = '\0';
    s_putsCount = 0u;
    s_dropped   = 0u;
}

const char* MockDrvDbglog_GetText(void)      { return s_text; }
size_t      MockDrvDbglog_GetPutsCount(void) { return s_putsCount; }
size_t      MockDrvDbglog_GetDropCount(void) { return s_dropped; }

void DrvDbglog_Init(bool enabledDefault) { s_enabled = enabledDefault; }
void DrvDbglog_SetEnabled(bool enabled)  { s_enabled = enabled; }
bool DrvDbglog_IsEnabled(void)           { return s_enabled; }

void DrvDbglog_Puts(const char* s)
{
    if (!s_enabled || (s == NULL))
    {
        return;
    }
    ++s_putsCount;
    size_t n    = strlen(s);
    size_t room = MOCK_DBGLOG_CAP - 1u - s_len;
    if (n > room)
    {
        s_dropped += n - room;   /* synligt: testene påstår 0 */
        n = room;
    }
    memcpy(&s_text[s_len], s, n);
    s_len += n;
    s_text[s_len] = '\0';
}

/* Formattererne modelleres med snprintf. Semantikken (hele tallet, ellers "" og 0) er den ægte
 * drv's, som testes i test_drv_dbglog. */
static size_t FormatVia(char* dst, size_t cap, const char* fmt, uint32_t v)
{
    if ((dst == NULL) || (cap == 0u))
    {
        return 0u;
    }
    int n = snprintf(dst, cap, fmt, (unsigned long)v);
    if ((n < 0) || ((size_t)n >= cap))
    {
        dst[0] = '\0';
        return 0u;
    }
    return (size_t)n;
}

size_t DrvDbglog_FormatU32(char* dst, size_t cap, uint32_t v)   { return FormatVia(dst, cap, "%lu", v); }
size_t DrvDbglog_FormatHex32(char* dst, size_t cap, uint32_t v) { return FormatVia(dst, cap, "0x%08lX", v); }
