/*
 * test_gui_autostby_overlay.c — navigationen for Auto Standby-advarslen (#17, TST-58): vis ved
 * stigende kant, action ved faldende kant, menu-exit ved annullering i menuen (§9.36), ingen
 * menu-exit ved udløb, gentagelse efter BUSY og nedtælling kun ved ændring. PRD FR-816, FR-882.
 */
#include "unity.h"
#include "gui/gui_autostby_overlay.h"

#define WARN      true
#define NO_WARN   false
#define EXPIRED   true
#define NOT_EXPIRED false
#define MENU      true
#define NO_MENU   false

void setUp(void)    { GuiAutostbyOverlay_Init(); }
void tearDown(void) {}

static void ShowConfirmed(bool menuOpen)
{
    TEST_ASSERT_EQUAL(GUIAUTOSTBYOVL_ACTION_SHOW, GuiAutostbyOverlay_GetAction(WARN, NOT_EXPIRED));
    GuiAutostbyOverlay_Confirm(GUIAUTOSTBYOVL_ACTION_SHOW, menuOpen);
}

void test_GuiAutostbyOverlay_NothingWithoutWarning(void)
{
    TEST_ASSERT_EQUAL(GUIAUTOSTBYOVL_ACTION_NONE, GuiAutostbyOverlay_GetAction(NO_WARN, NOT_EXPIRED));
    TEST_ASSERT_FALSE(GuiAutostbyOverlay_IsShown());
}

void test_GuiAutostbyOverlay_RisingEdgeShowsOverlay(void)
{
    ShowConfirmed(NO_MENU);
    TEST_ASSERT_TRUE(GuiAutostbyOverlay_IsShown());
    TEST_ASSERT_EQUAL(GUIAUTOSTBYOVL_ACTION_NONE, GuiAutostbyOverlay_GetAction(WARN, NOT_EXPIRED));
}

/* [D333] #192: uden kvittering (BUSY) kommer samme handling igen næste tick. */
void test_GuiAutostbyOverlay_UnconfirmedShowIsRepeated(void)
{
    TEST_ASSERT_EQUAL(GUIAUTOSTBYOVL_ACTION_SHOW, GuiAutostbyOverlay_GetAction(WARN, NOT_EXPIRED));
    TEST_ASSERT_EQUAL(GUIAUTOSTBYOVL_ACTION_SHOW, GuiAutostbyOverlay_GetAction(WARN, NOT_EXPIRED));
    TEST_ASSERT_FALSE(GuiAutostbyOverlay_IsShown());
}

/* FR-816: annullering uden menu viser action. */
void test_GuiAutostbyOverlay_CancelShowsAction(void)
{
    ShowConfirmed(NO_MENU);
    TEST_ASSERT_EQUAL(GUIAUTOSTBYOVL_ACTION_EXIT_TO_ACTION,
                      GuiAutostbyOverlay_GetAction(NO_WARN, NOT_EXPIRED));
    GuiAutostbyOverlay_Confirm(GUIAUTOSTBYOVL_ACTION_EXIT_TO_ACTION, NO_MENU);
    TEST_ASSERT_FALSE(GuiAutostbyOverlay_IsShown());
    TEST_ASSERT_EQUAL(GUIAUTOSTBYOVL_ACTION_NONE, GuiAutostbyOverlay_GetAction(NO_WARN, NOT_EXPIRED));
}

/* §9.36: var menuen åben, da overlayet kom, går annulleringen ud via menu-exit. Menu-tilstanden
   huskes fra visningen, for under overlayet er menuen ikke den aktuelle skærm. */
void test_GuiAutostbyOverlay_CancelFromMenuRunsMenuExit(void)
{
    ShowConfirmed(MENU);
    TEST_ASSERT_EQUAL(GUIAUTOSTBYOVL_ACTION_EXIT_VIA_MENU,
                      GuiAutostbyOverlay_GetAction(NO_WARN, NOT_EXPIRED));
    GuiAutostbyOverlay_Confirm(GUIAUTOSTBYOVL_ACTION_EXIT_VIA_MENU, NO_MENU);
    TEST_ASSERT_FALSE(GuiAutostbyOverlay_IsShown());
}

