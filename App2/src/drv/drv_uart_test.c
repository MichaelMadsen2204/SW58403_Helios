/*
 * drv_uart_test.c — UART1-testinterfacets driver (se drv_uart_test.h).
 *
 * RX: Poll() flytter hardware-FIFO'en til en intern ringbuffer (kaldes fra main-loopet, ikke fra
 * ISR). TX: strengen skrives byte for byte gennem drv_uart1's bundne putc. Filen rører ikke
 * plib_uart1 og bygges derfor ens på host og target; test_drv_uart_test linker den mod
 * mock_drv_uart1. Porteret fra [D333] `drv_uart_test.c` @ fe1787d.
 *
 * Worst-case pr. Poll(): DRV_UART_TEST_POLL_MAX_BYTES (16) iterationer × (RxReady + fejlstatus +
 * RxReadByte), og ét dræn ved en fejl (≤ FIFO-dybde + 1 læsninger, drv_uart1.h). Ingen af dem
 * venter på hardware (§4). Worst-case pr. WriteStr(): len × DRV_UART1_TX_BYTE_TIMEOUT_MS, og kun
 * ved død TX.
 */
#include "drv_uart_test.h"
#include "drv_uart1.h"

#include <stddef.h>

#define DRV_UART_TEST_RX_MASK   (DRV_UART_TEST_RX_BUF - 1u)

_Static_assert((DRV_UART_TEST_RX_BUF & DRV_UART_TEST_RX_MASK) == 0u,
               "DRV_UART_TEST_RX_BUF skal være en 2-potens (maske-baseret ring)");

static uint8_t  s_rx[DRV_UART_TEST_RX_BUF];
static uint16_t s_head;       /* skriveindeks (Poll) */
static uint16_t s_tail;       /* læseindeks (ReadByte) */
static uint32_t s_rxErrors;   /* RX-fejlhændelser siden Init */

void DrvUartTest_Init(void)
{
    s_head     = 0u;
    s_tail     = 0u;
    s_rxErrors = 0u;
}

void DrvUartTest_Poll(void)
{
    for (uint32_t n = 0u; (n < DRV_UART_TEST_POLL_MAX_BYTES) && DrvUart1_RxReady(); ++n)
    {
        if (DrvUart1_RxErrorGetAndClear())
        {
            ++s_rxErrors;
            break;   /* Helios: bytes efter drænet hører til næste poll (drv_uart_test.h) */
        }

        uint16_t next = (uint16_t)((s_head + 1u) & DRV_UART_TEST_RX_MASK);
        if (next == s_tail)
        {
            break;   /* ringen er fuld; resten bliver i FIFO'en til næste poll */
        }
        s_rx[s_head] = DrvUart1_RxReadByte();
        s_head = next;
    }
}

bool DrvUartTest_ReadByte(uint8_t* b)
{
    if ((b == NULL) || (s_tail == s_head))
    {
        return false;
    }
    *b = s_rx[s_tail];
    s_tail = (uint16_t)((s_tail + 1u) & DRV_UART_TEST_RX_MASK);
    return true;
}

uint32_t DrvUartTest_GetRxErrorCount(void)
{
    return s_rxErrors;
}

DrvUartTest_Status_t DrvUartTest_WriteStr(const char* str)
{
    if (str == NULL)
    {
        return DRVUARTTEST_ERR_PARAM;
    }

    DrvUartTest_Status_t st = DRVUARTTEST_OK;
    while (*str != '\0')
    {
        if (DrvUart1_PutByte((uint8_t)*str) != DRVUART1_OK)
        {
            st = DRVUARTTEST_ERR_TX_TIMEOUT;   /* byten er opgivet; resten forsøges, hver bundet */
        }
        ++str;
    }
    return st;
}
