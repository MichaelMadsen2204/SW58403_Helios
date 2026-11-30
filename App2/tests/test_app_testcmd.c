/*
 * test_app_testcmd.c — UART-rammeparseren (#11, TST-07, PRD FR-1200, §9.45, §9.46, §9.49, §9.51).
 *
 * Tester den ægte app_testcmd.c mod mock_drv_uart_test (RX-injektion, TX-opsamling) og
 * mock_drv_dbglog (fritekst-kontakten). Handleren er en spion. Kommandoernes indhold testes i
 * test_app_uartcmd.
 *
 * Sektionen "RX-fejl" påstår på loglinjen `[UART] rx-fejl N`. Loglinjen ER adfærden (PRD §6:
 * "Synlig som `[UART] rx-fejl <n>`"), og den underliggende tæller testes mod
 * DrvUartTest_GetRxErrorCount i test_drv_uart_test. Ingen produkt-observable er tilsigtet: linjen
 * findes, for at en bænk-pc kan se fejl på et link, kun bænken har (CONVENTIONS §1, 0.30 H2).
 */
#include "unity.h"
#include "app/app_testcmd.h"
#include "app/app_uartfmt.h"
#include "mock_drv_uart_test.h"
#include "mock_drv_dbglog.h"
#include <string.h>

#define SPY_MAX_CALLS  16u

static uint32_t s_calls;
static char     s_cmd[SPY_MAX_CALLS];
static uint8_t  s_val[SPY_MAX_CALLS];

static void SpyHandler(char cmd, uint8_t value)
{
    if (s_calls < SPY_MAX_CALLS)
    {
        s_cmd[s_calls] = cmd;
        s_val[s_calls] = value;
    }
    ++s_calls;
}

static void OtherHandler(char cmd, uint8_t value)
{
    (void)cmd;
    (void)value;
    TEST_FAIL_MESSAGE("den gamle handler skulle være bevaret");
}

static void Rx(const char* s)
{
    TEST_ASSERT_TRUE_MESSAGE(MockDrvUartTest_InjectRxStr(s), "mock-RX fuld — bytes droppet i mocken");
}

void setUp(void)
{
    MockDrvUartTest_Reset();
    MockDrvDbglog_Reset();
    s_calls = 0u;
    memset(s_cmd, 0, sizeof(s_cmd));
    memset(s_val, 0, sizeof(s_val));

    AppTestcmd_Init();
    TEST_ASSERT_EQUAL(APPTESTCMD_OK, AppTestcmd_RegisterHandler(SpyHandler));
    AppTestcmd_SetEnabled(true);
}

void tearDown(void)
{
    TEST_ASSERT_EQUAL_size_t_MESSAGE(0u, MockDrvUartTest_GetTxDropCount(), "mock-TX fuld");
    TEST_ASSERT_EQUAL_size_t_MESSAGE(0u, MockDrvDbglog_GetDropCount(), "mock-dbglog fuld");
}

/* ============================ Init og vinduet (§9.51) ============================ */

void test_AppTestcmd_Init_InitialisererDriveren(void)
{
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUartTest_GetInitCount());
}

