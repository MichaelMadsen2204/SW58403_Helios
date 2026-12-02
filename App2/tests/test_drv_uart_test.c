/*
 * test_drv_uart_test.c — RX-pollen og TX-strengen i drv_uart_test (#11, PRD §9.46, §9.49).
 *
 * Tester den ægte drv_uart_test.c mod mock_drv_uart1 (fødet RX-FIFO med plib-semantik og en
 * TX-opsamler, der kan stalles). Porteret fra [D333] `tests/test_drv_uart_test.c` @ fe1787d, plus
 * Helios-afvigelsen: Poll() stopper ved en RX-fejl (se drv_uart_test.h).
 */
#include "unity.h"
#include "drv/drv_uart_test.h"
#include "mock_drv_uart1.h"
#include <string.h>

void setUp(void)
{
    MockDrvUart1_Reset();
    DrvUartTest_Init();
}

void tearDown(void)
{
    TEST_ASSERT_EQUAL_size_t_MESSAGE(0u, MockDrvUart1_GetTxDropCount(), "mock-TX fuld — bytes droppet i mocken");
}

/* Fød én byte. Et drop ved fuld mock-FIFO er en fejl i måleudstyret, så den påstås her. */
static void Push(uint8_t b, bool rxError)
{
    TEST_ASSERT_TRUE_MESSAGE(MockDrvUart1_PushRx(b, rxError), "mock-FIFO fuld — byte droppet i mocken");
}

/* Tøm ringen og returnér antal bytes (sidste byte i *last, hvis last != NULL). */
static uint32_t DrainRing(uint8_t* last)
{
    uint32_t n = 0u;
    uint8_t  b = 0u;
    while (DrvUartTest_ReadByte(&b))
    {
        ++n;
        if (last != NULL)
        {
            *last = b;
        }
    }
    return n;
}

/* ============================ Normal vej ============================ */

void test_DrvUartTest_Poll_GodeBytes_FlyttesTilRingIRaekkefoelge(void)
{
    Push((uint8_t)'$', false);
    Push((uint8_t)'1', false);
    Push((uint8_t)':', false);

    DrvUartTest_Poll();

    uint8_t b = 0u;
    TEST_ASSERT_TRUE(DrvUartTest_ReadByte(&b));
    TEST_ASSERT_EQUAL_UINT8((uint8_t)'$', b);
    TEST_ASSERT_TRUE(DrvUartTest_ReadByte(&b));
    TEST_ASSERT_EQUAL_UINT8((uint8_t)'1', b);
    TEST_ASSERT_TRUE(DrvUartTest_ReadByte(&b));
    TEST_ASSERT_EQUAL_UINT8((uint8_t)':', b);
    TEST_ASSERT_FALSE(DrvUartTest_ReadByte(&b));
    TEST_ASSERT_EQUAL_UINT32(0u, DrvUartTest_GetRxErrorCount());
}

void test_DrvUartTest_Poll_TomFifo_IngenBytesIngenFejl(void)
{
    DrvUartTest_Poll();

    TEST_ASSERT_EQUAL_UINT32(0u, DrainRing(NULL));
    TEST_ASSERT_EQUAL_UINT32(0u, DrvUartTest_GetRxErrorCount());
}

void test_DrvUartTest_ReadByte_NullPeger_ReturnererFalseOgTagerIntet(void)
{
    Push((uint8_t)'A', false);
    DrvUartTest_Poll();

    TEST_ASSERT_FALSE(DrvUartTest_ReadByte(NULL));
    TEST_ASSERT_EQUAL_UINT32(1u, DrainRing(NULL));
}

/* ============================ RX-fejl (§9.46) ============================ */

void test_DrvUartTest_Poll_FejlPaaOeversteByte_TaellerOgKasserer(void)
{
    Push(0x00u, true);

    DrvUartTest_Poll();

    TEST_ASSERT_EQUAL_UINT32(1u, DrvUartTest_GetRxErrorCount());
    TEST_ASSERT_EQUAL_UINT32(0u, DrainRing(NULL));
}

void test_DrvUartTest_Poll_FejlByteEfterfulgtAfGode_DraenerAltSomPlibOgTaellerEn(void)
{
    Push(0x00u, true);
    Push((uint8_t)'$', false);
    Push((uint8_t)'1', false);

    DrvUartTest_Poll();

    TEST_ASSERT_EQUAL_UINT32(1u, DrvUartTest_GetRxErrorCount());
    TEST_ASSERT_EQUAL_UINT32(0u, DrainRing(NULL));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUart1_GetRxPending());
}

