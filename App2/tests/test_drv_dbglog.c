/*
 * test_drv_dbglog.c — fritekst-kontakten (drv_dbglog, #11, PRD §9.44).
 *
 * Tester den ægte drv_dbglog.c mod mock_drv_uart1: kontakten, at Puts kun når UART1, når den er
 * tændt, at en død TX hverken hænger Puts eller efterlader rester, og tal-formattererne. Porteret
 * fra [D333] `tests/test_drv_dbglog.c` @ fe1787d.
 */
#include "unity.h"
#include "drv/drv_dbglog.h"
#include "mock_drv_uart1.h"
#include <string.h>

void setUp(void)
{
    MockDrvUart1_Reset();
}

void tearDown(void)
{
    TEST_ASSERT_EQUAL_size_t_MESSAGE(0u, MockDrvUart1_GetTxDropCount(), "mock-TX fuld — bytes droppet i mocken");
}

/* ============================ Kontakten ============================ */

void test_DrvDbglog_Init_TagerStarttilstanden(void)
{
    DrvDbglog_Init(true);
    TEST_ASSERT_TRUE(DrvDbglog_IsEnabled());
    DrvDbglog_Init(false);
    TEST_ASSERT_FALSE(DrvDbglog_IsEnabled());
}

void test_DrvDbglog_SetEnabled_SkifterIsEnabled(void)
{
    DrvDbglog_Init(false);
    DrvDbglog_SetEnabled(true);
    TEST_ASSERT_TRUE(DrvDbglog_IsEnabled());
    DrvDbglog_SetEnabled(false);
    TEST_ASSERT_FALSE(DrvDbglog_IsEnabled());
}

void test_DrvDbglog_Puts_Taendt_NaarUart1Ordret(void)
{
    DrvDbglog_Init(true);
    DrvDbglog_Puts("[BOOT] Helios 2.0\r\n");
    TEST_ASSERT_EQUAL_STRING("[BOOT] Helios 2.0\r\n", MockDrvUart1_GetTx());
}

void test_DrvDbglog_Puts_Slukket_Tavs(void)
{
    DrvDbglog_Init(false);
    DrvDbglog_Puts("[BOOT] Helios 2.0\r\n");
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUart1_GetTxCount());
}

void test_DrvDbglog_Puts_Null_Ufarlig(void)
{
    DrvDbglog_Init(true);
    DrvDbglog_Puts(NULL);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUart1_GetTxCount());
}

/* ============================ Død TX (§9.44: kan ikke hænge opstarten) ============================ */

void test_DrvDbglog_Puts_DoedTx_OpgiverHverByteOgReturnerer(void)
{
    const char* line = "[BOOT] x\r\n";
    DrvDbglog_Init(true);
    MockDrvUart1_SetTxStalled(true);

    DrvDbglog_Puts(line);

    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUart1_GetTxCount());
    TEST_ASSERT_EQUAL_UINT32((uint32_t)strlen(line), MockDrvUart1_GetTxTimeoutCount());
}

void test_DrvDbglog_Puts_SlukketVedDoedTx_RoererIkkeUart1(void)
{
    DrvDbglog_Init(false);
    MockDrvUart1_SetTxStalled(true);

    DrvDbglog_Puts("[BOOT] x\r\n");

    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUart1_GetTxTimeoutCount());
}

/* ============================ Tal-formatering ============================ */

void test_DrvDbglog_FormatU32_Nul_GiverEtCiffer(void)
{
    char buf[DRVDBGLOG_U32_DEC_DIGITS + 1u];
    TEST_ASSERT_EQUAL_size_t(1u, DrvDbglog_FormatU32(buf, sizeof(buf), 0u));
    TEST_ASSERT_EQUAL_STRING("0", buf);
}

void test_DrvDbglog_FormatU32_Max_GiverTiCifre(void)
{
    char buf[DRVDBGLOG_U32_DEC_DIGITS + 1u];
    TEST_ASSERT_EQUAL_size_t(10u, DrvDbglog_FormatU32(buf, sizeof(buf), 4294967295u));
    TEST_ASSERT_EQUAL_STRING("4294967295", buf);
}

void test_DrvDbglog_FormatU32_MellemVaerdi_IngenForanstilledeNuller(void)
{
    char buf[DRVDBGLOG_U32_DEC_DIGITS + 1u];
    TEST_ASSERT_EQUAL_size_t(4u, DrvDbglog_FormatU32(buf, sizeof(buf), 1234u));
    TEST_ASSERT_EQUAL_STRING("1234", buf);
}

