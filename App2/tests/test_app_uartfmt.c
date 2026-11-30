/*
 * test_app_uartfmt.c — linjeformaterne på UART-testinterfacet (#11, PRD §4.12, §6, §10.5).
 *
 * Rene formatterere: ingen UART, ingen kontakt. Linker den ægte drv_dbglog.c (tal-primitiven) mod
 * mock_drv_uart1. Teksterne er Helios 1.0's (`uart_control.c`) og PRD'ens.
 */
#include "unity.h"
#include "app/app_uartfmt.h"
#include "mock_drv_uart1.h"
#include <string.h>

static char s_buf[APPUARTFMT_LINE_CAP * 2u];

void setUp(void)
{
    MockDrvUart1_Reset();
    memset(s_buf, 'x', sizeof(s_buf) - 1u);
    s_buf[sizeof(s_buf) - 1u] = '\0';
}

void tearDown(void) {}

/* ============================ Kvitteringer (FR-1200) ============================ */

void test_AppUartfmt_FormatAck_ToCifreMedForanstilletNul(void)
{
    TEST_ASSERT_EQUAL_size_t(8u, AppUartfmt_FormatAck(s_buf, sizeof(s_buf), '1', 5u));
    TEST_ASSERT_EQUAL_STRING("#1:05;\r\n", s_buf);
}

void test_AppUartfmt_FormatAck_Nul_GiverDobbeltNul(void)
{
    (void)AppUartfmt_FormatAck(s_buf, sizeof(s_buf), '3', 0u);
    TEST_ASSERT_EQUAL_STRING("#3:00;\r\n", s_buf);
}

void test_AppUartfmt_FormatAck_99_GiverToCifre(void)
{
    (void)AppUartfmt_FormatAck(s_buf, sizeof(s_buf), 'M', 99u);
    TEST_ASSERT_EQUAL_STRING("#M:99;\r\n", s_buf);
}

void test_AppUartfmt_FormatAck_Over99_GiverAlleCifreSomPrintf(void)
{
    /* 1.0's %02d afkorter aldrig; et tal over 99 får tre cifre. */
    TEST_ASSERT_EQUAL_size_t(9u, AppUartfmt_FormatAck(s_buf, sizeof(s_buf), '1', 255u));
    TEST_ASSERT_EQUAL_STRING("#1:255;\r\n", s_buf);
}

void test_AppUartfmt_FormatAck_CapPraecisNok_Lykkes(void)
{
    TEST_ASSERT_EQUAL_size_t(8u, AppUartfmt_FormatAck(s_buf, 9u, '1', 5u));
    TEST_ASSERT_EQUAL_STRING("#1:05;\r\n", s_buf);
}

void test_AppUartfmt_FormatAck_CapEnForLille_TomStrengOgNul(void)
{
    TEST_ASSERT_EQUAL_size_t(0u, AppUartfmt_FormatAck(s_buf, 8u, '1', 5u));
    TEST_ASSERT_EQUAL_STRING("", s_buf);
}

void test_AppUartfmt_FormatAck_NullDst_GiverNul(void)
{
    TEST_ASSERT_EQUAL_size_t(0u, AppUartfmt_FormatAck(NULL, 16u, '1', 5u));
}

void test_AppUartfmt_FormatAck_CapNul_RoererIkkeBufferen(void)
{
    TEST_ASSERT_EQUAL_size_t(0u, AppUartfmt_FormatAck(s_buf, 0u, '1', 5u));
    TEST_ASSERT_EQUAL_CHAR('x', s_buf[0]);
}

void test_AppUartfmt_FormatAckHex_StoreHexCifre(void)
{
    TEST_ASSERT_EQUAL_size_t(8u, AppUartfmt_FormatAckHex(s_buf, sizeof(s_buf), 'C', 0xA5u));
    TEST_ASSERT_EQUAL_STRING("#C:A5;\r\n", s_buf);
}

