/*
 * test_svc_dac.c — DAC-modulet mod mock_drv_es9039/ak4118/dacexp og mock_drv_time (TST-55, TST-04;
 * FR-203, FR-400–406, §9.13, §9.15, §9.19).
 *
 * Testene for retry, eskalering og helbreds-gaten er D333's `tests/test_svc_dac.c` (@ fe1787d),
 * oversat til Helios' inputs og til, at FR-203 kører som tilstandsmaskine fra SvcDac_Tick.
 */
#include "unity.h"
#include "svc/svc_dac.h"
#include "mock_drv_es9039.h"
#include "mock_drv_ak4118.h"
#include "mock_drv_dacexp.h"
#include "mock_dac_log.h"
#include "mock_drv_time.h"

#define USB        7u
#define SPDIF_8    8u
#define SPDIF_11   11u

#define ST_LOCK     DRV_DACEXP_STAT_SIGNAL_LOCK
#define ST_PLUGGED  DRV_DACEXP_STAT_USB_PLUGGED
#define ST_DSD      DRV_DACEXP_STAT_DSD_ON

static uint32_t s_settle[8];
static uint32_t s_settleCount;

static void RecordSettle(uint32_t ms)
{
    if (s_settleCount < 8u)
    {
        s_settle[s_settleCount] = ms;
    }
    s_settleCount++;
}

static void Run(uint32_t ms)
{
    for (uint32_t i = 0u; i < ms; i++)
    {
        MockDrvTime_AdvanceMs(1u);
        SvcDac_Tick();
    }
}

static void Status(uint16_t raw)
{
    SvcDac_UpdateFromRaw(raw, DRVDACEXP_OK);
}

static MockDac_Event_t Ev(uint32_t i)
{
    return MockDacLog_Get(i);
}

static void AssertEv(uint32_t i, MockDac_Chip_t chip, uint8_t reg, uint8_t value)
{
    const MockDac_Event_t e = Ev(i);
    TEST_ASSERT_EQUAL_INT(chip, e.chip);
    TEST_ASSERT_EQUAL_UINT8(reg, e.reg);
    TEST_ASSERT_EQUAL_UINT8(value, e.value);
}

static uint32_t ChannelUnmuteCount(void)
{
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < MockDacLog_GetCount(); i++)
    {
        const MockDac_Event_t e = Ev(i);
        if ((e.chip == MOCKDAC_CHIP_ES9039) && (e.reg == DRV_ES9039_REG_DAC_MUTE) && (e.value == 0u))
        {
            n++;
        }
    }
    return n;
}

/* Valg kørt til ende (175 + 5 + 35 ms og lidt luft). */
static void SelectDone(uint8_t inp)
{
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_SelectInput(inp));
    Run(250u);
    TEST_ASSERT_FALSE(SvcDac_IsSelectPending());
}

void setUp(void)
{
    MockDrvTime_Reset();
    MockDrvTime_SetMs(1000u);
    MockDacLog_Reset();
    MockDrvEs9039_Reset();
    MockDrvAk4118_Reset();
    MockDrvDacexp_Reset();
    s_settleCount = 0u;
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_Init(4u, false, RecordSettle));
    MockDacLog_Reset();
}

void tearDown(void) {}

/* ---------------------------------------------------------------- init (FR-400) */

void test_SvcDac_InitRunsSequenceInOrderWithSettles(void)
{
    MockDacLog_Reset();
    s_settleCount = 0u;
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_Init(6u, false, RecordSettle));

    TEST_ASSERT_EQUAL_UINT32(6u, MockDacLog_GetCount());
    AssertEv(0u, MOCKDAC_CHIP_DACEXP, MOCKDAC_REG_INIT, 0u);
    AssertEv(1u, MOCKDAC_CHIP_DACEXP, MOCKDAC_EXP_ASYNC, 1u);
    AssertEv(2u, MOCKDAC_CHIP_ES9039, MOCKDAC_REG_INIT, 6u);
    AssertEv(3u, MOCKDAC_CHIP_DACEXP, MOCKDAC_EXP_MUX_USB, 0u);   /* mux til DIR */
    AssertEv(4u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_AUTOMUTE, 1u);
    AssertEv(5u, MOCKDAC_CHIP_AK4118, MOCKDAC_AK_FORMAT, 0x5Au);

    /* 500 ms (TIM-20), 2 × 150 ms (TIM-75) og 1 ms efter mux'en. */
    TEST_ASSERT_EQUAL_UINT32(4u, s_settleCount);
    TEST_ASSERT_EQUAL_UINT32(500u, s_settle[0]);
    TEST_ASSERT_EQUAL_UINT32(150u, s_settle[1]);
    TEST_ASSERT_EQUAL_UINT32(150u, s_settle[2]);
    TEST_ASSERT_EQUAL_UINT32(1u, s_settle[3]);
    TEST_ASSERT_TRUE(SvcDac_IsInstalled());
    TEST_ASSERT_TRUE(SvcDac_IsResponsive());
}

void test_SvcDac_InitInvalidFilterGivesFilter4(void)
{
    MockDacLog_Reset();
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_Init(0u, false, NULL));
    AssertEv(2u, MOCKDAC_CHIP_ES9039, MOCKDAC_REG_INIT, 4u);
    TEST_ASSERT_EQUAL_UINT8(4u, SvcDac_GetPcmFilter());
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_Init(8u, false, NULL));
    TEST_ASSERT_EQUAL_UINT8(4u, SvcDac_GetPcmFilter());
}

