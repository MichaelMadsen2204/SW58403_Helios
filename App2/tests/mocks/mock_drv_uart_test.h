/*
 * mock_drv_uart_test.h — host-mock af UART1-testinterfacets driver (drv/drv_uart_test.h, #11).
 *
 * Lader app_testcmd- og app_uartcmd-tests injicere RX-bytes (som ReadByte leverer), sætte
 * fejltælleren og læse den opsamlede TX. Drops er synlige ([D333] #303): InjectRx returnerer false,
 * hvis ikke alle bytes kunne lægges ind, og TX ud over opsamlingen tælles i GetTxDropCount, som
 * testene påstår er 0.
 */
#pragma once

#include "drv/drv_uart_test.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MOCK_UART_TEST_RX_BUF   512u
#define MOCK_UART_TEST_TX_BUF   2048u

/* Tom RX og TX, fejltæller 0, tællere 0. Kald i setUp(). */
void MockDrvUartTest_Reset(void);

/* Kø bytes til ReadByte. false = ikke plads til alle; INGEN af dem er lagt ind. */
bool MockDrvUartTest_InjectRx(const uint8_t* data, size_t len);
bool MockDrvUartTest_InjectRxStr(const char* s);

/* Bytes i køen, som ReadByte endnu ikke har leveret. */
size_t MockDrvUartTest_GetRxPending(void);

/* Opsamlet TX som nul-termineret tekst, antal bytes, bytes der ikke kunne opsamles, og tøm. */
const char* MockDrvUartTest_GetTx(void);
size_t      MockDrvUartTest_GetTxCount(void);
size_t      MockDrvUartTest_GetTxDropCount(void);
void        MockDrvUartTest_ClearTx(void);

/* Det GetRxErrorCount svarer. */
void MockDrvUartTest_SetRxErrorCount(uint32_t n);

/* Antal kald siden Reset. */
uint32_t MockDrvUartTest_GetInitCount(void);
uint32_t MockDrvUartTest_GetPollCount(void);
