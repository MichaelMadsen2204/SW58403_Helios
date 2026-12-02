/*
 * mock_drv_uart_test.c — host-mock af UART1-testinterfacets driver (se mock_drv_uart_test.h).
 */
#include "mock_drv_uart_test.h"

#include <string.h>

static uint8_t  s_rx[MOCK_UART_TEST_RX_BUF];
static size_t   s_rxLen;
static size_t   s_rxPos;
static char     s_tx[MOCK_UART_TEST_TX_BUF];
static size_t   s_txLen;
static size_t   s_txDropped;
static uint32_t s_rxErrorCount;
static uint32_t s_initCount;
static uint32_t s_pollCount;

void MockDrvUartTest_Reset(void)
{
    s_rxLen        = 0u;
    s_rxPos        = 0u;
    s_txLen        = 0u;
    s_txDropped    = 0u;
    s_rxErrorCount = 0u;
    s_initCount    = 0u;
    s_pollCount    = 0u;
    memset(s_rx, 0, sizeof(s_rx));
    memset(s_tx, 0, sizeof(s_tx));
}

bool MockDrvUartTest_InjectRx(const uint8_t* data, size_t len)
{
    if ((data == NULL) || (len > (MOCK_UART_TEST_RX_BUF - s_rxLen)))
    {
        return false;
    }
    memcpy(&s_rx[s_rxLen], data, len);
    s_rxLen += len;
    return true;
}

bool MockDrvUartTest_InjectRxStr(const char* s)
{
    if (s == NULL)
    {
        return false;
    }
    return MockDrvUartTest_InjectRx((const uint8_t*)s, strlen(s));
}

size_t      MockDrvUartTest_GetRxPending(void)           { return s_rxLen - s_rxPos; }
const char* MockDrvUartTest_GetTx(void)                  { return s_tx; }
size_t      MockDrvUartTest_GetTxCount(void)             { return s_txLen; }
size_t      MockDrvUartTest_GetTxDropCount(void)         { return s_txDropped; }
void        MockDrvUartTest_SetRxErrorCount(uint32_t n)  { s_rxErrorCount = n; }
uint32_t    MockDrvUartTest_GetInitCount(void)           { return s_initCount; }
uint32_t    MockDrvUartTest_GetPollCount(void)           { return s_pollCount; }

void MockDrvUartTest_ClearTx(void)
{
    s_txLen = 0u;
    s_tx[0] = '\0';
}

/* --- Mockede driver-funktioner --- */

void DrvUartTest_Init(void)
{
    ++s_initCount;
}

void DrvUartTest_Poll(void)
{
    ++s_pollCount;   /* RX injiceres direkte af testen */
}

bool DrvUartTest_ReadByte(uint8_t* b)
{
    if ((b == NULL) || (s_rxPos >= s_rxLen))
    {
        return false;
    }
    *b = s_rx[s_rxPos];
    ++s_rxPos;
    return true;
}

uint32_t DrvUartTest_GetRxErrorCount(void)
{
    return s_rxErrorCount;
}

DrvUartTest_Status_t DrvUartTest_WriteStr(const char* str)
{
    if (str == NULL)
    {
        return DRVUARTTEST_ERR_PARAM;
    }
    while (*str != '\0')
    {
        if (s_txLen < (MOCK_UART_TEST_TX_BUF - 1u))
        {
            s_tx[s_txLen] = *str;
            ++s_txLen;
            s_tx[s_txLen] = '\0';
        }
        else
        {
            ++s_txDropped;   /* synligt: testene påstår 0 */
        }
        ++str;
    }
    return DRVUARTTEST_OK;
}