void test_DrvDbglog_FormatU32_CapForLille_TomStrengOgNul(void)
{
    char buf[DRVDBGLOG_U32_DEC_DIGITS];
    buf[0] = 'x';
    TEST_ASSERT_EQUAL_size_t(0u, DrvDbglog_FormatU32(buf, sizeof(buf), 4294967295u));
    TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_DrvDbglog_FormatU32_CapNul_RoererIkkeBufferen(void)
{
    char buf[2] = { 'x', 'y' };
    TEST_ASSERT_EQUAL_size_t(0u, DrvDbglog_FormatU32(buf, 0u, 7u));
    TEST_ASSERT_EQUAL_CHAR('x', buf[0]);
}

void test_DrvDbglog_FormatU32_NullDst_GiverNul(void)
{
    TEST_ASSERT_EQUAL_size_t(0u, DrvDbglog_FormatU32(NULL, 16u, 7u));
}

void test_DrvDbglog_FormatHex32_Nul_GiverPraefiksOgOtteNuller(void)
{
    char buf[DRVDBGLOG_HEX32_LEN + 1u];
    TEST_ASSERT_EQUAL_size_t(DRVDBGLOG_HEX32_LEN, DrvDbglog_FormatHex32(buf, sizeof(buf), 0u));
    TEST_ASSERT_EQUAL_STRING("0x00000000", buf);
}

void test_DrvDbglog_FormatHex32_AlleCifre_FastBreddeStoreBogstaver(void)
{
    char buf[DRVDBGLOG_HEX32_LEN + 1u];
    TEST_ASSERT_EQUAL_size_t(DRVDBGLOG_HEX32_LEN, DrvDbglog_FormatHex32(buf, sizeof(buf), 0x89ABCDEFu));
    TEST_ASSERT_EQUAL_STRING("0x89ABCDEF", buf);
}

void test_DrvDbglog_FormatHex32_LilleVaerdi_BeholderFastBredde(void)
{
    char buf[DRVDBGLOG_HEX32_LEN + 1u];
    TEST_ASSERT_EQUAL_size_t(DRVDBGLOG_HEX32_LEN, DrvDbglog_FormatHex32(buf, sizeof(buf), 0x8014u));
    TEST_ASSERT_EQUAL_STRING("0x00008014", buf);
}

void test_DrvDbglog_FormatHex32_CapForLille_TomStrengOgNul(void)
{
    char buf[DRVDBGLOG_HEX32_LEN];
    buf[0] = 'x';
    TEST_ASSERT_EQUAL_size_t(0u, DrvDbglog_FormatHex32(buf, sizeof(buf), 0x12345678u));
    TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_DrvDbglog_FormatHex32_NullDst_GiverNul(void)
{
    TEST_ASSERT_EQUAL_size_t(0u, DrvDbglog_FormatHex32(NULL, 16u, 7u));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_DrvDbglog_Init_TagerStarttilstanden);
    RUN_TEST(test_DrvDbglog_SetEnabled_SkifterIsEnabled);
    RUN_TEST(test_DrvDbglog_Puts_Taendt_NaarUart1Ordret);
    RUN_TEST(test_DrvDbglog_Puts_Slukket_Tavs);
    RUN_TEST(test_DrvDbglog_Puts_Null_Ufarlig);
    RUN_TEST(test_DrvDbglog_Puts_DoedTx_OpgiverHverByteOgReturnerer);
    RUN_TEST(test_DrvDbglog_Puts_SlukketVedDoedTx_RoererIkkeUart1);
    RUN_TEST(test_DrvDbglog_FormatU32_Nul_GiverEtCiffer);
    RUN_TEST(test_DrvDbglog_FormatU32_Max_GiverTiCifre);
    RUN_TEST(test_DrvDbglog_FormatU32_MellemVaerdi_IngenForanstilledeNuller);
    RUN_TEST(test_DrvDbglog_FormatU32_CapForLille_TomStrengOgNul);
    RUN_TEST(test_DrvDbglog_FormatU32_CapNul_RoererIkkeBufferen);
    RUN_TEST(test_DrvDbglog_FormatU32_NullDst_GiverNul);
    RUN_TEST(test_DrvDbglog_FormatHex32_Nul_GiverPraefiksOgOtteNuller);
    RUN_TEST(test_DrvDbglog_FormatHex32_AlleCifre_FastBreddeStoreBogstaver);
    RUN_TEST(test_DrvDbglog_FormatHex32_LilleVaerdi_BeholderFastBredde);
    RUN_TEST(test_DrvDbglog_FormatHex32_CapForLille_TomStrengOgNul);
    RUN_TEST(test_DrvDbglog_FormatHex32_NullDst_GiverNul);
    return UNITY_END();
}
