/*
 * test_gui_text.c — skærmenes tekster uden Legato (#17, TST-58): '%' i et inputnavn er data
 * (§9.28), kapacitet afledt af bufferen (NFR-021), display-modes (FR-811), Auto Standby og
 * nedtælling (FR-815, FR-816) og fontdækning (GUI-002).
 */
#include "unity.h"
#include "gui/gui_text.h"
#include "cfg/cfg_product.h"
#include "cfg/cfg_settings.h"

#include <stdbool.h>
#include <string.h>

void setUp(void)    {}
void tearDown(void) {}

/* ===== §9.28: inputnavne er data ===== */

/* 1.0: sprintf(buf, inpNames[...]) tolkede '%s' som format. Her vises navnet, som det står. */
void test_GuiText_PercentInNameIsCopiedLiterally(void)
{
    char out[16];
    const char name[CFG_SETTINGS_NAME_LEN] = { 'C', 'D', '%', 's', '%', 'n', '%', '%' };
    TEST_ASSERT_EQUAL_size_t(8u, GuiText_CopyName(out, sizeof out, name, CFG_SETTINGS_NAME_LEN));
    TEST_ASSERT_EQUAL_STRING("CD%s%n%%", out);
}

/* EEPROM-navnet er 8 bytes uden NUL. Kopien stopper ved nameMax og terminerer selv. */
void test_GuiText_NameWithoutTerminatorStopsAtEight(void)
{
    char out[16];
    memset(out, 'x', sizeof out);
    const char block[CFG_SETTINGS_NAME_LEN + 2u] = { 'A','B','C','D','E','F','G','H','Z','Z' };
    TEST_ASSERT_EQUAL_size_t(8u, GuiText_CopyName(out, sizeof out, block, CFG_SETTINGS_NAME_LEN));
    TEST_ASSERT_EQUAL_STRING("ABCDEFGH", out);
}

void test_GuiText_NameStopsAtNul(void)
{
    char out[16];
    TEST_ASSERT_EQUAL_size_t(3u, GuiText_CopyName(out, sizeof out, "USB", CFG_SETTINGS_NAME_LEN));
    TEST_ASSERT_EQUAL_STRING("USB", out);
}

/* Bufferen er grænsen: ingen skrivning ud over den, og altid NUL. */
void test_GuiText_NameIsClippedToBuffer(void)
{
    struct { char out[5]; char guard; } b = { { 'x', 'x', 'x', 'x', 'x' }, 'G' };
    TEST_ASSERT_EQUAL_size_t(4u, GuiText_CopyName(b.out, sizeof b.out, "%%%%%%%%",
                                                  CFG_SETTINGS_NAME_LEN));
    TEST_ASSERT_EQUAL_STRING("%%%%", b.out);
    TEST_ASSERT_EQUAL_CHAR('G', b.guard);
}

void test_GuiText_NameNullArgumentsAreSafe(void)
{
    char out[4] = { 'x', 'x', 'x', 'x' };
    TEST_ASSERT_EQUAL_size_t(0u, GuiText_CopyName(NULL, 4u, "AB", 2u));
    TEST_ASSERT_EQUAL_size_t(0u, GuiText_CopyName(out, 0u, "AB", 2u));
    TEST_ASSERT_EQUAL_CHAR('x', out[0]);
    TEST_ASSERT_EQUAL_size_t(0u, GuiText_CopyName(out, sizeof out, NULL, 2u));
    TEST_ASSERT_EQUAL_STRING("", out);
}

/* Danske bogstaver (Windows-1252, ét byte hver) kopieres uændret. */
void test_GuiText_NameKeepsDanishBytes(void)
{
    char out[16];
    (void)GuiText_CopyName(out, sizeof out, "\xC6\xD8\xC5", CFG_SETTINGS_NAME_LEN);
    TEST_ASSERT_EQUAL_STRING("\xC6\xD8\xC5", out);
}

/* ===== NFR-021: kapacitet afledt af bufferen ===== */

/* 1.0 gav kapaciteten 16 til buffere på 8 og 9 elementer. Makroen giver bufferens egen længde,
   også for 4-byte-elementer som leChar. */
void test_GuiText_CapacityIsElementCount(void)
{
    uint32_t leCharLike[9];
    char     plain[8];
    TEST_ASSERT_EQUAL_size_t(9u, GUITEXT_CAPACITY(leCharLike));
    TEST_ASSERT_EQUAL_size_t(8u, GUITEXT_CAPACITY(plain));
    (void)leCharLike;
    (void)plain;
}