void test_SvcDac_InitFailureLeavesModuleNotInstalled(void)
{
    MockDrvEs9039_SetRegReturn(MOCKDAC_REG_INIT, DRVES9039_ERR_I2C_PERMANENT);
    TEST_ASSERT_EQUAL(SVCDAC_ERR_DRIVER, SvcDac_Init(4u, false, NULL));
    TEST_ASSERT_FALSE(SvcDac_IsInstalled());

    MockDacLog_Reset();
    TEST_ASSERT_EQUAL(SVCDAC_ERR_NOT_INSTALLED, SvcDac_SelectInput(USB));
    TEST_ASSERT_EQUAL(SVCDAC_ERR_NOT_INSTALLED, SvcDac_SetChannelMute(false));
    TEST_ASSERT_EQUAL(SVCDAC_ERR_NOT_INSTALLED, SvcDac_SetPcmFilter(3u));
    Run(1000u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDacLog_GetCount());
}

void test_SvcDac_InitClearsEscalationButKeepsCount(void)
{
    MockDrvEs9039_SetRegReturn(DRV_ES9039_REG_DAC_MUTE, DRVES9039_ERR_PARAM);
    (void)SvcDac_SelectInput(USB);
    TEST_ASSERT_TRUE(SvcDac_IsSelectEscalated());
    const uint32_t count = SvcDac_GetEscalationCount();

    MockDrvEs9039_Reset();
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_Init(4u, false, NULL));
    TEST_ASSERT_FALSE(SvcDac_IsSelectEscalated());
    TEST_ASSERT_FALSE(SvcDac_IsSelectPending());
    TEST_ASSERT_EQUAL_UINT32(count, SvcDac_GetEscalationCount());
}

/* ---------------------------------------------------------------- FR-203 */

void test_SvcDac_SelectRejectsNonDigitalInputs(void)
{
    TEST_ASSERT_EQUAL(SVCDAC_ERR_PARAM, SvcDac_SelectInput(0u));
    TEST_ASSERT_EQUAL(SVCDAC_ERR_PARAM, SvcDac_SelectInput(6u));
    TEST_ASSERT_EQUAL(SVCDAC_ERR_PARAM, SvcDac_SelectInput(12u));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDacLog_GetCount());
    TEST_ASSERT_FALSE(SvcDac_IsSelectPending());
}

void test_SvcDac_SelectUsbMutesAndWaits175MsBeforeReconfigure(void)
{
    Status(ST_PLUGGED | ST_LOCK);
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_SelectInput(USB));

    TEST_ASSERT_EQUAL_UINT32(1u, MockDacLog_GetCount());
    AssertEv(0u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_DAC_MUTE, 1u);
    TEST_ASSERT_TRUE(SvcDac_IsSelectPending());

    Run(174u);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDacLog_GetCount());
    Run(1u);
    AssertEv(1u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_RECEIVER, DRV_ES9039_RECV_I2S);
    AssertEv(2u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_SPDIF_SEL, 0u);
    AssertEv(3u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_INPUT_SEL, DRV_ES9039_FMT_I2S_PCM);
    TEST_ASSERT_EQUAL_UINT32(1175u, Ev(1u).atMs);
    TEST_ASSERT_FALSE(SvcDac_IsSelectPending());
    TEST_ASSERT_EQUAL_UINT8(USB, SvcDac_GetCurrentInput());
}

void test_SvcDac_SelectSpdifRunsLegacySequenceWithWaitsAsStates(void)
{
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_SelectInput(SPDIF_8));
    Run(250u);

    AssertEv(0u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_DAC_MUTE, 1u);
    TEST_ASSERT_EQUAL_UINT32(1000u, Ev(0u).atMs);
    AssertEv(1u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_RECEIVER, DRV_ES9039_RECV_SPDIF);
    AssertEv(2u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_SPDIF_SEL, 6u);    /* (8 − 2) · 16 + 4 */
    AssertEv(3u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_INPUT_SEL, DRV_ES9039_FMT_SPDIF);
    AssertEv(4u, MOCKDAC_CHIP_AK4118, MOCKDAC_AK_RX, 0u);               /* 0x48 + 8 − 8 */
    AssertEv(5u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_SERIAL_MAST, 1u);
    TEST_ASSERT_EQUAL_UINT32(1175u, Ev(1u).atMs);
    TEST_ASSERT_EQUAL_UINT32(1175u, Ev(5u).atMs);
    AssertEv(6u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_SERIAL_MAST, 0u);
    TEST_ASSERT_EQUAL_UINT32(1180u, Ev(6u).atMs);                       /* 5 ms */
    AssertEv(7u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_FILTER, 4u);       /* status: PCM-filtret */
    TEST_ASSERT_EQUAL_UINT32(1215u, Ev(7u).atMs);                       /* 5 + 30 ms */
    TEST_ASSERT_EQUAL_UINT32(8u, MockDacLog_GetCount());
    TEST_ASSERT_FALSE(SvcDac_IsSelectPending());
}

void test_SvcDac_SelectSpdifTopMapsSelectorAndRx(void)
{
    SelectDone(SPDIF_11);
    AssertEv(2u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_SPDIF_SEL, 9u);
    AssertEv(4u, MOCKDAC_CHIP_AK4118, MOCKDAC_AK_RX, 3u);
}

