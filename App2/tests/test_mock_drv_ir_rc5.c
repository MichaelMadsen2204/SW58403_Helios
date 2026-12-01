/*
 * test_mock_drv_ir_rc5.c — mocken af RC5-dekoderens API (#8, CONVENTIONS §11).
 *
 * Beviser, at mocken leverer en frame i kø præcis én gang, tæller Init og tåler NULL, så
 * app-tests i #18 kan bygge på den. Kernen testes i test_drv_ir_rc5.
 */
#include "unity.h"
#include "mock_drv_ir_rc5.h"

void setUp(void)    { MockDrvIrRc5_Reset(); }
void tearDown(void) {}

void test_MockDrvIrRc5_NothingQueued_GetCommandFalse(void)
{
    uint8_t cmd = 0xAAu;
    bool tg = true;
    TEST_ASSERT_FALSE(DrvIrRc5_GetCommand(&cmd, &tg));
    TEST_ASSERT_EQUAL_UINT8(0xAAu, cmd);   /* udparametrene røres ikke */
    TEST_ASSERT_TRUE(tg);
}

void test_MockDrvIrRc5_QueuedFrameDeliveredOnce(void)
{
    uint8_t cmd = 0u;
    bool tg = false;
    MockDrvIrRc5_QueueCommand(124u, true);

    TEST_ASSERT_TRUE(DrvIrRc5_GetCommand(&cmd, &tg));
    TEST_ASSERT_EQUAL_UINT8(124u, cmd);
    TEST_ASSERT_TRUE(tg);
    TEST_ASSERT_FALSE(DrvIrRc5_GetCommand(&cmd, &tg));
}

void test_MockDrvIrRc5_NullArgsKeepFrameQueued(void)
{
    uint8_t cmd = 0u;
    bool tg = true;
    MockDrvIrRc5_QueueCommand(16u, false);

    TEST_ASSERT_FALSE(DrvIrRc5_GetCommand(NULL, &tg));
    TEST_ASSERT_FALSE(DrvIrRc5_GetCommand(&cmd, NULL));
    TEST_ASSERT_TRUE(DrvIrRc5_GetCommand(&cmd, &tg));
    TEST_ASSERT_EQUAL_UINT8(16u, cmd);
    TEST_ASSERT_FALSE(tg);
}

void test_MockDrvIrRc5_InitCountedAndResetClearsAll(void)
{
    uint8_t cmd = 0u;
    bool tg = false;
    DrvIrRc5_Init();
    DrvIrRc5_Init();
    DrvIrRc5_SuspendDecode(true);
    DrvIrRc5_SuspendDecode(false);
    MockDrvIrRc5_QueueCommand(1u, true);
    TEST_ASSERT_EQUAL_UINT8(2u, MockDrvIrRc5_GetInitCount());

    MockDrvIrRc5_Reset();
    TEST_ASSERT_EQUAL_UINT8(0u, MockDrvIrRc5_GetInitCount());
    TEST_ASSERT_FALSE(DrvIrRc5_GetCommand(&cmd, &tg));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_MockDrvIrRc5_NothingQueued_GetCommandFalse);
    RUN_TEST(test_MockDrvIrRc5_QueuedFrameDeliveredOnce);
    RUN_TEST(test_MockDrvIrRc5_NullArgsKeepFrameQueued);
    RUN_TEST(test_MockDrvIrRc5_InitCountedAndResetClearsAll);
    return UNITY_END();
}
