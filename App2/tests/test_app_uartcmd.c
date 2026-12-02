/*
 * test_app_uartcmd.c — UART-testinterfacets kommandoer (#11, TST-07, PRD FR-1200, §6, §9.44–9.50,
 * §10.5).
 *
 * Rammerne går hele vejen ind som bytes: den ægte app_testcmd.c parser dem fra mock_drv_uart_test,
 * og den ægte app_uartcmd.c udfører dem mod en falsk afhængighedstabel. Kvitteringerne læses fra
 * mock-TX'en. Fritekst-kontakten er mock_drv_dbglog.
 */
#include "unity.h"
#include "app/app_uartcmd.h"
#include "app/app_testcmd.h"
#include "app/app_uartfmt.h"
#include "mock_drv_uart_test.h"
#include "mock_drv_dbglog.h"
#include <string.h>

/* ============================ Falsk afhængighedstabel ============================ */

#define FAKE_MAX_VOLUME   84u   /* TST-02: grænserne 0 og 84 */
#define FAKE_MAX_INPUT    6u
#define FAKE_DDR_MIN      1u
#define FAKE_DDR_MAX      31u
#define FAKE_NACK_MAX     2u
#define FAKE_FW           "SW58403_V2.00"

static uint8_t  f_vol;
static bool     f_volStuck;          /* SetVolume virker ikke (fangsten er kvitteringen) */
static uint32_t f_setVolCalls;
static uint8_t  f_maxInp;
static uint8_t  f_inp;
static uint32_t f_selectCalls;
static uint32_t f_muteCalls;
static bool     f_muteLast;
static uint8_t  f_irSource;         /* intern model: CFG_SETTINGS_IR_* */
static uint32_t f_irCalls;
static uint32_t f_factoryCalls;
static size_t   f_factoryTxAtCall;
static bool     f_voltHigh;
static uint8_t  f_sn[APPUARTFMT_SN_DIGITS];
static bool     f_snLoadOk;
static bool     f_snSaveOk;
static uint32_t f_snLoadCalls;
static uint32_t f_snSaveCalls;
static uint8_t  f_snSaved[APPUARTFMT_SN_DIGITS];
static bool     f_ac;
static uint8_t  f_faultByte[APPHEALTH_FAULT_PAGE_BOOT + 1u];   /* app_health's side 0 og 1 */
static uint32_t f_faultCalls;
static bool     f_faultFail;          /* GetFaultByte giver ERR_PARAM */
static bool     f_eraseOk;
static uint32_t f_eraseCalls;
static uint32_t f_busClearCalls;
static uint32_t f_i2cDiagCalls;
static size_t   f_i2cTxAtCall;
static uint32_t f_ddrCalls;
static uint8_t  f_ddrLast;
static size_t   f_ddrTxAtCall;
static uint32_t f_nackCalls;
static uint8_t  f_nackLast;
static size_t   f_nackTxAtCall;
static uint32_t f_wdtDiagCalls;
static uint32_t f_wdtHangCalls;
static bool     f_wdtHangIrqOff;
static uint32_t f_wdtEmptyCalls;
static uint32_t f_wdtArmCalls;
static size_t   f_wdtTxAtCall;
static char     f_wdtOrder[8];
static uint32_t f_wdtOrderLen;

static void WdtOrder(char c)
{
    if (f_wdtOrderLen < (sizeof(f_wdtOrder) - 1u))
    {
        f_wdtOrder[f_wdtOrderLen] = c;
        ++f_wdtOrderLen;
    }
}

static uint8_t FakeGetVolume(void)            { return f_vol; }
static uint8_t FakeGetMaxVolume(void)         { return FAKE_MAX_VOLUME; }
static void    FakeSetVolume(uint8_t level)   { ++f_setVolCalls; if (!f_volStuck) { f_vol = level; } }
static uint8_t FakeGetInput(void)             { return f_inp; }
static uint8_t FakeGetMaxInput(void)          { return f_maxInp; }
static void    FakeSelectInput(uint8_t input) { ++f_selectCalls; f_inp = input; }
static void    FakeSetMute(bool on)           { ++f_muteCalls; f_muteLast = on; }
static uint8_t FakeGetIrSource(void)           { return f_irSource; }
static void    FakeSetIrSource(uint8_t source) { ++f_irCalls; f_irSource = source; }
static void    FakeFactoryReset(void)         { ++f_factoryCalls; f_factoryTxAtCall = MockDrvUartTest_GetTxCount(); }
static const char* FakeGetFwVersion(void)     { return FAKE_FW; }
static bool    FakeIsVoltageHigh(void)        { return f_voltHigh; }

static bool FakeLoadSerialDigits(uint8_t digits[APPUARTFMT_SN_DIGITS])
{
    ++f_snLoadCalls;
    if (!f_snLoadOk)
    {
        return false;
    }
    memcpy(digits, f_sn, APPUARTFMT_SN_DIGITS);
    return true;
}

static bool FakeSaveSerialDigits(const uint8_t digits[APPUARTFMT_SN_DIGITS])
{
    ++f_snSaveCalls;
    memcpy(f_snSaved, digits, APPUARTFMT_SN_DIGITS);
    if (!f_snSaveOk)
    {
        return false;
    }
    memcpy(f_sn, digits, APPUARTFMT_SN_DIGITS);
    return true;
}

static bool FakeGetAcResult(void)                         { return f_ac; }
static AppHealth_Status_t FakeGetFaultByte(uint8_t page, uint8_t* out)
{
    ++f_faultCalls;
    if (f_faultFail || (page > APPHEALTH_FAULT_PAGE_BOOT) || (out == NULL))
    {
        return APPHEALTH_ERR_PARAM;
    }
    *out = f_faultByte[page];
    return APPHEALTH_OK;
}
static bool FakeEraseEeprom(void)                         { ++f_eraseCalls; return f_eraseOk; }
static void FakeI2c2BusClear(void) { ++f_busClearCalls; f_i2cTxAtCall = MockDrvUartTest_GetTxCount(); }
static void FakeI2c2Diag(void)     { ++f_i2cDiagCalls;  f_i2cTxAtCall = MockDrvUartTest_GetTxCount(); }

