/*
 * test_app_dacview.c — Fs-visningen mod mock_svc_dac og mock_drv_time (TST-55; FR-406, §9.16,
 * §9.19).
 */
#include "unity.h"
#include "app/app_dacview.h"
#include "mock_svc_dac.h"
#include "mock_drv_time.h"

#define USB      7u
#define SPDIF_9  9u

static SvcDac_Status_t s_st;

static void Apply(void)
{
    MockSvcDac_SetFullStatus(&s_st);
}

static void Run(uint8_t inp, uint32_t ms)
{
    for (uint32_t i = 0u; i < ms; i++)
    {
        MockDrvTime_AdvanceMs(1u);
        AppDacView_Tick(inp);
    }
}

static void UsbPlaying(uint8_t fsCode)
{
    s_st = (SvcDac_Status_t){ 0 };
    s_st.usbPlugged = true;
    s_st.signalLock = true;
    s_st.usbFsCode  = fsCode;
    Apply();
}

void setUp(void)
{
    MockDrvTime_Reset();
    MockDrvTime_SetMs(1000u);
    MockSvcDac_Reset();
    AppDacView_Init();
    s_st = (SvcDac_Status_t){ 0 };
}

void tearDown(void) {}

void test_AppDacView_AnalogInputIsBlank(void)
{
    UsbPlaying(2u);
    Run(3u, 10u);
    TEST_ASSERT_EQUAL_STRING("", AppDacView_GetFsText());
}

void test_AppDacView_UsbShowsFsFromTable(void)
{
    UsbPlaying(1u);
    Run(USB, 1u);
    TEST_ASSERT_EQUAL_STRING("FS: 44.1kHz", AppDacView_GetFsText());
}

void test_AppDacView_UsbDsdAndTopRates(void)
{
    UsbPlaying(8u);
    Run(USB, 1u);
    TEST_ASSERT_EQUAL_STRING("FS: 384kHz", AppDacView_GetFsText());
    AppDacView_Init();
    UsbPlaying(12u);
    Run(USB, 1u);
    TEST_ASSERT_EQUAL_STRING("DSD 512", AppDacView_GetFsText());
}

void test_AppDacView_UsbCodeWithoutEntryShowsNa(void)
{
    UsbPlaying(13u);
    Run(USB, 1u);
    TEST_ASSERT_EQUAL_STRING("NA", AppDacView_GetFsText());   /* §9.16 */
    AppDacView_Init();
    UsbPlaying(15u);
    Run(USB, 1u);
    TEST_ASSERT_EQUAL_STRING("NA", AppDacView_GetFsText());
}

void test_AppDacView_UsbUnpluggedAndPluggedWithoutLock(void)
{
    Run(USB, 1u);
    TEST_ASSERT_EQUAL_STRING("USB UNPLUGGED", AppDacView_GetFsText());
    AppDacView_Init();
    s_st.usbPlugged = true;
    Apply();
    Run(USB, 1u);
    TEST_ASSERT_EQUAL_STRING("", AppDacView_GetFsText());     /* 1.0: tomt uden lock */
}

void test_AppDacView_UsbDacMuteCountsAsNoLock(void)
{
    UsbPlaying(2u);
    s_st.dacMute = true;
    Apply();
    Run(USB, 1u);
    TEST_ASSERT_EQUAL_STRING("", AppDacView_GetFsText());
}

void test_AppDacView_UsbChangeIsHeld350Ms(void)
{
    UsbPlaying(2u);
    Run(USB, 1u);
    TEST_ASSERT_EQUAL_STRING("FS: 48kHz", AppDacView_GetFsText());

    UsbPlaying(4u);
    Run(USB, 350u);                                   /* holdet starter ved første tick */
    TEST_ASSERT_EQUAL_STRING("FS: 48kHz", AppDacView_GetFsText());
    Run(USB, 1u);
    TEST_ASSERT_EQUAL_STRING("FS: 96kHz", AppDacView_GetFsText());
}

