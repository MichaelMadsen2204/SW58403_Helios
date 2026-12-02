/*
 * test_gui_name_edit.c — redigering af et inputnavn (#17, TST-58): tastaturopslag i 1.0's layout,
 * '%' som almindeligt tegn (§9.28), grænsen på 8 tegn, backspace, mellemrum, input 1–11, tomt navn
 * gemmes ikke, og tastaturets tegn har glyffer i Avenir18 og Avenir64 (GUI-002).
 * Skabelon: [D333] tests/test_gui_name_edit.c @ fe1787d.
 */
#include "unity.h"
#include "gui/gui_name_edit.h"
#include "gui/gui_text.h"

#include <string.h>

#define ROW_QWERTY   0u
#define COL_Q        0u
#define COL_W        1u
#define ROW_BACKSP   2u
#define COL_BACKSP   10u
#define ROW_ZXC      2u
#define COL_Z        1u
#define ROW_SYMBOL   4u
#define COL_PERCENT  3u
#define COL_S_ROW1   1u    /* 'S' i række 1 */

void setUp(void)    { GuiNameEdit_Init(); }
void tearDown(void) {}

void test_GuiNameEdit_InitIsEmpty(void)
{
    TEST_ASSERT_EQUAL_UINT8(0u, GuiNameEdit_GetCount());
    TEST_ASSERT_EQUAL_STRING("", GuiNameEdit_GetText());
    TEST_ASSERT_EQUAL_UINT8(0u, GuiNameEdit_GetTargetInput());
    TEST_ASSERT_FALSE(GuiNameEdit_CanCommit());
}

void test_GuiNameEdit_BeginCopiesInitialAndTarget(void)
{
    GuiNameEdit_Begin(7u, "USB");
    TEST_ASSERT_EQUAL_UINT8(7u, GuiNameEdit_GetTargetInput());
    TEST_ASSERT_EQUAL_UINT8(3u, GuiNameEdit_GetCount());
    TEST_ASSERT_EQUAL_STRING("USB", GuiNameEdit_GetText());
}

/* Navnet i cfg_settings er 8 bytes uden NUL: kopien stopper ved 8. */
void test_GuiNameEdit_BeginTruncatesToEight(void)
{
    GuiNameEdit_Begin(1u, "ABCDEFGHIJ");
    TEST_ASSERT_EQUAL_UINT8(GUINAMEEDIT_MAX_LEN, GuiNameEdit_GetCount());
    TEST_ASSERT_EQUAL_STRING("ABCDEFGH", GuiNameEdit_GetText());
}

void test_GuiNameEdit_BeginNullGivesEmpty(void)
{
    GuiNameEdit_Begin(3u, NULL);
    TEST_ASSERT_EQUAL_UINT8(3u, GuiNameEdit_GetTargetInput());
    TEST_ASSERT_EQUAL_STRING("", GuiNameEdit_GetText());
}

/* Helios har 11 input (FR-200): input 11 kan omdøbes, 0 og 12 kan ikke. */
void test_GuiNameEdit_TargetCoversElevenInputs(void)
{
    GuiNameEdit_Begin(11u, "X");
    TEST_ASSERT_EQUAL_UINT8(11u, GuiNameEdit_GetTargetInput());
    GuiNameEdit_Begin(0u, "X");
    TEST_ASSERT_EQUAL_UINT8(0u, GuiNameEdit_GetTargetInput());
    GuiNameEdit_Begin(12u, "X");
    TEST_ASSERT_EQUAL_UINT8(0u, GuiNameEdit_GetTargetInput());
}

void test_GuiNameEdit_KeyAppendsFromLayout(void)
{
    GuiNameEdit_Begin(1u, NULL);
    TEST_ASSERT_EQUAL(GUINAMEEDIT_CHANGED, GuiNameEdit_Key(ROW_QWERTY, COL_Q));
    TEST_ASSERT_EQUAL(GUINAMEEDIT_CHANGED, GuiNameEdit_Key(ROW_QWERTY, COL_W));
    TEST_ASSERT_EQUAL_STRING("QW", GuiNameEdit_GetText());
}