void test_SvcDac_SelectLeavesChannelMuted(void)
{
    Status(ST_PLUGGED | ST_LOCK);
    SelectDone(SPDIF_8);
    SelectDone(USB);
    Run(2000u);
    TEST_ASSERT_EQUAL_UINT32(0u, ChannelUnmuteCount());   /* §9.13: kun svc_mute unmuter */
    TEST_ASSERT_TRUE(MockDrvEs9039_GetChannelMuted());
}

void test_SvcDac_SelectWhilePendingLatestWins(void)
{
    (void)SvcDac_SelectInput(SPDIF_8);
    Run(100u);
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_SelectInput(SPDIF_11));
    Run(300u);
    TEST_ASSERT_EQUAL_UINT8(SPDIF_11, SvcDac_GetCurrentInput());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDacLog_CountOf(MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_SPDIF_SEL));
    AssertEv((uint32_t)MockDacLog_LastIndexOf(MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_SPDIF_SEL),
             MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_SPDIF_SEL, 9u);
}

void test_SvcDac_SetChannelMuteWritesReg86(void)
{
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_SetChannelMute(false));
    AssertEv(0u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_DAC_MUTE, 0u);
    MockDrvEs9039_SetReturnValue(DRVES9039_ERR_I2C_TRANSIENT);
    TEST_ASSERT_EQUAL(SVCDAC_ERR_DRIVER, SvcDac_SetChannelMute(true));
    TEST_ASSERT_EQUAL_UINT32(2u, MockDacLog_GetCount());   /* intet internt nyt forsøg */
}

/* ---------------------------------------------------------------- status (FR-403, FR-405) */

void test_SvcDac_UpdateFromRawUnpacksAllBits(void)
{
    Status(0x7D0Au);
    const SvcDac_Status_t *st = SvcDac_GetStatus();
    TEST_ASSERT_EQUAL_UINT8(0x0Au, st->usbFsCode);
    TEST_ASSERT_TRUE(st->signalLock);
    TEST_ASSERT_TRUE(st->dirInt);
    TEST_ASSERT_TRUE(st->usbCharging);
    TEST_ASSERT_TRUE(st->dsdOn);
    TEST_ASSERT_TRUE(st->usbPlugged);
    TEST_ASSERT_TRUE(st->dacMute);
    Status(0x0000u);
    TEST_ASSERT_FALSE(st->signalLock);
    TEST_ASSERT_FALSE(st->usbPlugged);
}

void test_SvcDac_UsbReceiverFollowsPluggedWithoutTouchingMute(void)
{
    Status(ST_PLUGGED | ST_LOCK);
    SelectDone(USB);
    TEST_ASSERT_EQUAL_UINT8(DRV_ES9039_RECV_I2S, MockDrvEs9039_GetLastReceiver());
    const uint32_t muteWrites = MockDacLog_CountOf(MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_DAC_MUTE);

    Status(0u);                                   /* kablet ud */
    Run(1u);
    TEST_ASSERT_EQUAL_UINT8(DRV_ES9039_RECV_SPDIF, MockDrvEs9039_GetLastReceiver());
    Status(ST_PLUGGED);                           /* i igen, endnu uden lock */
    Run(1u);
    TEST_ASSERT_EQUAL_UINT8(DRV_ES9039_RECV_I2S, MockDrvEs9039_GetLastReceiver());
    Status(ST_PLUGGED | ST_LOCK);
    Run(1u);

    /* TST-04: ingen af kombinationerne skriver kanalens mute her; gaten er App's (FR-404). */
    TEST_ASSERT_EQUAL_UINT32(muteWrites, MockDacLog_CountOf(MOCKDAC_CHIP_ES9039,
                                                            DRV_ES9039_REG_DAC_MUTE));
}

void test_SvcDac_UsbDsdAppliesLowPassAndPcmReappliesFilter(void)
{
    (void)SvcDac_SetDsdLpFilter(true);
    Status(ST_PLUGGED | ST_LOCK);
    SelectDone(USB);
    TEST_ASSERT_FALSE(MockDrvDacexp_GetDsdLp());          /* PCM: lavpas fra */

    MockDacLog_Reset();
    Status(ST_PLUGGED | ST_LOCK | ST_DSD);
    Run(1u);
    TEST_ASSERT_TRUE(MockDrvDacexp_GetDsdLp());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDacLog_CountOf(MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_FILTER));

    Status(ST_PLUGGED | ST_LOCK);
    Run(1u);
    TEST_ASSERT_FALSE(MockDrvDacexp_GetDsdLp());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDacLog_CountOf(MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_FILTER));
    TEST_ASSERT_EQUAL_UINT8(4u, MockDrvEs9039_GetLastPcmFilter());
}

void test_SvcDac_StatusWritesOnlyOnRelevantChange(void)
{
    Status(ST_PLUGGED);
    SelectDone(USB);
    MockDacLog_Reset();

    Run(1000u);
    Status(ST_PLUGGED | ST_LOCK);    /* lock alene er App's gate, ikke en DAC-skrivning */
    Run(1000u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDacLog_GetCount());
}

void test_SvcDac_SpdifStatusChangeWritesNothingButFilterOnce(void)
{
    SelectDone(SPDIF_8);
    MockDacLog_Reset();
    Status(ST_PLUGGED);
    Run(10u);
    Status(0u);
    Run(10u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDacLog_CountOf(MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_RECEIVER));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDacLog_CountOf(MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_FILTER));
}