void test_AppUartfmt_FormatAckHex_LilleVaerdi_ForanstilletNul(void)
{
    (void)AppUartfmt_FormatAckHex(s_buf, sizeof(s_buf), 'C', 0x03u);
    TEST_ASSERT_EQUAL_STRING("#C:03;\r\n", s_buf);
}

void test_AppUartfmt_FormatAckHex_CapForLille_TomStrengOgNul(void)
{
    TEST_ASSERT_EQUAL_size_t(0u, AppUartfmt_FormatAckHex(s_buf, 8u, 'C', 0xFFu));
    TEST_ASSERT_EQUAL_STRING("", s_buf);
}

/* ============================ Statuslinjer (FR-1201) ============================ */

void test_AppUartfmt_FormatPowerStatus_Taendt_GiverNul01(void)
{
    (void)AppUartfmt_FormatPowerStatus(s_buf, sizeof(s_buf), true);
    TEST_ASSERT_EQUAL_STRING("#0:01;\r\n", s_buf);
}

void test_AppUartfmt_FormatPowerStatus_Slukket_GiverNul00(void)
{
    (void)AppUartfmt_FormatPowerStatus(s_buf, sizeof(s_buf), false);
    TEST_ASSERT_EQUAL_STRING("#0:00;\r\n", s_buf);
}

/* ============================ Boot-linjen (FR-1202) ============================ */

void test_AppUartfmt_FormatBootLine_ProduktFwOgBuild(void)
{
    char line[96] = { 0 };
    size_t n = AppUartfmt_FormatBootLine(line, sizeof(line), "2.00", "Nov 30 2026", "12:34:56");
    TEST_ASSERT_EQUAL_STRING("[BOOT] Helios 2.00  build Nov 30 2026 12:34:56\r\n", line);
    TEST_ASSERT_EQUAL_size_t(strlen(line), n);
}

void test_AppUartfmt_FormatBootLine_CapForLille_TomStrengOgNul(void)
{
    char line[20] = { 0 };
    TEST_ASSERT_EQUAL_size_t(0u, AppUartfmt_FormatBootLine(line, sizeof(line), "2.00", "Nov 30 2026", "12:34:56"));
    TEST_ASSERT_EQUAL_STRING("", line);
}

void test_AppUartfmt_FormatBootLine_NullTekst_TomStrengOgNul(void)
{
    char line[96] = { 0 };
    TEST_ASSERT_EQUAL_size_t(0u, AppUartfmt_FormatBootLine(line, sizeof(line), NULL, "d", "t"));
    TEST_ASSERT_EQUAL_STRING("", line);
}

/* ============================ 1.0's tekstlinjer ============================ */

void test_AppUartfmt_FormatFwLine_High(void)
{
    char line[96] = { 0 };
    (void)AppUartfmt_FormatFwLine(line, sizeof(line), "SW58403_V1.00", true);
    TEST_ASSERT_EQUAL_STRING("SW58403_V1.00  -  Voltage Setting = High\r\n", line);
}

void test_AppUartfmt_FormatFwLine_Low(void)
{
    char line[96] = { 0 };
    (void)AppUartfmt_FormatFwLine(line, sizeof(line), "SW58403_V1.00", false);
    TEST_ASSERT_EQUAL_STRING("SW58403_V1.00  -  Voltage Setting = Low\r\n", line);
}

void test_AppUartfmt_FormatSerialLine_FireCifreEfterPraefiks(void)
{
    const uint8_t d[APPUARTFMT_SN_DIGITS] = { 1u, 2u, 0u, 9u };
    TEST_ASSERT_EQUAL_size_t(13u, AppUartfmt_FormatSerialLine(s_buf, sizeof(s_buf), d));
    TEST_ASSERT_EQUAL_STRING("SN: 5841209\r\n", s_buf);
}

void test_AppUartfmt_FormatSerialLine_CifferOver9_TomStrengOgNul(void)
{
    const uint8_t d[APPUARTFMT_SN_DIGITS] = { 1u, 10u, 0u, 9u };
    TEST_ASSERT_EQUAL_size_t(0u, AppUartfmt_FormatSerialLine(s_buf, sizeof(s_buf), d));
    TEST_ASSERT_EQUAL_STRING("", s_buf);
}

