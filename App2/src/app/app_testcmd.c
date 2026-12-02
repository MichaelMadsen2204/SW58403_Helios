/*
 * app_testcmd.c — UART-testinterfacets rammeparser (se app_testcmd.h).
 *
 * Rammen er fast på 6 tegn: `$` <c> `:` <tiere> <enere> `;` (FR-1200). 1.0 ventede 10 ms
 * blokerende og læste hele FIFO'en på én gang (§9.49). Her samles rammer ikke-blokerende byte for
 * byte i Tick, og et `$` genstarter altid samleren (resynkronisering efter støj). Tilstanden er
 * rammesamlerens position s_idx: 0 = venter på `$`, 1–5 = midt i en ramme.
 *
 * Ejer drv_uart_test direkte under §1's "Eksklusiv driver-ejerskab i App-laget" (0.27), som i
 * [D333] (#265): app_testcmd er driverens eneste forbruger (krav 1, håndhævet af check_layering).
 * Driveren rører ingen delt perifer-enhed, for UART1 ejes af drv_uart1, som drv_uart_test og
 * drv_dbglog begge bruger (krav 2). Den leverer færdige bytes og statuskoder uden registersemantik
 * (krav 3). Al politik her (rammesamling, resync, vinduet, fejlsvar) er FR-kortlagt
 * applikationslogik, så et svc_uart ville være ren videresendelse (krav 4). Host-testet mod
 * mock_drv_uart_test (krav 5). Opstår en anden forbruger, falder undtagelsen (krav 6).
 */
#include "app_testcmd.h"
#include "app_uartfmt.h"
#include "drv/drv_uart_test.h"
#include "drv/drv_dbglog.h"    /* [UART]-linjen — tværgående diagnostisk udgang, jf. CONVENTIONS §1 */

#include <stddef.h>

/* Rammens layout (FR-1200). */
#define APPTESTCMD_FRAME_LEN    6u
#define APPTESTCMD_POS_START    0u   /* '$' */
#define APPTESTCMD_POS_CMD      1u
#define APPTESTCMD_POS_COLON    2u   /* ':' */
#define APPTESTCMD_POS_TENS     3u
#define APPTESTCMD_POS_ONES     4u
#define APPTESTCMD_POS_END      5u   /* ';' */
#define APPTESTCMD_IDX_IDLE     0u   /* venter på '$' */

#define APPTESTCMD_START_CHAR   '$'
#define APPTESTCMD_COLON_CHAR   ':'
#define APPTESTCMD_END_CHAR     ';'
#define APPTESTCMD_DEC_RADIX    10u

static AppTestcmd_Handler_t s_handler;
static bool                 s_enabled;        /* vinduet (§9.51) */
static uint8_t              s_frame[APPTESTCMD_FRAME_LEN];
static uint8_t              s_idx;            /* rammesamlerens position, se filhovedet */
static uint32_t             s_lastRxErrors;   /* sidst sete fejltæller */

/* Skriv en streng på UART1 gennem den ejede driver. Alle kvitteringer og fejlsvar går her.
 *
 * accepteret-tab: WriteStr melder ERR_TX_TIMEOUT, hvis drv_uart1 måtte opgive mindst én byte (død
 * TX). Der er ingen fangst og ingen gentagelse: den eneste kanal, tabet kunne meldes på, er den, der
 * er død, og en gentagelse ville spilde endnu len × timeout. Observablen er den manglende eller
 * afkortede kvittering på bænk-pc'en, som gentager kommandoen (FR-1200, §9.49). */
static void WriteOut(const char* s)
{
    // CONVENTION-EXCEPTION: eksklusiv driver-ejerskab i App-laget (§1, 0.27 — #11): app_testcmd
    // ejer drv_uart_test; krav 2 holder, fordi UART1 ejes af drv_uart1 (se filhovedet).
    (void)DrvUartTest_WriteStr(s);
}

/* Skriv "[UART] rx-fejl <n>" som én Puts gennem fritekst-kontakten (§9.46). */
static void LogRxErrors(uint32_t n)
{
    char line[APPUARTFMT_LINE_CAP];
    if (AppUartfmt_FormatRxErrorLine(line, sizeof(line), n) != 0u)
    {
        DrvDbglog_Puts(line);
    }
}

void AppTestcmd_Init(void)
{
    s_handler      = NULL;
    s_enabled      = false;   /* §9.51: ingen kommandoer under opstart; roden åbner vinduet */
    s_idx          = APPTESTCMD_IDX_IDLE;
    s_lastRxErrors = 0u;

    // CONVENTION-EXCEPTION: eksklusiv driver-ejerskab i App-laget (§1, 0.27 — #11): app_testcmd
    // ejer drv_uart_test; krav 2 holder, fordi UART1 ejes af drv_uart1 (se filhovedet).
    DrvUartTest_Init();
}