/* Et inputnavn (8 tegn) og den længste mode-tekst ("AUTO OFF") passer i en buffer på 9. */
void test_GuiText_LongestTextsFitNineElementBuffer(void)
{
    char buf[CFG_SETTINGS_NAME_LEN + 1u];
    TEST_ASSERT_EQUAL_size_t(8u, GuiText_CopyName(buf, GUITEXT_CAPACITY(buf), "12345678", 8u));
    TEST_ASSERT_TRUE(strlen(GuiText_DispMode(CFG_PRODUCT_DISPMODE_AUTO_OFF)) < GUITEXT_CAPACITY(buf));
}

/* ===== Display-modes (FR-811, 1.0 ui_globals.c:54-59) ===== */

void test_GuiText_DispModeTextsAreFromV10(void)
{
    TEST_ASSERT_EQUAL_STRING("100%",     GuiText_DispMode(CFG_PRODUCT_DISPMODE_100));
    TEST_ASSERT_EQUAL_STRING("75%",      GuiText_DispMode(CFG_PRODUCT_DISPMODE_75));
    TEST_ASSERT_EQUAL_STRING("50%",      GuiText_DispMode(CFG_PRODUCT_DISPMODE_50));
    TEST_ASSERT_EQUAL_STRING("25%",      GuiText_DispMode(CFG_PRODUCT_DISPMODE_25));
    TEST_ASSERT_EQUAL_STRING("AUTO OFF", GuiText_DispMode(CFG_PRODUCT_DISPMODE_AUTO_OFF));
    TEST_ASSERT_EQUAL_STRING("AUTO DIM", GuiText_DispMode(CFG_PRODUCT_DISPMODE_AUTO_DIM));
}

void test_GuiText_DispModeMasksSimpleViewBitAndClampsInvalid(void)
{
    TEST_ASSERT_EQUAL_STRING("AUTO DIM",
        GuiText_DispMode((uint8_t)(CFG_PRODUCT_DISPMODE_AUTO_DIM | CFG_SETTINGS_DISP_SIMPLEVIEW_BIT)));
    TEST_ASSERT_EQUAL_STRING("100%", GuiText_DispMode(6u));
    TEST_ASSERT_EQUAL_STRING("100%", GuiText_DispMode(0x7Fu));
}

/* GUI-002: display-moden vises med avenir48, som har 0x20 og 0x23–0x5A (PRD §3.3). */
void test_GuiText_DispModeTextsAreCoveredByAvenir48(void)
{
    for (uint8_t m = 0u; m < CFG_PRODUCT_DISPMODE_COUNT; ++m)
    {
        const char* t = GuiText_DispMode(m);
        for (size_t i = 0u; t[i] != '\0'; ++i)
        {
            unsigned char c = (unsigned char)t[i];
            TEST_ASSERT_TRUE_MESSAGE((c == 0x20u) || ((c >= 0x23u) && (c <= 0x5Au)),
                                     "tegn uden glyf i avenir48");
        }
    }
}

/* ===== Auto Standby (FR-815) og nedtælling (FR-816) ===== */

void test_GuiText_AutoStandbyOffAndHours(void)
{
    char buf[8];
    TEST_ASSERT_EQUAL_size_t(3u, GuiText_AutoStandby(buf, sizeof buf, 0u));
    TEST_ASSERT_EQUAL_STRING("OFF", buf);
    (void)GuiText_AutoStandby(buf, sizeof buf, 1u);
    TEST_ASSERT_EQUAL_STRING("1 h", buf);
    TEST_ASSERT_EQUAL_size_t(4u, GuiText_AutoStandby(buf, sizeof buf, 10u));
    TEST_ASSERT_EQUAL_STRING("10 h", buf);
}

/* Over 10 er OFF, som app_standby normaliserer. */
void test_GuiText_AutoStandbyAboveMaxIsOff(void)
{
    char buf[8];
    (void)GuiText_AutoStandby(buf, sizeof buf, 11u);
    TEST_ASSERT_EQUAL_STRING("OFF", buf);
    (void)GuiText_AutoStandby(buf, sizeof buf, 0xFFu);
    TEST_ASSERT_EQUAL_STRING("OFF", buf);
}