void test_AppDacView_UsbHoldIsExtendedByNewChange(void)
{
    UsbPlaying(2u);
    Run(USB, 1u);
    UsbPlaying(4u);
    Run(USB, 200u);
    UsbPlaying(6u);                                   /* ny ændring forlænger holdet */
    Run(USB, 350u);
    TEST_ASSERT_EQUAL_STRING("FS: 48kHz", AppDacView_GetFsText());
    Run(USB, 1u);
    TEST_ASSERT_EQUAL_STRING("FS: 192kHz", AppDacView_GetFsText());
}

void test_AppDacView_SpdifShowsDirFsWithLock(void)
{
    s_st.signalLock = true;
    Apply();
    MockSvcDac_SetSpdifFsCode(14u);
    Run(SPDIF_9, 1u);
    TEST_ASSERT_EQUAL_STRING("FS: 192kHz", AppDacView_GetFsText());
    MockSvcDac_SetSpdifFsCode(0u);
    Run(SPDIF_9, 1u);
    TEST_ASSERT_EQUAL_STRING("FS: 44.1kHz", AppDacView_GetFsText());   /* intet hold på S/PDIF */
}

void test_AppDacView_SpdifCodesWithoutEntryShowNa(void)
{
    s_st.signalLock = true;
    Apply();
    MockSvcDac_SetSpdifFsCode(13u);
    Run(SPDIF_9, 1u);
    TEST_ASSERT_EQUAL_STRING("NA", AppDacView_GetFsText());
    MockSvcDac_SetSpdifFsCode(15u);
    Run(SPDIF_9, 1u);
    TEST_ASSERT_EQUAL_STRING("NA", AppDacView_GetFsText());   /* §9.16: 1.0 læste uden for tabellen */
}

void test_AppDacView_SpdifWithoutLockShowsNoSignal(void)
{
    MockSvcDac_SetSpdifFsCode(2u);
    Run(SPDIF_9, 1u);
    TEST_ASSERT_EQUAL_STRING("NO SIGNAL", AppDacView_GetFsText());
}

void test_AppDacView_PendingOrEscalatedSelectShowsNoSignal(void)
{
    UsbPlaying(2u);
    MockSvcDac_SetSelectPending(true);
    Run(USB, 1u);
    TEST_ASSERT_EQUAL_STRING("NO SIGNAL", AppDacView_GetFsText());
    MockSvcDac_SetSelectPending(false);
    MockSvcDac_SetSelectEscalated(true);
    s_st.signalLock = true;
    Apply();
    MockSvcDac_SetSpdifFsCode(2u);
    Run(SPDIF_9, 1u);
    TEST_ASSERT_EQUAL_STRING("NO SIGNAL", AppDacView_GetFsText());
}

void test_AppDacView_DirtyOnlyWhenTextChanges(void)
{
    UsbPlaying(2u);
    Run(USB, 1u);
    TEST_ASSERT_TRUE(AppDacView_GetDirtyFlag());
    AppDacView_ClearDirtyFlag();
    Run(USB, 100u);
    TEST_ASSERT_FALSE(AppDacView_GetDirtyFlag());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AppDacView_AnalogInputIsBlank);
    RUN_TEST(test_AppDacView_UsbShowsFsFromTable);
    RUN_TEST(test_AppDacView_UsbDsdAndTopRates);
    RUN_TEST(test_AppDacView_UsbCodeWithoutEntryShowsNa);
    RUN_TEST(test_AppDacView_UsbUnpluggedAndPluggedWithoutLock);
    RUN_TEST(test_AppDacView_UsbDacMuteCountsAsNoLock);
    RUN_TEST(test_AppDacView_UsbChangeIsHeld350Ms);
    RUN_TEST(test_AppDacView_UsbHoldIsExtendedByNewChange);
    RUN_TEST(test_AppDacView_SpdifShowsDirFsWithLock);
    RUN_TEST(test_AppDacView_SpdifCodesWithoutEntryShowNa);
    RUN_TEST(test_AppDacView_SpdifWithoutLockShowsNoSignal);
    RUN_TEST(test_AppDacView_PendingOrEscalatedSelectShowsNoSignal);
    RUN_TEST(test_AppDacView_DirtyOnlyWhenTextChanges);
    return UNITY_END();
}