/* §9.28: tastaturet giver stadig '%', og det er et almindeligt tegn i navnet. Vist via gui_text
   bliver det stående som '%', ikke tolket som format. */
void test_GuiNameEdit_PercentKeyIsOrdinaryCharacter(void)
{
    GuiNameEdit_Begin(2u, "CD");
    TEST_ASSERT_EQUAL(GUINAMEEDIT_CHANGED, GuiNameEdit_Key(ROW_SYMBOL, COL_PERCENT));
    TEST_ASSERT_EQUAL(GUINAMEEDIT_CHANGED, GuiNameEdit_Key(1u, COL_S_ROW1));
    TEST_ASSERT_EQUAL_STRING("CD%S", GuiNameEdit_GetText());

    char shown[GUINAMEEDIT_MAX_LEN + 1u];
    (void)GuiText_CopyName(shown, GUITEXT_CAPACITY(shown), GuiNameEdit_GetText(), GUINAMEEDIT_MAX_LEN);
    TEST_ASSERT_EQUAL_STRING("CD%S", shown);
}

/* 1.0's layout: Å [0][10], Æ [1][9], Ø [1][10] virker allerede i 1.0 (Windows-1252). */
void test_GuiNameEdit_DanishKeysAppendSingleBytes(void)
{
    GuiNameEdit_Begin(1u, NULL);
    TEST_ASSERT_EQUAL(GUINAMEEDIT_CHANGED, GuiNameEdit_Key(0u, 10u));
    TEST_ASSERT_EQUAL(GUINAMEEDIT_CHANGED, GuiNameEdit_Key(1u, 9u));
    TEST_ASSERT_EQUAL(GUINAMEEDIT_CHANGED, GuiNameEdit_Key(1u, 10u));
    TEST_ASSERT_EQUAL_STRING("\xC5\xC6\xD8", GuiNameEdit_GetText());
    TEST_ASSERT_EQUAL_UINT8(3u, GuiNameEdit_GetCount());
}

void test_GuiNameEdit_EmptyAndOutOfRangeCellsAreNoOp(void)
{
    GuiNameEdit_Begin(1u, NULL);
    TEST_ASSERT_EQUAL(GUINAMEEDIT_NONE, GuiNameEdit_Key(6u, 0u));
    TEST_ASSERT_EQUAL(GUINAMEEDIT_NONE, GuiNameEdit_Key(0u, 11u));
    TEST_ASSERT_EQUAL(GUINAMEEDIT_NONE, GuiNameEdit_Key(99u, 0u));
    TEST_ASSERT_EQUAL(GUINAMEEDIT_NONE, GuiNameEdit_Key(0u, 99u));
    TEST_ASSERT_EQUAL_UINT8(0u, GuiNameEdit_GetCount());
}

/* Backspace-cellerne er [2][10] og [5][10] (1.0 initQwerty). */
void test_GuiNameEdit_BackspaceCellsDeleteLast(void)
{
    GuiNameEdit_Begin(1u, "ABC");
    TEST_ASSERT_EQUAL(GUINAMEEDIT_CHANGED, GuiNameEdit_Key(ROW_BACKSP, COL_BACKSP));
    TEST_ASSERT_EQUAL(GUINAMEEDIT_CHANGED, GuiNameEdit_Key(5u, 10u));
    TEST_ASSERT_EQUAL_STRING("A", GuiNameEdit_GetText());
}

void test_GuiNameEdit_BackspaceOnEmptyIsNoOp(void)
{
    GuiNameEdit_Begin(1u, NULL);
    TEST_ASSERT_EQUAL(GUINAMEEDIT_NONE, GuiNameEdit_Key(ROW_BACKSP, COL_BACKSP));
}