static void FakeDdrMemtest(uint8_t window)
{
    ++f_ddrCalls;
    f_ddrLast     = window;
    f_ddrTxAtCall = MockDrvUartTest_GetTxCount();
}

static void FakeSimulateNack(uint8_t device)
{
    ++f_nackCalls;
    f_nackLast     = device;
    f_nackTxAtCall = MockDrvUartTest_GetTxCount();
}

static void FakeWdtLogDiag(void)       { ++f_wdtDiagCalls; f_wdtTxAtCall = MockDrvUartTest_GetTxCount(); WdtOrder('D'); }
static void FakeWdtHang(bool irqOff)   { ++f_wdtHangCalls; f_wdtHangIrqOff = irqOff; f_wdtTxAtCall = MockDrvUartTest_GetTxCount(); WdtOrder('H'); }
static void FakeWdtHangEmptyLoop(void) { ++f_wdtEmptyCalls; f_wdtTxAtCall = MockDrvUartTest_GetTxCount(); WdtOrder('E'); }
static void FakeWdtArmBootHang(void)   { ++f_wdtArmCalls; WdtOrder('A'); }

static const AppUartcmd_Deps_t k_Deps =
{
    .GetVolume        = FakeGetVolume,
    .GetMaxVolume     = FakeGetMaxVolume,
    .SetVolume        = FakeSetVolume,
    .GetInput         = FakeGetInput,
    .GetMaxInput      = FakeGetMaxInput,
    .SelectInput      = FakeSelectInput,
    .SetMute          = FakeSetMute,
    .GetIrSource      = FakeGetIrSource,
    .SetIrSource      = FakeSetIrSource,
    .FactoryReset     = FakeFactoryReset,
    .GetFwVersion     = FakeGetFwVersion,
    .IsVoltageHigh    = FakeIsVoltageHigh,
    .LoadSerialDigits = FakeLoadSerialDigits,
    .SaveSerialDigits = FakeSaveSerialDigits,
    .GetAcResult      = FakeGetAcResult,
    .GetFaultByte     = FakeGetFaultByte,
    .EraseEeprom      = FakeEraseEeprom,
    .I2c2BusClear     = FakeI2c2BusClear,
    .I2c2Diag         = FakeI2c2Diag,
    .ddrWindowMin     = FAKE_DDR_MIN,
    .ddrWindowMax     = FAKE_DDR_MAX,
    .DdrMemtest       = FakeDdrMemtest,
    .nackMaxValue     = FAKE_NACK_MAX,
    .SimulateNack     = FakeSimulateNack,
    .WdtLogDiag       = FakeWdtLogDiag,
    .WdtHang          = FakeWdtHang,
    .WdtHangEmptyLoop = FakeWdtHangEmptyLoop,
    .WdtArmBootHang   = FakeWdtArmBootHang,
};

static void ResetFakes(void)
{
    f_vol = 20u;            f_volStuck = false;      f_setVolCalls = 0u;
    f_maxInp = FAKE_MAX_INPUT; f_inp = 1u;           f_selectCalls = 0u;
    f_muteCalls = 0u;       f_muteLast = false;
    f_irSource = CFG_SETTINGS_IR_FRONT; f_irCalls = 0u;
    f_factoryCalls = 0u;    f_factoryTxAtCall = 0u;
    f_voltHigh = true;
    memset(f_sn, 0, sizeof(f_sn));
    f_snLoadOk = true;      f_snSaveOk = true;
    f_snLoadCalls = 0u;     f_snSaveCalls = 0u;
    memset(f_snSaved, 0xEE, sizeof(f_snSaved));
    f_ac = false;
    memset(f_faultByte, 0, sizeof(f_faultByte)); f_faultCalls = 0u; f_faultFail = false;
    f_eraseOk = true;       f_eraseCalls = 0u;
    f_busClearCalls = 0u;   f_i2cDiagCalls = 0u;     f_i2cTxAtCall = 0u;
    f_ddrCalls = 0u;        f_ddrLast = 0u;          f_ddrTxAtCall = 0u;
    f_nackCalls = 0u;       f_nackLast = 0xFFu;      f_nackTxAtCall = 0u;
    f_wdtDiagCalls = 0u;    f_wdtHangCalls = 0u;     f_wdtHangIrqOff = false;
    f_wdtEmptyCalls = 0u;   f_wdtArmCalls = 0u;      f_wdtTxAtCall = 0u;
    memset(f_wdtOrder, 0, sizeof(f_wdtOrder));
    f_wdtOrderLen = 0u;
}

/* ============================ Hjælpere ============================ */

static void Send(const char* frames)
{
    TEST_ASSERT_TRUE_MESSAGE(MockDrvUartTest_InjectRxStr(frames), "mock-RX fuld — bytes droppet i mocken");
    AppTestcmd_Tick();
}

static const char* Tx(void)
{
    return MockDrvUartTest_GetTx();
}

void setUp(void)
{
    MockDrvUartTest_Reset();
    MockDrvDbglog_Reset();
    ResetFakes();

    AppTestcmd_Init();
    AppTestcmd_SetEnabled(true);
    TEST_ASSERT_EQUAL(APPUARTCMD_OK, AppUartcmd_Init(&k_Deps));
}

void tearDown(void)
{
    TEST_ASSERT_EQUAL_size_t_MESSAGE(0u, MockDrvUartTest_GetTxDropCount(), "mock-TX fuld");
    TEST_ASSERT_EQUAL_size_t_MESSAGE(0u, MockDrvDbglog_GetDropCount(), "mock-dbglog fuld");
}

/* ============================ Init ============================ */

