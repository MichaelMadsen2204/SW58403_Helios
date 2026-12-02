/*
 * drv_uart_test.h — UART1-testinterfacets driver (Hardware Layer, PRD FR-1200, §9.46, §9.49).
 *
 * Ikke-blokerende adgang til UART1 for testprotokollen (app_testcmd): Poll() flytter bytes fra
 * hardware-FIFO'en til en intern ringbuffer, og WriteStr() skriver en streng. Rører ikke plib_uart1
 * selv: UART1 ejes af drv_uart1, som denne driver og drv_dbglog begge bruger. Mekanismen er
 * [D333]'s (`drv_uart_test.h` @ fe1787d, #273).
 *
 * Poll() venter aldrig på hardware. Den tjekker fejlflag før hver byte (PRD §9.46), tæller og
 * kasserer fejl og er bundet til DRV_UART_TEST_POLL_MAX_BYTES pr. kald (CONVENTIONS §4).
 *
 * Helios-afvigelse fra [D333]: Poll() stopper ved en RX-fejl i stedet for at læse videre. Så ligger
 * alle bytes i ringen fra før fejlen, når app_testcmd ser fejltælleren ændre sig, og den kan tabe
 * den halve ramme præcist (PRD §6: "Fejlen ryddes, og rammen tabes").
 *
 * Host-testet mod mock_drv_uart1 (test_drv_uart_test).
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

/* UART1's RX-FIFO er 8 bytes dyb (PIC32MZ DA). Loftet pr. Poll() er 2 × dybden, så en normal FIFO
 * tømmes i ét kald, mens kontinuerlig støj aldrig kan holde tick'et fanget (§4).
 *
 * Åben risiko (review 2026-11-30 på #11): Ved 115200 baud er FIFO'en fuld efter ca. 0,7 ms. Sender
 * et stativ to rammer i træk, og er main-loopet langsommere end det, giver det OERR (§9.46), og
 * rammen tabes. Mocken modellerer ikke OERR, så det kan kun måles på bænken (§9.49). Målingen og
 * valget mellem poll og RX-interrupt hører til target-wiringen af UART (#18). */
#define DRV_UART_TEST_HW_FIFO_DEPTH    8u
#define DRV_UART_TEST_POLL_MAX_BYTES   (2u * DRV_UART_TEST_HW_FIFO_DEPTH)

/* Intern RX-ringbuffer (brugbar kapacitet = RX_BUF - 1). Skal være en 2-potens (maske-baseret
 * ring). Eksponeret, så testen kan påstå den eksakte kapacitet. */
#define DRV_UART_TEST_RX_BUF           64u

typedef enum
{
    DRVUARTTEST_OK = 0,
    DRVUARTTEST_ERR_PARAM,        /* NULL-streng */
    DRVUARTTEST_ERR_TX_TIMEOUT,   /* mindst én byte blev opgivet af drv_uart1 (død TX); resten er forsøgt */
} DrvUartTest_Status_t;

/* Nulstil ringbufferen og fejltælleren. UART1 selv initialiseres af Harmony. */
void DrvUartTest_Init(void);

/* Flyt tilgængelige RX-bytes fra hardware-FIFO'en til ringen. Ikke-blokerende og bundet. Ved en
 * RX-fejl tælles fejlen, og pollen stopper (se filhovedet).
 *
 * accepteret-tab: ved en RX-fejl dræner drv_uart1 hele hardware-FIFO'en (plib-semantik), så også
 * gode bytes bag fejlbyten går tabt. Tabet er afgrænset til den igangværende ramme: app_testcmd
 * taber den halve ramme, `$` resynkroniserer, og afsenderen gentager kommandoen (PRD §9.46). */
void DrvUartTest_Poll(void);

/* Hent én byte fra ringen. Returnerer false, hvis den er tom eller b er NULL. */
bool DrvUartTest_ReadByte(uint8_t* b);

/* Antal RX-fejlhændelser (én fejl = ét dræn af FIFO'en) siden Init. Monoton, wrapper ved
 * UINT32_MAX. */
uint32_t DrvUartTest_GetRxErrorCount(void);

/* Skriv en nul-termineret streng gennem drv_uart1's bundne putc. Synkron: når kaldet returnerer, er
 * hver byte afleveret eller opgivet. En opgivet byte stopper ikke resten. Returnerer ERR_TX_TIMEOUT,
 * hvis mindst én byte blev opgivet, og ERR_PARAM ved NULL. */
DrvUartTest_Status_t DrvUartTest_WriteStr(const char* str);
