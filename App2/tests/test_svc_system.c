/*
 * test_svc_system.c — TST-53 (AC-majoriteten) og svc_system's tynde indpakning af drv_sysio (#13).
 *
 * Majoriteten er D333's (test_svc_system.c:36-80 @ fe1787d) og gælder her både AC_RESULT og
 * AC_RESET (§9.4). Samples styres med mock_drv_sysio's køer.
 */
#include "unity.h"
#include "svc/svc_system.h"
#include "cfg/cfg_product.h"
#include "mock_drv_sysio.h"
#include "mock_drv_i2c2.h"
#include "mock_drv_i2c3.h"
#include "mock_drv_uart1.h"

void setUp(void)
{
    MockDrvSysio_Reset();
    MockDrvI2C2_Reset();
    MockDrvI2C3_Reset();
    MockDrvUart1_Reset();
}

void tearDown(void) {}

/* ===================== AC_RESULT → spændingsvariant ===================== */

void test_MeasureAcVariant_UnanimousLow_GivesLow(void)
{
    MockDrvSysio_SetAcResult(true);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, SvcSystem_MeasureAcVariant());
}

void test_MeasureAcVariant_UnanimousHigh_GivesHigh(void)
{
    MockDrvSysio_SetAcResult(false);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, SvcSystem_MeasureAcVariant());
}

void test_MeasureAcVariant_SingleGlitch_DoesNotFlipHigh(void)
{
    static const bool k_Samples[SVCSYSTEM_AC_SAMPLE_COUNT] = { false, false, false, false, true,
                                                               false, false, false, false };
    MockDrvSysio_QueueAcResult(k_Samples, SVCSYSTEM_AC_SAMPLE_COUNT);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, SvcSystem_MeasureAcVariant());
}

void test_MeasureAcVariant_SingleGlitch_DoesNotFlipLow(void)
{
    static const bool k_Samples[SVCSYSTEM_AC_SAMPLE_COUNT] = { true, false, true, true, true,
                                                               true, true, true, true };
    MockDrvSysio_QueueAcResult(k_Samples, SVCSYSTEM_AC_SAMPLE_COUNT);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, SvcSystem_MeasureAcVariant());
}

/* Grænsen: 5 af 9 er majoritet, 4 af 9 er ikke. */
void test_MeasureAcVariant_FiveOfNineLow_GivesLow(void)
{
    static const bool k_Samples[SVCSYSTEM_AC_SAMPLE_COUNT] = { true, false, true, false, true,
                                                               false, true, false, true };
    MockDrvSysio_QueueAcResult(k_Samples, SVCSYSTEM_AC_SAMPLE_COUNT);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, SvcSystem_MeasureAcVariant());
}

void test_MeasureAcVariant_FourOfNineLow_GivesHigh(void)
{
    static const bool k_Samples[SVCSYSTEM_AC_SAMPLE_COUNT] = { false, true, false, true, false,
                                                               true, false, true, false };
    MockDrvSysio_QueueAcResult(k_Samples, SVCSYSTEM_AC_SAMPLE_COUNT);
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, SvcSystem_MeasureAcVariant());
}

/* 9 samples med 100 µs imellem, ikke efter det sidste (D333 svc_system.c:94-97). */
void test_MeasureAcVariant_ReadsNineSamplesWithEightSpacings(void)
{
    (void)SvcSystem_MeasureAcVariant();
    TEST_ASSERT_EQUAL_UINT32(SVCSYSTEM_AC_SAMPLE_COUNT, MockDrvSysio_GetAcResultReadCount());
    TEST_ASSERT_EQUAL_UINT32(SVCSYSTEM_AC_SAMPLE_COUNT - 1u, MockDrvSysio_GetAcSampleDelayCount());
    TEST_ASSERT_EQUAL_UINT32(SVCSYSTEM_AC_SAMPLE_SPACING_US, MockDrvSysio_GetAcSampleDelayLastUs());
}

void test_MeasureAcVariant_HasNoSideEffectOnRelay(void)
{
    MockDrvSysio_SetAcResult(true);
    (void)SvcSystem_MeasureAcVariant();
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetEventCount());
}

/* ===================== AC_RESET → venstre forsyning ===================== */

