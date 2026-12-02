/*
 * test_svc_iostatus.c — I/O-status mod mock_drv_mbexp, mock_drv_dacexp, mock_drv_sysio og
 * mock_drv_time (TST-55; FR-403, FR-407, FR-830 E13, §9.63).
 *
 * Poll-vinduet, StopPolling og E13-kørslen følger D333's `tests/test_svc_ampstatus.c` (@ fe1787d).
 */
#include "unity.h"
#include "svc/svc_iostatus.h"
#include "cfg/cfg_health.h"
#include "mock_drv_mbexp.h"
#include "mock_drv_dacexp.h"
#include "mock_drv_sysio.h"
#include "mock_drv_time.h"

static void Run(uint32_t ms)
{
    for (uint32_t i = 0u; i < ms; i++)
    {
        MockDrvTime_AdvanceMs(1u);
        SvcIostatus_Tick();
    }
}

void setUp(void)
{
    MockDrvTime_Reset();
    MockDrvTime_SetMs(5000u);
    MockDrvMbexp_Reset();
    MockDrvDacexp_Reset();
    MockDrvSysio_Reset();
    SvcIostatus_Init();
}

void tearDown(void) {}

/* ---------------------------------------------------------------- moduldetektion (FR-407) */

void test_SvcIostatus_DetectsModulesFromByte1AndSetsLeds(void)
{
    MockDrvMbexp_SetInputs(DRVMBEXP_IN_PHONO_BIT | DRVMBEXP_IN_DAC_BIT | 0x04u);
    TEST_ASSERT_EQUAL(SVCIOSTATUS_OK, SvcIostatus_DetectModules());
    TEST_ASSERT_TRUE(SvcIostatus_IsPhonoPresent());
    TEST_ASSERT_TRUE(SvcIostatus_IsDacPresent());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvMbexp_GetCallCount());
    TEST_ASSERT_EQUAL(MOCKDRVMBEXP_OP_MODULE_LEDS, MockDrvMbexp_GetCall(0u).op);
    TEST_ASSERT_EQUAL_UINT8(0x03u, MockDrvMbexp_GetCall(0u).value);
    /* Aktiv lav: begge LED-bit er 0 (tændt). */
    TEST_ASSERT_EQUAL_HEX8(0x00u, MockDrvMbexp_GetByte2() & (DRVMBEXP_PHONO_LED_OFF_BIT
                                                             | DRVMBEXP_DAC_LED_OFF_BIT));
}

void test_SvcIostatus_OnlyDacModule(void)
{
    MockDrvMbexp_SetInputs(DRVMBEXP_IN_DAC_BIT);
    (void)SvcIostatus_DetectModules();
    TEST_ASSERT_FALSE(SvcIostatus_IsPhonoPresent());
    TEST_ASSERT_TRUE(SvcIostatus_IsDacPresent());
    TEST_ASSERT_EQUAL_HEX8(DRVMBEXP_PHONO_LED_OFF_BIT, MockDrvMbexp_GetByte2()
                           & (DRVMBEXP_PHONO_LED_OFF_BIT | DRVMBEXP_DAC_LED_OFF_BIT));
}

void test_SvcIostatus_DetectReadFailureMeansNoModules(void)
{
    MockDrvMbexp_SetInputs(DRVMBEXP_IN_PHONO_BIT | DRVMBEXP_IN_DAC_BIT);
    MockDrvMbexp_SetReadReturn(DRVMBEXP_ERR_I2C_PERMANENT);
    TEST_ASSERT_EQUAL(SVCIOSTATUS_ERR_DRIVER, SvcIostatus_DetectModules());
    TEST_ASSERT_FALSE(SvcIostatus_IsPhonoPresent());
    TEST_ASSERT_FALSE(SvcIostatus_IsDacPresent());
    TEST_ASSERT_EQUAL_UINT8(0x00u, MockDrvMbexp_GetCall(0u).value);   /* LED'erne slukket */
}