void AppTestcmd_SetEnabled(bool enabled)
{
    s_enabled = enabled;
    if (!enabled)
    {
        s_idx = APPTESTCMD_IDX_IDLE;   /* en halv ramme bevares ikke */
    }
}

AppTestcmd_Status_t AppTestcmd_RegisterHandler(AppTestcmd_Handler_t fn)
{
    if (fn == NULL)
    {
        return APPTESTCMD_ERR_PARAM;
    }
    s_handler = fn;
    return APPTESTCMD_OK;
}

void AppTestcmd_SendStatus(const char* status)
{
    if (status != NULL)
    {
        WriteOut(status);
    }
}

static bool IsDigit(uint8_t b)
{
    return (b >= (uint8_t)'0') && (b <= (uint8_t)'9');
}

/* Validér den samlede ramme, og kald handleren eller svar med 1.0's fejltekst (§9.45, §10.5). */
static void ProcessFrame(void)
{
    /* `$` på plads 0 tjekkes ikke: FeedByte starter kun en ramme på `$` (resync, §9.65), så
     * pladsen kan ikke være andet. */
    bool structOk = (s_frame[APPTESTCMD_POS_COLON] == (uint8_t)APPTESTCMD_COLON_CHAR)
                 && (s_frame[APPTESTCMD_POS_END]   == (uint8_t)APPTESTCMD_END_CHAR);
    if (!structOk)
    {
        WriteOut(APPUARTFMT_TEXT_READ_ERROR);
        return;
    }

    if (!IsDigit(s_frame[APPTESTCMD_POS_TENS]) || !IsDigit(s_frame[APPTESTCMD_POS_ONES]))
    {
        WriteOut(APPUARTFMT_TEXT_PARSE_ERROR);
        return;
    }

    char    cmd   = (char)s_frame[APPTESTCMD_POS_CMD];
    uint8_t value = (uint8_t)(((uint32_t)(s_frame[APPTESTCMD_POS_TENS] - (uint8_t)'0') * APPTESTCMD_DEC_RADIX)
                              + (uint32_t)(s_frame[APPTESTCMD_POS_ONES] - (uint8_t)'0'));

    /* Gentag fejltælleren ved hver gyldig ramme, så den kan aflæses, efter at en adapter er sat i
     * ([D333] #273). */
    if (s_lastRxErrors > 0u)
    {
        LogRxErrors(s_lastRxErrors);
    }

    if (s_handler != NULL)
    {
        s_handler(cmd, value);
    }
}

/* Tilfør én RX-byte til rammesamleren. Et '$' genstarter altid (resync). */
static void FeedByte(uint8_t b)
{
    if (b == (uint8_t)APPTESTCMD_START_CHAR)
    {
        s_frame[APPTESTCMD_POS_START] = b;
        s_idx = APPTESTCMD_POS_START + 1u;
        return;
    }
    if (s_idx == APPTESTCMD_IDX_IDLE)
    {
        return;   /* støj før rammestart */
    }

    s_frame[s_idx] = b;
    ++s_idx;
    if (s_idx >= APPTESTCMD_FRAME_LEN)
    {
        s_idx = APPTESTCMD_IDX_IDLE;
        ProcessFrame();
    }
}

void AppTestcmd_Tick(void)
{
    // CONVENTION-EXCEPTION: eksklusiv driver-ejerskab i App-laget (§1, 0.27 — #11), som ovenfor.
    DrvUartTest_Poll();

    /* RX tømmes altid, også uden for vinduet, så der aldrig opstår overrun (§9.51). Ringen har kun
     * bytes fra før en eventuel fejl i denne poll (drv_uart_test.h), så de behandles først. */
    uint8_t b = 0u;
    // CONVENTION-EXCEPTION: eksklusiv driver-ejerskab i App-laget (§1, 0.27 — #11), som ovenfor.
    while (DrvUartTest_ReadByte(&b))
    {
        if (!s_enabled)
        {
            s_idx = APPTESTCMD_IDX_IDLE;   /* kasseret uden svar; ingen halv ramme bevares */
            continue;
        }
        FeedByte(b);
    }

    // CONVENTION-EXCEPTION: eksklusiv driver-ejerskab i App-laget (§1, 0.27 — #11), som ovenfor.
    uint32_t rxErrors = DrvUartTest_GetRxErrorCount();
    if (rxErrors != s_lastRxErrors)
    {
        s_lastRxErrors = rxErrors;
        s_idx = APPTESTCMD_IDX_IDLE;   /* §6: "Fejlen ryddes, og rammen tabes" */
        LogRxErrors(rxErrors);
    }
}