void test_MeasureLeftSupply_UnanimousPresent_GivesTrue(void)
{
    MockDrvSysio_SetAcReset(true);
    TEST_ASSERT_TRUE(SvcSystem_MeasureLeftSupplyPresent());
}

void test_MeasureLeftSupply_UnanimousMissing_GivesFalse(void)
{
    MockDrvSysio_SetAcReset(false);
    TEST_ASSERT_FALSE(SvcSystem_MeasureLeftSupplyPresent());
}

void test_MeasureLeftSupply_SingleGlitch_DoesNotFlipPresent(void)
{
    static const bool k_Samples[SVCSYSTEM_AC_SAMPLE_COUNT] = { true, true, true, true, false,
                                                               true, true, true, true };
    MockDrvSysio_QueueAcReset(k_Samples, SVCSYSTEM_AC_SAMPLE_COUNT);
    TEST_ASSERT_TRUE(SvcSystem_MeasureLeftSupplyPresent());
}

void test_MeasureLeftSupply_SingleGlitch_DoesNotFlipMissing(void)
{
    static const bool k_Samples[SVCSYSTEM_AC_SAMPLE_COUNT] = { false, false, true, false, false,
                                                               false, false, false, false };
    MockDrvSysio_QueueAcReset(k_Samples, SVCSYSTEM_AC_SAMPLE_COUNT);
    TEST_ASSERT_FALSE(SvcSystem_MeasureLeftSupplyPresent());
}

void test_MeasureLeftSupply_FiveOfNinePresent_GivesTrue(void)
{
    static const bool k_Samples[SVCSYSTEM_AC_SAMPLE_COUNT] = { true, false, true, false, true,
                                                               false, true, false, true };
    MockDrvSysio_QueueAcReset(k_Samples, SVCSYSTEM_AC_SAMPLE_COUNT);
    TEST_ASSERT_TRUE(SvcSystem_MeasureLeftSupplyPresent());
}

void test_MeasureLeftSupply_FourOfNinePresent_GivesFalse(void)
{
    static const bool k_Samples[SVCSYSTEM_AC_SAMPLE_COUNT] = { false, true, false, true, false,
                                                               true, false, true, false };
    MockDrvSysio_QueueAcReset(k_Samples, SVCSYSTEM_AC_SAMPLE_COUNT);
    TEST_ASSERT_FALSE(SvcSystem_MeasureLeftSupplyPresent());
}

void test_MeasureLeftSupply_ReadsNineSamplesWithEightSpacings(void)
{
    (void)SvcSystem_MeasureLeftSupplyPresent();
    TEST_ASSERT_EQUAL_UINT32(SVCSYSTEM_AC_SAMPLE_COUNT, MockDrvSysio_GetAcResetReadCount());
    TEST_ASSERT_EQUAL_UINT32(SVCSYSTEM_AC_SAMPLE_COUNT - 1u, MockDrvSysio_GetAcSampleDelayCount());
    TEST_ASSERT_EQUAL_UINT32(SVCSYSTEM_AC_SAMPLE_SPACING_US, MockDrvSysio_GetAcSampleDelayLastUs());
}

/* ===================== Relæ og LED ===================== */

void test_ApplyVoltageRelay_Low_SetsRelay(void)
{
    SvcSystem_ApplyVoltageRelay(CFG_PRODUCT_VOLTAGE_LOW);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_SP_RELAY));
}

void test_ApplyVoltageRelay_High_ClearsRelay(void)
{
    SvcSystem_ApplyVoltageRelay(CFG_PRODUCT_VOLTAGE_HIGH);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_SP_RELAY));
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_SP_RELAY));
}

void test_SetStatusLed_WritesOnStbyLed(void)
{
    SvcSystem_SetStatusLed(true);
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_ONSTBY_LED));
    SvcSystem_SetStatusLed(false);
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_ONSTBY_LED));
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_ONSTBY_LED));
}

/* ===================== Indgange og systemhandlinger ===================== */

