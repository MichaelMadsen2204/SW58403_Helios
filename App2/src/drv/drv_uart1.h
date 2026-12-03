/*
 * drv_uart1.h — UART1-perifer-ejer (Hardware Layer, PRD FR-1200, §9.49).
 *
 * Det eneste håndskrevne modul, der må kalde plib_uart1. UART1 er en delt ressource:
 * drv_dbglog (fri udviklertekst bag `$D`-kontakten) og drv_uart_test (FR-1200/1201-kvitteringer og
 * RX-pollen) bruger samme fysiske linje og går begge gennem ÉN bundet putc (CONVENTIONS §1, 0.27
 * krav 2). Mekanismen er [D333]'s (`drv_uart1.h` @ fe1787d, #265).
 *
 * Arbitrering findes ikke og er ikke nødvendig: alle kald sker i main-loop-kontekst, og hvert kald
 * afleverer hele sin streng synkront. Ingen ISR eller NMI skriver her (#11: intet output fra ISR).
 * Kommer der en, skal linje-serialisering indføres her, ikke i forbrugerne.
 *
 * Headeren er fri for Harmony-typer, så forbrugere og mocks kan inkludere den uden XC32.
 * drv_uart1.c bygges kun til target og hører til det separate HITL-issue for UART1 (#11). Host-tests
 * bruger tests/mocks/mock_drv_uart1, hvis RX-FIFO er en håndkopi af plib'ens semantik (se mocken).
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

/* Maks. ventetid pr. byte på TX-plads (UTXBF), derefter opgives byten (PRD §9.49: "en byte venter
 * højst 2 ms på TX-plads og opgives derefter"). 2 ms ≈ 23 byte-tider ved 115200 baud (FR-1200), så
 * grænsen nås kun med død TX-hardware. */
#define DRV_UART1_TX_BYTE_TIMEOUT_MS   2u

typedef enum
{
    DRVUART1_OK = 0,
    DRVUART1_ERR_TX_TIMEOUT,   /* byten blev opgivet: UTXBF var sat i hele timeouten */
} DrvUart1_Status_t;

/* TX: skriv én byte, bundet. Venter højst DRV_UART1_TX_BYTE_TIMEOUT_MS på plads i TX-FIFO'en og
 * returnerer ERR_TX_TIMEOUT, hvis byten opgives. Blokerer aldrig ud over timeouten. */
DrvUart1_Status_t DrvUart1_PutByte(uint8_t b);

/* Maks. ventetid på, at TX-FIFO'en og skifteregistret er tømt før sleep (FR-120). 8 bytes i FIFO'en
 * tager ca. 0,7 ms ved 115200 baud, så grænsen nås kun med død TX-hardware. */
#define DRV_UART1_DRAIN_TIMEOUT_MS     5u

/* Vent, til alt sendt er ude af linjen (TRMT), højst DRV_UART1_DRAIN_TIMEOUT_MS. Undtagelse fra
 * NFR-011, som PRD §4.1 nævner: kun før sleep. Returnerer DRVUART1_ERR_TX_TIMEOUT ved timeout. */
DrvUart1_Status_t DrvUart1_DrainTx(void);

/* RX-primitiver. Ingen af dem venter på hardware (CONVENTIONS §4). plib'ens UART1_Read er forbudt,
 * for den venter ubundet på URXDA.
 *   - RxReady:            ren statuslæsning (U1STA.URXDA): mindst én byte i hardware-FIFO'en.
 *   - RxErrorGetAndClear: FERR/PERR/OERR på øverste byte? Rydder flagene og dræner HELE
 *                         hardware-FIFO'en (plib-semantik, PRD §9.46).
 *   - RxReadByte:         én U1RXREG-læsning; kun meningsfuld efter RxReady == true. */
bool    DrvUart1_RxReady(void);
bool    DrvUart1_RxErrorGetAndClear(void);
uint8_t DrvUart1_RxReadByte(void);
