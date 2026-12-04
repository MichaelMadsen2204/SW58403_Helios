/*
 * test_svc_volume.c — TST-02 og FR-301 (svc_volume, #9).
 *
 * Dækker relæ-indekset pr. kanal (grænserne 0 og 84, balance i 13 trin, level match, digital
 * gain, AV-indekset 66), start- og maxniveau, trin og grænser for niveauet, make-before-break
 * (fasernes rækkefølge, relæmønstre og TIM-09 som tidsstempler), latest wins (NFR-004) og
 * fejlvejen med failsafe (NFR-005) og budgettet pr. expander med failsafe-genforsøg (FR-830,
 * #14). Køres på host mod mock_drv_volctl og mock_drv_time.
 * Repeat (FR-304) testes i test_app_volrepeat.c.
 */
#include "unity.h"
#include "svc/svc_volume.h"
#include "cfg/cfg_volume.h"
#include "cfg/cfg_health.h"
#include "mock_drv_volctl.h"
#include "mock_drv_time.h"

/* ---------------------------------------------------------------- hjælpere */

static const SvcVolume_Context_t k_Analog1  = { 1u, false, 0u, false };
static const SvcVolume_Context_t k_DigiGain = { 7u, false, 0u, true };
static const SvcVolume_Context_t k_DigiNone = { 8u, false, 0u, false };
static const SvcVolume_Context_t k_Av3      = { 3u, true, 5u, false };

/* Kør tilstandsmaskinen til den er færdig, 1 ms ad gangen (bundet). */
static void RunUntilIdle(void)
{
    SvcVolume_Tick();
    for (uint32_t i = 0u; (i < 1000u) && SvcVolume_IsBusy(); i++)
    {
        MockDrvTime_AdvanceMs(1u);
        SvcVolume_Tick();
    }
    TEST_ASSERT_FALSE(SvcVolume_IsBusy());
}

static void TableBytes(uint8_t idx, uint8_t out[3])
{
    out[0] = k_CfgVolume_RelayByte1[idx];
    out[1] = k_CfgVolume_RelayByte2[idx];
    out[2] = k_CfgVolume_RelayByte3[idx];
}

/* Forventede bytes i fase 1–3 (legacy `Level_Control.c:128-164`). */
static void PhaseBytes(uint8_t phase, const uint8_t o[3], const uint8_t n[3], uint8_t out[3])
{
    if (phase == 1u)
    {
        out[0] = (uint8_t)((n[0] & 0xFCu) | o[0]);
        out[1] = (uint8_t)(n[1] | o[1]);
        out[2] = (uint8_t)(n[2] | o[2]);
    }
    else if (phase == 2u)
    {
        out[0] = (uint8_t)(n[0] | o[0]);
        out[1] = (uint8_t)(n[1] | o[1]);
        out[2] = (uint8_t)(n[2] | o[2]);
    }
    else
    {
        out[0] = n[0];
        out[1] = n[1];
        out[2] = n[2];
    }
}

static void AssertWrite(uint32_t i, DrvVolctl_Channel_t ch, const uint8_t b[3])
{
    MockDrvVolctl_Write_t w = MockDrvVolctl_GetWrite(i);
    TEST_ASSERT_EQUAL_INT_MESSAGE(ch, w.ch, "kanal");
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(b[0], w.b[0], "byte 1");
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(b[1], w.b[1], "byte 2");
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(b[2], w.b[2], "byte 3");
}

/* Påstå en hel MBB-sekvens fra skrivning `first`: L1 R1 L2 R2 L3 R3 (FR-301). */
static void AssertMbb(uint32_t first, const uint8_t oL[3], const uint8_t oR[3],
                      const uint8_t nL[3], const uint8_t nR[3])
{
    uint8_t exp[3];
    for (uint8_t phase = 1u; phase <= 3u; phase++)
    {
        uint32_t i = first + (uint32_t)(phase - 1u) * 2u;
        PhaseBytes(phase, oL, nL, exp);
        AssertWrite(i, DRVVOLCTL_CH_LEFT, exp);
        PhaseBytes(phase, oR, nR, exp);
        AssertWrite(i + 1u, DRVVOLCTL_CH_RIGHT, exp);
    }
}

static void AssertMbbIndex(uint32_t first, uint8_t oL, uint8_t oR, uint8_t nL, uint8_t nR)
{
    uint8_t a[3], b[3], c[3], d[3];
    TableBytes(oL, a);
    TableBytes(oR, b);
    TableBytes(nL, c);
    TableBytes(nR, d);
    AssertMbb(first, a, b, c, d);
}

/* Bring modulet til et bekræftet niveau på analogt input 1 og nulstil mock-loggen. */
static void SettleAtLevel(uint8_t level)
{
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(level));
    RunUntilIdle();
    MockDrvVolctl_Reset();
}

void setUp(void)
{
    MockDrvTime_Reset();
    MockDrvVolctl_Reset();
    SvcVolume_Init();
    SvcVolume_SetContext(&k_Analog1);
}

void tearDown(void) {}

/* ======================================================= indeks: analogt (FR-302) */