void test_Inputs_PassThroughDriverLevels(void)
{
    MockDrvSysio_SetLink12V(true);
    MockDrvSysio_SetOnOffButton(true);
    MockDrvSysio_SetActivateBootloader(true);
    TEST_ASSERT_TRUE(SvcSystem_IsLink12VActive());
    TEST_ASSERT_TRUE(SvcSystem_IsOnOffButtonPressed());
    TEST_ASSERT_TRUE(SvcSystem_IsBootloaderRequested());

    MockDrvSysio_SetLink12V(false);
    MockDrvSysio_SetOnOffButton(false);
    MockDrvSysio_SetActivateBootloader(false);
    TEST_ASSERT_FALSE(SvcSystem_IsLink12VActive());
    TEST_ASSERT_FALSE(SvcSystem_IsOnOffButtonPressed());
    TEST_ASSERT_FALSE(SvcSystem_IsBootloaderRequested());
}

void test_SetIrSource_WritesIrSourcePin(void)
{
    SvcSystem_SetIrSource(true);
    TEST_ASSERT_TRUE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_IR_SOURCE));
    SvcSystem_SetIrSource(false);
    TEST_ASSERT_FALSE(MockDrvSysio_GetLevel(MOCKDRVSYSIO_PIN_IR_SOURCE));
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvSysio_GetWriteCount(MOCKDRVSYSIO_PIN_IR_SOURCE));
}

void test_InitControlBus_InitsI2c2OnceWithoutTransfer(void)
{
    SvcSystem_InitControlBus();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvI2C2_GetInitCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvI2C2_GetCount());
}

/* MCC-004 på volumenbussen: samme fælde som på I²C2 (#19). */
void test_InitVolumeBus_InitsI2c3OnceWithoutTransfer(void)
{
    SvcSystem_InitVolumeBus();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvI2C3_GetInitCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvI2C3_GetCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvI2C2_GetInitCount());
}

/* ===================== Standby (FR-120) ===================== */

void test_EnterDeepSleep_DrainsUartThenSleeps(void)
{
    SvcSystem_EnterDeepSleep();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUart1_GetDrainCount());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetDeepSleepCount());
}

void test_EnterDeepSleep_DeadTx_StillSleeps(void)
{
    MockDrvUart1_SetTxStalled(true);
    SvcSystem_EnterDeepSleep();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetDeepSleepCount());
}

void test_IdleArm_DrainsUartThenArms(void)
{
    SvcSystem_IdleArm();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUart1_GetDrainCount());
    TEST_ASSERT_TRUE(MockDrvSysio_IsIdleArmed());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetDeepSleepCount());
}

void test_Idle_WaitWokenDisarm_PassThrough(void)
{
    MockDrvSysio_SetIdleWakeAfterWaits(2u);
    SvcSystem_IdleArm();
    SvcSystem_IdleWait();
    TEST_ASSERT_FALSE(SvcSystem_IdleWoken());
    SvcSystem_IdleWait();
    TEST_ASSERT_TRUE(SvcSystem_IdleWoken());
    SvcSystem_IdleDisarm();
    TEST_ASSERT_FALSE(MockDrvSysio_IsIdleArmed());
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvSysio_GetIdleWaitCount());
}

void test_SoftwareReset_CallsDriverOnce(void)
{
    SvcSystem_SoftwareReset();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetSoftwareResetCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetBootloaderResetCount());
}

void test_ResetToBootloader_CallsDriverOnce(void)
{
    SvcSystem_ResetToBootloader();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetBootloaderResetCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());
}

/* ===================== Reset-årsag (§4.1, §4.12, WDT-005) ===================== */

void test_CaptureResetCause_CallsDriverOnce(void)
{
    SvcSystem_CaptureResetCause();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetResetCaptureCount());
}

/* Bit 30-31 bærer ingen information (WDT-004, WDT-005) og maskeres væk. */
void test_GetResetRcon_MasksBits30And31(void)
{
    MockDrvSysio_SetResetCauseRaw(0xC0000000u | DRVSYSIO_RCON_DPSLP | DRVSYSIO_RCON_POR);
    TEST_ASSERT_EQUAL_HEX32(DRVSYSIO_RCON_DPSLP | DRVSYSIO_RCON_POR, SvcSystem_GetResetRcon());
}