void test_GuiNameEdit_AppendStopsAtEight(void)
{
    GuiNameEdit_Begin(1u, "ABCDEFGH");
    TEST_ASSERT_EQUAL(GUINAMEEDIT_NONE, GuiNameEdit_Key(ROW_ZXC, COL_Z));
    TEST_ASSERT_FALSE(GuiNameEdit_Space());
    TEST_ASSERT_EQUAL_STRING("ABCDEFGH", GuiNameEdit_GetText());
}

void test_GuiNameEdit_SpaceAppendsBlank(void)
{
    GuiNameEdit_Begin(1u, "A");
    TEST_ASSERT_TRUE(GuiNameEdit_Space());
    TEST_ASSERT_EQUAL_STRING("A ", GuiNameEdit_GetText());
}

/* 1.0 (Screen_Qwerty_Keypad.c:118-129): OK med et tomt navn beholder det gamle navn. */
void test_GuiNameEdit_EmptyNameCannotBeCommitted(void)
{
    GuiNameEdit_Begin(4u, "A");
    TEST_ASSERT_TRUE(GuiNameEdit_CanCommit());
    (void)GuiNameEdit_Key(ROW_BACKSP, COL_BACKSP);
    TEST_ASSERT_FALSE(GuiNameEdit_CanCommit());
}

void test_GuiNameEdit_NoSessionCannotBeCommitted(void)
{
    GuiNameEdit_Begin(0u, "ABC");
    TEST_ASSERT_FALSE(GuiNameEdit_CanCommit());
}

/* GUI-002: inputnavne vises med Avenir18 og Avenir64, som har 0x20–0x7E og 0xC5–0xD8 (PRD §3.3).
   Alle tegn, tastaturet kan give, skal ligge i de intervaller. */
void test_GuiNameEdit_AllKeysAreCoveredByNameFonts(void)
{
    for (uint32_t row = 0u; row < 7u; ++row)
    {
        for (uint32_t col = 0u; col < 12u; ++col)
        {
            GuiNameEdit_Begin(1u, NULL);
            if (GuiNameEdit_Key(row, col) != GUINAMEEDIT_CHANGED)
            {
                continue;   /* tom celle eller backspace */
            }
            unsigned char c = (unsigned char)GuiNameEdit_GetText()[0];
            TEST_ASSERT_TRUE_MESSAGE(((c >= 0x20u) && (c <= 0x7Eu)) || ((c >= 0xC5u) && (c <= 0xD8u)),
                                     "tastaturtegn uden glyf i navnefontene");
        }
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_GuiNameEdit_InitIsEmpty);
    RUN_TEST(test_GuiNameEdit_BeginCopiesInitialAndTarget);
    RUN_TEST(test_GuiNameEdit_BeginTruncatesToEight);
    RUN_TEST(test_GuiNameEdit_BeginNullGivesEmpty);
    RUN_TEST(test_GuiNameEdit_TargetCoversElevenInputs);
    RUN_TEST(test_GuiNameEdit_KeyAppendsFromLayout);
    RUN_TEST(test_GuiNameEdit_PercentKeyIsOrdinaryCharacter);
    RUN_TEST(test_GuiNameEdit_DanishKeysAppendSingleBytes);
    RUN_TEST(test_GuiNameEdit_EmptyAndOutOfRangeCellsAreNoOp);
    RUN_TEST(test_GuiNameEdit_BackspaceCellsDeleteLast);
    RUN_TEST(test_GuiNameEdit_BackspaceOnEmptyIsNoOp);
    RUN_TEST(test_GuiNameEdit_AppendStopsAtEight);
    RUN_TEST(test_GuiNameEdit_SpaceAppendsBlank);
    RUN_TEST(test_GuiNameEdit_EmptyNameCannotBeCommitted);
    RUN_TEST(test_GuiNameEdit_NoSessionCannotBeCommitted);
    RUN_TEST(test_GuiNameEdit_AllKeysAreCoveredByNameFonts);
    return UNITY_END();
}