void test_SvcDac_CancelSelectStopsSequenceAndStatusWrites(void)
{
    (void)SvcDac_SelectInput(SPDIF_8);
    Run(50u);
    SvcDac_CancelSelect();
    MockDacLog_Reset();

    Status(ST_PLUGGED | ST_LOCK);
    Run(2000u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDacLog_GetCount());
    TEST_ASSERT_FALSE(SvcDac_IsSelectPending());
    TEST_ASSERT_FALSE(SvcDac_IsSelectEscalated());
}

void test_SvcDac_SetPcmFilterInvalidGives4(void)
{
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_SetPcmFilter(2u));
    TEST_ASSERT_EQUAL_UINT8(2u, MockDrvEs9039_GetLastPcmFilter());
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_SetPcmFilter(9u));
    TEST_ASSERT_EQUAL_UINT8(4u, MockDrvEs9039_GetLastPcmFilter());
    TEST_ASSERT_EQUAL_UINT8(4u, SvcDac_GetPcmFilter());
}

void test_SvcDac_DsdLpWrittenOnlyOnUsbWithDsd(void)
{
    SelectDone(SPDIF_8);
    MockDacLog_Reset();
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_SetDsdLpFilter(true));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDacLog_GetCount());

    Status(ST_PLUGGED | ST_DSD);
    SelectDone(USB);
    TEST_ASSERT_TRUE(MockDrvDacexp_GetDsdLp());           /* gemt valg anvendt */
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_SetDsdLpFilter(false));
    TEST_ASSERT_FALSE(MockDrvDacexp_GetDsdLp());
}

/* ---------------------------------------------------------------- helbreds-gaten (D333 #97, #312) */

void test_SvcDac_GateClosesAfterThreeTransientReadFailures(void)
{
    SvcDac_UpdateFromRaw(0u, DRVDACEXP_ERR_I2C_TRANSIENT);
    SvcDac_UpdateFromRaw(0u, DRVDACEXP_ERR_I2C_TRANSIENT);
    TEST_ASSERT_TRUE(SvcDac_IsResponsive());
    SvcDac_UpdateFromRaw(0u, DRVDACEXP_ERR_I2C_TRANSIENT);
    TEST_ASSERT_FALSE(SvcDac_IsResponsive());

    TEST_ASSERT_EQUAL(SVCDAC_ERR_NOT_RESPONDING, SvcDac_SetChannelMute(true));
    TEST_ASSERT_EQUAL(SVCDAC_ERR_NOT_RESPONDING, SvcDac_SetPcmFilter(3u));
    TEST_ASSERT_EQUAL(SVCDAC_ERR_NOT_RESPONDING, SvcDac_SetDsdLpFilter(true));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDacLog_GetCount());

    Status(0u);
    TEST_ASSERT_TRUE(SvcDac_IsResponsive());
}

void test_SvcDac_GateClosesAtOnceOnNack(void)
{
    SvcDac_UpdateFromRaw(0u, DRVDACEXP_ERR_I2C_PERMANENT);
    TEST_ASSERT_FALSE(SvcDac_IsResponsive());
    SvcDac_UpdateFromRaw(0u, DRVDACEXP_ERR_I2C_TRANSIENT);
    TEST_ASSERT_FALSE(SvcDac_IsResponsive());
    Status(0u);
    TEST_ASSERT_TRUE(SvcDac_IsResponsive());
}

void test_SvcDac_SelectWhileGateClosedWaitsForGateWithoutUsingBudget(void)
{
    SvcDac_UpdateFromRaw(0u, DRVDACEXP_ERR_I2C_PERMANENT);
    TEST_ASSERT_EQUAL(SVCDAC_ERR_NOT_RESPONDING, SvcDac_SelectInput(USB));
    TEST_ASSERT_TRUE(SvcDac_IsSelectPending());
    Run(20000u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDacLog_GetCount());
    TEST_ASSERT_FALSE(SvcDac_IsSelectEscalated());

    Status(ST_PLUGGED);
    Run(1u);
    AssertEv(0u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_DAC_MUTE, 1u);
    Run(200u);
    TEST_ASSERT_FALSE(SvcDac_IsSelectPending());
    TEST_ASSERT_EQUAL_UINT8(USB, SvcDac_GetCurrentInput());
}

/* ---------------------------------------------------------------- retry (§9.19) */

void test_SvcDac_FailedSelectGoesPendingAndRetriesAfter500Ms(void)
{
    MockDrvEs9039_SetReturnValue(DRVES9039_ERR_I2C_TRANSIENT);
    TEST_ASSERT_EQUAL(SVCDAC_ERR_DRIVER, SvcDac_SelectInput(SPDIF_8));
    TEST_ASSERT_TRUE(SvcDac_IsSelectPending());
    TEST_ASSERT_FALSE(SvcDac_IsSelectEscalated());

    Run(499u);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDacLog_GetCount());
    MockDrvEs9039_SetReturnValue(DRVES9039_OK);
    Run(1u);
    TEST_ASSERT_EQUAL_UINT32(2u, MockDacLog_GetCount());
    Run(250u);
    TEST_ASSERT_FALSE(SvcDac_IsSelectPending());
    TEST_ASSERT_EQUAL_UINT8(SPDIF_8, SvcDac_GetCurrentInput());
}