void test_AppUartcmd_Init_NullTabel_ErrParamOgIntetSvar(void)
{
    AppTestcmd_Init();
    AppTestcmd_SetEnabled(true);

    TEST_ASSERT_EQUAL(APPUARTCMD_ERR_PARAM, AppUartcmd_Init(NULL));
    Send("$1:30;");

    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

void test_AppUartcmd_Init_NullFunktionITabellen_ErrParam(void)
{
    AppUartcmd_Deps_t deps = k_Deps;
    deps.WdtArmBootHang = NULL;

    TEST_ASSERT_EQUAL(APPUARTCMD_ERR_PARAM, AppUartcmd_Init(&deps));
}

void test_AppUartcmd_Init_DdrMinOverMax_ErrParam(void)
{
    AppUartcmd_Deps_t deps = k_Deps;
    deps.ddrWindowMin = 5u;
    deps.ddrWindowMax = 4u;

    TEST_ASSERT_EQUAL(APPUARTCMD_ERR_PARAM, AppUartcmd_Init(&deps));
}

/* ============================ Vinduet og kontakten ============================ */

void test_AppUartcmd_VinduetLukket_IngenKommandoUdfoeres(void)
{
    AppTestcmd_SetEnabled(false);

    Send("$1:30;$6:00;$W:01;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_setVolCalls);
    TEST_ASSERT_EQUAL_UINT32(0u, f_factoryCalls);
    TEST_ASSERT_EQUAL_UINT32(0u, f_wdtHangCalls);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

void test_AppUartcmd_Kvitteringer_GaarUdenomFritekstKontakten(void)
{
    DrvDbglog_SetEnabled(false);

    Send("$1:30;$8:00;");

    TEST_ASSERT_EQUAL_STRING("#1:30;\r\n#8:00;\r\n" FAKE_FW "  -  Voltage Setting = High\r\n", Tx());
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvDbglog_GetPutsCount());
}

/* ============================ $1 volumen ============================ */

void test_AppUartcmd_Vol_IndenforMax_SaetterOgKvittererFaktisk(void)
{
    Send("$1:30;");

    TEST_ASSERT_EQUAL_UINT8(30u, f_vol);
    TEST_ASSERT_EQUAL_STRING("#1:30;\r\n", Tx());
}

void test_AppUartcmd_Vol_Nul_Accepteres(void)
{
    Send("$1:00;");

    TEST_ASSERT_EQUAL_UINT32(1u, f_setVolCalls);
    TEST_ASSERT_EQUAL_STRING("#1:00;\r\n", Tx());
}

void test_AppUartcmd_Vol_LigMax_Accepteres(void)
{
    Send("$1:84;");

    TEST_ASSERT_EQUAL_STRING("#1:84;\r\n", Tx());
}

void test_AppUartcmd_Vol_OverMax_IgnoreresOgKvittererAktuelt(void)
{
    Send("$1:85;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_setVolCalls);
    TEST_ASSERT_EQUAL_STRING("#1:20;\r\n", Tx());
}

void test_AppUartcmd_Vol_Setteren_VirkerIkke_KvitteringViserFaktisk(void)
{
    f_volStuck = true;

    Send("$1:30;");

    TEST_ASSERT_EQUAL_STRING("#1:20;\r\n", Tx());
}

/* ============================ $2 input (§9.47) ============================ */

void test_AppUartcmd_Inp_Gyldigt_VaelgerOgKvittererAktuelt(void)
{
    Send("$2:03;");

    TEST_ASSERT_EQUAL_UINT32(1u, f_selectCalls);
    TEST_ASSERT_EQUAL_STRING("#2:03;\r\n", Tx());
}

void test_AppUartcmd_Inp_Nul_IgnoreresOgKvittererAktuelt(void)
{
    Send("$2:00;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_selectCalls);
    TEST_ASSERT_EQUAL_STRING("#2:01;\r\n", Tx());
}

void test_AppUartcmd_Inp_LigMax_Accepteres(void)
{
    Send("$2:06;");

    TEST_ASSERT_EQUAL_STRING("#2:06;\r\n", Tx());
}

void test_AppUartcmd_Inp_OverMax_IgnoreresOgKvittererAktuelt(void)
{
    Send("$2:07;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_selectCalls);
    TEST_ASSERT_EQUAL_STRING("#2:01;\r\n", Tx());
}

void test_AppUartcmd_Inp_MaxFoelgerModulerne(void)
{
    f_maxInp = 4u;

    Send("$2:05;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_selectCalls);
    TEST_ASSERT_EQUAL_STRING("#2:01;\r\n", Tx());
}

void test_AppUartcmd_Inp_Uaendret_VaelgesIkkeIgen(void)
{
    /* §9.47: et uændret input giver hverken mute eller relæskift. */
    f_inp = 3u;

    Send("$2:03;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_selectCalls);
    TEST_ASSERT_EQUAL_STRING("#2:03;\r\n", Tx());
}

/* ============================ $3 mute ============================ */

void test_AppUartcmd_Mute_01_Til(void)
{
    Send("$3:01;");

    TEST_ASSERT_EQUAL_UINT32(1u, f_muteCalls);
    TEST_ASSERT_TRUE(f_muteLast);
    TEST_ASSERT_EQUAL_STRING("#3:01;\r\n", Tx());
}

void test_AppUartcmd_Mute_00_Fra(void)
{
    Send("$3:00;");

    TEST_ASSERT_FALSE(f_muteLast);
    TEST_ASSERT_EQUAL_STRING("#3:00;\r\n", Tx());
}

void test_AppUartcmd_Mute_AndenVaerdi_Fra(void)
{
    Send("$3:02;");

    TEST_ASSERT_EQUAL_UINT32(1u, f_muteCalls);
    TEST_ASSERT_FALSE(f_muteLast);
    TEST_ASSERT_EQUAL_STRING("#3:00;\r\n", Tx());
}

/* ============================ $5 IR-kilde (§9.48) ============================
 * Linjen: 00 = front, 01 = bag (1.0). Modellen: CFG_SETTINGS_IR_FRONT (1) og CFG_SETTINGS_IR_REAR
 * (0), som EEPROM 0x05 og pinnen. app_uartcmd oversætter begge veje (beslutning 2026-12-01, #11). */

void test_AppUartcmd_Ir_00_SaetterFront(void)
{
    f_irSource = CFG_SETTINGS_IR_REAR;

    Send("$5:00;");

    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_IR_FRONT, f_irSource);
    TEST_ASSERT_EQUAL_STRING("#5:00;\r\n", Tx());
}

void test_AppUartcmd_Ir_01_SaetterBag(void)
{
    f_irSource = CFG_SETTINGS_IR_FRONT;

    Send("$5:01;");

    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_IR_REAR, f_irSource);
    TEST_ASSERT_EQUAL_STRING("#5:01;\r\n", Tx());
}

void test_AppUartcmd_Ir_ModelFront_KvittererMedLinjensKodning(void)
{
    f_irSource = CFG_SETTINGS_IR_FRONT;

    Send("$5:09;");   /* over 1: ingen ændring, kun kvittering af den faktiske */

    TEST_ASSERT_EQUAL_STRING("#5:00;\r\n", Tx());
}

void test_AppUartcmd_Ir_ModelBag_KvittererMedLinjensKodning(void)
{
    f_irSource = CFG_SETTINGS_IR_REAR;

    Send("$5:09;");

    TEST_ASSERT_EQUAL_STRING("#5:01;\r\n", Tx());
}

void test_AppUartcmd_Ir_OverEt_IgnoreresOgKvittererFaktisk(void)
{
    f_irSource = CFG_SETTINGS_IR_REAR;

    Send("$5:07;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_irCalls);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_IR_REAR, f_irSource);
    TEST_ASSERT_EQUAL_STRING("#5:01;\r\n", Tx());
}

/* ============================ $6 fabriksreset ============================ */

void test_AppUartcmd_Factory_00_KvittererFoerHandlingen(void)
{
    Send("$6:00;");

    TEST_ASSERT_EQUAL_UINT32(1u, f_factoryCalls);
    TEST_ASSERT_EQUAL_size_t(strlen("#6:00;\r\n"), f_factoryTxAtCall);
    TEST_ASSERT_EQUAL_STRING("#6:00;\r\n", Tx());
}

void test_AppUartcmd_Factory_AndenVaerdi_KunKvittering(void)
{
    Send("$6:05;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_factoryCalls);
    TEST_ASSERT_EQUAL_STRING("#6:05;\r\n", Tx());
}

/* ============================ $8 livsprøve (HIL-003) ============================ */

void test_AppUartcmd_Fw_00_KvitteringOgFwLinjeHigh(void)
{
    Send("$8:00;");

    TEST_ASSERT_EQUAL_STRING("#8:00;\r\n" FAKE_FW "  -  Voltage Setting = High\r\n", Tx());
}

void test_AppUartcmd_Fw_00_Low(void)
{
    f_voltHigh = false;

    Send("$8:00;");

    TEST_ASSERT_EQUAL_STRING("#8:00;\r\n" FAKE_FW "  -  Voltage Setting = Low\r\n", Tx());
}

void test_AppUartcmd_Fw_AndenVaerdi_KunKvittering(void)
{
    Send("$8:01;");

    TEST_ASSERT_EQUAL_STRING("#8:01;\r\n", Tx());
}

/* ============================ $9 serienummer ============================ */

void test_AppUartcmd_Sn_00_KvitteringOgSnLinje(void)
{
    const uint8_t sn[APPUARTFMT_SN_DIGITS] = { 1u, 2u, 3u, 4u };
    memcpy(f_sn, sn, sizeof(sn));

    Send("$9:00;");

    TEST_ASSERT_EQUAL_STRING("#9:00;\r\nSN: 5841234\r\n", Tx());
}

void test_AppUartcmd_Sn_00_Laesefejl_KvitteringOgFejllinje(void)
{
    f_snLoadOk = false;

    Send("$9:00;");

    TEST_ASSERT_EQUAL_STRING("#9:00;\r\nuart eeprom error\r\n", Tx());
}

void test_AppUartcmd_Sn_00_LagretCifferOverNi_KvitteringOgFejllinje(void)
{
    /* §9.64, TST-07: fx efter $E står cifrene på 0xFF. Det er ikke et SN. */
    const uint8_t sn[APPUARTFMT_SN_DIGITS] = { 1u, 0xFFu, 3u, 4u };
    memcpy(f_sn, sn, sizeof(sn));

    Send("$9:00;");

    TEST_ASSERT_EQUAL_STRING("#9:00;\r\nuart eeprom error\r\n", Tx());
}

void test_AppUartcmd_Sn_AndenVaerdi_KunKvittering(void)
{
    Send("$9:01;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_snLoadCalls);
    TEST_ASSERT_EQUAL_STRING("#9:01;\r\n", Tx());
}

/* ============================ $T $H $t $S SN-cifre ============================ */

void test_AppUartcmd_SnCifre_THt_KvittererUdenAtGemme(void)
{
    Send("$T:01;$H:02;$t:03;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_snSaveCalls);
    TEST_ASSERT_EQUAL_STRING("#T:01;\r\n#H:02;\r\n#t:03;\r\n", Tx());
}

void test_AppUartcmd_SnCifre_OverNi_Tavse(void)
{
    Send("$T:10;$H:10;$t:99;$S:10;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_snSaveCalls);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

void test_AppUartcmd_SnCifre_S_DannerSnSkriverOgGemmer(void)
{
    Send("$T:01;$H:02;$t:03;$S:04;");

    const uint8_t want[APPUARTFMT_SN_DIGITS] = { 1u, 2u, 3u, 4u };
    TEST_ASSERT_EQUAL_UINT32(1u, f_snSaveCalls);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, f_snSaved, APPUARTFMT_SN_DIGITS);
    TEST_ASSERT_EQUAL_STRING("#T:01;\r\n#H:02;\r\n#t:03;\r\n#S:04;\r\nSN: 5841234\r\n", Tx());
}

void test_AppUartcmd_SnCifre_KunS_BeholderGemteCifre(void)
{
    const uint8_t stored[APPUARTFMT_SN_DIGITS] = { 5u, 6u, 7u, 8u };
    memcpy(f_sn, stored, sizeof(stored));

    Send("$S:09;");

    const uint8_t want[APPUARTFMT_SN_DIGITS] = { 5u, 6u, 7u, 9u };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, f_snSaved, APPUARTFMT_SN_DIGITS);
    TEST_ASSERT_EQUAL_STRING("#S:09;\r\nSN: 5845679\r\n", Tx());
}

void test_AppUartcmd_SnCifre_AlleFireSat_GemmerUdenAtLaese(void)
{
    f_snLoadOk = false;

    Send("$T:09;$H:08;$t:07;$S:06;");

    const uint8_t want[APPUARTFMT_SN_DIGITS] = { 9u, 8u, 7u, 6u };
    TEST_ASSERT_EQUAL_UINT32(0u, f_snLoadCalls);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, f_snSaved, APPUARTFMT_SN_DIGITS);
}

void test_AppUartcmd_SnCifre_S_Laesefejl_FejllinjeOgIntetGemt(void)
{
    f_snLoadOk = false;

    Send("$S:04;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_snSaveCalls);
    TEST_ASSERT_EQUAL_STRING("#S:04;\r\nuart eeprom error\r\n", Tx());
}

void test_AppUartcmd_SnCifre_S_LagretCifferOverNi_FejllinjeOgIntetGemt(void)
{
    /* §9.64, TST-07: et lagret, ikke-ventende ciffer over 9 (fx 0xFF efter $E) giver intet SN. */
    memset(f_sn, 0xFF, sizeof(f_sn));

    Send("$t:03;$S:04;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_snSaveCalls);
    TEST_ASSERT_EQUAL_STRING("#t:03;\r\n#S:04;\r\nuart eeprom error\r\n", Tx());
}

void test_AppUartcmd_SnCifre_S_LagretCifferOverNi_VentendeCifreBevares(void)
{
    memset(f_sn, 0xFF, sizeof(f_sn));
    Send("$t:03;$S:04;");
    MockDrvUartTest_ClearTx();

    Send("$T:01;$H:02;$S:04;");   /* $t:03 venter stadig, så alle fire er sat */

    const uint8_t want[APPUARTFMT_SN_DIGITS] = { 1u, 2u, 3u, 4u };
    TEST_ASSERT_EQUAL_UINT32(1u, f_snSaveCalls);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, f_snSaved, APPUARTFMT_SN_DIGITS);
    TEST_ASSERT_EQUAL_STRING("#T:01;\r\n#H:02;\r\n#S:04;\r\nSN: 5841234\r\n", Tx());
}

void test_AppUartcmd_SnCifre_S_Gemmefejl_SnLinjeOgFejllinje(void)
{
    f_snSaveOk = false;

    Send("$T:01;$H:02;$t:03;$S:04;");

    TEST_ASSERT_EQUAL_STRING("#T:01;\r\n#H:02;\r\n#t:03;\r\n#S:04;\r\nSN: 5841234\r\nuart eeprom error\r\n", Tx());
}

void test_AppUartcmd_SnCifre_EfterGemtS_NulstillesVentendeCifre(void)
{
    Send("$T:01;$H:02;$t:03;$S:04;");
    const uint8_t stored[APPUARTFMT_SN_DIGITS] = { 7u, 7u, 7u, 7u };
    memcpy(f_sn, stored, sizeof(stored));

    Send("$S:05;");

    const uint8_t want[APPUARTFMT_SN_DIGITS] = { 7u, 7u, 7u, 5u };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, f_snSaved, APPUARTFMT_SN_DIGITS);
}

void test_AppUartcmd_SnCifre_9_KasserVentendeCifreSom10(void)
{
    /* 1.0's `$9` genindlæste cifrene fra EEPROM og overskrev dem, der ventede (getSNFromEEProm). */
    const uint8_t stored[APPUARTFMT_SN_DIGITS] = { 5u, 6u, 7u, 8u };
    memcpy(f_sn, stored, sizeof(stored));

    Send("$T:01;$9:00;$S:04;");

    const uint8_t want[APPUARTFMT_SN_DIGITS] = { 5u, 6u, 7u, 4u };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, f_snSaved, APPUARTFMT_SN_DIGITS);
}

void test_AppUartcmd_SnCifre_Init_KasserVentendeCifre(void)
{
    Send("$T:01;");
    TEST_ASSERT_EQUAL(APPUARTCMD_OK, AppUartcmd_Init(&k_Deps));

    Send("$S:04;");

    const uint8_t want[APPUARTFMT_SN_DIGITS] = { 0u, 0u, 0u, 4u };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, f_snSaved, APPUARTFMT_SN_DIGITS);
}

/* ============================ $B AC-resultat ============================ */

void test_AppUartcmd_Ac_Hoej_Kvitterer01(void)
{
    f_ac = true;

    Send("$B:00;");

    TEST_ASSERT_EQUAL_STRING("#B:01;\r\n", Tx());
}

void test_AppUartcmd_Ac_Lav_Kvitterer00(void)
{
    Send("$B:09;");

    TEST_ASSERT_EQUAL_STRING("#B:00;\r\n", Tx());
}

void test_AppUartcmd_Ac_OverNi_Tavs(void)
{
    f_ac = true;

    Send("$B:10;");

    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

/* ============================ $C fejlstatus (PRD §6) ============================ */

void test_AppUartcmd_Fejl_Side0_IngenFejl_Kvitterer00(void)
{
    Send("$C:00;");

    TEST_ASSERT_EQUAL_STRING("#C:00;\r\n", Tx());
}

/* app_health ejer koderne og bitplaceringen (test_app_health). Her testes kun, at `$C` viser
 * app_health's byte for den rigtige side som hex, og at andre værdier kun kvitteres. */

void test_AppUartcmd_Fejl_Side0_ViserAppHealthsByteSomHex(void)
{
    f_faultByte[APPHEALTH_FAULT_PAGE_CODES] = 0x05u;   /* E11 og E13 */

    Send("$C:00;");

    TEST_ASSERT_EQUAL_UINT32(1u, f_faultCalls);
    TEST_ASSERT_EQUAL_STRING("#C:05;\r\n", Tx());
}

void test_AppUartcmd_Fejl_Side0_AlleSat_FF(void)
{
    f_faultByte[APPHEALTH_FAULT_PAGE_CODES] = 0xFFu;

    Send("$C:00;");

    TEST_ASSERT_EQUAL_STRING("#C:FF;\r\n", Tx());
}

void test_AppUartcmd_Fejl_Side1_ViserBootSiden(void)
{
    f_faultByte[APPHEALTH_FAULT_PAGE_CODES] = 0xFFu;
    f_faultByte[APPHEALTH_FAULT_PAGE_BOOT]  = 0x02u;   /* E42 */

    Send("$C:01;");

    TEST_ASSERT_EQUAL_STRING("#C:02;\r\n", Tx());
}

void test_AppUartcmd_Fejl_Side0_BrugerIkkeBootSiden(void)
{
    f_faultByte[APPHEALTH_FAULT_PAGE_BOOT] = 0x03u;

    Send("$C:00;");

    TEST_ASSERT_EQUAL_STRING("#C:00;\r\n", Tx());
}

void test_AppUartcmd_Fejl_GetFaultByteFejler_FejltekstUdenMaske(void)
{
    /* En kvittering ville ligne en gyldig maske (#C:00;), så fejlen skal kunne skelnes. */
    f_faultFail = true;

    Send("$C:00;");

    TEST_ASSERT_EQUAL_STRING("uart health error\r\n", Tx());
}

void test_AppUartcmd_Fejl_AndenVaerdi_KunKvitteringDecimal(void)
{
    f_faultByte[APPHEALTH_FAULT_PAGE_CODES] = 0x01u;

    Send("$C:02;$C:99;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_faultCalls);
    TEST_ASSERT_EQUAL_STRING("#C:02;\r\n#C:99;\r\n", Tx());
}
/* ============================ $D fritekst-kontakten (§9.44) ============================ */

void test_AppUartcmd_Dbg_00_SlukkerOgKvittererFaktisk(void)
{
    Send("$D:00;");

    TEST_ASSERT_FALSE(DrvDbglog_IsEnabled());
    TEST_ASSERT_EQUAL_STRING("#D:00;\r\n", Tx());
}

void test_AppUartcmd_Dbg_01_TaenderOgKvittererFaktisk(void)
{
    DrvDbglog_SetEnabled(false);

    Send("$D:01;");

    TEST_ASSERT_TRUE(DrvDbglog_IsEnabled());
    TEST_ASSERT_EQUAL_STRING("#D:01;\r\n", Tx());
}

void test_AppUartcmd_Dbg_AndenVaerdi_TavsOgUaendret(void)
{
    Send("$D:02;");

    TEST_ASSERT_TRUE(DrvDbglog_IsEnabled());
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

/* ============================ $E slet EEPROM (§9.50) ============================ */

void test_AppUartcmd_Erase_00_Lykkes_KvitteringOgTekst(void)
{
    Send("$E:00;");

    TEST_ASSERT_EQUAL_UINT32(1u, f_eraseCalls);
    TEST_ASSERT_EQUAL_STRING("#E:00;\r\nEEPROM erased to 0xFF - power-cycle now\r\n", Tx());
}

void test_AppUartcmd_Erase_00_Fejler_KvitteringOgFejltekst(void)
{
    f_eraseOk = false;

    Send("$E:00;");

    TEST_ASSERT_EQUAL_STRING("#E:00;\r\nEEPROM erase FAILED\r\n", Tx());
}

void test_AppUartcmd_Erase_AndenVaerdi_TavsOgIntetSlettet(void)
{
    Send("$E:01;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_eraseCalls);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

/* ============================ $I I²C2 (§9.50) ============================ */

void test_AppUartcmd_I2c_01_KvitteringFoerBusClear(void)
{
    Send("$I:01;");

    TEST_ASSERT_EQUAL_UINT32(1u, f_busClearCalls);
    TEST_ASSERT_EQUAL_UINT32(0u, f_i2cDiagCalls);
    TEST_ASSERT_EQUAL_size_t(strlen("#I:01;\r\n"), f_i2cTxAtCall);
    TEST_ASSERT_EQUAL_STRING("#I:01;\r\n", Tx());
}

void test_AppUartcmd_I2c_02_KvitteringFoerRegisterdump(void)
{
    Send("$I:02;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_busClearCalls);
    TEST_ASSERT_EQUAL_UINT32(1u, f_i2cDiagCalls);
    TEST_ASSERT_EQUAL_size_t(strlen("#I:02;\r\n"), f_i2cTxAtCall);
}

void test_AppUartcmd_I2c_AndreVaerdier_Tavse(void)
{
    Send("$I:00;$I:03;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_busClearCalls + f_i2cDiagCalls);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

/* ============================ $M DDR2 (§9.50) ============================ */

void test_AppUartcmd_Ddr_IVinduet_KvitteringFoerTest(void)
{
    Send("$M:05;");

    TEST_ASSERT_EQUAL_UINT32(1u, f_ddrCalls);
    TEST_ASSERT_EQUAL_UINT8(5u, f_ddrLast);
    TEST_ASSERT_EQUAL_size_t(strlen("#M:05;\r\n"), f_ddrTxAtCall);
    TEST_ASSERT_EQUAL_STRING("#M:05;\r\n", Tx());
}

void test_AppUartcmd_Ddr_Graenserne_Accepteres(void)
{
    Send("$M:01;$M:31;");

    TEST_ASSERT_EQUAL_UINT32(2u, f_ddrCalls);
    TEST_ASSERT_EQUAL_UINT8(31u, f_ddrLast);
}

void test_AppUartcmd_Ddr_UdenforGraenserne_Tavse(void)
{
    Send("$M:00;$M:32;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_ddrCalls);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

/* ============================ $N NACK-simulering (§9.50) ============================ */

void test_AppUartcmd_Nack_00_GenopretterEfterKvittering(void)
{
    Send("$N:00;");

    TEST_ASSERT_EQUAL_UINT32(1u, f_nackCalls);
    TEST_ASSERT_EQUAL_UINT8(0u, f_nackLast);
    TEST_ASSERT_EQUAL_size_t(strlen("#N:00;\r\n"), f_nackTxAtCall);
    TEST_ASSERT_EQUAL_STRING("#N:00;\r\n", Tx());
}

void test_AppUartcmd_Nack_Max_Accepteres(void)
{
    Send("$N:02;");

    TEST_ASSERT_EQUAL_UINT8(2u, f_nackLast);
    TEST_ASSERT_EQUAL_STRING("#N:02;\r\n", Tx());
}

void test_AppUartcmd_Nack_OverMax_Tavs(void)
{
    Send("$N:03;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_nackCalls);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

/* ============================ $W watchdog (§9.50) ============================ */

void test_AppUartcmd_Wdt_00_KvitteringFoerDump(void)
{
    Send("$W:00;");

    TEST_ASSERT_EQUAL_STRING("D", f_wdtOrder);
    TEST_ASSERT_EQUAL_size_t(strlen("#W:00;\r\n"), f_wdtTxAtCall);
    TEST_ASSERT_EQUAL_STRING("#W:00;\r\n", Tx());
}

void test_AppUartcmd_Wdt_01_HaengMedInterrupts(void)
{
    Send("$W:01;");

    TEST_ASSERT_EQUAL_UINT32(1u, f_wdtHangCalls);
    TEST_ASSERT_FALSE(f_wdtHangIrqOff);
    TEST_ASSERT_EQUAL_size_t(strlen("#W:01;\r\n"), f_wdtTxAtCall);
    TEST_ASSERT_EQUAL_STRING("#W:01;\r\n", Tx());
}

void test_AppUartcmd_Wdt_02_HaengUdenInterrupts(void)
{
    Send("$W:02;");

    TEST_ASSERT_EQUAL_UINT32(1u, f_wdtHangCalls);
    TEST_ASSERT_TRUE(f_wdtHangIrqOff);
    TEST_ASSERT_EQUAL_STRING("#W:02;\r\n", Tx());
}

void test_AppUartcmd_Wdt_03_TomLoekkeEfterKvittering(void)
{
    Send("$W:03;");

    TEST_ASSERT_EQUAL_STRING("E", f_wdtOrder);
    TEST_ASSERT_EQUAL_size_t(strlen("#W:03;\r\n"), f_wdtTxAtCall);
    TEST_ASSERT_EQUAL_STRING("#W:03;\r\n", Tx());
}

void test_AppUartcmd_Wdt_04_ArmererOgHaengerStraks(void)
{
    Send("$W:04;");

    TEST_ASSERT_EQUAL_STRING("AE", f_wdtOrder);
    TEST_ASSERT_EQUAL_STRING("#W:04;\r\n", Tx());
}

void test_AppUartcmd_Wdt_AndenVaerdi_Tavs(void)
{
    Send("$W:05;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_wdtOrderLen);
    TEST_ASSERT_EQUAL_size_t(0u, MockDrvUartTest_GetTxCount());
}

/* ============================ Ukendte kommandoer (§10.5) ============================ */

void test_AppUartcmd_Ukendt_FejltekstMedTegnet(void)
{
    /* $4 (monitor) og $7 findes i [D333], ikke i Helios. */
    Send("$4:01;$0:01;$7:00;$z:00;");

    TEST_ASSERT_EQUAL_STRING("uart unknown command '4'\r\n"
                             "uart unknown command '0'\r\n"
                             "uart unknown command '7'\r\n"
                             "uart unknown command 'z'\r\n", Tx());
}

void test_AppUartcmd_Ukendt_IntetKaldes(void)
{
    Send("$4:01;");

    TEST_ASSERT_EQUAL_UINT32(0u, f_setVolCalls + f_selectCalls + f_muteCalls + f_irCalls);
    TEST_ASSERT_EQUAL_UINT32(0u, f_factoryCalls + f_eraseCalls + f_wdtOrderLen);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AppUartcmd_Init_NullTabel_ErrParamOgIntetSvar);
    RUN_TEST(test_AppUartcmd_Init_NullFunktionITabellen_ErrParam);
    RUN_TEST(test_AppUartcmd_Init_DdrMinOverMax_ErrParam);
    RUN_TEST(test_AppUartcmd_VinduetLukket_IngenKommandoUdfoeres);
    RUN_TEST(test_AppUartcmd_Kvitteringer_GaarUdenomFritekstKontakten);
    RUN_TEST(test_AppUartcmd_Vol_IndenforMax_SaetterOgKvittererFaktisk);
    RUN_TEST(test_AppUartcmd_Vol_Nul_Accepteres);
    RUN_TEST(test_AppUartcmd_Vol_LigMax_Accepteres);
    RUN_TEST(test_AppUartcmd_Vol_OverMax_IgnoreresOgKvittererAktuelt);
    RUN_TEST(test_AppUartcmd_Vol_Setteren_VirkerIkke_KvitteringViserFaktisk);
    RUN_TEST(test_AppUartcmd_Inp_Gyldigt_VaelgerOgKvittererAktuelt);
    RUN_TEST(test_AppUartcmd_Inp_Nul_IgnoreresOgKvittererAktuelt);
    RUN_TEST(test_AppUartcmd_Inp_LigMax_Accepteres);
    RUN_TEST(test_AppUartcmd_Inp_OverMax_IgnoreresOgKvittererAktuelt);
    RUN_TEST(test_AppUartcmd_Inp_MaxFoelgerModulerne);
    RUN_TEST(test_AppUartcmd_Inp_Uaendret_VaelgesIkkeIgen);
    RUN_TEST(test_AppUartcmd_Mute_01_Til);
    RUN_TEST(test_AppUartcmd_Mute_00_Fra);
    RUN_TEST(test_AppUartcmd_Mute_AndenVaerdi_Fra);
    RUN_TEST(test_AppUartcmd_Ir_00_SaetterFront);
    RUN_TEST(test_AppUartcmd_Ir_01_SaetterBag);
    RUN_TEST(test_AppUartcmd_Ir_ModelFront_KvittererMedLinjensKodning);
    RUN_TEST(test_AppUartcmd_Ir_ModelBag_KvittererMedLinjensKodning);
    RUN_TEST(test_AppUartcmd_Ir_OverEt_IgnoreresOgKvittererFaktisk);
    RUN_TEST(test_AppUartcmd_Factory_00_KvittererFoerHandlingen);
    RUN_TEST(test_AppUartcmd_Factory_AndenVaerdi_KunKvittering);
    RUN_TEST(test_AppUartcmd_Fw_00_KvitteringOgFwLinjeHigh);
    RUN_TEST(test_AppUartcmd_Fw_00_Low);
    RUN_TEST(test_AppUartcmd_Fw_AndenVaerdi_KunKvittering);
    RUN_TEST(test_AppUartcmd_Sn_00_KvitteringOgSnLinje);
    RUN_TEST(test_AppUartcmd_Sn_00_Laesefejl_KvitteringOgFejllinje);
    RUN_TEST(test_AppUartcmd_Sn_00_LagretCifferOverNi_KvitteringOgFejllinje);
    RUN_TEST(test_AppUartcmd_Sn_AndenVaerdi_KunKvittering);
    RUN_TEST(test_AppUartcmd_SnCifre_THt_KvittererUdenAtGemme);
    RUN_TEST(test_AppUartcmd_SnCifre_OverNi_Tavse);
    RUN_TEST(test_AppUartcmd_SnCifre_S_DannerSnSkriverOgGemmer);
    RUN_TEST(test_AppUartcmd_SnCifre_KunS_BeholderGemteCifre);
    RUN_TEST(test_AppUartcmd_SnCifre_AlleFireSat_GemmerUdenAtLaese);
    RUN_TEST(test_AppUartcmd_SnCifre_S_Laesefejl_FejllinjeOgIntetGemt);
    RUN_TEST(test_AppUartcmd_SnCifre_S_LagretCifferOverNi_FejllinjeOgIntetGemt);
    RUN_TEST(test_AppUartcmd_SnCifre_S_LagretCifferOverNi_VentendeCifreBevares);
    RUN_TEST(test_AppUartcmd_SnCifre_S_Gemmefejl_SnLinjeOgFejllinje);
    RUN_TEST(test_AppUartcmd_SnCifre_EfterGemtS_NulstillesVentendeCifre);
    RUN_TEST(test_AppUartcmd_SnCifre_9_KasserVentendeCifreSom10);
    RUN_TEST(test_AppUartcmd_SnCifre_Init_KasserVentendeCifre);
    RUN_TEST(test_AppUartcmd_Ac_Hoej_Kvitterer01);
    RUN_TEST(test_AppUartcmd_Ac_Lav_Kvitterer00);
    RUN_TEST(test_AppUartcmd_Ac_OverNi_Tavs);
    RUN_TEST(test_AppUartcmd_Fejl_Side0_IngenFejl_Kvitterer00);
    RUN_TEST(test_AppUartcmd_Fejl_Side0_ViserAppHealthsByteSomHex);
    RUN_TEST(test_AppUartcmd_Fejl_Side0_AlleSat_FF);
    RUN_TEST(test_AppUartcmd_Fejl_Side1_ViserBootSiden);
    RUN_TEST(test_AppUartcmd_Fejl_Side0_BrugerIkkeBootSiden);
    RUN_TEST(test_AppUartcmd_Fejl_GetFaultByteFejler_FejltekstUdenMaske);
    RUN_TEST(test_AppUartcmd_Fejl_AndenVaerdi_KunKvitteringDecimal);
    RUN_TEST(test_AppUartcmd_Dbg_00_SlukkerOgKvittererFaktisk);
    RUN_TEST(test_AppUartcmd_Dbg_01_TaenderOgKvittererFaktisk);
    RUN_TEST(test_AppUartcmd_Dbg_AndenVaerdi_TavsOgUaendret);
    RUN_TEST(test_AppUartcmd_Erase_00_Lykkes_KvitteringOgTekst);
    RUN_TEST(test_AppUartcmd_Erase_00_Fejler_KvitteringOgFejltekst);
    RUN_TEST(test_AppUartcmd_Erase_AndenVaerdi_TavsOgIntetSlettet);
    RUN_TEST(test_AppUartcmd_I2c_01_KvitteringFoerBusClear);
    RUN_TEST(test_AppUartcmd_I2c_02_KvitteringFoerRegisterdump);
    RUN_TEST(test_AppUartcmd_I2c_AndreVaerdier_Tavse);
    RUN_TEST(test_AppUartcmd_Ddr_IVinduet_KvitteringFoerTest);
    RUN_TEST(test_AppUartcmd_Ddr_Graenserne_Accepteres);
    RUN_TEST(test_AppUartcmd_Ddr_UdenforGraenserne_Tavse);
    RUN_TEST(test_AppUartcmd_Nack_00_GenopretterEfterKvittering);
    RUN_TEST(test_AppUartcmd_Nack_Max_Accepteres);
    RUN_TEST(test_AppUartcmd_Nack_OverMax_Tavs);
    RUN_TEST(test_AppUartcmd_Wdt_00_KvitteringFoerDump);
    RUN_TEST(test_AppUartcmd_Wdt_01_HaengMedInterrupts);
    RUN_TEST(test_AppUartcmd_Wdt_02_HaengUdenInterrupts);
    RUN_TEST(test_AppUartcmd_Wdt_03_TomLoekkeEfterKvittering);
    RUN_TEST(test_AppUartcmd_Wdt_04_ArmererOgHaengerStraks);
    RUN_TEST(test_AppUartcmd_Wdt_AndenVaerdi_Tavs);
    RUN_TEST(test_AppUartcmd_Ukendt_FejltekstMedTegnet);
    RUN_TEST(test_AppUartcmd_Ukendt_IntetKaldes);
    return UNITY_END();
}
