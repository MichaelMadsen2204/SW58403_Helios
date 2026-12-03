/*
 * drv_uart1.c — UART1-perifer-ejer på target (se drv_uart1.h).
 *
 * Target-only: bygges kun i MPLAB-projektet. Host-tests linker tests/mocks/mock_drv_uart1.c.
 * Det eneste håndskrevne modul, der kalder plib_uart1. Porteret 1:1 fra [D333]
 * `SW_U3_REBUILD/firmware/src/drv/drv_uart1.c` @ fe1787d.
 *
 * Baud: MCC sætter PBCLK2 = 75 MHz, BRGH = 1 og U1BRG = 162, dvs. 75 MHz / (4 × 163) ≈ 115031 baud
 * (−0,15 % fra FR-1200's 115200), samme opsætning som 1.0.
 *
 * MCC's stdio (config/default/stdio/xc32_monitor.c) leder printf/scanf til UART1_Write/UART1_Read,
 * som venter ubundet. Egen kode må derfor aldrig bruge stdio; al UART1-trafik går herigennem.
 *
 * TX: UART1_WriteByte kaldes KUN efter UART1_TransmitterIsReady() har sagt ja (UTXBF ryddet), så
 * plib'ens egen `while (UTXBF)` i WriteByte aldrig spinner.
 */
#include "drv_uart1.h"

#include "definitions.h"   /* Harmony: UART1_*, SYS_TIME_CounterGet/CountToMS */

DrvUart1_Status_t DrvUart1_PutByte(uint8_t b)
{
    /* CONVENTIONS §1: rå SYS_TIME-poll til en lokal timeout (udgangen må ikke blokere boot).
     * Differencen af den rå 32-bit-tæller er wrap-sikker; MCC-006 rammer kun absolutte værdier. */
    uint32_t t0 = SYS_TIME_CounterGet();
    while (!UART1_TransmitterIsReady())
    {
        if (SYS_TIME_CountToMS(SYS_TIME_CounterGet() - t0) >= DRV_UART1_TX_BYTE_TIMEOUT_MS)
        {
            return DRVUART1_ERR_TX_TIMEOUT;   /* opgiv byten: udgangen må aldrig hænge main-loopen */
        }
    }
    UART1_WriteByte((int)b);
    return DRVUART1_OK;
}

DrvUart1_Status_t DrvUart1_DrainTx(void)
{
    /* jf. CONVENTIONS §1: rå SYS_TIME-poll til en lokal timeout, som PutByte. */
    uint32_t t0 = SYS_TIME_CounterGet();
    while (!UART1_TransmitComplete())
    {
        if (SYS_TIME_CountToMS(SYS_TIME_CounterGet() - t0) >= DRV_UART1_DRAIN_TIMEOUT_MS)
        {
            return DRVUART1_ERR_TX_TIMEOUT;
        }
    }
    return DRVUART1_OK;
}

bool DrvUart1_RxReady(void)
{
    return UART1_ReceiverIsReady();
}

bool DrvUart1_RxErrorGetAndClear(void)
{
    return UART1_ErrorGet() != UART_ERROR_NONE;   /* rydder flagene og dræner FIFO'en ved fejl */
}

uint8_t DrvUart1_RxReadByte(void)
{
    return (uint8_t)UART1_ReadByte();
}