void test_SvcDac_FailureMidSequenceRetriesWholeDacPart(void)
{
    MockDrvAk4118_SetReturnValue(DRVAK4118_ERR_I2C_PERMANENT);   /* NACK på DIR'en */
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_SelectInput(SPDIF_8));
    Run(200u);
    TEST_ASSERT_TRUE(SvcDac_IsSelectPending());
    TEST_ASSERT_FALSE(SvcDac_IsSelectEscalated());               /* NACK bruger budgettet (#408) */
    TEST_ASSERT_EQUAL_UINT8(SVCDAC_INPUT_NONE, SvcDac_GetCurrentInput());

    MockDrvAk4118_SetReturnValue(DRVAK4118_OK);
    Run(800u);
    TEST_ASSERT_FALSE(SvcDac_IsSelectPending());
    TEST_ASSERT_EQUAL_UINT32(2u, MockDacLog_CountOf(MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_SPDIF_SEL));
    TEST_ASSERT_EQUAL_UINT32(2u, MockDacLog_CountOf(MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_DAC_MUTE));
}

void test_SvcDac_ExhaustedBudgetEscalatesAndStopsRetrying(void)
{
    MockDrvEs9039_SetReturnValue(DRVES9039_ERR_I2C_PERMANENT);
    const uint32_t before = SvcDac_GetEscalationCount();
    (void)SvcDac_SelectInput(USB);

    Run(SVCDAC_SELECT_RETRY_MS * SVCDAC_SELECT_RETRIES - 1u);
    TEST_ASSERT_FALSE(SvcDac_IsSelectEscalated());
    Run(1u);
    TEST_ASSERT_TRUE(SvcDac_IsSelectEscalated());
    TEST_ASSERT_FALSE(SvcDac_IsSelectPending());
    TEST_ASSERT_EQUAL_UINT32(before + 1u, SvcDac_GetEscalationCount());
    TEST_ASSERT_EQUAL_UINT32(1u + SVCDAC_SELECT_RETRIES, MockDacLog_GetCount());

    Status(ST_PLUGGED);
    Run(5000u);
    TEST_ASSERT_EQUAL_UINT32(1u + SVCDAC_SELECT_RETRIES, MockDacLog_GetCount());
}

void test_SvcDac_ParamErrorEscalatesAtOnce(void)
{
    MockDrvEs9039_SetRegReturn(DRV_ES9039_REG_DAC_MUTE, DRVES9039_ERR_PARAM);
    TEST_ASSERT_EQUAL(SVCDAC_ERR_DRIVER, SvcDac_SelectInput(USB));
    TEST_ASSERT_TRUE(SvcDac_IsSelectEscalated());
    TEST_ASSERT_FALSE(SvcDac_IsSelectPending());
    Run(5000u);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDacLog_GetCount());
}

void test_SvcDac_NewSelectAfterEscalationHasFullBudget(void)
{
    MockDrvEs9039_SetReturnValue(DRVES9039_ERR_I2C_TRANSIENT);
    (void)SvcDac_SelectInput(USB);
    Run(SVCDAC_SELECT_RETRY_MS * SVCDAC_SELECT_RETRIES);
    TEST_ASSERT_TRUE(SvcDac_IsSelectEscalated());

    MockDacLog_Reset();
    (void)SvcDac_SelectInput(SPDIF_8);
    TEST_ASSERT_FALSE(SvcDac_IsSelectEscalated());
    TEST_ASSERT_TRUE(SvcDac_IsSelectPending());
    Run(SVCDAC_SELECT_RETRY_MS * SVCDAC_SELECT_RETRIES - 1u);
    TEST_ASSERT_FALSE(SvcDac_IsSelectEscalated());
    Run(1u);
    TEST_ASSERT_TRUE(SvcDac_IsSelectEscalated());
}

void test_SvcDac_CancelClearsEscalation(void)
{
    MockDrvEs9039_SetRegReturn(DRV_ES9039_REG_DAC_MUTE, DRVES9039_ERR_PARAM);
    (void)SvcDac_SelectInput(USB);
    TEST_ASSERT_TRUE(SvcDac_IsSelectEscalated());
    SvcDac_CancelSelect();
    TEST_ASSERT_FALSE(SvcDac_IsSelectEscalated());
}

void test_SvcDac_StatusWriteFailureRetriesWholeDacPartWithInheritedBudget(void)
{
    Status(ST_PLUGGED);
    SelectDone(USB);

    MockDrvEs9039_SetRegReturn(DRV_ES9039_REG_RECEIVER, DRVES9039_ERR_I2C_TRANSIENT);
    Status(0u);
    Run(1u);
    TEST_ASSERT_TRUE(SvcDac_IsSelectPending());           /* gaten lukkes af App imens */

    MockDrvEs9039_SetRegReturn(DRV_ES9039_REG_RECEIVER, DRVES9039_OK);
    MockDacLog_Reset();
    Run(500u);
    AssertEv(0u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_DAC_MUTE, 1u);   /* hele DAC-delen igen */
    Run(200u);
    TEST_ASSERT_FALSE(SvcDac_IsSelectPending());
    TEST_ASSERT_EQUAL_UINT8(DRV_ES9039_RECV_SPDIF, MockDrvEs9039_GetLastReceiver());
}

/* ---------------------------------------------------------------- S/PDIF-Fs (§9.15) */