void test_SvcVolume_AnalogIndexIsLevelPlusLevelMatch(void)
{
    SvcVolume_Context_t ctx = { 2u, false, 5u, false };
    TEST_ASSERT_EQUAL_UINT8(35u, SvcVolume_CalcIndex(30u, CFG_VOLUME_BALANCE_CENTER, &ctx, SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL_UINT8(35u, SvcVolume_CalcIndex(30u, CFG_VOLUME_BALANCE_CENTER, &ctx, SVCVOLUME_CH_RIGHT));
}

void test_SvcVolume_LevelMatchAppliesToAllAnalogInputs1To6(void)
{
    for (uint8_t inp = 1u; inp <= 6u; inp++)
    {
        SvcVolume_Context_t ctx = { inp, false, 8u, false };
        TEST_ASSERT_EQUAL_UINT8(18u, SvcVolume_CalcIndex(10u, CFG_VOLUME_BALANCE_CENTER, &ctx, SVCVOLUME_CH_LEFT));
    }
}

void test_SvcVolume_LevelMatchAboveEightIsClamped(void)
{
    SvcVolume_Context_t ctx = { 1u, false, 20u, false };
    TEST_ASSERT_EQUAL_UINT8(18u, SvcVolume_CalcIndex(10u, CFG_VOLUME_BALANCE_CENTER, &ctx, SVCVOLUME_CH_LEFT));
}

/* ======================================================= indeks: grænserne 0 og 84 */

void test_SvcVolume_Level0GivesIndex0(void)
{
    TEST_ASSERT_EQUAL_UINT8(0u, SvcVolume_CalcIndex(0u, CFG_VOLUME_BALANCE_CENTER, &k_Analog1, SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL_UINT8(0u, SvcVolume_CalcIndex(0u, CFG_VOLUME_BALANCE_CENTER, &k_Analog1, SVCVOLUME_CH_RIGHT));
}

void test_SvcVolume_Level84GivesIndex84(void)
{
    TEST_ASSERT_EQUAL_UINT8(84u, SvcVolume_CalcIndex(84u, CFG_VOLUME_BALANCE_CENTER, &k_Analog1, SVCVOLUME_CH_LEFT));
}

void test_SvcVolume_AnalogIndexCapsAt84(void)
{
    SvcVolume_Context_t ctx = { 1u, false, 8u, false };
    TEST_ASSERT_EQUAL_UINT8(84u, SvcVolume_CalcIndex(80u, 0u, &ctx, SVCVOLUME_CH_LEFT));     /* 80+6+8 */
}

void test_SvcVolume_DigitalWithGainCapsAt84(void)
{
    TEST_ASSERT_EQUAL_UINT8(84u, SvcVolume_CalcIndex(84u, CFG_VOLUME_BALANCE_CENTER, &k_DigiGain, SVCVOLUME_CH_LEFT));
}

void test_SvcVolume_DigitalWithoutGainCapsAt84(void)
{
    /* §9.10: legacy havde intet loft her (op til 90, læsning uden for tabellen). */
    TEST_ASSERT_EQUAL_UINT8(84u, SvcVolume_CalcIndex(84u, 12u, &k_DigiNone, SVCVOLUME_CH_RIGHT));
    TEST_ASSERT_EQUAL_UINT8(84u, SvcVolume_CalcIndex(255u, 0u, &k_DigiNone, SVCVOLUME_CH_LEFT));
}

/* ======================================================= indeks: digitalt (FR-302) */

void test_SvcVolume_DigitalWithGainAddsSix(void)
{
    TEST_ASSERT_EQUAL_UINT8(36u, SvcVolume_CalcIndex(30u, CFG_VOLUME_BALANCE_CENTER, &k_DigiGain, SVCVOLUME_CH_LEFT));
}

void test_SvcVolume_DigitalWithoutGainIsLevel(void)
{
    TEST_ASSERT_EQUAL_UINT8(30u, SvcVolume_CalcIndex(30u, CFG_VOLUME_BALANCE_CENTER, &k_DigiNone, SVCVOLUME_CH_LEFT));
}

void test_SvcVolume_DigitalIgnoresLevelMatch(void)
{
    SvcVolume_Context_t ctx = { 9u, false, 8u, false };
    TEST_ASSERT_EQUAL_UINT8(30u, SvcVolume_CalcIndex(30u, CFG_VOLUME_BALANCE_CENTER, &ctx, SVCVOLUME_CH_LEFT));
    ctx.digiGain = true;
    TEST_ASSERT_EQUAL_UINT8(36u, SvcVolume_CalcIndex(30u, CFG_VOLUME_BALANCE_CENTER, &ctx, SVCVOLUME_CH_LEFT));
}

void test_SvcVolume_GainIsIgnoredOnAnalogInput(void)
{
    SvcVolume_Context_t ctx = { 6u, false, 0u, true };
    TEST_ASSERT_EQUAL_UINT8(30u, SvcVolume_CalcIndex(30u, CFG_VOLUME_BALANCE_CENTER, &ctx, SVCVOLUME_CH_LEFT));
}

/* ======================================================= indeks: balance (FR-320) */

void test_SvcVolume_BalanceAllThirteenStepsPerChannel(void)
{
    /* Legacy `leftBal`/`rightBal` (`ui_globals.c:131-132`): den ene kanal hæves, den anden ikke. */
    static const uint8_t expL[13] = { 6, 5, 4, 3, 2, 1, 0, 0, 0, 0, 0, 0, 0 };
    static const uint8_t expR[13] = { 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6 };
    for (uint8_t bal = 0u; bal < 13u; bal++)
    {
        TEST_ASSERT_EQUAL_UINT8(20u + expL[bal], SvcVolume_CalcIndex(20u, bal, &k_Analog1, SVCVOLUME_CH_LEFT));
        TEST_ASSERT_EQUAL_UINT8(20u + expR[bal], SvcVolume_CalcIndex(20u, bal, &k_Analog1, SVCVOLUME_CH_RIGHT));
        TEST_ASSERT_EQUAL_UINT8(26u + expL[bal], SvcVolume_CalcIndex(20u, bal, &k_DigiGain, SVCVOLUME_CH_LEFT));
        TEST_ASSERT_EQUAL_UINT8(20u + expR[bal], SvcVolume_CalcIndex(20u, bal, &k_DigiNone, SVCVOLUME_CH_RIGHT));
    }
}

void test_SvcVolume_BalanceAboveTwelveIsClamped(void)
{
    TEST_ASSERT_EQUAL_UINT8(26u, SvcVolume_CalcIndex(20u, 200u, &k_Analog1, SVCVOLUME_CH_RIGHT));
    SvcVolume_SetBalance(13u);
    TEST_ASSERT_EQUAL_UINT8(12u, SvcVolume_GetBalance());
}

void test_SvcVolume_BalanceDefaultsToCenter(void)
{
    TEST_ASSERT_EQUAL_UINT8(CFG_VOLUME_BALANCE_CENTER, SvcVolume_GetBalance());
}

/* ======================================================= indeks: AV (FR-355) */

void test_SvcVolume_AvGivesFixedIndex66OnBothChannels(void)
{
    TEST_ASSERT_EQUAL_UINT8(66u, SvcVolume_CalcIndex(10u, CFG_VOLUME_BALANCE_CENTER, &k_Av3, SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL_UINT8(66u, SvcVolume_CalcIndex(10u, CFG_VOLUME_BALANCE_CENTER, &k_Av3, SVCVOLUME_CH_RIGHT));
}

void test_SvcVolume_AvIgnoresLevelBalanceLevelMatchAndGain(void)
{
    SvcVolume_Context_t ctx = { 4u, true, 8u, true };
    TEST_ASSERT_EQUAL_UINT8(66u, SvcVolume_CalcIndex(0u, 0u, &ctx, SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL_UINT8(66u, SvcVolume_CalcIndex(84u, 12u, &ctx, SVCVOLUME_CH_RIGHT));
}

void test_SvcVolume_AvRestoreWrites66(void)
{
    SettleAtLevel(20u);
    SvcVolume_SetContext(&k_Av3);
    SvcVolume_RequestRestore();
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT8(66u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL_UINT8(66u, SvcVolume_GetIndex(SVCVOLUME_CH_RIGHT));
    AssertMbbIndex(0u, 20u, 20u, 66u, 66u);
}

/* ======================================================= start- og maxniveau (FR-303) */

void test_SvcVolume_LimitDefaultsAreStart0Max84(void)
{
    TEST_ASSERT_EQUAL_UINT8(0u, SvcVolume_GetStartLevel());
    TEST_ASSERT_EQUAL_UINT8(84u, SvcVolume_GetMaxLevel());
}

void test_SvcVolume_StartLevelClampsTo66(void)
{
    SvcVolume_SetStartLevel(70u);
    TEST_ASSERT_EQUAL_UINT8(66u, SvcVolume_GetStartLevel());
    TEST_ASSERT_EQUAL_UINT8(84u, SvcVolume_GetMaxLevel());
}

void test_SvcVolume_MaxLevelClampsTo20And84(void)
{
    SvcVolume_SetMaxLevel(10u);
    TEST_ASSERT_EQUAL_UINT8(20u, SvcVolume_GetMaxLevel());
    SvcVolume_SetMaxLevel(90u);
    TEST_ASSERT_EQUAL_UINT8(84u, SvcVolume_GetMaxLevel());
}

void test_SvcVolume_MaxFollowsStartUp(void)
{
    SvcVolume_SetMaxLevel(30u);
    SvcVolume_SetStartLevel(40u);
    TEST_ASSERT_EQUAL_UINT8(40u, SvcVolume_GetStartLevel());
    TEST_ASSERT_EQUAL_UINT8(40u, SvcVolume_GetMaxLevel());
}

void test_SvcVolume_StartFollowsMaxDown(void)
{
    SvcVolume_SetStartLevel(50u);
    SvcVolume_SetMaxLevel(30u);
    TEST_ASSERT_EQUAL_UINT8(30u, SvcVolume_GetMaxLevel());
    TEST_ASSERT_EQUAL_UINT8(30u, SvcVolume_GetStartLevel());
}

void test_SvcVolume_LoadLimitsClampsIntoBounds(void)
{
    SvcVolume_LoadLimits(200u, 5u);
    TEST_ASSERT_EQUAL_UINT8(66u, SvcVolume_GetStartLevel());
    TEST_ASSERT_EQUAL_UINT8(66u, SvcVolume_GetMaxLevel());

    SvcVolume_LoadLimits(10u, 5u);
    TEST_ASSERT_EQUAL_UINT8(10u, SvcVolume_GetStartLevel());
    TEST_ASSERT_EQUAL_UINT8(20u, SvcVolume_GetMaxLevel());

    SvcVolume_LoadLimits(12u, 60u);
    TEST_ASSERT_EQUAL_UINT8(12u, SvcVolume_GetStartLevel());
    TEST_ASSERT_EQUAL_UINT8(60u, SvcVolume_GetMaxLevel());
}

void test_SvcVolume_RequestStartLevelWritesStartLevel(void)
{
    SvcVolume_SetStartLevel(25u);
    SvcVolume_RequestStartLevel();
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT8(25u, SvcVolume_GetLevel());
    TEST_ASSERT_EQUAL_UINT8(25u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL_UINT8(25u, SvcVolume_GetIndex(SVCVOLUME_CH_RIGHT));
}

/* ======================================================= niveau, trin og AV (FR-304, FR-305, FR-355) */

void test_SvcVolume_RequestLevelAboveMaxIsRejected(void)
{
    SvcVolume_SetMaxLevel(50u);
    TEST_ASSERT_FALSE(SvcVolume_RequestLevel(51u));
    TEST_ASSERT_FALSE(SvcVolume_IsBusy());
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(50u));
    TEST_ASSERT_EQUAL_UINT8(50u, SvcVolume_GetLevel());
}

void test_SvcVolume_StepUpStopsAtMax(void)
{
    SvcVolume_SetMaxLevel(20u);
    SettleAtLevel(19u);
    TEST_ASSERT_TRUE(SvcVolume_RequestStep(true));
    TEST_ASSERT_FALSE(SvcVolume_RequestStep(true));
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT8(20u, SvcVolume_GetLevel());
    TEST_ASSERT_EQUAL_UINT8(20u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
}

void test_SvcVolume_StepDownStopsAt0(void)
{
    SettleAtLevel(1u);
    TEST_ASSERT_TRUE(SvcVolume_RequestStep(false));
    TEST_ASSERT_FALSE(SvcVolume_RequestStep(false));
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT8(0u, SvcVolume_GetLevel());
    TEST_ASSERT_EQUAL_UINT8(0u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
}

void test_SvcVolume_StepsAccumulateFromRequestedLevel(void)
{
    TEST_ASSERT_TRUE(SvcVolume_RequestStep(true));
    SvcVolume_Tick();                                  /* første sekvens kører */
    TEST_ASSERT_TRUE(SvcVolume_RequestStep(true));
    TEST_ASSERT_TRUE(SvcVolume_RequestStep(true));
    TEST_ASSERT_EQUAL_UINT8(3u, SvcVolume_GetLevel());
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT8(3u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
}

void test_SvcVolume_StepsAreIgnoredOnAv(void)
{
    SettleAtLevel(20u);
    SvcVolume_SetContext(&k_Av3);
    TEST_ASSERT_FALSE(SvcVolume_RequestStep(true));
    TEST_ASSERT_FALSE(SvcVolume_RequestStep(false));
    TEST_ASSERT_EQUAL_UINT8(20u, SvcVolume_GetLevel());
    TEST_ASSERT_FALSE(SvcVolume_IsBusy());
}

void test_SvcVolume_AutoMuteLevelIsLevel0OffAv(void)
{
    TEST_ASSERT_TRUE(SvcVolume_IsAutoMuteLevel());
    SvcVolume_SetContext(&k_Av3);
    TEST_ASSERT_FALSE(SvcVolume_IsAutoMuteLevel());
    SvcVolume_SetContext(&k_Analog1);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(1u));
    TEST_ASSERT_FALSE(SvcVolume_IsAutoMuteLevel());
}

/* ======================================================= make-before-break (FR-301, TIM-09) */

void test_SvcVolume_RequestOnlyFlagsUntilTick(void)
{
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(30u));
    TEST_ASSERT_TRUE(SvcVolume_IsBusy());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvVolctl_GetWriteCount());
}

void test_SvcVolume_MbbWritesSixTimesAlternatingLeftRight(void)
{
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(30u));
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT32(SVCVOLUME_MBB_WRITES, MockDrvVolctl_GetWriteCount());
    AssertMbbIndex(0u, 0u, 0u, 30u, 30u);
    TEST_ASSERT_EQUAL_UINT8(30u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL_UINT8(30u, SvcVolume_GetIndex(SVCVOLUME_CH_RIGHT));
}

void test_SvcVolume_MbbPhaseBytesLiteral0To30(void)
{
    /* Indeks 0 = {00,00,06}, indeks 30 = {01,30,00}. Fase 1 maskerer byte 1 med 0xFC. */
    static const uint8_t ph1[3] = { 0x00, 0x30, 0x06 };
    static const uint8_t ph2[3] = { 0x01, 0x30, 0x06 };
    static const uint8_t ph3[3] = { 0x01, 0x30, 0x00 };
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(30u));
    RunUntilIdle();
    AssertWrite(0u, DRVVOLCTL_CH_LEFT, ph1);
    AssertWrite(1u, DRVVOLCTL_CH_RIGHT, ph1);
    AssertWrite(2u, DRVVOLCTL_CH_LEFT, ph2);
    AssertWrite(3u, DRVVOLCTL_CH_RIGHT, ph2);
    AssertWrite(4u, DRVVOLCTL_CH_LEFT, ph3);
    AssertWrite(5u, DRVVOLCTL_CH_RIGHT, ph3);
}

void test_SvcVolume_MbbUsesPerChannelIndexWithBalance(void)
{
    SettleAtLevel(20u);
    SvcVolume_SetBalance(0u);                          /* venstre +6 */
    SvcVolume_RequestRestore();
    RunUntilIdle();
    AssertMbbIndex(0u, 20u, 20u, 26u, 20u);
    TEST_ASSERT_EQUAL_UINT8(26u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL_UINT8(20u, SvcVolume_GetIndex(SVCVOLUME_CH_RIGHT));
}

void test_SvcVolume_MbbWaitsTim09AfterEachWrite(void)
{
    MockDrvTime_SetMs(1000u);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(30u));
    SvcVolume_Tick();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvVolctl_GetWriteCount());

    for (uint32_t k = 1u; k < SVCVOLUME_MBB_WRITES; k++)
    {
        MockDrvTime_AdvanceMs(SVCVOLUME_T_MBB_WRITE_MS - 1u);
        SvcVolume_Tick();
        TEST_ASSERT_EQUAL_UINT32(k, MockDrvVolctl_GetWriteCount());   /* for tidligt */
        MockDrvTime_AdvanceMs(1u);
        SvcVolume_Tick();
        TEST_ASSERT_EQUAL_UINT32(k + 1u, MockDrvVolctl_GetWriteCount());
        TEST_ASSERT_EQUAL_UINT32(1000u + k * SVCVOLUME_T_MBB_WRITE_MS, MockDrvVolctl_GetWrite(k).atMs);
    }

    /* Også efter sjette skrivning ventes 2 ms, før sekvensen er bekræftet (2 ms × 6). */
    MockDrvTime_AdvanceMs(SVCVOLUME_T_MBB_WRITE_MS - 1u);
    SvcVolume_Tick();
    TEST_ASSERT_TRUE(SvcVolume_IsBusy());
    TEST_ASSERT_EQUAL_UINT8(0u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    MockDrvTime_AdvanceMs(1u);
    SvcVolume_Tick();
    TEST_ASSERT_FALSE(SvcVolume_IsBusy());
    TEST_ASSERT_EQUAL_UINT8(30u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL_UINT32(SVCVOLUME_MBB_WRITES, MockDrvVolctl_GetWriteCount());
}

void test_SvcVolume_MbbTimingSurvivesTimeWrap(void)
{
    MockDrvTime_SetMs(0xFFFFFFFCu);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(30u));
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT32(SVCVOLUME_MBB_WRITES, MockDrvVolctl_GetWriteCount());
    for (uint32_t k = 1u; k < SVCVOLUME_MBB_WRITES; k++)
    {
        uint32_t dt = MockDrvVolctl_GetWrite(k).atMs - MockDrvVolctl_GetWrite(k - 1u).atMs;
        TEST_ASSERT_EQUAL_UINT32(SVCVOLUME_T_MBB_WRITE_MS, dt);
    }
}

void test_SvcVolume_LevelIsConfirmedOnlyAfterSequence(void)
{
    SettleAtLevel(10u);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();
    TEST_ASSERT_EQUAL_UINT8(10u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT8(40u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    AssertMbbIndex(0u, 10u, 10u, 40u, 40u);
}

void test_SvcVolume_ZeroWritesIndex0AndKeepsLevel(void)
{
    SettleAtLevel(30u);
    SvcVolume_RequestZero();
    RunUntilIdle();
    AssertMbbIndex(0u, 30u, 30u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(0u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL_UINT8(30u, SvcVolume_GetLevel());

    MockDrvVolctl_Reset();
    SvcVolume_RequestRestore();
    RunUntilIdle();
    AssertMbbIndex(0u, 0u, 0u, 30u, 30u);
}

void test_SvcVolume_RestoreUsesNewLevelMatch(void)
{
    SettleAtLevel(30u);
    SvcVolume_Context_t ctx = { 1u, false, 4u, false };
    SvcVolume_SetContext(&ctx);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvVolctl_GetWriteCount());   /* SetContext skriver intet */
    SvcVolume_RequestRestore();
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT8(34u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL_UINT8(34u, SvcVolume_GetIndex(SVCVOLUME_CH_RIGHT));
}

/* ======================================================= latest wins (NFR-004) */

void test_SvcVolume_LatestWinsBeforeSequenceStarts(void)
{
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(10u));
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(20u));
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT32(SVCVOLUME_MBB_WRITES, MockDrvVolctl_GetWriteCount());
    AssertMbbIndex(0u, 0u, 0u, 20u, 20u);
}

void test_SvcVolume_LatestWinsReplacesPendingDuringSequence(void)
{
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(10u));
    SvcVolume_Tick();                                  /* sekvens mod 10 kører */
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(20u));
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(25u));
    RunUntilIdle();
    /* Den kørende sekvens fuldføres (relæerne står i overlap), derefter kun den seneste. */
    TEST_ASSERT_EQUAL_UINT32(2u * SVCVOLUME_MBB_WRITES, MockDrvVolctl_GetWriteCount());
    AssertMbbIndex(0u, 0u, 0u, 10u, 10u);
    AssertMbbIndex(SVCVOLUME_MBB_WRITES, 10u, 10u, 25u, 25u);
    TEST_ASSERT_EQUAL_UINT8(25u, SvcVolume_GetLevel());
    TEST_ASSERT_EQUAL_UINT8(25u, SvcVolume_GetIndex(SVCVOLUME_CH_RIGHT));
}

void test_SvcVolume_ZeroReplacesPendingLevel(void)
{
    SettleAtLevel(30u);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_RequestZero();
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT32(SVCVOLUME_MBB_WRITES, MockDrvVolctl_GetWriteCount());
    AssertMbbIndex(0u, 30u, 30u, 0u, 0u);
}

/* ======================================================= fejlvej og failsafe (NFR-005) */

void test_SvcVolume_I2cErrorSetsStatusAndRunsFailsafeToIndex0(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_FailOnNthWrite(3u, DRVVOLCTL_ERR_I2C);   /* L, fase 2 */
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();
    MockDrvTime_AdvanceMs(SVCVOLUME_T_MBB_WRITE_MS);
    SvcVolume_Tick();
    MockDrvTime_AdvanceMs(SVCVOLUME_T_MBB_WRITE_MS);
    SvcVolume_Tick();                                      /* skrivning 3 fejler */
    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvVolctl_GetWriteCount());
    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_GetStatus());
    TEST_ASSERT_EQUAL_UINT8(30u, SvcVolume_GetLevel());    /* klatrer ikke */
    TEST_ASSERT_TRUE(SvcVolume_IsBusy());                  /* failsafe venter */

    /* Failsafe venter TIM-09 efter den fejlede skrivning. */
    SvcVolume_Tick();
    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvVolctl_GetWriteCount());

    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT32(3u + SVCVOLUME_MBB_WRITES, MockDrvVolctl_GetWriteCount());

    /* Overlap-tilstanden er ukendt: failsafe bygger på supersættet gammel|ny (D333 #182). */
    uint8_t o30[3], o40[3], sup[3], zero[3];
    TableBytes(30u, o30);
    TableBytes(40u, o40);
    TableBytes(0u, zero);
    for (uint8_t i = 0u; i < 3u; i++)
    {
        sup[i] = (uint8_t)(o30[i] | o40[i]);
    }
    AssertMbb(3u, sup, sup, zero, zero);

    TEST_ASSERT_EQUAL_UINT8(0u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL_UINT8(0u, SvcVolume_GetIndex(SVCVOLUME_CH_RIGHT));
    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_GetStatus());   /* låst efter failsafe */
}

/* Inden for CFG_HEALTH_EXPANDER_RETRY_MS prøves failsafe kun én gang pr. fejl. */
void test_SvcVolume_FailsafeIsNotRepeatedWithinRetryMs(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_SetReturnValue(DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    RunUntilIdle();
    for (uint32_t i = 0u; i < 50u; i++)
    {
        MockDrvTime_AdvanceMs(1u);
        SvcVolume_Tick();
    }
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvVolctl_GetWriteCount());   /* forsøget + failsafe */
    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_GetStatus());
    TEST_ASSERT_EQUAL_UINT8(30u, SvcVolume_GetLevel());
}

/* SETTLE: failsafe-skrivningen venter TIM-09 efter den fejlede skrivning, hverken kortere
   eller længere (review af #9: −1/præcis). */
void test_SvcVolume_FailsafeWaitsExactlyTim09AfterFault(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_FailOnNthWrite(1u, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();                                      /* fejler */
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvVolctl_GetWriteCount());

    MockDrvTime_AdvanceMs(SVCVOLUME_T_MBB_WRITE_MS - 1u);
    SvcVolume_Tick();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvVolctl_GetWriteCount());   /* −1: venter stadig */

    MockDrvTime_AdvanceMs(1u);
    SvcVolume_Tick();
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvVolctl_GetWriteCount());   /* præcis: failsafe skriver */
}

void test_SvcVolume_FaultDropsPendingRequest(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_FailOnNthWrite(2u, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(50u));         /* venter */
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT32(2u + SVCVOLUME_MBB_WRITES, MockDrvVolctl_GetWriteCount());
    TEST_ASSERT_EQUAL_UINT8(0u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL_UINT8(30u, SvcVolume_GetLevel());
}

void test_SvcVolume_RequestAfterFaultRunsAfterFailsafe(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_FailOnNthWrite(1u, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();                                      /* fejler */
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(20u));         /* ny anmodning efter fejlen */
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT32(1u + 2u * SVCVOLUME_MBB_WRITES, MockDrvVolctl_GetWriteCount());
    AssertMbbIndex(1u + SVCVOLUME_MBB_WRITES, 0u, 0u, 20u, 20u);   /* failsafe først, så 20 */
    TEST_ASSERT_EQUAL_UINT8(20u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL(SVCVOLUME_OK, SvcVolume_GetStatus());
}

void test_SvcVolume_SuccessfulSequenceClearsFault(void)
{
    MockDrvVolctl_SetReturnValue(DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    RunUntilIdle();
    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_GetStatus());

    MockDrvVolctl_SetReturnValue(DRVVOLCTL_OK);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(10u));
    RunUntilIdle();
    TEST_ASSERT_EQUAL(SVCVOLUME_OK, SvcVolume_GetStatus());
    TEST_ASSERT_EQUAL_UINT8(10u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
}

void test_SvcVolume_StepDuringFaultDoesNotClimb(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_SetReturnValue(DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestStep(true));
    RunUntilIdle();
    TEST_ASSERT_TRUE(SvcVolume_RequestStep(true));
    RunUntilIdle();
    TEST_ASSERT_EQUAL_UINT8(30u, SvcVolume_GetLevel());
}

void test_SvcVolume_InitClearsFault(void)
{
    MockDrvVolctl_SetReturnValue(DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    RunUntilIdle();
    SvcVolume_Init();
    TEST_ASSERT_EQUAL(SVCVOLUME_OK, SvcVolume_GetStatus());
    TEST_ASSERT_FALSE(SvcVolume_IsBusy());
}

/* NFR-005: Muten efter en fejl (ZERO, §9.11) lykkes og rydder tilstanden, men hændelsen
   skal stadig kunne læses opad (beslutning 2026-12-01 på #9). */
void test_SvcVolume_FaultEventSurvivesSuccessfulZero(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_FailOnNthWrite(1u, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();                                      /* fejler */
    SvcVolume_RequestZero();                               /* mute efter fejlen */
    RunUntilIdle();
    TEST_ASSERT_EQUAL(SVCVOLUME_OK, SvcVolume_GetStatus());   /* tilstanden er ryddet */
    TEST_ASSERT_TRUE(SvcVolume_TakeFault());               /* hændelsen er ikke */
    TEST_ASSERT_FALSE(SvcVolume_TakeFault());              /* læs og ryd */
}

void test_SvcVolume_NoFaultEventWithoutFault(void)
{
    SettleAtLevel(30u);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    RunUntilIdle();
    TEST_ASSERT_FALSE(SvcVolume_TakeFault());
}

void test_SvcVolume_InitClearsFaultEvent(void)
{
    MockDrvVolctl_SetReturnValue(DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    RunUntilIdle();
    SvcVolume_Init();
    TEST_ASSERT_FALSE(SvcVolume_TakeFault());
}

/* ============================================ budget pr. expander (FR-830, #14, D333 #235) */

/* Kør tilstandsmaskinen ms millisekunder frem, 1 ms ad gangen. */
static void TickFor(uint32_t ms)
{
    for (uint32_t i = 0u; i < ms; i++)
    {
        MockDrvTime_AdvanceMs(1u);
        SvcVolume_Tick();
    }
}

/* Fejler failsafe, prøves den igen hvert CFG_HEALTH_EXPANDER_RETRY_MS (ikke kun én gang). */
void test_SvcVolume_FailedFailsafeIsRetriedEveryRetryMs(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_SetReturnValue(DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();                                      /* t0: fejler */
    TickFor(CFG_HEALTH_EXPANDER_RETRY_MS - 1u);
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvVolctl_GetWriteCount());   /* forsøget + failsafe */
    TickFor(1u);
    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvVolctl_GetWriteCount());   /* genforsøg ved t0 + 500 */
    MockDrvVolctl_Write_t w = MockDrvVolctl_GetWrite(2u);
    TEST_ASSERT_EQUAL_INT(DRVVOLCTL_CH_LEFT, w.ch);        /* failsafe-sekvensens første skrivning */
}

/* U16 fejler hver gang: død præcis ved CFG_HEALTH_EXPANDER_BUDGET_MS efter første fejl. */
void test_SvcVolume_LeftExpanderDeadExactlyAtBudget(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_SetChannelReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();                                      /* t0: forsøg 1 */
    TickFor(CFG_HEALTH_EXPANDER_BUDGET_MS - 1u);
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
    TickFor(1u);                                           /* forsøg nr. ATTEMPTS */
    TEST_ASSERT_TRUE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_RIGHT));
}

/* U20 fejler: fejlen henføres til højre kanal, og ikke før budgettet. */
void test_SvcVolume_RightFailureIsAttributedToRight(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_SetChannelReturnValue(DRVVOLCTL_CH_RIGHT, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();                                      /* L lykkes */
    MockDrvTime_AdvanceMs(SVCVOLUME_T_MBB_WRITE_MS);
    SvcVolume_Tick();                                      /* t0: R fejler */
    TickFor(CFG_HEALTH_EXPANDER_BUDGET_MS - 1u);
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_RIGHT));
    TickFor(CFG_HEALTH_EXPANDER_ATTEMPTS * 2u * SVCVOLUME_T_MBB_WRITE_MS);   /* L's skrivninger først */
    TEST_ASSERT_TRUE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_RIGHT));
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
}