void test_SvcIostatus_ModulesCannotChangeWhileOn(void)
{
    MockDrvMbexp_SetInputs(DRVMBEXP_IN_DAC_BIT);
    (void)SvcIostatus_DetectModules();
    SvcIostatus_Start();
    MockDrvMbexp_SetInputs(DRVMBEXP_IN_PHONO_BIT);
    Run(5000u);
    TEST_ASSERT_FALSE(SvcIostatus_IsPhonoPresent());
    TEST_ASSERT_TRUE(SvcIostatus_IsDacPresent());
}

/* ---------------------------------------------------------------- poll (FR-403) */

void test_SvcIostatus_HeartbeatReadsOncePerSecondWithoutInt(void)
{
    SvcIostatus_Start();
    Run(999u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvMbexp_GetReadCount());
    Run(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvMbexp_GetReadCount());
    Run(4000u);
    TEST_ASSERT_EQUAL_UINT32(5u, MockDrvMbexp_GetReadCount());
}

void test_SvcIostatus_IntPollsAtOnceThenEvery50MsUntil400MsAfterLastInt(void)
{
    SvcIostatus_Start();
    Run(10u);
    MockDrvSysio_SetIoExpInt(true);
    Run(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvMbexp_GetReadCount());   /* straks */
    Run(100u);
    MockDrvSysio_SetIoExpInt(false);                            /* sidste INT ved +100 */
    TEST_ASSERT_EQUAL_UINT32(3u, MockDrvMbexp_GetReadCount());
    Run(399u);                                                   /* vinduet åbent til +500 */
    TEST_ASSERT_EQUAL_UINT32(10u, MockDrvMbexp_GetReadCount());
    Run(1000u);                                                  /* tilbage til hjerteslag */
    TEST_ASSERT_EQUAL_UINT32(11u, MockDrvMbexp_GetReadCount());
}

void test_SvcIostatus_NoPollBeforeStartOrAfterStop(void)
{
    MockDrvSysio_SetIoExpInt(true);
    Run(3000u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvMbexp_GetReadCount());
    SvcIostatus_Start();
    Run(100u);
    TEST_ASSERT_TRUE(MockDrvMbexp_GetReadCount() > 0u);
    SvcIostatus_StopPolling();
    const uint32_t n = MockDrvMbexp_GetReadCount();
    Run(3000u);
    TEST_ASSERT_EQUAL_UINT32(n, MockDrvMbexp_GetReadCount());
}

void test_SvcIostatus_DacReadOnlyWithDacModuleAndDigitalInput(void)
{
    SvcIostatus_Start();
    Run(1000u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvDacexp_GetReadCount());   /* intet modul */

    MockDrvMbexp_SetInputs(DRVMBEXP_IN_DAC_BIT);
    (void)SvcIostatus_DetectModules();
    Run(1000u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvDacexp_GetReadCount());   /* analogt input */

    SvcIostatus_SetDigitalInputActive(true);
    Run(1000u);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvDacexp_GetReadCount());
}

void test_SvcIostatus_DacSampleIsTakenOnceWithReadStatus(void)
{
    uint16_t raw = 0u;
    DrvDacexp_Status_t st = DRVDACEXP_OK;
    MockDrvMbexp_SetInputs(DRVMBEXP_IN_DAC_BIT);
    (void)SvcIostatus_DetectModules();
    SvcIostatus_SetDigitalInputActive(true);
    SvcIostatus_Start();
    TEST_ASSERT_FALSE(SvcIostatus_TakeDacSample(&raw, &st));

    MockDrvDacexp_SetReadStatus(0x2105u, DRVDACEXP_OK);
    Run(1000u);
    TEST_ASSERT_TRUE(SvcIostatus_TakeDacSample(&raw, &st));
    TEST_ASSERT_EQUAL_HEX16(0x2105u, raw);
    TEST_ASSERT_EQUAL(DRVDACEXP_OK, st);
    TEST_ASSERT_FALSE(SvcIostatus_TakeDacSample(&raw, &st));

    /* En fejlet læsning giver den sidst gyldige værdi og driverens udfald (D333 #312). */
    MockDrvDacexp_SetReadStatus(0x0000u, DRVDACEXP_ERR_I2C_PERMANENT);
    Run(1000u);
    TEST_ASSERT_TRUE(SvcIostatus_TakeDacSample(&raw, &st));
    TEST_ASSERT_EQUAL_HEX16(0x2105u, raw);
    TEST_ASSERT_EQUAL(DRVDACEXP_ERR_I2C_PERMANENT, st);
}