void test_DrvUartTest_Poll_GodeBytesFoerFejlByte_LeveresOgFejlenTaelles(void)
{
    Push((uint8_t)'$', false);
    Push((uint8_t)'1', false);
    Push(0x00u, true);

    DrvUartTest_Poll();

    uint8_t last = 0u;
    TEST_ASSERT_EQUAL_UINT32(2u, DrainRing(&last));
    TEST_ASSERT_EQUAL_UINT8((uint8_t)'1', last);
    TEST_ASSERT_EQUAL_UINT32(1u, DrvUartTest_GetRxErrorCount());
}

void test_DrvUartTest_Poll_StoejEfterFejl_StopperVedFejlenIDennePoll(void)
{
    /* Helios: bytes, der ankommer efter drænet, læses først i næste poll. Endless-støj står for
     * en byte, der når at ankomme under drænet. */
    Push(0x00u, true);
    MockDrvUart1_SetEndlessRx(true);

    DrvUartTest_Poll();

    TEST_ASSERT_EQUAL_UINT32(1u, DrvUartTest_GetRxErrorCount());
    TEST_ASSERT_EQUAL_UINT32(0u, DrainRing(NULL));
}

void test_DrvUartTest_Poll_EfterFejl_NaestePollLaeserNormaltIgen(void)
{
    Push(0x00u, true);
    DrvUartTest_Poll();

    Push((uint8_t)'A', false);
    DrvUartTest_Poll();

    uint8_t last = 0u;
    TEST_ASSERT_EQUAL_UINT32(1u, DrainRing(&last));
    TEST_ASSERT_EQUAL_UINT8((uint8_t)'A', last);
    TEST_ASSERT_EQUAL_UINT32(1u, DrvUartTest_GetRxErrorCount());
}

void test_DrvUartTest_Poll_FlereFejlOverFlerePolls_Akkumulerer(void)
{
    Push(0x00u, true);
    DrvUartTest_Poll();
    Push(0xFFu, true);
    DrvUartTest_Poll();
    Push(0x55u, true);
    DrvUartTest_Poll();

    TEST_ASSERT_EQUAL_UINT32(3u, DrvUartTest_GetRxErrorCount());
}

/* ============================ Bunding (CONVENTIONS §4) ============================ */

void test_DrvUartTest_Poll_FifoDerAldrigToemmes_StopperVedLoftet(void)
{
    MockDrvUart1_SetEndlessRx(true);

    DrvUartTest_Poll();

    TEST_ASSERT_EQUAL_UINT32((uint32_t)DRV_UART_TEST_POLL_MAX_BYTES, DrainRing(NULL));
}

void test_DrvUartTest_Poll_RingFuld_RummerPraeciskapaciteten(void)
{
    const uint32_t pollsToOverfill = (DRV_UART_TEST_RX_BUF / DRV_UART_TEST_POLL_MAX_BYTES) + 1u;
    MockDrvUart1_SetEndlessRx(true);
    for (uint32_t i = 0u; i < pollsToOverfill; ++i)
    {
        DrvUartTest_Poll();
    }

    TEST_ASSERT_EQUAL_UINT32((uint32_t)DRV_UART_TEST_RX_BUF - 1u, DrainRing(NULL));
    TEST_ASSERT_EQUAL_UINT32(0u, DrvUartTest_GetRxErrorCount());
}

void test_DrvUartTest_Poll_RingFuld_RestenBliverIFifoenTilNaestePoll(void)
{
    /* Fyld ringen til én plads før fuld, læg så tre bytes i FIFO'en: to må blive liggende. */
    const uint32_t fill = (uint32_t)DRV_UART_TEST_RX_BUF - 2u;
    for (uint32_t i = 0u; i < fill; )
    {
        uint32_t chunk = 0u;
        while ((chunk < DRV_UART_TEST_POLL_MAX_BYTES) && (i < fill))
        {
            Push((uint8_t)'x', false);
            ++chunk;
            ++i;
        }
        DrvUartTest_Poll();
    }
    Push((uint8_t)'a', false);
    Push((uint8_t)'b', false);
    Push((uint8_t)'c', false);

    DrvUartTest_Poll();

    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvUart1_GetRxPending());
    TEST_ASSERT_EQUAL_UINT32((uint32_t)DRV_UART_TEST_RX_BUF - 1u, DrainRing(NULL));
}

/* ============================ Mockens måleudstyr ============================ */

void test_MockDrvUart1_PushRx_FuldMockFifo_ReturnererFalse(void)
{
    uint32_t accepted = 0u;
    while ((accepted < 1000u) && MockDrvUart1_PushRx((uint8_t)accepted, false))
    {
        ++accepted;
    }

    TEST_ASSERT_EQUAL_UINT32(MOCK_UART1_RX_FIFO, accepted);
}

/* ============================ Init ============================ */

