/*
 * app_uartfmt.c — linjeformaterne på UART-testinterfacet (se app_uartfmt.h).
 *
 * Hver formatter bygger linjen med en lille, bundet linjebygger. Ender den over kapaciteten, gives
 * "" og 0 (headerens kontrakt). Decimaltal formateres af DrvDbglog_FormatU32, den tværgående
 * primitiv ([D333] #304: tal i en linje formateres ét sted). Ingen printf.
 */
#include "app_uartfmt.h"
#include "cfg/cfg_product.h"   /* CFG_PRODUCT_NAME, CFG_PRODUCT_SN_PREFIX (#27) */
#include "drv/drv_dbglog.h"   /* DrvDbglog_FormatU32 — tværgående primitiv, jf. CONVENTIONS §1 */

#define APPUARTFMT_EOL               "\r\n"
#define APPUARTFMT_ACK_START         '#'
#define APPUARTFMT_ACK_SEP           ':'
#define APPUARTFMT_ACK_END           ';'
#define APPUARTFMT_ACK_MIN_DIGITS    2u      /* `%02d` i 1.0 */
#define APPUARTFMT_POWER_CMD         '0'     /* FR-1201: `#0:vv;` */
#define APPUARTFMT_POWER_ON_VAL      1u
#define APPUARTFMT_POWER_OFF_VAL     0u
#define APPUARTFMT_HEX_SHIFT         4u
#define APPUARTFMT_HEX_NIBBLE_MASK   0xFu
#define APPUARTFMT_DIGIT_MAX         9u

/* FR-1202's boot-linje. Produktnavnet ejes af Configuration Layer (CONVENTIONS §1, #27). */
#define APPUARTFMT_BOOT_PREFIX       "[BOOT] " CFG_PRODUCT_NAME " "
#define APPUARTFMT_BOOT_BUILD        "  build "

/* §4.12: reset-linjen. Teksterne står i samme rækkefølge som SvcSystem_ResetCause_t. */
#define APPUARTFMT_RESET_PREFIX      "[BOOT] reset RCON="
#define APPUARTFMT_RESET_OPEN        " ("
#define APPUARTFMT_RESET_CLOSE       ")"

static const char* const k_resetCauseText[SVCSYSTEM_RESET_COUNT] = {
    [SVCSYSTEM_RESET_UNKNOWN]    = "ukendt",
    [SVCSYSTEM_RESET_WATCHDOG]   = "watchdog",
    [SVCSYSTEM_RESET_DEEP_SLEEP] = "deep sleep",
    [SVCSYSTEM_RESET_POWER_ON]   = "POR",
    [SVCSYSTEM_RESET_MCLR]       = "MCLR",
    [SVCSYSTEM_RESET_SOFTWARE]   = "software",
};

/* `$8` (1.0, `uart_control.c:421-422`). */
#define APPUARTFMT_FW_SEP            "  -  Voltage Setting = "
#define APPUARTFMT_VOLT_HIGH         "High"
#define APPUARTFMT_VOLT_LOW          "Low"

/* `$9` og `$S` (1.0 createSN: "SN: 584" + fire cifre). Præfikset ejes af Configuration Layer (#27). */
#define APPUARTFMT_SN_PREFIX         "SN: " CFG_PRODUCT_SN_PREFIX

/* §10.5. */
#define APPUARTFMT_UNKNOWN_PREFIX    "uart unknown command '"
#define APPUARTFMT_UNKNOWN_SUFFIX    "'"

/* §9.46. */
#define APPUARTFMT_RXERR_PREFIX      "[UART] rx-fejl "

/* Linjebygger: skriver i dst og husker, om kapaciteten blev overskredet. */
typedef struct
{
    char*  dst;
    size_t cap;
    size_t len;
    bool   overflow;
} AppUartfmt_Line_t;

static bool LineBegin(AppUartfmt_Line_t* ln, char* dst, size_t cap)
{
    ln->dst      = dst;
    ln->cap      = cap;
    ln->len      = 0u;
    ln->overflow = false;
    return (dst != NULL) && (cap != 0u);
}