/* En OK-skrivning til kanalen nulstiller budgettet: en ny fejl skal bruge hele budgettet igen. */
void test_SvcVolume_SuccessfulWriteResetsBudget(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_SetChannelReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();                                      /* forsøg 1 */
    TickFor(4u * CFG_HEALTH_EXPANDER_RETRY_MS);            /* forsøg 5 */

    MockDrvVolctl_SetChannelReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_OK);
    TickFor(CFG_HEALTH_EXPANDER_RETRY_MS + 20u);           /* genforsøget lykkes */
    const uint32_t afterOk = MockDrvVolctl_GetWriteCount();
    TickFor(2u * CFG_HEALTH_EXPANDER_RETRY_MS);
    TEST_ASSERT_EQUAL_UINT32(afterOk, MockDrvVolctl_GetWriteCount());   /* ingen flere genforsøg */

    MockDrvVolctl_SetChannelReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(20u));
    SvcVolume_Tick();                                      /* t1: ny fejl, forsøg 1 igen */
    TickFor(CFG_HEALTH_EXPANDER_BUDGET_MS - 1u);
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
    TickFor(1u);
    TEST_ASSERT_TRUE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
}

/* Hurtige brugertrin på en død U16 brænder ikke budgettet af før tid: en fejl tæller højst
   én gang pr. CFG_HEALTH_EXPANDER_RETRY_MS, så E23/E24 når at latche før E21 (app_health). */
