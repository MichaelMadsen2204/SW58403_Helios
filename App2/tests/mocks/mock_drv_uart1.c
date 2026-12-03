/*
 * mock_drv_uart1.c — host-mock af UART1-perifer-ejeren (se mock_drv_uart1.h).
 */
#include "mock_drv_uart1.h"

#include <string.h>

#define MOCK_UART1_RX_NOISE_BYTE  0x55u   /* endless-tilstand: vilkårlig støjbyte uden fejlflag */

typedef struct
{
    uint8_t byte;
    bool    error;
} MockUart1_RxEntry_t;

static MockUart1_RxEntry_t s_rxFifo[MOCK_UART1_RX_FIFO];
static uint32_t            s_rxCount;
static bool                s_rxEndless;

static char     s_tx[MOCK_UART1_TX_BUF];
static size_t   s_txLen;
static size_t   s_txDropped;
static bool     s_txStalled;
static uint32_t s_txTimeouts;
static uint32_t s_drainCount;

void MockDrvUart1_Reset(void)
{
    s_rxCount    = 0u;
    s_rxEndless  = false;
    s_txLen      = 0u;
    s_txDropped  = 0u;
    s_txStalled  = false;
    s_txTimeouts = 0u;
    s_drainCount = 0u;
    memset(s_tx, 0, sizeof(s_tx));
}

bool MockDrvUart1_PushRx(uint8_t b, bool rxError)
{
    if (s_rxCount >= MOCK_UART1_RX_FIFO)
    {
        return false;
    }
    s_rxFifo[s_rxCount].byte  = b;
    s_rxFifo[s_rxCount].error = rxError;
    ++s_rxCount;
    return true;
}

void     MockDrvUart1_SetEndlessRx(bool endless) { s_rxEndless = endless; }
uint32_t MockDrvUart1_GetRxPending(void)         { return s_rxCount; }

const char* MockDrvUart1_GetTx(void)              { return s_tx; }
size_t      MockDrvUart1_GetTxCount(void)         { return s_txLen; }
size_t      MockDrvUart1_GetTxDropCount(void)     { return s_txDropped; }
void        MockDrvUart1_SetTxStalled(bool st)    { s_txStalled = st; }
uint32_t    MockDrvUart1_GetTxTimeoutCount(void)  { return s_txTimeouts; }

static void RxPop(void)
{
    for (uint32_t i = 1u; i < s_rxCount; ++i)
    {
        s_rxFifo[i - 1u] = s_rxFifo[i];
    }
    --s_rxCount;
}

/* --- Mockede driver-funktioner --- */

DrvUart1_Status_t DrvUart1_PutByte(uint8_t b)
{
    if (s_txStalled)
    {
        ++s_txTimeouts;
        return DRVUART1_ERR_TX_TIMEOUT;
    }
    if (s_txLen < (MOCK_UART1_TX_BUF - 1u))
    {
        s_tx[s_txLen] = (char)b;
        ++s_txLen;
        s_tx[s_txLen] = '\0';
    }
    else
    {
        ++s_txDropped;   /* synligt: testene påstår 0 */
    }
    return DRVUART1_OK;
}

bool DrvUart1_RxReady(void)
{
    return (s_rxCount > 0u) || s_rxEndless;
}

/* plib-semantik: fejlflaget gælder øverste byte; ved fejl ryddes flaget, og hele FIFO'en drænes. */
bool DrvUart1_RxErrorGetAndClear(void)
{
    if ((s_rxCount > 0u) && s_rxFifo[0].error)
    {
        s_rxCount = 0u;
        return true;
    }
    return false;
}

uint8_t DrvUart1_RxReadByte(void)
{
    if (s_rxCount == 0u)
    {
        return MOCK_UART1_RX_NOISE_BYTE;
    }
    uint8_t b = s_rxFifo[0].byte;
    RxPop();
    return b;
}

uint32_t MockDrvUart1_GetDrainCount(void) { return s_drainCount; }

DrvUart1_Status_t DrvUart1_DrainTx(void)
{
    s_drainCount++;
    return s_txStalled ? DRVUART1_ERR_TX_TIMEOUT : DRVUART1_OK;
}