static void PutChar(AppUartfmt_Line_t* ln, char c)
{
    if (ln->overflow || ((ln->len + 1u) >= ln->cap))   /* plads til tegnet + '\0' */
    {
        ln->overflow = true;
        return;
    }
    ln->dst[ln->len] = c;
    ++ln->len;
}

static void PutStr(AppUartfmt_Line_t* ln, const char* s)
{
    if (s == NULL)
    {
        ln->overflow = true;   /* NULL-tekst: hele linjen afvises */
        return;
    }
    while ((*s != '\0') && !ln->overflow)
    {
        PutChar(ln, *s);
        ++s;
    }
}

/* Decimal med mindst minDigits cifre (foranstillede nuller). */
static void PutDec(AppUartfmt_Line_t* ln, uint32_t v, size_t minDigits)
{
    char   digits[DRVDBGLOG_U32_DEC_DIGITS + 1u];
    size_t n = DrvDbglog_FormatU32(digits, sizeof(digits), v);   /* kan ikke afvise: plads til UINT32_MAX */

    for (size_t pad = n; pad < minDigits; ++pad)
    {
        PutChar(ln, '0');
    }
    PutStr(ln, digits);
}

static void PutHex8(AppUartfmt_Line_t* ln, uint8_t v)
{
    static const char k_hex[] = "0123456789ABCDEF";
    PutChar(ln, k_hex[(v >> APPUARTFMT_HEX_SHIFT) & APPUARTFMT_HEX_NIBBLE_MASK]);
    PutChar(ln, k_hex[v & APPUARTFMT_HEX_NIBBLE_MASK]);
}

static size_t LineEnd(AppUartfmt_Line_t* ln)
{
    if (ln->overflow)
    {
        ln->dst[0] = '\0';   /* en afkortet linje er en falsk aflæsning */
        return 0u;
    }
    ln->dst[ln->len] = '\0';
    return ln->len;
}

static void PutAckHead(AppUartfmt_Line_t* ln, char cmd)
{
    PutChar(ln, APPUARTFMT_ACK_START);
    PutChar(ln, cmd);
    PutChar(ln, APPUARTFMT_ACK_SEP);
}

static void PutAckTail(AppUartfmt_Line_t* ln)
{
    PutChar(ln, APPUARTFMT_ACK_END);
    PutStr(ln, APPUARTFMT_EOL);
}

/* ===== Offentlige formatterere ============================================== */

size_t AppUartfmt_FormatAck(char* dst, size_t cap, char cmd, uint8_t value)
{
    AppUartfmt_Line_t ln;
    if (!LineBegin(&ln, dst, cap))
    {
        return 0u;
    }
    PutAckHead(&ln, cmd);
    PutDec(&ln, value, APPUARTFMT_ACK_MIN_DIGITS);
    PutAckTail(&ln);
    return LineEnd(&ln);
}

size_t AppUartfmt_FormatAckHex(char* dst, size_t cap, char cmd, uint8_t value)
{
    AppUartfmt_Line_t ln;
    if (!LineBegin(&ln, dst, cap))
    {
        return 0u;
    }
    PutAckHead(&ln, cmd);
    PutHex8(&ln, value);
    PutAckTail(&ln);
    return LineEnd(&ln);
}

size_t AppUartfmt_FormatPowerStatus(char* dst, size_t cap, bool on)
{
    return AppUartfmt_FormatAck(dst, cap, APPUARTFMT_POWER_CMD,
                                on ? APPUARTFMT_POWER_ON_VAL : APPUARTFMT_POWER_OFF_VAL);
}