void test_SvcVolume_UserStepsCountAtMostOncePerRetryMs(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_SetChannelReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();                                      /* t0: forsøg 1 */
    uint32_t elapsed = 0u;
    for (uint32_t i = 0u; i < 3u * CFG_HEALTH_EXPANDER_ATTEMPTS; i++)
    {
        (void)SvcVolume_RequestStep(true);
        TickFor(10u);
        elapsed += 10u;
    }
    TEST_ASSERT_LESS_THAN_UINT32(CFG_HEALTH_EXPANDER_BUDGET_MS, elapsed);
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
    TickFor(CFG_HEALTH_EXPANDER_BUDGET_MS - elapsed - 1u);
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));   /* loftet holder til −1 */
    TickFor(1u);
    TEST_ASSERT_TRUE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
}

/* U16 ACK'er første skrivning i hver sekvens og NAK'er den næste. Budgettet nulstilles først,
   når kanalens sidste skrivning (fase 3) lykkes, så kanalen dør alligevel (review A1). */
void test_SvcVolume_FailureLaterInSequenceStillUsesBudget(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_SetChannelFailEvery(DRVVOLCTL_CH_LEFT, 2u);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();                                      /* L fase 1 lykkes */
    MockDrvTime_AdvanceMs(SVCVOLUME_T_MBB_WRITE_MS);
    SvcVolume_Tick();                                      /* R fase 1 */
    MockDrvTime_AdvanceMs(SVCVOLUME_T_MBB_WRITE_MS);
    SvcVolume_Tick();                                      /* t0: L fase 2 fejler, forsøg 1 */
    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_GetStatus());
    TickFor(CFG_HEALTH_EXPANDER_BUDGET_MS - 1u);
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
    TickFor(CFG_HEALTH_EXPANDER_ATTEMPTS * 2u * SVCVOLUME_T_MBB_WRITE_MS);   /* L fase 1 + R først */
    TEST_ASSERT_TRUE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
}