void test_AppTestcmd_Init_VinduetLukket_RammeKasseresUdenSvar(void)
{
    AppTestcmd_Init();
    TEST_ASSERT_EQUAL(APPTESTCMD_OK, AppTestcmd_RegisterHandler(SpyHandler));
    Rx("$1:05;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(0u, s_calls);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

void test_AppTestcmd_Tick_UdenForVinduet_DraenerRxSaaDerIkkeOpstaarOverrun(void)
{
    AppTestcmd_SetEnabled(false);
    Rx("$1:05;$2:03;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetRxPending());
    TEST_ASSERT_EQUAL_UINT32(0u, s_calls);
}

void test_AppTestcmd_Tick_KasseretUdenForVinduet_UdfoeresIkkeSenere(void)
{
    AppTestcmd_SetEnabled(false);
    Rx("$1:05;");
    AppTestcmd_Tick();

    AppTestcmd_SetEnabled(true);
    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(0u, s_calls);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

void test_AppTestcmd_SetEnabledFalse_MidtIRamme_TaberDenHalveRamme(void)
{
    Rx("$1:0");
    AppTestcmd_Tick();
    AppTestcmd_SetEnabled(false);
    AppTestcmd_Tick();
    AppTestcmd_SetEnabled(true);
    Rx("5;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(0u, s_calls);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());   /* "5;" er støj uden '$' */
}

void test_AppTestcmd_SetEnabled_AabnetIgen_NaesteRammeUdfoeres(void)
{
    AppTestcmd_SetEnabled(false);
    AppTestcmd_SetEnabled(true);
    Rx("$2:03;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(1u, s_calls);
}

void test_AppTestcmd_Tick_PollerDriverenHverGang(void)
{
    AppTestcmd_Tick();
    AppTestcmd_Tick();
    AppTestcmd_SetEnabled(false);
    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvUartTest_GetPollCount());
}

/* ============================ Gyldige rammer (FR-1200) ============================ */

void test_AppTestcmd_GyldigRamme_KalderHandlerMedCmdOgVaerdi(void)
{
    Rx("$1:05;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(1u, s_calls);
    TEST_ASSERT_EQUAL_CHAR('1', s_cmd[0]);
    TEST_ASSERT_EQUAL_UINT8(5u, s_val[0]);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());   /* kvitteringen er handlerens */
}

void test_AppTestcmd_GyldigRamme_Graensevaerdier00Og99(void)
{
    Rx("$W:00;$M:99;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(2u, s_calls);
    TEST_ASSERT_EQUAL_UINT8(0u, s_val[0]);
    TEST_ASSERT_EQUAL_CHAR('M', s_cmd[1]);
    TEST_ASSERT_EQUAL_UINT8(99u, s_val[1]);
}

void test_AppTestcmd_GyldigRamme_KommandotegnGivesRaat(void)
{
    /* Små og store bogstaver er forskellige kommandoer ($T og $t). */
    Rx("$t:04;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_CHAR('t', s_cmd[0]);
}

void test_AppTestcmd_RammeDeltOverToTicks_UdfoeresEfterAndet(void)
{
    Rx("$3:0");
    AppTestcmd_Tick();
    TEST_ASSERT_EQUAL_UINT32(0u, s_calls);

    Rx("1;");
    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(1u, s_calls);
    TEST_ASSERT_EQUAL_UINT8(1u, s_val[0]);
}

void test_AppTestcmd_FlereRammerIEtTick_AlleUdfoeresIRaekkefoelge(void)
{
    /* §9.49: 1.0 udførte kun den første ramme i FIFO'en. */
    Rx("$1:05;$2:03;$3:01;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(3u, s_calls);
    TEST_ASSERT_EQUAL_CHAR('1', s_cmd[0]);
    TEST_ASSERT_EQUAL_CHAR('2', s_cmd[1]);
    TEST_ASSERT_EQUAL_CHAR('3', s_cmd[2]);
}

void test_AppTestcmd_StoejFoerDollar_IgnoreresUdenSvar(void)
{
    Rx("\r\nxyz;$1:05;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(1u, s_calls);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

void test_AppTestcmd_DollarMidtIRamme_Resynkroniserer(void)
{
    Rx("$1:$2:03;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(1u, s_calls);
    TEST_ASSERT_EQUAL_CHAR('2', s_cmd[0]);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

/* ============================ Ugyldige rammer (§9.45, §10.5) ============================ */

void test_AppTestcmd_ManglerKolon_ReadErrorOgIntetUdfoeres(void)
{
    Rx("$1x05;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(0u, s_calls);
    TEST_ASSERT_EQUAL_STRING(APPUARTFMT_TEXT_READ_ERROR, MockDrvUartTest_GetTx());
}

void test_AppTestcmd_ManglerSemikolon_ReadErrorOgIntetUdfoeres(void)
{
    Rx("$1:05:");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(0u, s_calls);
    TEST_ASSERT_EQUAL_STRING("uart read error\r\n", MockDrvUartTest_GetTx());
}

void test_AppTestcmd_IkkeCifferIEnerne_ParseErrorOgIntetUdfoeres(void)
{
    /* 1.0 udførte `$1:0X;` som volumen 0 (§9.45). */
    Rx("$1:0X;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(0u, s_calls);
    TEST_ASSERT_EQUAL_STRING("uart parse error\r\n", MockDrvUartTest_GetTx());
}

void test_AppTestcmd_MellemrumITierne_ParseError(void)
{
    /* 1.0 udførte `$1: 5;` som volumen 5. */
    Rx("$1: 5;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(0u, s_calls);
    TEST_ASSERT_EQUAL_STRING(APPUARTFMT_TEXT_PARSE_ERROR, MockDrvUartTest_GetTx());
}

void test_AppTestcmd_FortegnITierne_ParseError(void)
{
    Rx("$1:+5;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(0u, s_calls);
    TEST_ASSERT_EQUAL_STRING(APPUARTFMT_TEXT_PARSE_ERROR, MockDrvUartTest_GetTx());
}

void test_AppTestcmd_CifferGraenserneSlashOgKolon_ParseError(void)
{
    /* '/' og ':' ligger lige uden for '0'..'9'. */
    Rx("$1:/0;$1:9:;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(0u, s_calls);
    TEST_ASSERT_EQUAL_STRING("uart parse error\r\nuart parse error\r\n", MockDrvUartTest_GetTx());
}

void test_AppTestcmd_StrukturOgCifferFejl_ReadErrorVinder(void)
{
    Rx("$1x0X;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_STRING(APPUARTFMT_TEXT_READ_ERROR, MockDrvUartTest_GetTx());
}

void test_AppTestcmd_UgyldigRamme_NaesteGyldigeUdfoeres(void)
{
    Rx("$1:0X;$1:05;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(1u, s_calls);
    TEST_ASSERT_EQUAL_UINT8(5u, s_val[0]);
}

void test_AppTestcmd_Fejlsvar_GaarUdenomFritekstKontakten(void)
{
    DrvDbglog_SetEnabled(false);
    Rx("$1x05;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_STRING(APPUARTFMT_TEXT_READ_ERROR, MockDrvUartTest_GetTx());
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvDbglog_GetPutsCount());
}

/* ============================ Handler og SendStatus ============================ */

void test_AppTestcmd_RegisterHandler_Null_ErrParamOgGammelBevares(void)
{
    TEST_ASSERT_EQUAL(APPTESTCMD_ERR_PARAM, AppTestcmd_RegisterHandler(NULL));
    Rx("$1:05;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(1u, s_calls);
}

void test_AppTestcmd_RegisterHandler_NyHandler_ErstatterDenGamle(void)
{
    TEST_ASSERT_EQUAL(APPTESTCMD_OK, AppTestcmd_RegisterHandler(OtherHandler));
    TEST_ASSERT_EQUAL(APPTESTCMD_OK, AppTestcmd_RegisterHandler(SpyHandler));
    Rx("$1:05;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(1u, s_calls);
}

void test_AppTestcmd_UdenHandler_GyldigRammeIgnoreresUdenSvar(void)
{
    AppTestcmd_Init();
    AppTestcmd_SetEnabled(true);
    Rx("$1:05;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(0u, s_calls);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

void test_AppTestcmd_SendStatus_SkriverOrdretUdenomKontakten(void)
{
    char line[APPUARTFMT_LINE_CAP] = { 0 };
    DrvDbglog_SetEnabled(false);
    (void)AppUartfmt_FormatPowerStatus(line, sizeof(line), true);

    AppTestcmd_SendStatus(line);

    TEST_ASSERT_EQUAL_STRING("#0:01;\r\n", MockDrvUartTest_GetTx());
}

void test_AppTestcmd_SendStatus_Null_Ignoreres(void)
{
    AppTestcmd_SendStatus(NULL);

    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

/* ============================ RX-fejl (§9.46) ============================
 * Loglinjen `[UART] rx-fejl N` ER adfærden (se filhovedet). */

void test_AppTestcmd_RxFejl_NulFejl_LoggerIntet(void)
{
    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_size_t(0u, MockDrvDbglog_GetPutsCount());
}

void test_AppTestcmd_RxFejl_TaellerAendret_LoggerEnLinje(void)
{
    MockDrvUartTest_SetRxErrorCount(3u);

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_STRING("[UART] rx-fejl 3\r\n", MockDrvDbglog_GetText());
    TEST_ASSERT_EQUAL_size_t(1u, MockDrvDbglog_GetPutsCount());
}

void test_AppTestcmd_RxFejl_TaellerUaendret_GentagerIkke(void)
{
    MockDrvUartTest_SetRxErrorCount(3u);
    AppTestcmd_Tick();

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_size_t(1u, MockDrvDbglog_GetPutsCount());
}

void test_AppTestcmd_RxFejl_StortTal_FuldDecimal(void)
{
    MockDrvUartTest_SetRxErrorCount(1234567890u);

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_STRING("[UART] rx-fejl 1234567890\r\n", MockDrvDbglog_GetText());
}

void test_AppTestcmd_RxFejl_GentagesVedGyldigRamme(void)
{
    /* Tælleren kan aflæses, efter at en adapter er sat i ([D333] #273). */
    MockDrvUartTest_SetRxErrorCount(2u);
    AppTestcmd_Tick();
    Rx("$1:05;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_STRING("[UART] rx-fejl 2\r\n[UART] rx-fejl 2\r\n", MockDrvDbglog_GetText());
    TEST_ASSERT_EQUAL_UINT32(1u, s_calls);
}

void test_AppTestcmd_RxFejl_IngenGentagelseVedUgyldigRamme(void)
{
    MockDrvUartTest_SetRxErrorCount(2u);
    AppTestcmd_Tick();
    Rx("$1:0X;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_size_t(1u, MockDrvDbglog_GetPutsCount());
}

void test_AppTestcmd_RxFejl_TaberDenHalveRamme(void)
{
    /* PRD §6: "Fejlen ryddes, og rammen tabes." Bytes efter fejlen må ikke fuldende rammen. */
    Rx("$1:0");
    AppTestcmd_Tick();
    MockDrvUartTest_SetRxErrorCount(1u);
    AppTestcmd_Tick();
    Rx("7;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(0u, s_calls);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

void test_AppTestcmd_RxFejl_BytesFoerFejlenIRingen_BehandlesFoerRammenTabes(void)
{
    /* drv_uart_test stopper ved fejlen, så ringen kun har bytes fra før den. En hel ramme dér er
     * gyldig og udføres; den halve bagefter tabes. */
    Rx("$1:05;$2:0");
    MockDrvUartTest_SetRxErrorCount(1u);
    AppTestcmd_Tick();
    Rx("3;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(1u, s_calls);
    TEST_ASSERT_EQUAL_CHAR('1', s_cmd[0]);
}

void test_AppTestcmd_RxFejl_InterfacetVirkerVedNaesteRamme(void)
{
    MockDrvUartTest_SetRxErrorCount(1u);
    AppTestcmd_Tick();
    Rx("$1:05;");

    AppTestcmd_Tick();

    TEST_ASSERT_EQUAL_UINT32(1u, s_calls);
}

void test_AppTestcmd_RxFejl_KontaktenSlukket_IntetLogMenTaellesStadig(void)
{
    DrvDbglog_SetEnabled(false);
    MockDrvUartTest_SetRxErrorCount(1u);
    AppTestcmd_Tick();
    DrvDbglog_SetEnabled(true);

    AppTestcmd_Tick();   /* uændret tæller: ingen ny linje */

    TEST_ASSERT_EQUAL_size_t(0u, MockDrvDbglog_GetPutsCount());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AppTestcmd_Init_InitialisererDriveren);
    RUN_TEST(test_AppTestcmd_Init_VinduetLukket_RammeKasseresUdenSvar);
    RUN_TEST(test_AppTestcmd_Tick_UdenForVinduet_DraenerRxSaaDerIkkeOpstaarOverrun);
    RUN_TEST(test_AppTestcmd_Tick_KasseretUdenForVinduet_UdfoeresIkkeSenere);
    RUN_TEST(test_AppTestcmd_SetEnabledFalse_MidtIRamme_TaberDenHalveRamme);
    RUN_TEST(test_AppTestcmd_SetEnabled_AabnetIgen_NaesteRammeUdfoeres);
    RUN_TEST(test_AppTestcmd_Tick_PollerDriverenHverGang);
    RUN_TEST(test_AppTestcmd_GyldigRamme_KalderHandlerMedCmdOgVaerdi);
    RUN_TEST(test_AppTestcmd_GyldigRamme_Graensevaerdier00Og99);
    RUN_TEST(test_AppTestcmd_GyldigRamme_KommandotegnGivesRaat);
    RUN_TEST(test_AppTestcmd_RammeDeltOverToTicks_UdfoeresEfterAndet);
    RUN_TEST(test_AppTestcmd_FlereRammerIEtTick_AlleUdfoeresIRaekkefoelge);
    RUN_TEST(test_AppTestcmd_StoejFoerDollar_IgnoreresUdenSvar);
    RUN_TEST(test_AppTestcmd_DollarMidtIRamme_Resynkroniserer);
    RUN_TEST(test_AppTestcmd_ManglerKolon_ReadErrorOgIntetUdfoeres);
    RUN_TEST(test_AppTestcmd_ManglerSemikolon_ReadErrorOgIntetUdfoeres);
    RUN_TEST(test_AppTestcmd_IkkeCifferIEnerne_ParseErrorOgIntetUdfoeres);
    RUN_TEST(test_AppTestcmd_MellemrumITierne_ParseError);
    RUN_TEST(test_AppTestcmd_FortegnITierne_ParseError);
    RUN_TEST(test_AppTestcmd_CifferGraenserneSlashOgKolon_ParseError);
    RUN_TEST(test_AppTestcmd_StrukturOgCifferFejl_ReadErrorVinder);
    RUN_TEST(test_AppTestcmd_UgyldigRamme_NaesteGyldigeUdfoeres);
    RUN_TEST(test_AppTestcmd_Fejlsvar_GaarUdenomFritekstKontakten);
    RUN_TEST(test_AppTestcmd_RegisterHandler_Null_ErrParamOgGammelBevares);
    RUN_TEST(test_AppTestcmd_RegisterHandler_NyHandler_ErstatterDenGamle);
    RUN_TEST(test_AppTestcmd_UdenHandler_GyldigRammeIgnoreresUdenSvar);
    RUN_TEST(test_AppTestcmd_SendStatus_SkriverOrdretUdenomKontakten);
    RUN_TEST(test_AppTestcmd_SendStatus_Null_Ignoreres);
    RUN_TEST(test_AppTestcmd_RxFejl_NulFejl_LoggerIntet);
    RUN_TEST(test_AppTestcmd_RxFejl_TaellerAendret_LoggerEnLinje);
    RUN_TEST(test_AppTestcmd_RxFejl_TaellerUaendret_GentagerIkke);
    RUN_TEST(test_AppTestcmd_RxFejl_StortTal_FuldDecimal);
    RUN_TEST(test_AppTestcmd_RxFejl_GentagesVedGyldigRamme);
    RUN_TEST(test_AppTestcmd_RxFejl_IngenGentagelseVedUgyldigRamme);
    RUN_TEST(test_AppTestcmd_RxFejl_TaberDenHalveRamme);
    RUN_TEST(test_AppTestcmd_RxFejl_BytesFoerFejlenIRingen_BehandlesFoerRammenTabes);
    RUN_TEST(test_AppTestcmd_RxFejl_InterfacetVirkerVedNaesteRamme);
    RUN_TEST(test_AppTestcmd_RxFejl_KontaktenSlukket_IntetLogMenTaellesStadig);
    return UNITY_END();
}
