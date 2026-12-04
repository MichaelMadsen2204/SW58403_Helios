/*
 * test_cfg_name_keyboard.c — tastaturets tegnsæt (#10, svar 2026-12-02, GUI-002).
 *
 * Tabellen i cfg er den eneste kilde for både qwerty-tastaturet (gui_name_edit) og valideringen af
 * gemte navne (svc_settings). Testen låser, at den giver præcis det besluttede tegnsæt: A–Z, 0–9,
 * mellemrum, `. + ! ' # % & / ( ) = ? ~ < > $ ; : , - _ ^` og Å Æ Ø (Windows-1252), og at
 * backspace-cellerne står, hvor 1.0 havde dem.
 */
#include "unity.h"
#include "cfg/cfg_name_keyboard.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/* Det besluttede tegnsæt (DAYLOG 2026-12-02, "Svar på de åbne spørgsmål", #10). */
static const char k_Decided[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    "0123456789"
    " .+!'#%&/()=?~<>$;:,-_^"
    "\xC5\xC6\xD8";

void setUp(void)    {}
void tearDown(void) {}

static bool InLayout(char c)
{
    for (uint32_t row = 0u; row < CFG_NAME_KEYBOARD_ROWS; ++row)
    {
        for (uint32_t col = 0u; col < CFG_NAME_KEYBOARD_COLS; ++col)
        {
            if (k_CfgNameKeyboard_Layout[row][col] == c)
            {
                return true;
            }
        }
    }
    return false;
}

void test_CfgNameKeyboard_LayoutHasEveryDecidedCharacter(void)
{
    for (size_t i = 0u; i < (sizeof(k_Decided) - 1u); ++i)
    {
        char msg[32];
        (void)snprintf(msg, sizeof msg, "mangler tegn 0x%02X", (unsigned)(unsigned char)k_Decided[i]);
        TEST_ASSERT_TRUE_MESSAGE(InLayout(k_Decided[i]), msg);
    }
}

void test_CfgNameKeyboard_LayoutHasNoOtherCharacter(void)
{
    for (uint32_t row = 0u; row < CFG_NAME_KEYBOARD_ROWS; ++row)
    {
        for (uint32_t col = 0u; col < CFG_NAME_KEYBOARD_COLS; ++col)
        {
            const char c = k_CfgNameKeyboard_Layout[row][col];
            if ((c == '\0') || (c == CFG_NAME_KEYBOARD_BACKSPACE))
            {
                continue;
            }
            char msg[48];
            (void)snprintf(msg, sizeof msg, "uventet tegn 0x%02X i [%u][%u]", (unsigned)(unsigned char)c,
                           (unsigned)row, (unsigned)col);
            TEST_ASSERT_NOT_NULL_MESSAGE(memchr(k_Decided, c, sizeof(k_Decided) - 1u), msg);
        }
    }
}

/* 1.0 initQwerty: backspace i [2][10] og [5][10]. */
void test_CfgNameKeyboard_BackspaceCellsAsInV10(void)
{
    TEST_ASSERT_EQUAL_CHAR(CFG_NAME_KEYBOARD_BACKSPACE, k_CfgNameKeyboard_Layout[2][10]);
    TEST_ASSERT_EQUAL_CHAR(CFG_NAME_KEYBOARD_BACKSPACE, k_CfgNameKeyboard_Layout[5][10]);
    TEST_ASSERT_EQUAL_CHAR('\b', CFG_NAME_KEYBOARD_BACKSPACE);
}

/* GUI-002: navnefontene (Avenir18, Avenir64) har 0x20–0x7E og 0xC5–0xD8. */
void test_CfgNameKeyboard_EveryCharacterHasGlyph(void)
{
    for (size_t i = 0u; i < (sizeof(k_Decided) - 1u); ++i)
    {
        const unsigned char c = (unsigned char)k_Decided[i];
        TEST_ASSERT_TRUE(((c >= 0x20u) && (c <= 0x7Eu)) || ((c >= 0xC5u) && (c <= 0xD8u)));
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_CfgNameKeyboard_LayoutHasEveryDecidedCharacter);
    RUN_TEST(test_CfgNameKeyboard_LayoutHasNoOtherCharacter);
    RUN_TEST(test_CfgNameKeyboard_BackspaceCellsAsInV10);
    RUN_TEST(test_CfgNameKeyboard_EveryCharacterHasGlyph);
    return UNITY_END();
}
