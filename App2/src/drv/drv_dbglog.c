/*
 * drv_dbglog.c — fritekst-kontakten (se drv_dbglog.h).
 *
 * Kontakten og formattererne er host-testet (test_drv_dbglog mod mock_drv_uart1). Bytes går gennem
 * drv_uart1's bundne putc; filen rører ikke plib'en og bygges ens på host og target. Porteret fra
 * [D333] `drv_dbglog.c` @ fe1787d.
 */
#include "drv_dbglog.h"
#include "drv_uart1.h"

#include <stddef.h>

#define DRVDBGLOG_DEC_RADIX         10u
#define DRVDBGLOG_HEX_SHIFT         4u          /* bits pr. hex-ciffer */
#define DRVDBGLOG_HEX_NIBBLE_MASK   0xFu
#define DRVDBGLOG_HEX_DIGITS        8u          /* cifre i et 32-bit-ord */
#define DRVDBGLOG_HEX_PREFIX        "0x"

static bool s_enabled = false;

/* ===== Kontakten ============================================================ */

void DrvDbglog_Init(bool enabledDefault)
{
    s_enabled = enabledDefault;
}

void DrvDbglog_SetEnabled(bool enabled)
{
    s_enabled = enabled;
}

bool DrvDbglog_IsEnabled(void)
{
    return s_enabled;
}

void DrvDbglog_Puts(const char* s)
{
    if (!s_enabled || (s == NULL))
    {
        return;
    }
    while (*s != '\0')
    {
        /* accepteret-tab: en opgivet byte (død TX) tabes uden fangst. Fri tekst er diagnostik, ikke
         * produktadfærd (§6), og den eneste kanal at melde tabet på er den TX, der er død.
         * Observablen er den afkortede linje på bænk-pc'en. Resten af linjen forsøges, hver byte
         * bundet for sig (drv_uart1.h). */
        (void)DrvUart1_PutByte((uint8_t)*s);
        ++s;
    }
}

/* ===== Tal-formatering ====================================================== */

size_t DrvDbglog_FormatU32(char* dst, size_t cap, uint32_t v)
{
    char   digits[DRVDBGLOG_U32_DEC_DIGITS];
    size_t nd = 0u;

    if ((dst == NULL) || (cap == 0u))
    {
        return 0u;
    }

    do
    {
        digits[nd++] = (char)('0' + (v % DRVDBGLOG_DEC_RADIX));
        v /= DRVDBGLOG_DEC_RADIX;
    } while (v != 0u);

    if (nd >= cap)   /* hele tallet + '\0' skal kunne stå der, ellers intet */
    {
        dst[0] = '\0';
        return 0u;
    }

    size_t len = nd;
    for (size_t i = 0u; i < len; ++i)
    {
        dst[i] = digits[--nd];
    }
    dst[len] = '\0';
    return len;
}

size_t DrvDbglog_FormatHex32(char* dst, size_t cap, uint32_t v)
{
    static const char k_hex[] = "0123456789ABCDEF";

    if ((dst == NULL) || (cap == 0u))
    {
        return 0u;
    }
    if (cap <= DRVDBGLOG_HEX32_LEN)
    {
        dst[0] = '\0';
        return 0u;
    }

    size_t pos = 0u;
    for (const char* p = DRVDBGLOG_HEX_PREFIX; *p != '\0'; ++p)
    {
        dst[pos++] = *p;
    }
    for (size_t i = 0u; i < DRVDBGLOG_HEX_DIGITS; ++i)
    {
        unsigned shift = (unsigned)((DRVDBGLOG_HEX_DIGITS - 1u - i) * DRVDBGLOG_HEX_SHIFT);
        dst[pos++] = k_hex[(v >> shift) & DRVDBGLOG_HEX_NIBBLE_MASK];
    }
    dst[pos] = '\0';
    return pos;
}