/* ---------------------------------------------------------------- E13 (FR-830) */

void test_SvcIostatus_E13LatchesAfterTe13OfFailedReads(void)
{
    SvcIostatus_Start();
    MockDrvMbexp_SetReadReturn(DRVMBEXP_ERR_I2C_TRANSIENT);
    Run(1000u);                                     /* første fejl: kørslen starter */
    Run(CFG_HEALTH_T_E13_MS - 1000u);
    TEST_ASSERT_FALSE(SvcIostatus_IsU26Unresponsive());
    Run(1000u);                                     /* fejl ≥ T_E13 efter starten */
    TEST_ASSERT_TRUE(SvcIostatus_IsU26Unresponsive());

    MockDrvMbexp_SetReadReturn(DRVMBEXP_OK);
    Run(5000u);
    TEST_ASSERT_TRUE(SvcIostatus_IsU26Unresponsive());   /* latcher til Init */
    SvcIostatus_Init();
    TEST_ASSERT_FALSE(SvcIostatus_IsU26Unresponsive());
}

void test_SvcIostatus_E13RunRestartsAfterOkRead(void)
{
    SvcIostatus_Start();
    MockDrvMbexp_SetReadReturn(DRVMBEXP_ERR_I2C_PERMANENT);
    Run(4000u);                                     /* fejl ved 1, 2, 3 og 4 s */
    MockDrvMbexp_SetReadReturn(DRVMBEXP_OK);
    Run(1000u);
    MockDrvMbexp_SetReadReturn(DRVMBEXP_ERR_I2C_PERMANENT);
    Run(4000u);
    TEST_ASSERT_FALSE(SvcIostatus_IsU26Unresponsive());
}

void test_SvcIostatus_E13DetectFailureCountsInRun(void)
{
    MockDrvMbexp_SetReadReturn(DRVMBEXP_ERR_I2C_TRANSIENT);
    (void)SvcIostatus_DetectModules();              /* ON5: første fejl */
    SvcIostatus_Start();
    Run(CFG_HEALTH_T_E13_MS);
    TEST_ASSERT_TRUE(SvcIostatus_IsU26Unresponsive());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_SvcIostatus_DetectsModulesFromByte1AndSetsLeds);
    RUN_TEST(test_SvcIostatus_OnlyDacModule);
    RUN_TEST(test_SvcIostatus_DetectReadFailureMeansNoModules);
    RUN_TEST(test_SvcIostatus_ModulesCannotChangeWhileOn);
    RUN_TEST(test_SvcIostatus_HeartbeatReadsOncePerSecondWithoutInt);
    RUN_TEST(test_SvcIostatus_IntPollsAtOnceThenEvery50MsUntil400MsAfterLastInt);
    RUN_TEST(test_SvcIostatus_NoPollBeforeStartOrAfterStop);
    RUN_TEST(test_SvcIostatus_DacReadOnlyWithDacModuleAndDigitalInput);
    RUN_TEST(test_SvcIostatus_DacSampleIsTakenOnceWithReadStatus);
    RUN_TEST(test_SvcIostatus_E13LatchesAfterTe13OfFailedReads);
    RUN_TEST(test_SvcIostatus_E13RunRestartsAfterOkRead);
    RUN_TEST(test_SvcIostatus_E13DetectFailureCountsInRun);
    return UNITY_END();
}