/* En brugersekvens, der lykkes, mens et genforsøg venter, annullerer genforsøget. Ellers kører
   et forældet failsafe relæerne til 0 uden fejl (review A4). */
void test_SvcVolume_SuccessfulUserSequenceCancelsWaitingRetry(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_SetReturnValue(DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();
    TickFor(10u);                                          /* failsafe fejlet, genforsøg venter */
    MockDrvVolctl_SetReturnValue(DRVVOLCTL_OK);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    RunUntilIdle();
    const uint32_t afterUser = MockDrvVolctl_GetWriteCount();
    TickFor(2u * CFG_HEALTH_EXPANDER_RETRY_MS);
    TEST_ASSERT_EQUAL_UINT32(afterUser, MockDrvVolctl_GetWriteCount());
    TEST_ASSERT_EQUAL_UINT8(40u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
    TEST_ASSERT_EQUAL(SVCVOLUME_OK, SvcVolume_GetStatus());
}

/* Kadencen og budgettet bruger usigneret differens: de holder hen over 32-bit-wrap (review O3). */
void test_SvcVolume_BudgetSurvivesTimeWrap(void)
{
    MockDrvTime_SetMs(0xFFFFFFFFu - 1000u);
    SettleAtLevel(30u);
    MockDrvVolctl_SetChannelReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();                                      /* t0, før wrap */
    TickFor(CFG_HEALTH_EXPANDER_BUDGET_MS - 1u);           /* hen over wrap */
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
    TickFor(1u);
    TEST_ASSERT_TRUE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
}

/* En død expander prøves ikke igen: bussen er stille, og E21/E22 er blokerende. */
void test_SvcVolume_NoRetriesAfterExpanderDead(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_SetChannelReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();
    TickFor(CFG_HEALTH_EXPANDER_BUDGET_MS);
    TEST_ASSERT_TRUE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
    const uint32_t atDeath = MockDrvVolctl_GetWriteCount();
    TickFor(5u * CFG_HEALTH_EXPANDER_RETRY_MS);
    TEST_ASSERT_EQUAL_UINT32(atDeath, MockDrvVolctl_GetWriteCount());
}

/* Et ventende genforsøg er ikke "busy": svc_mute venter på IsBusy og må ikke hænge i 4,5 s. */
void test_SvcVolume_WaitingRetryIsNotBusy(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_SetReturnValue(DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();
    TickFor(10u);                                          /* failsafe er fejlet, genforsøg venter */
    TEST_ASSERT_FALSE(SvcVolume_IsBusy());
    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_GetStatus());
}

void test_SvcVolume_InitClearsDeadAndRetries(void)
{
    SettleAtLevel(30u);
    MockDrvVolctl_SetChannelReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();
    TickFor(CFG_HEALTH_EXPANDER_RETRY_MS - 10u);           /* genforsøg venter */
    SvcVolume_Init();
    const uint32_t atInit = MockDrvVolctl_GetWriteCount();
    TickFor(2u * CFG_HEALTH_EXPANDER_RETRY_MS);
    TEST_ASSERT_EQUAL_UINT32(atInit, MockDrvVolctl_GetWriteCount());
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
}

void test_SvcVolume_InitClearsExpanderDead(void)
{
    MockDrvVolctl_SetChannelReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();
    TickFor(CFG_HEALTH_EXPANDER_BUDGET_MS);
    TEST_ASSERT_TRUE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
    SvcVolume_Init();
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));

    /* Init nulstiller også tællingen: er U16 stadig død efter næste tænding, bruges hele budgettet
       igen, og kanalen dør igen (review A5). */
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(40u));
    SvcVolume_Tick();                                      /* t1: forsøg 1 */
    TickFor(CFG_HEALTH_EXPANDER_BUDGET_MS - 1u);
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
    TickFor(1u);
    TEST_ASSERT_TRUE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
}