void test_SvcDac_FsLockEdgeReinitsDirAndReadsAfter30Ms(void)
{
    SelectDone(SPDIF_8);
    TEST_ASSERT_EQUAL_UINT8(SVCDAC_FS_INVALID, SvcDac_GetSpdifFsCode());
    MockDrvAk4118_SetFsCode(2u);
    MockDacLog_Reset();

    Status(ST_LOCK);
    Run(1u);
    AssertEv(0u, MOCKDAC_CHIP_AK4118, MOCKDAC_AK_RESET, 0u);
    AssertEv(1u, MOCKDAC_CHIP_AK4118, MOCKDAC_AK_FORMAT, 0x5Au);
    AssertEv(2u, MOCKDAC_CHIP_AK4118, MOCKDAC_AK_RX, 0u);
    Run(29u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDacLog_CountOf(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_GETFS));
    Run(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDacLog_CountOf(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_GETFS));
    TEST_ASSERT_EQUAL_UINT8(2u, SvcDac_GetSpdifFsCode());
}

void test_SvcDac_FsInvalidReadsRetryEvery20MsUpToTen(void)
{
    SelectDone(SPDIF_8);
    Status(ST_LOCK);
    Run(31u);                                             /* flanken + 30 ms: første læsning, ugyldig */
    TEST_ASSERT_EQUAL_UINT32(1u, MockDacLog_CountOf(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_GETFS));
    Run(20u);
    TEST_ASSERT_EQUAL_UINT32(2u, MockDacLog_CountOf(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_GETFS));
    Run(8u * 20u);
    TEST_ASSERT_EQUAL_UINT32(10u, MockDacLog_CountOf(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_GETFS));
    Run(29u);                                             /* ny runde efter 30 ms */
    TEST_ASSERT_EQUAL_UINT32(10u, MockDacLog_CountOf(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_GETFS));
    Run(1u);
    TEST_ASSERT_EQUAL_UINT32(11u, MockDacLog_CountOf(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_GETFS));
    TEST_ASSERT_EQUAL_UINT8(SVCDAC_FS_INVALID, SvcDac_GetSpdifFsCode());
}

void test_SvcDac_FsReinitsDirAfterThreeRoundsAtMostThreeTimesPerLock(void)
{
    SelectDone(SPDIF_8);
    MockDacLog_Reset();
    Status(ST_LOCK);
    Run(20000u);
    /* Lock-flanken + højst 3 re-init pr. lock (TIM-79). */
    TEST_ASSERT_EQUAL_UINT32(4u, MockDacLog_CountOf(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_RESET));

    Status(0u);
    Run(1u);
    Status(ST_LOCK);
    Run(1u);
    TEST_ASSERT_EQUAL_UINT32(5u, MockDacLog_CountOf(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_RESET));
}

void test_SvcDac_FsMonitorsEvery200MsAndBlanksAfterThreeBad(void)
{
    SelectDone(SPDIF_8);
    MockDrvAk4118_SetFsCode(2u);
    Status(ST_LOCK);
    Run(31u);
    TEST_ASSERT_EQUAL_UINT8(2u, SvcDac_GetSpdifFsCode());

    MockDrvAk4118_SetFsCode(10u);
    Run(199u);
    TEST_ASSERT_EQUAL_UINT8(2u, SvcDac_GetSpdifFsCode());
    Run(1u);
    TEST_ASSERT_EQUAL_UINT8(10u, SvcDac_GetSpdifFsCode());   /* §9.63: Fs følger uden inputskift */

    MockDrvAk4118_SetFsCode(SVCDAC_FS_INVALID);
    Run(400u);
    TEST_ASSERT_EQUAL_UINT8(10u, SvcDac_GetSpdifFsCode());
    Run(200u);
    TEST_ASSERT_EQUAL_UINT8(SVCDAC_FS_INVALID, SvcDac_GetSpdifFsCode());
}

void test_SvcDac_FsLockLostGivesNoSignalAtOnce(void)
{
    SelectDone(SPDIF_8);
    MockDrvAk4118_SetFsCode(14u);
    Status(ST_LOCK);
    Run(31u);
    TEST_ASSERT_EQUAL_UINT8(14u, SvcDac_GetSpdifFsCode());
    Status(0u);
    Run(1u);
    TEST_ASSERT_EQUAL_UINT8(SVCDAC_FS_INVALID, SvcDac_GetSpdifFsCode());
}

void test_SvcDac_FsReadFailureCountsAsInvalid(void)
{
    SelectDone(SPDIF_8);
    MockDrvAk4118_SetFsCode(0u);                          /* 44,1 kHz, men læsningen fejler */
    MockDrvAk4118_SetReturnValue(DRVAK4118_ERR_I2C_TRANSIENT);
    Status(ST_LOCK);
    Run(31u);
    TEST_ASSERT_EQUAL_UINT8(SVCDAC_FS_INVALID, SvcDac_GetSpdifFsCode());
}

void test_SvcDac_FsNotPolledOnUsbOrAfterCancel(void)
{
    Status(ST_PLUGGED | ST_LOCK);
    SelectDone(USB);
    Run(2000u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDacLog_CountOf(MOCKDAC_CHIP_AK4118, MOCKDAC_AK_GETFS));

    SelectDone(SPDIF_8);
    SvcDac_CancelSelect();
    MockDacLog_Reset();
    Run(2000u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDacLog_GetCount());
}

