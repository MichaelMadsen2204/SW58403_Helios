/*
 * mock_drv_uart1.h — host-mock af UART1-perifer-ejeren (drv/drv_uart1.h, #11).
 *
 * RX-siden er en fødet FIFO med plib_uart1's semantik: fejlflaget gælder øverste byte, og
 * RxErrorGetAndClear rydder flaget og dræner HELE FIFO'en (PRD §9.46). Det er en håndkopi af
 * genereret kode ([D333] `mock_drv_uart1.c` @ fe1787d, #299). Helios har endnu ingen
 * check_uart_contract.py, der bevogter kopien mod App2's plib_uart1; indtil da holdes den af review
 * (CONVENTIONS §0, "Vagter i Helios").
 *
 * TX-siden opsamler bytes og kan stalles, så forbrugernes timeout-sti kan host-testes.
 * Drops er synlige ([D333] #303): PushRx returnerer false ved fuld FIFO, og TX-bytes ud over
 * opsamlingen tælles i GetTxDropCount, som testene påstår er 0.
 */
#pragma once

#include "drv/drv_uart1.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define MOCK_UART1_RX_FIFO   32u    /* > DRV_UART_TEST_POLL_MAX_BYTES */
#define MOCK_UART1_TX_BUF    512u

/* Tom RX-FIFO, ikke endless, TX tom og ikke stallet, tællere 0. Kald i setUp(). */
void MockDrvUart1_Reset(void);

/* Læg én byte bagest i RX-FIFO'en, med eller uden fejlflag. false = mock-FIFO fuld, byten er IKKE
 * lagt ind. */
bool MockDrvUart1_PushRx(uint8_t b, bool rxError);

/* Endless: RxReady svarer altid ja (kontinuerlig støj uden fejlflag). */
void MockDrvUart1_SetEndlessRx(bool endless);

/* Antal bytes tilbage i RX-FIFO'en. */
uint32_t MockDrvUart1_GetRxPending(void);

/* Opsamlet TX som nul-termineret tekst, antal opsamlede bytes og antal bytes, der ikke kunne
 * opsamles (mock-bufferen fuld). */
const char* MockDrvUart1_GetTx(void);
size_t      MockDrvUart1_GetTxCount(void);
size_t      MockDrvUart1_GetTxDropCount(void);

/* TX-stall: PutByte opgiver hver byte med ERR_TX_TIMEOUT, som en død TX med UTXBF sat. */
void     MockDrvUart1_SetTxStalled(bool stalled);
uint32_t MockDrvUart1_GetTxTimeoutCount(void);
uint32_t MockDrvUart1_GetDrainCount(void);   /* antal DrvUart1_DrainTx; svarer TIMEOUT, når TX er stallet */