void test_GetResetRcon_KeepsHighCauseBits(void)
{
    uint32_t high = DRVSYSIO_RCON_VBAT | DRVSYSIO_RCON_VBPOR | DRVSYSIO_RCON_BCFGFAIL
                  | DRVSYSIO_RCON_BCFGERR | DRVSYSIO_RCON_HVDCORE;
    MockDrvSysio_SetResetCauseRaw(high);
    TEST_ASSERT_EQUAL_HEX32(high, SvcSystem_GetResetRcon());
}

void test_GetResetCause_UsesMaskedDriverValue(void)
{
    MockDrvSysio_SetResetCauseRaw(0x80000000u | DRVSYSIO_RCON_EXTR);
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_MCLR, SvcSystem_GetResetCause());
}

void test_ClassifyReset_Dmto_IsWatchdog(void)
{
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_WATCHDOG, SvcSystem_ClassifyReset(DRVSYSIO_RCON_DMTO));
}

void test_ClassifyReset_Wdto_IsWatchdog(void)
{
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_WATCHDOG, SvcSystem_ClassifyReset(DRVSYSIO_RCON_WDTO));
}

/* Watchdog vinder over alt andet: en hængning må aldrig se ud som en normal opvågning. */
void test_ClassifyReset_WatchdogBeatsDeepSleepAndPor(void)
{
    uint32_t rcon = DRVSYSIO_RCON_DMTO | DRVSYSIO_RCON_DPSLP | DRVSYSIO_RCON_POR;
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_WATCHDOG, SvcSystem_ClassifyReset(rcon));
}

void test_ClassifyReset_Dpslp_IsDeepSleep(void)
{
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_DEEP_SLEEP, SvcSystem_ClassifyReset(DRVSYSIO_RCON_DPSLP));
}

/* Opvågning fra deep sleep kan også sætte POR (antagelse, BNK-04). DPSLP afgør. */
void test_ClassifyReset_DeepSleepBeatsPor(void)
{
    uint32_t rcon = DRVSYSIO_RCON_DPSLP | DRVSYSIO_RCON_POR | DRVSYSIO_RCON_BOR;
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_DEEP_SLEEP, SvcSystem_ClassifyReset(rcon));
}

void test_ClassifyReset_DeepSleepBeatsMclr(void)
{
    uint32_t rcon = DRVSYSIO_RCON_DPSLP | DRVSYSIO_RCON_EXTR;
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_DEEP_SLEEP, SvcSystem_ClassifyReset(rcon));
}

void test_ClassifyReset_PorAndBor_IsPowerOn(void)
{
    uint32_t rcon = DRVSYSIO_RCON_POR | DRVSYSIO_RCON_BOR;
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_POWER_ON, SvcSystem_ClassifyReset(rcon));
}

void test_ClassifyReset_BorAlone_IsPowerOn(void)
{
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_POWER_ON, SvcSystem_ClassifyReset(DRVSYSIO_RCON_BOR));
}

void test_ClassifyReset_PorBeatsMclr(void)
{
    uint32_t rcon = DRVSYSIO_RCON_POR | DRVSYSIO_RCON_EXTR;
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_POWER_ON, SvcSystem_ClassifyReset(rcon));
}

void test_ClassifyReset_Extr_IsMclr(void)
{
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_MCLR, SvcSystem_ClassifyReset(DRVSYSIO_RCON_EXTR));
}

void test_ClassifyReset_MclrBeatsSoftware(void)
{
    uint32_t rcon = DRVSYSIO_RCON_EXTR | DRVSYSIO_RCON_SWR;
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_MCLR, SvcSystem_ClassifyReset(rcon));
}

void test_ClassifyReset_Swr_IsSoftware(void)
{
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_SOFTWARE, SvcSystem_ClassifyReset(DRVSYSIO_RCON_SWR));
}

void test_ClassifyReset_Zero_IsUnknown(void)
{
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_UNKNOWN, SvcSystem_ClassifyReset(0u));
}