/* ---------------------------------------------------------------- review af PR #43 */

void test_SvcDac_UsbAfterInterruptedSpdifWritesBckNormal(void)
{
    (void)SvcDac_SelectInput(SPDIF_8);
    Run(176u);                                            /* BCK-invert er sat (WAIT_BCK) */
    TEST_ASSERT_EQUAL_UINT8(1u, Ev((uint32_t)MockDacLog_LastIndexOf(MOCKDAC_CHIP_ES9039,
                                                                    DRV_ES9039_REG_SERIAL_MAST)).value);
    MockDacLog_Reset();
    Status(ST_PLUGGED);
    SelectDone(USB);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDacLog_CountOf(MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_SERIAL_MAST));
    AssertEv((uint32_t)MockDacLog_LastIndexOf(MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_SERIAL_MAST),
             MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_SERIAL_MAST, 0u);
}

void test_SvcDac_PcmFilterSetWhileGateClosedIsAppliedWhenGateOpens(void)
{
    SelectDone(SPDIF_8);
    SvcDac_UpdateFromRaw(0u, DRVDACEXP_ERR_I2C_PERMANENT);
    TEST_ASSERT_EQUAL(SVCDAC_ERR_NOT_RESPONDING, SvcDac_SetPcmFilter(2u));
    TEST_ASSERT_EQUAL_UINT8(2u, SvcDac_GetPcmFilter());
    MockDacLog_Reset();
    Status(0u);
    Run(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDacLog_CountOf(MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_FILTER));
    TEST_ASSERT_EQUAL_UINT8(2u, MockDrvEs9039_GetLastPcmFilter());
}

void test_SvcDac_PcmFilterWriteFailureIsReappliedOnNextTick(void)
{
    SelectDone(SPDIF_8);
    MockDrvEs9039_SetRegReturn(DRV_ES9039_REG_FILTER, DRVES9039_ERR_I2C_TRANSIENT);
    TEST_ASSERT_EQUAL(SVCDAC_ERR_DRIVER, SvcDac_SetPcmFilter(3u));
    MockDrvEs9039_SetRegReturn(DRV_ES9039_REG_FILTER, DRVES9039_OK);
    MockDacLog_Reset();
    Run(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDacLog_CountOf(MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_FILTER));
    TEST_ASSERT_EQUAL_UINT8(3u, MockDrvEs9039_GetLastPcmFilter());
}

void test_SvcDac_DsdLpSetWhileGateClosedIsAppliedWhenGateOpens(void)
{
    Status(ST_PLUGGED | ST_DSD);
    SelectDone(USB);
    TEST_ASSERT_FALSE(MockDrvDacexp_GetDsdLp());
    SvcDac_UpdateFromRaw(0u, DRVDACEXP_ERR_I2C_PERMANENT);
    TEST_ASSERT_EQUAL(SVCDAC_ERR_NOT_RESPONDING, SvcDac_SetDsdLpFilter(true));
    Status(ST_PLUGGED | ST_DSD);
    Run(1u);
    TEST_ASSERT_TRUE(MockDrvDacexp_GetDsdLp());
}

void test_SvcDac_DsdLpWriteFailureIsReappliedOnNextTick(void)
{
    Status(ST_PLUGGED | ST_DSD);
    SelectDone(USB);
    MockDrvDacexp_SetReturnValue(DRVDACEXP_ERR_I2C_TRANSIENT);
    TEST_ASSERT_EQUAL(SVCDAC_ERR_DRIVER, SvcDac_SetDsdLpFilter(true));
    MockDrvDacexp_SetReturnValue(DRVDACEXP_OK);
    MockDacLog_Reset();
    Run(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDacLog_CountOf(MOCKDAC_CHIP_DACEXP, MOCKDAC_EXP_DSD_LP));
    TEST_ASSERT_TRUE(MockDrvDacexp_GetDsdLp());
}

void test_SvcDac_FailedInitEscalatesAsE31UntilNextInit(void)
{
    const uint32_t before = SvcDac_GetEscalationCount();
    MockDrvEs9039_SetRegReturn(MOCKDAC_REG_INIT, DRVES9039_ERR_I2C_PERMANENT);
    TEST_ASSERT_EQUAL(SVCDAC_ERR_DRIVER, SvcDac_Init(4u, false, NULL));
    TEST_ASSERT_TRUE(SvcDac_IsSelectEscalated());
    TEST_ASSERT_EQUAL_UINT32(before + 1u, SvcDac_GetEscalationCount());

    SvcDac_CancelSelect();                                /* skift til analogt rydder den ikke */
    TEST_ASSERT_EQUAL(SVCDAC_ERR_NOT_INSTALLED, SvcDac_SelectInput(USB));
    TEST_ASSERT_TRUE(SvcDac_IsSelectEscalated());

    MockDrvEs9039_Reset();
    TEST_ASSERT_EQUAL(SVCDAC_OK, SvcDac_Init(4u, false, NULL));
    TEST_ASSERT_FALSE(SvcDac_IsSelectEscalated());
}

void test_SvcDac_FinishFailureKeepsOldCurrentInput(void)
{
    Status(ST_PLUGGED);
    SelectDone(USB);
    MockDrvEs9039_SetRegReturn(DRV_ES9039_REG_FILTER, DRVES9039_ERR_I2C_TRANSIENT);
    (void)SvcDac_SelectInput(SPDIF_8);
    Run(250u);
    TEST_ASSERT_TRUE(SvcDac_IsSelectPending());
    TEST_ASSERT_EQUAL_UINT8(USB, SvcDac_GetCurrentInput());
}