/* Udløb: sluk ejer skærmen. Ingen menu-exit, så mute ikke hæves midt i sluk. */
void test_GuiAutostbyOverlay_ExpiryFromMenuSkipsMenuExit(void)
{
    ShowConfirmed(MENU);
    TEST_ASSERT_EQUAL(GUIAUTOSTBYOVL_ACTION_EXIT_TO_ACTION,
                      GuiAutostbyOverlay_GetAction(NO_WARN, EXPIRED));
}

/* [D333] #192 hul 1: en BUSY-afvist exit gentages. */
void test_GuiAutostbyOverlay_UnconfirmedExitIsRepeated(void)
{
    ShowConfirmed(MENU);
    (void)GuiAutostbyOverlay_GetAction(NO_WARN, NOT_EXPIRED);
    TEST_ASSERT_TRUE(GuiAutostbyOverlay_IsShown());
    TEST_ASSERT_EQUAL(GUIAUTOSTBYOVL_ACTION_EXIT_VIA_MENU,
                      GuiAutostbyOverlay_GetAction(NO_WARN, NOT_EXPIRED));
}

/* En ny advarsel efter en annullering i menuen husker ikke den gamle menu-tilstand. */
void test_GuiAutostbyOverlay_MenuStateIsClearedAfterExit(void)
{
    ShowConfirmed(MENU);
    GuiAutostbyOverlay_Confirm(GUIAUTOSTBYOVL_ACTION_EXIT_VIA_MENU, NO_MENU);
    ShowConfirmed(NO_MENU);
    TEST_ASSERT_EQUAL(GUIAUTOSTBYOVL_ACTION_EXIT_TO_ACTION,
                      GuiAutostbyOverlay_GetAction(NO_WARN, NOT_EXPIRED));
}

/* NFR-020: widgetet skrives kun, når sekundtallet ændres. Første gang efter SHOW altid. */
void test_GuiAutostbyOverlay_SecondsChangedOnlyOnChange(void)
{
    ShowConfirmed(NO_MENU);
    TEST_ASSERT_TRUE(GuiAutostbyOverlay_TakeSecondsChanged(30u));
    TEST_ASSERT_FALSE(GuiAutostbyOverlay_TakeSecondsChanged(30u));
    TEST_ASSERT_TRUE(GuiAutostbyOverlay_TakeSecondsChanged(29u));
    TEST_ASSERT_FALSE(GuiAutostbyOverlay_TakeSecondsChanged(29u));
}

void test_GuiAutostbyOverlay_NewShowForcesFirstSecondsUpdate(void)
{
    ShowConfirmed(NO_MENU);
    TEST_ASSERT_TRUE(GuiAutostbyOverlay_TakeSecondsChanged(30u));
    GuiAutostbyOverlay_Confirm(GUIAUTOSTBYOVL_ACTION_EXIT_TO_ACTION, NO_MENU);
    ShowConfirmed(NO_MENU);
    TEST_ASSERT_TRUE(GuiAutostbyOverlay_TakeSecondsChanged(30u));
}

void test_GuiAutostbyOverlay_ConfirmNoneIsIgnored(void)
{
    GuiAutostbyOverlay_Confirm(GUIAUTOSTBYOVL_ACTION_NONE, MENU);
    TEST_ASSERT_FALSE(GuiAutostbyOverlay_IsShown());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_GuiAutostbyOverlay_NothingWithoutWarning);
    RUN_TEST(test_GuiAutostbyOverlay_RisingEdgeShowsOverlay);
    RUN_TEST(test_GuiAutostbyOverlay_UnconfirmedShowIsRepeated);
    RUN_TEST(test_GuiAutostbyOverlay_CancelShowsAction);
    RUN_TEST(test_GuiAutostbyOverlay_CancelFromMenuRunsMenuExit);
    RUN_TEST(test_GuiAutostbyOverlay_ExpiryFromMenuSkipsMenuExit);
    RUN_TEST(test_GuiAutostbyOverlay_UnconfirmedExitIsRepeated);
    RUN_TEST(test_GuiAutostbyOverlay_MenuStateIsClearedAfterExit);
    RUN_TEST(test_GuiAutostbyOverlay_SecondsChangedOnlyOnChange);
    RUN_TEST(test_GuiAutostbyOverlay_NewShowForcesFirstSecondsUpdate);
    RUN_TEST(test_GuiAutostbyOverlay_ConfirmNoneIsIgnored);
    return UNITY_END();
}