void test_AppUartfmt_FormatUnknownCmd_CitererTegnet(void)
{
    (void)AppUartfmt_FormatUnknownCmd(s_buf, sizeof(s_buf), 'Z');
    TEST_ASSERT_EQUAL_STRING("uart unknown command 'Z'\r\n", s_buf);
}

void test_AppUartfmt_FejlTeksterne_Er10Teksterne(void)
{
    TEST_ASSERT_EQUAL_STRING("uart read error\r\n", APPUARTFMT_TEXT_READ_ERROR);
    TEST_ASSERT_EQUAL_STRING("uart parse error\r\n", APPUARTFMT_TEXT_PARSE_ERROR);
}

/* ============================ [UART] rx-fejl (§9.46) ============================ */

void test_AppUartfmt_FormatRxErrorLine_LilleTal(void)
{
    (void)AppUartfmt_FormatRxErrorLine(s_buf, sizeof(s_buf), 3u);
    TEST_ASSERT_EQUAL_STRING("[UART] rx-fejl 3\r\n", s_buf);
}

void test_AppUartfmt_FormatRxErrorLine_Max_FuldDecimalIndenForLinjeloftet(void)
{
    char line[APPUARTFMT_LINE_CAP] = { 0 };
    TEST_ASSERT_NOT_EQUAL(0u, AppUartfmt_FormatRxErrorLine(line, sizeof(line), 4294967295u));
    TEST_ASSERT_EQUAL_STRING("[UART] rx-fejl 4294967295\r\n", line);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AppUartfmt_FormatAck_ToCifreMedForanstilletNul);
    RUN_TEST(test_AppUartfmt_FormatAck_Nul_GiverDobbeltNul);
    RUN_TEST(test_AppUartfmt_FormatAck_99_GiverToCifre);
    RUN_TEST(test_AppUartfmt_FormatAck_Over99_GiverAlleCifreSomPrintf);
    RUN_TEST(test_AppUartfmt_FormatAck_CapPraecisNok_Lykkes);
    RUN_TEST(test_AppUartfmt_FormatAck_CapEnForLille_TomStrengOgNul);
    RUN_TEST(test_AppUartfmt_FormatAck_NullDst_GiverNul);
    RUN_TEST(test_AppUartfmt_FormatAck_CapNul_RoererIkkeBufferen);
    RUN_TEST(test_AppUartfmt_FormatAckHex_StoreHexCifre);
    RUN_TEST(test_AppUartfmt_FormatAckHex_LilleVaerdi_ForanstilletNul);
    RUN_TEST(test_AppUartfmt_FormatAckHex_CapForLille_TomStrengOgNul);
    RUN_TEST(test_AppUartfmt_FormatPowerStatus_Taendt_GiverNul01);
    RUN_TEST(test_AppUartfmt_FormatPowerStatus_Slukket_GiverNul00);
    RUN_TEST(test_AppUartfmt_FormatBootLine_ProduktFwOgBuild);
    RUN_TEST(test_AppUartfmt_FormatBootLine_CapForLille_TomStrengOgNul);
    RUN_TEST(test_AppUartfmt_FormatBootLine_NullTekst_TomStrengOgNul);
    RUN_TEST(test_AppUartfmt_FormatFwLine_High);
    RUN_TEST(test_AppUartfmt_FormatFwLine_Low);
    RUN_TEST(test_AppUartfmt_FormatSerialLine_FireCifreEfterPraefiks);
    RUN_TEST(test_AppUartfmt_FormatSerialLine_CifferOver9_TomStrengOgNul);
    RUN_TEST(test_AppUartfmt_FormatUnknownCmd_CitererTegnet);
    RUN_TEST(test_AppUartfmt_FejlTeksterne_Er10Teksterne);
    RUN_TEST(test_AppUartfmt_FormatRxErrorLine_LilleTal);
    RUN_TEST(test_AppUartfmt_FormatRxErrorLine_Max_FuldDecimalIndenForLinjeloftet);
    return UNITY_END();
}