void test_SvcVolume_InvalidChannelIsNeverDead(void)
{
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_COUNT));
}

/* ---------------------------------------------------------------- init af expanderne (#19, D333 #211) */

static void AssertInit(uint32_t i, DrvVolctl_Channel_t ch)
{
    uint8_t zero[3];
    TableBytes(0u, zero);
    MockDrvVolctl_Write_t w = MockDrvVolctl_GetInit(i);
    TEST_ASSERT_EQUAL_INT_MESSAGE(ch, w.ch, "kanal");
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(zero[0], w.b[0], "byte 1");
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(zero[1], w.b[1], "byte 2");
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(zero[2], w.b[2], "byte 3");
}

void test_SvcVolume_InitExpandersWritesIndex0LeftThenRight(void)
{
    TEST_ASSERT_EQUAL(SVCVOLUME_OK, SvcVolume_InitExpanders());

    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvVolctl_GetInitCount());
    AssertInit(0u, DRVVOLCTL_CH_LEFT);
    AssertInit(1u, DRVVOLCTL_CH_RIGHT);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvVolctl_GetWriteCount());
    TEST_ASSERT_FALSE(SvcVolume_IsBusy());
}

void test_SvcVolume_InitExpandersIsDoneOncePerInit(void)
{
    TEST_ASSERT_EQUAL(SVCVOLUME_OK, SvcVolume_InitExpanders());
    TEST_ASSERT_EQUAL(SVCVOLUME_OK, SvcVolume_InitExpanders());
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvVolctl_GetInitCount());

    /* U16 og U20 mister forsyningen i standby, så næste tænding skal skrive igen. */
    SvcVolume_Init();
    TEST_ASSERT_EQUAL(SVCVOLUME_OK, SvcVolume_InitExpanders());
    TEST_ASSERT_EQUAL_UINT32(4u, MockDrvVolctl_GetInitCount());
}