size_t AppUartfmt_FormatBootLine(char* dst, size_t cap, const char* fw, const char* date,
                                 const char* time)
{
    AppUartfmt_Line_t ln;
    if (!LineBegin(&ln, dst, cap))
    {
        return 0u;
    }
    PutStr(&ln, APPUARTFMT_BOOT_PREFIX);
    PutStr(&ln, fw);
    PutStr(&ln, APPUARTFMT_BOOT_BUILD);
    PutStr(&ln, date);
    PutChar(&ln, ' ');
    PutStr(&ln, time);
    PutStr(&ln, APPUARTFMT_EOL);
    return LineEnd(&ln);
}

size_t AppUartfmt_FormatResetLine(char* dst, size_t cap, uint32_t rcon, SvcSystem_ResetCause_t cause)
{
    AppUartfmt_Line_t ln;
    char              hex[DRVDBGLOG_HEX32_LEN + 1u];

    if (!LineBegin(&ln, dst, cap))
    {
        return 0u;
    }
    if (((uint32_t)cause >= (uint32_t)SVCSYSTEM_RESET_COUNT) || (k_resetCauseText[cause] == NULL))
    {
        cause = SVCSYSTEM_RESET_UNKNOWN;
    }
    (void)DrvDbglog_FormatHex32(hex, sizeof(hex), rcon);   /* kan ikke afvise: plads til "0x" + 8 */
    PutStr(&ln, APPUARTFMT_RESET_PREFIX);
    PutStr(&ln, hex);
    PutStr(&ln, APPUARTFMT_RESET_OPEN);
    PutStr(&ln, k_resetCauseText[cause]);
    PutStr(&ln, APPUARTFMT_RESET_CLOSE);
    PutStr(&ln, APPUARTFMT_EOL);
    return LineEnd(&ln);
}

size_t AppUartfmt_FormatFwLine(char* dst, size_t cap, const char* fw, bool voltageHigh)
{
    AppUartfmt_Line_t ln;
    if (!LineBegin(&ln, dst, cap))
    {
        return 0u;
    }
    PutStr(&ln, fw);
    PutStr(&ln, APPUARTFMT_FW_SEP);
    PutStr(&ln, voltageHigh ? APPUARTFMT_VOLT_HIGH : APPUARTFMT_VOLT_LOW);
    PutStr(&ln, APPUARTFMT_EOL);
    return LineEnd(&ln);
}

size_t AppUartfmt_FormatSerialLine(char* dst, size_t cap, const uint8_t digits[APPUARTFMT_SN_DIGITS])
{
    AppUartfmt_Line_t ln;
    if (!LineBegin(&ln, dst, cap))
    {
        return 0u;
    }
    if (digits == NULL)
    {
        dst[0] = '\0';
        return 0u;
    }
    PutStr(&ln, APPUARTFMT_SN_PREFIX);
    for (size_t i = 0u; i < APPUARTFMT_SN_DIGITS; ++i)
    {
        if (digits[i] > APPUARTFMT_DIGIT_MAX)
        {
            ln.overflow = true;   /* et ciffer over 9 er ikke et SN; ingen falsk linje */
        }
        PutDec(&ln, digits[i], 1u);
    }
    PutStr(&ln, APPUARTFMT_EOL);
    return LineEnd(&ln);
}

size_t AppUartfmt_FormatUnknownCmd(char* dst, size_t cap, char cmd)
{
    AppUartfmt_Line_t ln;
    if (!LineBegin(&ln, dst, cap))
    {
        return 0u;
    }
    PutStr(&ln, APPUARTFMT_UNKNOWN_PREFIX);
    PutChar(&ln, cmd);
    PutStr(&ln, APPUARTFMT_UNKNOWN_SUFFIX);
    PutStr(&ln, APPUARTFMT_EOL);
    return LineEnd(&ln);
}

size_t AppUartfmt_FormatRxErrorLine(char* dst, size_t cap, uint32_t n)
{
    AppUartfmt_Line_t ln;
    if (!LineBegin(&ln, dst, cap))
    {
        return 0u;
    }
    PutStr(&ln, APPUARTFMT_RXERR_PREFIX);
    PutDec(&ln, n, 1u);
    PutStr(&ln, APPUARTFMT_EOL);
    return LineEnd(&ln);
}