void test_SvcDac_GateClosingMidSequenceRestartsFromMute(void)
{
    (void)SvcDac_SelectInput(SPDIF_8);
    Run(100u);
    SvcDac_UpdateFromRaw(0u, DRVDACEXP_ERR_I2C_PERMANENT);
    Run(1000u);
    MockDacLog_Reset();
    Status(0u);
    Run(1u);
    AssertEv(0u, MOCKDAC_CHIP_ES9039, DRV_ES9039_REG_DAC_MUTE, 1u);
    Run(250u);
    TEST_ASSERT_FALSE(SvcDac_IsSelectPending());
    TEST_ASSERT_EQUAL_UINT8(SPDIF_8, SvcDac_GetCurrentInput());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_SvcDac_InitRunsSequenceInOrderWithSettles);
    RUN_TEST(test_SvcDac_InitInvalidFilterGivesFilter4);
    RUN_TEST(test_SvcDac_InitFailureLeavesModuleNotInstalled);
    RUN_TEST(test_SvcDac_InitClearsEscalationButKeepsCount);
    RUN_TEST(test_SvcDac_SelectRejectsNonDigitalInputs);
    RUN_TEST(test_SvcDac_SelectUsbMutesAndWaits175MsBeforeReconfigure);
    RUN_TEST(test_SvcDac_SelectSpdifRunsLegacySequenceWithWaitsAsStates);
    RUN_TEST(test_SvcDac_SelectSpdifTopMapsSelectorAndRx);
    RUN_TEST(test_SvcDac_SelectLeavesChannelMuted);
    RUN_TEST(test_SvcDac_SelectWhilePendingLatestWins);
    RUN_TEST(test_SvcDac_SetChannelMuteWritesReg86);
    RUN_TEST(test_SvcDac_UpdateFromRawUnpacksAllBits);
    RUN_TEST(test_SvcDac_UsbReceiverFollowsPluggedWithoutTouchingMute);
    RUN_TEST(test_SvcDac_UsbDsdAppliesLowPassAndPcmReappliesFilter);
    RUN_TEST(test_SvcDac_StatusWritesOnlyOnRelevantChange);
    RUN_TEST(test_SvcDac_SpdifStatusChangeWritesNothingButFilterOnce);
    RUN_TEST(test_SvcDac_CancelSelectStopsSequenceAndStatusWrites);
    RUN_TEST(test_SvcDac_SetPcmFilterInvalidGives4);
    RUN_TEST(test_SvcDac_DsdLpWrittenOnlyOnUsbWithDsd);
    RUN_TEST(test_SvcDac_GateClosesAfterThreeTransientReadFailures);
    RUN_TEST(test_SvcDac_GateClosesAtOnceOnNack);
    RUN_TEST(test_SvcDac_SelectWhileGateClosedWaitsForGateWithoutUsingBudget);
    RUN_TEST(test_SvcDac_FailedSelectGoesPendingAndRetriesAfter500Ms);
    RUN_TEST(test_SvcDac_FailureMidSequenceRetriesWholeDacPart);
    RUN_TEST(test_SvcDac_ExhaustedBudgetEscalatesAndStopsRetrying);
    RUN_TEST(test_SvcDac_ParamErrorEscalatesAtOnce);
    RUN_TEST(test_SvcDac_NewSelectAfterEscalationHasFullBudget);
    RUN_TEST(test_SvcDac_CancelClearsEscalation);
    RUN_TEST(test_SvcDac_StatusWriteFailureRetriesWholeDacPartWithInheritedBudget);
    RUN_TEST(test_SvcDac_FsLockEdgeReinitsDirAndReadsAfter30Ms);
    RUN_TEST(test_SvcDac_FsInvalidReadsRetryEvery20MsUpToTen);
    RUN_TEST(test_SvcDac_FsReinitsDirAfterThreeRoundsAtMostThreeTimesPerLock);
    RUN_TEST(test_SvcDac_FsMonitorsEvery200MsAndBlanksAfterThreeBad);
    RUN_TEST(test_SvcDac_FsLockLostGivesNoSignalAtOnce);
    RUN_TEST(test_SvcDac_FsReadFailureCountsAsInvalid);
    RUN_TEST(test_SvcDac_FsNotPolledOnUsbOrAfterCancel);
    RUN_TEST(test_SvcDac_UsbAfterInterruptedSpdifWritesBckNormal);
    RUN_TEST(test_SvcDac_PcmFilterSetWhileGateClosedIsAppliedWhenGateOpens);
    RUN_TEST(test_SvcDac_PcmFilterWriteFailureIsReappliedOnNextTick);
    RUN_TEST(test_SvcDac_DsdLpSetWhileGateClosedIsAppliedWhenGateOpens);
    RUN_TEST(test_SvcDac_DsdLpWriteFailureIsReappliedOnNextTick);
    RUN_TEST(test_SvcDac_FailedInitEscalatesAsE31UntilNextInit);
    RUN_TEST(test_SvcDac_FinishFailureKeepsOldCurrentInput);
    RUN_TEST(test_SvcDac_GateClosingMidSequenceRestartsFromMute);
    return UNITY_END();
}