void test_GuiText_AutoStandbyIsClippedToBuffer(void)
{
    char buf[3];
    TEST_ASSERT_EQUAL_size_t(2u, GuiText_AutoStandby(buf, sizeof buf, 10u));
    TEST_ASSERT_EQUAL_STRING("10", buf);
    TEST_ASSERT_EQUAL_size_t(0u, GuiText_AutoStandby(NULL, 3u, 1u));
}

void test_GuiText_SecondsCountdown(void)
{
    char buf[8];
    TEST_ASSERT_EQUAL_size_t(2u, GuiText_Seconds(buf, sizeof buf, 30u));
    TEST_ASSERT_EQUAL_STRING("30", buf);
    (void)GuiText_Seconds(buf, sizeof buf, 1u);
    TEST_ASSERT_EQUAL_STRING("1", buf);
    TEST_ASSERT_EQUAL_size_t(0u, GuiText_Seconds(buf, 0u, 1u));
}

/* GUI-002 ([D333] #115): hver dynamisk tekst låses til sit tegnsæt, så fonten i #21 kan få et
   interval, der dækker det. Auto Standby: "OFF", "1 h" … "10 h". */
static bool InSet(const char* text, const char* allowed)
{
    for (size_t i = 0u; text[i] != '\0'; ++i)
    {
        if (strchr(allowed, text[i]) == NULL)
        {
            return false;
        }
    }
    return true;
}

void test_GuiText_AutoStandbyCharsetIsLocked(void)
{
    char buf[8];
    for (uint16_t h = 0u; h <= 0xFFu; ++h)
    {
        (void)GuiText_AutoStandby(buf, sizeof buf, (uint8_t)h);
        TEST_ASSERT_TRUE_MESSAGE(InSet(buf, GUITEXT_AUTOSTBY_CHARSET), buf);
    }
}

/* Nedtællingen: kun cifre. */
void test_GuiText_SecondsCharsetIsLocked(void)
{
    char buf[12];
    const uint32_t samples[] = { 0u, 1u, 9u, 10u, 29u, 30u, 0xFFFFFFFFu };
    for (size_t i = 0u; i < (sizeof samples / sizeof samples[0]); ++i)
    {
        (void)GuiText_Seconds(buf, sizeof buf, samples[i]);
        TEST_ASSERT_TRUE_MESSAGE(InSet(buf, GUITEXT_SECONDS_CHARSET), buf);
    }
}

/* Display-modens tegnsæt er det, avenir48 dækker (se testen ovenfor). */
void test_GuiText_DispModeCharsetIsLocked(void)
{
    for (uint8_t m = 0u; m < CFG_PRODUCT_DISPMODE_COUNT; ++m)
    {
        TEST_ASSERT_TRUE(InSet(GuiText_DispMode(m), GUITEXT_DISPMODE_CHARSET));
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_GuiText_PercentInNameIsCopiedLiterally);
    RUN_TEST(test_GuiText_NameWithoutTerminatorStopsAtEight);
    RUN_TEST(test_GuiText_NameStopsAtNul);
    RUN_TEST(test_GuiText_NameIsClippedToBuffer);
    RUN_TEST(test_GuiText_NameNullArgumentsAreSafe);
    RUN_TEST(test_GuiText_NameKeepsDanishBytes);
    RUN_TEST(test_GuiText_CapacityIsElementCount);
    RUN_TEST(test_GuiText_LongestTextsFitNineElementBuffer);
    RUN_TEST(test_GuiText_DispModeTextsAreFromV10);
    RUN_TEST(test_GuiText_DispModeMasksSimpleViewBitAndClampsInvalid);
    RUN_TEST(test_GuiText_DispModeTextsAreCoveredByAvenir48);
    RUN_TEST(test_GuiText_AutoStandbyOffAndHours);
    RUN_TEST(test_GuiText_AutoStandbyAboveMaxIsOff);
    RUN_TEST(test_GuiText_AutoStandbyIsClippedToBuffer);
    RUN_TEST(test_GuiText_SecondsCountdown);
    RUN_TEST(test_GuiText_AutoStandbyCharsetIsLocked);
    RUN_TEST(test_GuiText_SecondsCharsetIsLocked);
    RUN_TEST(test_GuiText_DispModeCharsetIsLocked);
    return UNITY_END();
}