/* Som sekvensen: der stoppes ved første fejl, så højre ikke røres, før venstre er klar. */
void test_SvcVolume_InitExpandersStopsAtFirstFailure(void)
{
    MockDrvVolctl_SetChannelInitReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);

    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_InitExpanders());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvVolctl_GetInitCount());
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
}

/* Kalderen må spørge hvert tick: bussen røres højst én gang pr. CFG_HEALTH_EXPANDER_RETRY_MS. */
void test_SvcVolume_InitExpandersRetriesAtBudgetCadence(void)
{
    MockDrvVolctl_SetChannelInitReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_InitExpanders());

    MockDrvTime_AdvanceMs(CFG_HEALTH_EXPANDER_RETRY_MS - 1u);
    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_InitExpanders());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvVolctl_GetInitCount());

    MockDrvTime_AdvanceMs(1u);
    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_InitExpanders());
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvVolctl_GetInitCount());
}

void test_SvcVolume_InitExpandersSucceedsAfterTransientFailure(void)
{
    MockDrvVolctl_SetChannelInitReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_InitExpanders());

    MockDrvVolctl_SetChannelInitReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_OK);
    MockDrvTime_AdvanceMs(CFG_HEALTH_EXPANDER_RETRY_MS);
    TEST_ASSERT_EQUAL(SVCVOLUME_OK, SvcVolume_InitExpanders());

    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvVolctl_GetInitCount());
    AssertInit(1u, DRVVOLCTL_CH_LEFT);
    AssertInit(2u, DRVVOLCTL_CH_RIGHT);
}

/* En kanal, der er klar, skrives ikke igen, mens den anden prøves. */
void test_SvcVolume_InitExpandersRetriesOnlyTheFailedChannel(void)
{
    MockDrvVolctl_SetChannelInitReturnValue(DRVVOLCTL_CH_RIGHT, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_InitExpanders());
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvVolctl_GetInitCount());

    MockDrvVolctl_SetChannelInitReturnValue(DRVVOLCTL_CH_RIGHT, DRVVOLCTL_OK);
    MockDrvTime_AdvanceMs(CFG_HEALTH_EXPANDER_RETRY_MS);
    TEST_ASSERT_EQUAL(SVCVOLUME_OK, SvcVolume_InitExpanders());

    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvVolctl_GetInitCount());
    AssertInit(2u, DRVVOLCTL_CH_RIGHT);
}

/* FR-830: en init, der bliver ved med at fejle, bruger samme budget som skrivningerne. */
void test_SvcVolume_InitExpandersDeadExactlyAtBudget(void)
{
    MockDrvVolctl_SetChannelInitReturnValue(DRVVOLCTL_CH_RIGHT, DRVVOLCTL_ERR_I2C);

    for (uint32_t i = 1u; i < CFG_HEALTH_EXPANDER_ATTEMPTS; i++)
    {
        TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_InitExpanders());
        TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_RIGHT));
        MockDrvTime_AdvanceMs(CFG_HEALTH_EXPANDER_RETRY_MS);
    }
    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_InitExpanders());
    TEST_ASSERT_TRUE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_RIGHT));
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
}

void test_SvcVolume_InitExpandersLeavesDeadChannelAlone(void)
{
    MockDrvVolctl_SetChannelInitReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);
    for (uint32_t i = 0u; i < CFG_HEALTH_EXPANDER_ATTEMPTS; i++)
    {
        (void)SvcVolume_InitExpanders();
        MockDrvTime_AdvanceMs(CFG_HEALTH_EXPANDER_RETRY_MS);
    }
    TEST_ASSERT_TRUE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
    const uint32_t before = MockDrvVolctl_GetInitCount();

    MockDrvTime_AdvanceMs(CFG_HEALTH_EXPANDER_RETRY_MS);
    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_I2C, SvcVolume_InitExpanders());
    TEST_ASSERT_EQUAL_UINT32(before, MockDrvVolctl_GetInitCount());
}

/* En lykket init nulstiller budgettet, så en senere skrivefejl starter forfra. */
void test_SvcVolume_InitExpandersSuccessResetsBudget(void)
{
    MockDrvVolctl_SetChannelInitReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);
    for (uint32_t i = 1u; i < CFG_HEALTH_EXPANDER_ATTEMPTS; i++)
    {
        (void)SvcVolume_InitExpanders();
        MockDrvTime_AdvanceMs(CFG_HEALTH_EXPANDER_RETRY_MS);
    }
    MockDrvVolctl_SetChannelInitReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_OK);
    TEST_ASSERT_EQUAL(SVCVOLUME_OK, SvcVolume_InitExpanders());

    MockDrvVolctl_SetChannelReturnValue(DRVVOLCTL_CH_LEFT, DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(10u));
    SvcVolume_Tick();
    TEST_ASSERT_FALSE(SvcVolume_IsExpanderDead(SVCVOLUME_CH_LEFT));
}

/* Midt i en sekvens står relæerne i overlap, så init må ikke skrive indeks 0 hen over den. */
void test_SvcVolume_InitExpandersRefusedWhileSequenceRuns(void)
{
    TEST_ASSERT_EQUAL(SVCVOLUME_OK, SvcVolume_InitExpanders());
    SvcVolume_Init();
    TEST_ASSERT_TRUE(SvcVolume_RequestLevel(10u));
    SvcVolume_Tick();
    TEST_ASSERT_TRUE(SvcVolume_IsBusy());

    TEST_ASSERT_EQUAL(SVCVOLUME_ERR_BUSY, SvcVolume_InitExpanders());
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvVolctl_GetInitCount());
}

