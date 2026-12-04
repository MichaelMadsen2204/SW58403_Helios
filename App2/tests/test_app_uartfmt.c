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

/* FR-1202, FR-1101: et testbyg har testmærke, testnummer og commit i versionsteksten. Den længste
 * tekst (40 tegn, APP_BOOT_VERSION_TEXT_MAX) skal kunne være i app.c's buffer på 96. */
void test_AppUartfmt_FormatBootLine_Testbyg_TekstenStaarUaendret(void)
{
    char line[96] = { 0 };
    size_t n = AppUartfmt_FormatBootLine(line, sizeof(line), "2.0 (test 0.431 0123abc+)", "Dec  4 2026", "11:40:11");
    TEST_ASSERT_EQUAL_STRING("[BOOT] Helios 2.0 (test 0.431 0123abc+)  build Dec  4 2026 11:40:11\r\n", line);
    TEST_ASSERT_EQUAL_size_t(strlen(line), n);
}

void test_AppUartfmt_FormatBootLine_LaengsteVersionstekst_Er_I_Bufferen(void)
{
    char line[96] = { 0 };
    const char* fw = "1234567890123456789012345678901234567890"; /* 40 tegn */
    size_t n = AppUartfmt_FormatBootLine(line, sizeof(line), fw, "Dec  4 2026", "11:40:11");
    TEST_ASSERT_EQUAL_size_t(strlen("[BOOT] Helios ") + 40u + strlen("  build Dec  4 2026 11:40:11\r\n"), n);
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

/* ======================= Reset-årsagen (§4.1, §4.12, WDT-005) ======================= */

void test_AppUartfmt_FormatResetLine_DeepSleep(void)
{
    char line[64] = { 0 };
    size_t n = AppUartfmt_FormatResetLine(line, sizeof(line), 0x00000400u, SVCSYSTEM_RESET_DEEP_SLEEP);
    TEST_ASSERT_EQUAL_STRING("[BOOT] reset RCON=0x00000400 (deep sleep)\r\n", line);
    TEST_ASSERT_EQUAL_size_t(strlen(line), n);
}

void test_AppUartfmt_FormatResetLine_Watchdog(void)
{
    char line[64] = { 0 };
    (void)AppUartfmt_FormatResetLine(line, sizeof(line), 0x00000020u, SVCSYSTEM_RESET_WATCHDOG);
    TEST_ASSERT_EQUAL_STRING("[BOOT] reset RCON=0x00000020 (watchdog)\r\n", line);
}

void test_AppUartfmt_FormatResetLine_PowerOn(void)
{
    char line[64] = { 0 };
    (void)AppUartfmt_FormatResetLine(line, sizeof(line), 0x00000003u, SVCSYSTEM_RESET_POWER_ON);
    TEST_ASSERT_EQUAL_STRING("[BOOT] reset RCON=0x00000003 (POR)\r\n", line);
}

void test_AppUartfmt_FormatResetLine_Mclr(void)
{
    char line[64] = { 0 };
    (void)AppUartfmt_FormatResetLine(line, sizeof(line), 0x00000080u, SVCSYSTEM_RESET_MCLR);
    TEST_ASSERT_EQUAL_STRING("[BOOT] reset RCON=0x00000080 (MCLR)\r\n", line);
}

void test_AppUartfmt_FormatResetLine_Software(void)
{
    char line[64] = { 0 };
    (void)AppUartfmt_FormatResetLine(line, sizeof(line), 0x00000040u, SVCSYSTEM_RESET_SOFTWARE);
    TEST_ASSERT_EQUAL_STRING("[BOOT] reset RCON=0x00000040 (software)\r\n", line);
}

/* Den rå værdi vises altid, også når tolkningen ikke kender den (bænken afkoder selv). */
void test_AppUartfmt_FormatResetLine_Unknown_ShowsHighBits(void)
{
    char line[64] = { 0 };
    (void)AppUartfmt_FormatResetLine(line, sizeof(line), 0x2C030000u, SVCSYSTEM_RESET_UNKNOWN);
    TEST_ASSERT_EQUAL_STRING("[BOOT] reset RCON=0x2C030000 (ukendt)\r\n", line);
}

void test_AppUartfmt_FormatResetLine_OutOfRangeCause_IsUnknown(void)
{
    char line[64] = { 0 };
    (void)AppUartfmt_FormatResetLine(line, sizeof(line), 0u, (SvcSystem_ResetCause_t)99);
    TEST_ASSERT_EQUAL_STRING("[BOOT] reset RCON=0x00000000 (ukendt)\r\n", line);
}

void test_AppUartfmt_FormatResetLine_CapForLille_TomStrengOgNul(void)
{
    char line[30] = { 0 };
    TEST_ASSERT_EQUAL_size_t(0u, AppUartfmt_FormatResetLine(line, sizeof(line), 0x400u,
                                                             SVCSYSTEM_RESET_DEEP_SLEEP));
    TEST_ASSERT_EQUAL_STRING("", line);
}

/* Den længste linje skal kunne være i APPUARTFMT_RESET_LINE_CAP. */
void test_AppUartfmt_FormatResetLine_LaengsteLinje_PasserICap(void)
{
    char line[APPUARTFMT_RESET_LINE_CAP] = { 0 };
    TEST_ASSERT_NOT_EQUAL(0u, AppUartfmt_FormatResetLine(line, sizeof(line), 0xFFFFFFFFu,
                                                         SVCSYSTEM_RESET_DEEP_SLEEP));
}

void test_AppUartfmt_TextWdtReboot(void)
{
    TEST_ASSERT_EQUAL_STRING("[WDT] watchdog-reboot\r\n", APPUARTFMT_TEXT_WDT_REBOOT);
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
    RUN_TEST(test_AppUartfmt_FormatBootLine_Testbyg_TekstenStaarUaendret);
    RUN_TEST(test_AppUartfmt_FormatBootLine_LaengsteVersionstekst_Er_I_Bufferen);
    RUN_TEST(test_AppUartfmt_FormatBootLine_CapForLille_TomStrengOgNul);
    RUN_TEST(test_AppUartfmt_FormatBootLine_NullTekst_TomStrengOgNul);
    RUN_TEST(test_AppUartfmt_FormatResetLine_DeepSleep);
    RUN_TEST(test_AppUartfmt_FormatResetLine_Watchdog);
    RUN_TEST(test_AppUartfmt_FormatResetLine_PowerOn);
    RUN_TEST(test_AppUartfmt_FormatResetLine_Mclr);
    RUN_TEST(test_AppUartfmt_FormatResetLine_Software);
    RUN_TEST(test_AppUartfmt_FormatResetLine_Unknown_ShowsHighBits);
    RUN_TEST(test_AppUartfmt_FormatResetLine_OutOfRangeCause_IsUnknown);
    RUN_TEST(test_AppUartfmt_FormatResetLine_CapForLille_TomStrengOgNul);
    RUN_TEST(test_AppUartfmt_FormatResetLine_LaengsteLinje_PasserICap);
    RUN_TEST(test_AppUartfmt_TextWdtReboot);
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
