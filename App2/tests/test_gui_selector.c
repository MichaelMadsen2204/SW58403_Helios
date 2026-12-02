/*
 * test_gui_selector.c — vælgerknapper tegnes ud fra modellen (#17, TST-58): valgt og disabled i en
 * eksklusiv vælger, AV 3/4 som bits, None og handlerens bit-vending. PRD §3.3 GUI-001, §9.39,
 * FR-855.
 */
#include "unity.h"
#include "gui/gui_selector.h"
#include "cfg/cfg_settings.h"

void setUp(void)    {}
void tearDown(void) {}

/* ===== Eksklusiv vælger (GUI-001) ===== */

void test_GuiSelector_ExclusiveSelectedButtonIsDisabled(void)
{
    GuiSelector_Button_t b = GuiSelector_Exclusive(CFG_SETTINGS_IR_FRONT, CFG_SETTINGS_IR_FRONT);
    TEST_ASSERT_TRUE(b.selected);
    TEST_ASSERT_FALSE(b.enabled);
}

void test_GuiSelector_ExclusiveOtherButtonIsEnabledAndUnselected(void)
{
    GuiSelector_Button_t b = GuiSelector_Exclusive(CFG_SETTINGS_IR_FRONT, CFG_SETTINGS_IR_REAR);
    TEST_ASSERT_FALSE(b.selected);
    TEST_ASSERT_TRUE(b.enabled);
}

/* Præcis én knap er valgt for hver modelværdi, fx display-modens seks knapper. */
void test_GuiSelector_ExclusiveExactlyOneSelected(void)
{
    for (uint8_t model = 0u; model <= CFG_SETTINGS_DISPMODE_MAX; ++model)
    {
        uint8_t selected = 0u;
        for (uint8_t btn = 0u; btn <= CFG_SETTINGS_DISPMODE_MAX; ++btn)
        {
            GuiSelector_Button_t b = GuiSelector_Exclusive(model, btn);
            TEST_ASSERT_TRUE(b.selected != b.enabled);
            selected = (uint8_t)(selected + (b.selected ? 1u : 0u));
        }
        TEST_ASSERT_EQUAL_UINT8(1u, selected);
    }
}

/* Visningen er en ren funktion af modellen: samme model giver samme knap, uanset hvor tit den
   tegnes (OnShow og ændring udefra kører ingen handler, §9.39). */
void test_GuiSelector_ExclusiveIsPureFunctionOfModel(void)
{
    GuiSelector_Button_t a = GuiSelector_Exclusive(CFG_SETTINGS_PICKUP_MM, CFG_SETTINGS_PICKUP_MM);
    GuiSelector_Button_t b = GuiSelector_Exclusive(CFG_SETTINGS_PICKUP_MM, CFG_SETTINGS_PICKUP_MM);
    TEST_ASSERT_EQUAL(a.selected, b.selected);
    TEST_ASSERT_EQUAL(a.enabled, b.enabled);
}

/* ===== AV-skærmen (FR-855) ===== */

void test_GuiSelector_AvNothingSelected(void)
{
    uint8_t m = CFG_SETTINGS_AV_NONE;
    TEST_ASSERT_FALSE(GuiSelector_AvInput(m, CFG_SETTINGS_AV_INP3).selected);
    TEST_ASSERT_FALSE(GuiSelector_AvInput(m, CFG_SETTINGS_AV_INP4).selected);
    TEST_ASSERT_TRUE(GuiSelector_AvNone(m).selected);
    TEST_ASSERT_FALSE(GuiSelector_AvNone(m).enabled);
}

/* Input 3 og 4 kan vælges samtidig, og knapperne forbliver enabled (et tryk fravælger). */
void test_GuiSelector_AvBothSelectedTogether(void)
{
    uint8_t m = (uint8_t)(CFG_SETTINGS_AV_INP3 | CFG_SETTINGS_AV_INP4);
    GuiSelector_Button_t b3 = GuiSelector_AvInput(m, CFG_SETTINGS_AV_INP3);
    GuiSelector_Button_t b4 = GuiSelector_AvInput(m, CFG_SETTINGS_AV_INP4);
    TEST_ASSERT_TRUE(b3.selected);
    TEST_ASSERT_TRUE(b3.enabled);
    TEST_ASSERT_TRUE(b4.selected);
    TEST_ASSERT_TRUE(b4.enabled);
    TEST_ASSERT_FALSE(GuiSelector_AvNone(m).selected);
    TEST_ASSERT_TRUE(GuiSelector_AvNone(m).enabled);
}

/* Handleren vender bittet i modellen. Knappen tegnes bagefter ud fra modellen. */
void test_GuiSelector_AvToggleFlipsOnlyThatBit(void)
{
    uint8_t m = CFG_SETTINGS_AV_NONE;
    m = GuiSelector_AvToggle(m, CFG_SETTINGS_AV_INP3);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AV_INP3, m);
    m = GuiSelector_AvToggle(m, CFG_SETTINGS_AV_INP4);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AV_INP3 | CFG_SETTINGS_AV_INP4, m);
    m = GuiSelector_AvToggle(m, CFG_SETTINGS_AV_INP3);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AV_INP4, m);
    TEST_ASSERT_TRUE(GuiSelector_AvInput(m, CFG_SETTINGS_AV_INP4).selected);
    TEST_ASSERT_FALSE(GuiSelector_AvInput(m, CFG_SETTINGS_AV_INP3).selected);
}

void test_GuiSelector_AvToggleIgnoresUnknownBitAndStrayBits(void)
{
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AV_INP3,
                            GuiSelector_AvToggle(CFG_SETTINGS_AV_INP3, 0x04u));
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AV_NONE, GuiSelector_AvToggle(0xF0u, 0x80u));
    TEST_ASSERT_FALSE(GuiSelector_AvInput(0xFFu, 0x04u).selected);
}

/* Fremmede bits i byten tæller ikke som et AV-valg for None. */
void test_GuiSelector_AvNoneIgnoresStrayBits(void)
{
    TEST_ASSERT_TRUE(GuiSelector_AvNone(0xF0u).selected);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_GuiSelector_ExclusiveSelectedButtonIsDisabled);
    RUN_TEST(test_GuiSelector_ExclusiveOtherButtonIsEnabledAndUnselected);
    RUN_TEST(test_GuiSelector_ExclusiveExactlyOneSelected);
    RUN_TEST(test_GuiSelector_ExclusiveIsPureFunctionOfModel);
    RUN_TEST(test_GuiSelector_AvNothingSelected);
    RUN_TEST(test_GuiSelector_AvBothSelectedTogether);
    RUN_TEST(test_GuiSelector_AvToggleFlipsOnlyThatBit);
    RUN_TEST(test_GuiSelector_AvToggleIgnoresUnknownBitAndStrayBits);
    RUN_TEST(test_GuiSelector_AvNoneIgnoresStrayBits);
    return UNITY_END();
}