int main(void)
{
    UNITY_BEGIN();
    /* indeks */
    RUN_TEST(test_SvcVolume_AnalogIndexIsLevelPlusLevelMatch);
    RUN_TEST(test_SvcVolume_LevelMatchAppliesToAllAnalogInputs1To6);
    RUN_TEST(test_SvcVolume_LevelMatchAboveEightIsClamped);
    RUN_TEST(test_SvcVolume_Level0GivesIndex0);
    RUN_TEST(test_SvcVolume_Level84GivesIndex84);
    RUN_TEST(test_SvcVolume_AnalogIndexCapsAt84);
    RUN_TEST(test_SvcVolume_DigitalWithGainCapsAt84);
    RUN_TEST(test_SvcVolume_DigitalWithoutGainCapsAt84);
    RUN_TEST(test_SvcVolume_DigitalWithGainAddsSix);
    RUN_TEST(test_SvcVolume_DigitalWithoutGainIsLevel);
    RUN_TEST(test_SvcVolume_DigitalIgnoresLevelMatch);
    RUN_TEST(test_SvcVolume_GainIsIgnoredOnAnalogInput);
    RUN_TEST(test_SvcVolume_BalanceAllThirteenStepsPerChannel);
    RUN_TEST(test_SvcVolume_BalanceAboveTwelveIsClamped);
    RUN_TEST(test_SvcVolume_BalanceDefaultsToCenter);
    RUN_TEST(test_SvcVolume_AvGivesFixedIndex66OnBothChannels);
    RUN_TEST(test_SvcVolume_AvIgnoresLevelBalanceLevelMatchAndGain);
    RUN_TEST(test_SvcVolume_AvRestoreWrites66);
    /* start/max */
    RUN_TEST(test_SvcVolume_LimitDefaultsAreStart0Max84);
    RUN_TEST(test_SvcVolume_StartLevelClampsTo66);
    RUN_TEST(test_SvcVolume_MaxLevelClampsTo20And84);
    RUN_TEST(test_SvcVolume_MaxFollowsStartUp);
    RUN_TEST(test_SvcVolume_StartFollowsMaxDown);
    RUN_TEST(test_SvcVolume_LoadLimitsClampsIntoBounds);
    RUN_TEST(test_SvcVolume_RequestStartLevelWritesStartLevel);
    /* niveau og trin */
    RUN_TEST(test_SvcVolume_RequestLevelAboveMaxIsRejected);
    RUN_TEST(test_SvcVolume_StepUpStopsAtMax);
    RUN_TEST(test_SvcVolume_StepDownStopsAt0);
    RUN_TEST(test_SvcVolume_StepsAccumulateFromRequestedLevel);
    RUN_TEST(test_SvcVolume_StepsAreIgnoredOnAv);
    RUN_TEST(test_SvcVolume_AutoMuteLevelIsLevel0OffAv);
    /* make-before-break */
    RUN_TEST(test_SvcVolume_RequestOnlyFlagsUntilTick);
    RUN_TEST(test_SvcVolume_MbbWritesSixTimesAlternatingLeftRight);
    RUN_TEST(test_SvcVolume_MbbPhaseBytesLiteral0To30);
    RUN_TEST(test_SvcVolume_MbbUsesPerChannelIndexWithBalance);
    RUN_TEST(test_SvcVolume_MbbWaitsTim09AfterEachWrite);
    RUN_TEST(test_SvcVolume_MbbTimingSurvivesTimeWrap);
    RUN_TEST(test_SvcVolume_LevelIsConfirmedOnlyAfterSequence);
    RUN_TEST(test_SvcVolume_ZeroWritesIndex0AndKeepsLevel);
    RUN_TEST(test_SvcVolume_RestoreUsesNewLevelMatch);
    /* latest wins */
    RUN_TEST(test_SvcVolume_LatestWinsBeforeSequenceStarts);
    RUN_TEST(test_SvcVolume_LatestWinsReplacesPendingDuringSequence);
    RUN_TEST(test_SvcVolume_ZeroReplacesPendingLevel);
    /* fejlvej */
    RUN_TEST(test_SvcVolume_I2cErrorSetsStatusAndRunsFailsafeToIndex0);
    RUN_TEST(test_SvcVolume_FailsafeIsNotRepeatedWithinRetryMs);
    RUN_TEST(test_SvcVolume_FailsafeWaitsExactlyTim09AfterFault);
    RUN_TEST(test_SvcVolume_FaultDropsPendingRequest);
    RUN_TEST(test_SvcVolume_RequestAfterFaultRunsAfterFailsafe);
    RUN_TEST(test_SvcVolume_SuccessfulSequenceClearsFault);
    RUN_TEST(test_SvcVolume_StepDuringFaultDoesNotClimb);
    RUN_TEST(test_SvcVolume_InitClearsFault);
    RUN_TEST(test_SvcVolume_FaultEventSurvivesSuccessfulZero);
    RUN_TEST(test_SvcVolume_NoFaultEventWithoutFault);
    RUN_TEST(test_SvcVolume_InitClearsFaultEvent);
    /* budget pr. expander */
    RUN_TEST(test_SvcVolume_FailedFailsafeIsRetriedEveryRetryMs);
    RUN_TEST(test_SvcVolume_LeftExpanderDeadExactlyAtBudget);
    RUN_TEST(test_SvcVolume_RightFailureIsAttributedToRight);
    RUN_TEST(test_SvcVolume_SuccessfulWriteResetsBudget);
    RUN_TEST(test_SvcVolume_UserStepsCountAtMostOncePerRetryMs);
    RUN_TEST(test_SvcVolume_FailureLaterInSequenceStillUsesBudget);
    RUN_TEST(test_SvcVolume_SuccessfulUserSequenceCancelsWaitingRetry);
    RUN_TEST(test_SvcVolume_BudgetSurvivesTimeWrap);
    RUN_TEST(test_SvcVolume_NoRetriesAfterExpanderDead);
    RUN_TEST(test_SvcVolume_WaitingRetryIsNotBusy);
    RUN_TEST(test_SvcVolume_InitClearsDeadAndRetries);
    RUN_TEST(test_SvcVolume_InitClearsExpanderDead);
    RUN_TEST(test_SvcVolume_InvalidChannelIsNeverDead);
    RUN_TEST(test_SvcVolume_InitExpandersWritesIndex0LeftThenRight);
    RUN_TEST(test_SvcVolume_InitExpandersIsDoneOncePerInit);
    RUN_TEST(test_SvcVolume_InitExpandersStopsAtFirstFailure);
    RUN_TEST(test_SvcVolume_InitExpandersRetriesAtBudgetCadence);
    RUN_TEST(test_SvcVolume_InitExpandersSucceedsAfterTransientFailure);
    RUN_TEST(test_SvcVolume_InitExpandersRetriesOnlyTheFailedChannel);
    RUN_TEST(test_SvcVolume_InitExpandersDeadExactlyAtBudget);
    RUN_TEST(test_SvcVolume_InitExpandersLeavesDeadChannelAlone);
    RUN_TEST(test_SvcVolume_InitExpandersSuccessResetsBudget);
    RUN_TEST(test_SvcVolume_InitExpandersRefusedWhileSequenceRuns);
    return UNITY_END();
}