void test_DrvUartTest_Init_NulstillerFejltaellerOgRing(void)
{
    Push(0x00u, true);
    DrvUartTest_Poll();
    Push((uint8_t)'y', false);
    DrvUartTest_Poll();
    TEST_ASSERT_EQUAL_UINT32(1u, DrvUartTest_GetRxErrorCount());

    DrvUartTest_Init();

    TEST_ASSERT_EQUAL_UINT32(0u, DrvUartTest_GetRxErrorCount());
    TEST_ASSERT_EQUAL_UINT32(0u, DrainRing(NULL));
}

/* ============================ TX gennem drv_uart1 ============================ */

void test_DrvUartTest_WriteStr_SkriverAlleBytesIRaekkefoelge(void)
{
    TEST_ASSERT_EQUAL(DRVUARTTEST_OK, DrvUartTest_WriteStr("#1:05;\r\n"));

    TEST_ASSERT_EQUAL_STRING("#1:05;\r\n", MockDrvUart1_GetTx());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUart1_GetTxTimeoutCount());
}

void test_DrvUartTest_WriteStr_TomStreng_OkOgIntetSkrevet(void)
{
    TEST_ASSERT_EQUAL(DRVUARTTEST_OK, DrvUartTest_WriteStr(""));
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUart1_GetTxCount());
}

void test_DrvUartTest_WriteStr_Null_ErrParamOgIntetSkrevet(void)
{
    TEST_ASSERT_EQUAL(DRVUARTTEST_ERR_PARAM, DrvUartTest_WriteStr(NULL));
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUart1_GetTxCount());
}

void test_DrvUartTest_WriteStr_DoedTx_OpgiverHverByteOgMelderTimeout(void)
{
    const char* ack = "#1:05;\r\n";
    MockDrvUart1_SetTxStalled(true);

    TEST_ASSERT_EQUAL(DRVUARTTEST_ERR_TX_TIMEOUT, DrvUartTest_WriteStr(ack));

    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUart1_GetTxCount());
    TEST_ASSERT_EQUAL_UINT32((uint32_t)strlen(ack), MockDrvUart1_GetTxTimeoutCount());
}

void test_DrvUartTest_WriteStr_TxLevendeIgen_SkriverNormalt(void)
{
    MockDrvUart1_SetTxStalled(true);
    (void)DrvUartTest_WriteStr("#1:05;\r\n");
    MockDrvUart1_SetTxStalled(false);

    TEST_ASSERT_EQUAL(DRVUARTTEST_OK, DrvUartTest_WriteStr("#2:03;\r\n"));

    TEST_ASSERT_EQUAL_STRING("#2:03;\r\n", MockDrvUart1_GetTx());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_DrvUartTest_Poll_GodeBytes_FlyttesTilRingIRaekkefoelge);
    RUN_TEST(test_DrvUartTest_Poll_TomFifo_IngenBytesIngenFejl);
    RUN_TEST(test_DrvUartTest_ReadByte_NullPeger_ReturnererFalseOgTagerIntet);
    RUN_TEST(test_DrvUartTest_Poll_FejlPaaOeversteByte_TaellerOgKasserer);
    RUN_TEST(test_DrvUartTest_Poll_FejlByteEfterfulgtAfGode_DraenerAltSomPlibOgTaellerEn);
    RUN_TEST(test_DrvUartTest_Poll_GodeBytesFoerFejlByte_LeveresOgFejlenTaelles);
    RUN_TEST(test_DrvUartTest_Poll_StoejEfterFejl_StopperVedFejlenIDennePoll);
    RUN_TEST(test_DrvUartTest_Poll_EfterFejl_NaestePollLaeserNormaltIgen);
    RUN_TEST(test_DrvUartTest_Poll_FlereFejlOverFlerePolls_Akkumulerer);
    RUN_TEST(test_DrvUartTest_Poll_FifoDerAldrigToemmes_StopperVedLoftet);
    RUN_TEST(test_DrvUartTest_Poll_RingFuld_RummerPraeciskapaciteten);
    RUN_TEST(test_DrvUartTest_Poll_RingFuld_RestenBliverIFifoenTilNaestePoll);
    RUN_TEST(test_MockDrvUart1_PushRx_FuldMockFifo_ReturnererFalse);
    RUN_TEST(test_DrvUartTest_Init_NulstillerFejltaellerOgRing);
    RUN_TEST(test_DrvUartTest_WriteStr_SkriverAlleBytesIRaekkefoelge);
    RUN_TEST(test_DrvUartTest_WriteStr_TomStreng_OkOgIntetSkrevet);
    RUN_TEST(test_DrvUartTest_WriteStr_Null_ErrParamOgIntetSkrevet);
    RUN_TEST(test_DrvUartTest_WriteStr_DoedTx_OpgiverHverByteOgMelderTimeout);
    RUN_TEST(test_DrvUartTest_WriteStr_TxLevendeIgen_SkriverNormalt);
    return UNITY_END();
}