/* IDLE, SLEEP, CMR og de høje bits er ikke selv en årsag til, at koden startede forfra. */
void test_ClassifyReset_OnlyNonResetBits_IsUnknown(void)
{
    uint32_t rcon = DRVSYSIO_RCON_IDLE | DRVSYSIO_RCON_SLEEP | DRVSYSIO_RCON_CMR
                  | DRVSYSIO_RCON_VBAT | DRVSYSIO_RCON_HVDCORE;
    TEST_ASSERT_EQUAL_INT(SVCSYSTEM_RESET_UNKNOWN, SvcSystem_ClassifyReset(rcon));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_MeasureAcVariant_UnanimousLow_GivesLow);
    RUN_TEST(test_MeasureAcVariant_UnanimousHigh_GivesHigh);
    RUN_TEST(test_MeasureAcVariant_SingleGlitch_DoesNotFlipHigh);
    RUN_TEST(test_MeasureAcVariant_SingleGlitch_DoesNotFlipLow);
    RUN_TEST(test_MeasureAcVariant_FiveOfNineLow_GivesLow);
    RUN_TEST(test_MeasureAcVariant_FourOfNineLow_GivesHigh);
    RUN_TEST(test_MeasureAcVariant_ReadsNineSamplesWithEightSpacings);
    RUN_TEST(test_MeasureAcVariant_HasNoSideEffectOnRelay);
    RUN_TEST(test_MeasureLeftSupply_UnanimousPresent_GivesTrue);
    RUN_TEST(test_MeasureLeftSupply_UnanimousMissing_GivesFalse);
    RUN_TEST(test_MeasureLeftSupply_SingleGlitch_DoesNotFlipPresent);
    RUN_TEST(test_MeasureLeftSupply_SingleGlitch_DoesNotFlipMissing);
    RUN_TEST(test_MeasureLeftSupply_FiveOfNinePresent_GivesTrue);
    RUN_TEST(test_MeasureLeftSupply_FourOfNinePresent_GivesFalse);
    RUN_TEST(test_MeasureLeftSupply_ReadsNineSamplesWithEightSpacings);
    RUN_TEST(test_ApplyVoltageRelay_Low_SetsRelay);
    RUN_TEST(test_ApplyVoltageRelay_High_ClearsRelay);
    RUN_TEST(test_SetStatusLed_WritesOnStbyLed);
    RUN_TEST(test_Inputs_PassThroughDriverLevels);
    RUN_TEST(test_SetIrSource_WritesIrSourcePin);
    RUN_TEST(test_InitControlBus_InitsI2c2OnceWithoutTransfer);
    RUN_TEST(test_InitVolumeBus_InitsI2c3OnceWithoutTransfer);
    RUN_TEST(test_EnterDeepSleep_DrainsUartThenSleeps);
    RUN_TEST(test_EnterDeepSleep_DeadTx_StillSleeps);
    RUN_TEST(test_IdleArm_DrainsUartThenArms);
    RUN_TEST(test_Idle_WaitWokenDisarm_PassThrough);
    RUN_TEST(test_SoftwareReset_CallsDriverOnce);
    RUN_TEST(test_ResetToBootloader_CallsDriverOnce);
    RUN_TEST(test_CaptureResetCause_CallsDriverOnce);
    RUN_TEST(test_GetResetRcon_MasksBits30And31);
    RUN_TEST(test_GetResetRcon_KeepsHighCauseBits);
    RUN_TEST(test_GetResetCause_UsesMaskedDriverValue);
    RUN_TEST(test_ClassifyReset_Dmto_IsWatchdog);
    RUN_TEST(test_ClassifyReset_Wdto_IsWatchdog);
    RUN_TEST(test_ClassifyReset_WatchdogBeatsDeepSleepAndPor);
    RUN_TEST(test_ClassifyReset_Dpslp_IsDeepSleep);
    RUN_TEST(test_ClassifyReset_DeepSleepBeatsPor);
    RUN_TEST(test_ClassifyReset_DeepSleepBeatsMclr);
    RUN_TEST(test_ClassifyReset_PorAndBor_IsPowerOn);
    RUN_TEST(test_ClassifyReset_BorAlone_IsPowerOn);
    RUN_TEST(test_ClassifyReset_PorBeatsMclr);
    RUN_TEST(test_ClassifyReset_Extr_IsMclr);
    RUN_TEST(test_ClassifyReset_MclrBeatsSoftware);
    RUN_TEST(test_ClassifyReset_Swr_IsSoftware);
    RUN_TEST(test_ClassifyReset_Zero_IsUnknown);
    RUN_TEST(test_ClassifyReset_OnlyNonResetBits_IsUnknown);
    return UNITY_END();
}
