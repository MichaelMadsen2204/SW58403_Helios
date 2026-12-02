/*
 * test_gui_action_timeout.c — T_ACTIONVIEW (#17, TST-58): action falder tilbage til simple view
 * efter 6 s uden betjening, kun når simple view er slået til og action vises. Ikke engangs, så et
 * BUSY-afvist skift prøves igen. PRD FR-810, TIM-16. Skabelon: [D333] gui_action_timeout @ fe1787d.
 */
#include "unity.h"
#include "gui/gui_action_timeout.h"

#define T  GUIACTIONTIMEOUT_MS

void setUp(void)    { GuiActionTimeout_Init(); }
void tearDown(void) {}

/* TIM-16: 6 s som 1.0 (app.h:84). */
void test_GuiActionTimeout_IsSixSeconds(void)
{
    TEST_ASSERT_EQUAL_UINT32(6000u, GUIACTIONTIMEOUT_MS);
}

void test_GuiActionTimeout_NotExpiredAfterInit(void)
{
    TEST_ASSERT_FALSE(GuiActionTimeout_IsExpired(T * 10u));
}

void test_GuiActionTimeout_ExpiresAfterSixSecondsWhenEnabledAndArmed(void)
{
    GuiActionTimeout_SetReturnEnabled(true);
    GuiActionTimeout_Arm(1000u);
    TEST_ASSERT_FALSE(GuiActionTimeout_IsExpired(1000u + T - 1u));
    TEST_ASSERT_TRUE(GuiActionTimeout_IsExpired(1000u + T));
}

/* Simple view slået fra: action bliver stående. */
void test_GuiActionTimeout_NeverExpiresWhenSimpleViewDisabled(void)
{
    GuiActionTimeout_SetReturnEnabled(false);
    GuiActionTimeout_Arm(0u);
    TEST_ASSERT_FALSE(GuiActionTimeout_IsExpired(T * 10u));
}

/* Menuen (eller en anden skærm) afarmerer: ingen retur fra menuen. */
void test_GuiActionTimeout_NeverExpiresWhenDisarmed(void)
{
    GuiActionTimeout_SetReturnEnabled(true);
    GuiActionTimeout_Arm(0u);
    GuiActionTimeout_Disarm();
    TEST_ASSERT_FALSE(GuiActionTimeout_IsExpired(T * 10u));
}

void test_GuiActionTimeout_ActivityRestartsCountdown(void)
{
    GuiActionTimeout_SetReturnEnabled(true);
    GuiActionTimeout_Arm(0u);
    GuiActionTimeout_NoteActivity(5000u);
    TEST_ASSERT_FALSE(GuiActionTimeout_IsExpired(5000u + T - 1u));
    TEST_ASSERT_TRUE(GuiActionTimeout_IsExpired(5000u + T));
}

/* Aktivitet uden armering ændrer intet: næste Arm sætter starttiden. */
void test_GuiActionTimeout_ActivityIgnoredWhileDisarmed(void)
{
    GuiActionTimeout_SetReturnEnabled(true);
    GuiActionTimeout_NoteActivity(50000u);
    GuiActionTimeout_Arm(100u);
    TEST_ASSERT_TRUE(GuiActionTimeout_IsExpired(100u + T));
}

/* [D333] #192: ikke engangs. Et BUSY-afvist skift prøves igen næste tick. */
void test_GuiActionTimeout_StaysExpiredUntilDisarmed(void)
{
    GuiActionTimeout_SetReturnEnabled(true);
    GuiActionTimeout_Arm(0u);
    TEST_ASSERT_TRUE(GuiActionTimeout_IsExpired(T));
    TEST_ASSERT_TRUE(GuiActionTimeout_IsExpired(T + 10u));
    GuiActionTimeout_Disarm();
    TEST_ASSERT_FALSE(GuiActionTimeout_IsExpired(T + 20u));
}

void test_GuiActionTimeout_IsWrapSafe(void)
{
    uint32_t start = 0xFFFFFFFFu - 1000u;
    GuiActionTimeout_SetReturnEnabled(true);
    GuiActionTimeout_Arm(start);
    TEST_ASSERT_FALSE(GuiActionTimeout_IsExpired(start + T - 1u));
    TEST_ASSERT_TRUE(GuiActionTimeout_IsExpired(start + T));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_GuiActionTimeout_IsSixSeconds);
    RUN_TEST(test_GuiActionTimeout_NotExpiredAfterInit);
    RUN_TEST(test_GuiActionTimeout_ExpiresAfterSixSecondsWhenEnabledAndArmed);
    RUN_TEST(test_GuiActionTimeout_NeverExpiresWhenSimpleViewDisabled);
    RUN_TEST(test_GuiActionTimeout_NeverExpiresWhenDisarmed);
    RUN_TEST(test_GuiActionTimeout_ActivityRestartsCountdown);
    RUN_TEST(test_GuiActionTimeout_ActivityIgnoredWhileDisarmed);
    RUN_TEST(test_GuiActionTimeout_StaysExpiredUntilDisarmed);
    RUN_TEST(test_GuiActionTimeout_IsWrapSafe);
    return UNITY_END();
}
