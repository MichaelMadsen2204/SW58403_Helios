#include "gfx/legato/generated/screen/le_gen_screen_systemErrorScreen.h"

// screen member widget declarations
static leWidget* root0;

leWidget* systemErrorScreen_backGroundPanel;
leLabelWidget* systemErrorScreen_line1Label;
leLabelWidget* systemErrorScreen_titleLabel;
leLabelWidget* systemErrorScreen_line2Label;
leLabelWidget* systemErrorScreen_codeTitleLabel;
leLabelWidget* systemErrorScreen_codesLabel;
leButtonWidget* systemErrorScreen_okButton;

static leBool initialized = LE_FALSE;
static leBool showing = LE_FALSE;

leResult screenInit_systemErrorScreen(void)
{
    if(initialized == LE_TRUE)
        return LE_FAILURE;

    initialized = LE_TRUE;

    return LE_SUCCESS;
}

leResult screenShow_systemErrorScreen(void)
{
    if(showing == LE_TRUE)
        return LE_FAILURE;

    // layer 0
    root0 = leWidget_New();
    root0->fn->setSize(root0, 480, 272);
    root0->fn->setBackgroundType(root0, LE_WIDGET_BACKGROUND_NONE);
    root0->fn->setMargins(root0, 0, 0, 0, 0);
    root0->flags |= LE_WIDGET_IGNOREEVENTS;
    root0->flags |= LE_WIDGET_IGNOREPICK;

    systemErrorScreen_backGroundPanel = leWidget_New();
    systemErrorScreen_backGroundPanel->fn->setPosition(systemErrorScreen_backGroundPanel, 0, 0);
    systemErrorScreen_backGroundPanel->fn->setSize(systemErrorScreen_backGroundPanel, 480, 272);
    systemErrorScreen_backGroundPanel->fn->setScheme(systemErrorScreen_backGroundPanel, &BlackScheme);
    root0->fn->addChild(root0, (leWidget*)systemErrorScreen_backGroundPanel);

    systemErrorScreen_line1Label = leLabelWidget_New();
    systemErrorScreen_line1Label->fn->setPosition(systemErrorScreen_line1Label, 0, 79);
    systemErrorScreen_line1Label->fn->setSize(systemErrorScreen_line1Label, 480, 28);
    systemErrorScreen_line1Label->fn->setScheme(systemErrorScreen_line1Label, &BlackScheme);
    systemErrorScreen_line1Label->fn->setHAlignment(systemErrorScreen_line1Label, LE_HALIGN_CENTER);
    systemErrorScreen_line1Label->fn->setVAlignment(systemErrorScreen_line1Label, LE_VALIGN_TOP);
    systemErrorScreen_line1Label->fn->setString(systemErrorScreen_line1Label, (leString*)&string_systemErrorLine1Str);
    root0->fn->addChild(root0, (leWidget*)systemErrorScreen_line1Label);

    systemErrorScreen_titleLabel = leLabelWidget_New();
    systemErrorScreen_titleLabel->fn->setPosition(systemErrorScreen_titleLabel, 0, 27);
    systemErrorScreen_titleLabel->fn->setSize(systemErrorScreen_titleLabel, 480, 35);
    systemErrorScreen_titleLabel->fn->setScheme(systemErrorScreen_titleLabel, &BlackScheme);
    systemErrorScreen_titleLabel->fn->setBackgroundType(systemErrorScreen_titleLabel, LE_WIDGET_BACKGROUND_NONE);
    systemErrorScreen_titleLabel->fn->setHAlignment(systemErrorScreen_titleLabel, LE_HALIGN_CENTER);
    systemErrorScreen_titleLabel->fn->setVAlignment(systemErrorScreen_titleLabel, LE_VALIGN_BOTTOM);
    systemErrorScreen_titleLabel->fn->setString(systemErrorScreen_titleLabel, (leString*)&string_systemErrorTitleStr);
    root0->fn->addChild(root0, (leWidget*)systemErrorScreen_titleLabel);

    systemErrorScreen_line2Label = leLabelWidget_New();
    systemErrorScreen_line2Label->fn->setPosition(systemErrorScreen_line2Label, 0, 110);
    systemErrorScreen_line2Label->fn->setSize(systemErrorScreen_line2Label, 480, 27);
    systemErrorScreen_line2Label->fn->setScheme(systemErrorScreen_line2Label, &BlackScheme);
    systemErrorScreen_line2Label->fn->setBackgroundType(systemErrorScreen_line2Label, LE_WIDGET_BACKGROUND_NONE);
    systemErrorScreen_line2Label->fn->setHAlignment(systemErrorScreen_line2Label, LE_HALIGN_CENTER);
    systemErrorScreen_line2Label->fn->setVAlignment(systemErrorScreen_line2Label, LE_VALIGN_TOP);
    systemErrorScreen_line2Label->fn->setString(systemErrorScreen_line2Label, (leString*)&string_systemErrorLine2Str);
    root0->fn->addChild(root0, (leWidget*)systemErrorScreen_line2Label);

    systemErrorScreen_codeTitleLabel = leLabelWidget_New();
    systemErrorScreen_codeTitleLabel->fn->setPosition(systemErrorScreen_codeTitleLabel, 120, 160);
    systemErrorScreen_codeTitleLabel->fn->setSize(systemErrorScreen_codeTitleLabel, 70, 25);
    systemErrorScreen_codeTitleLabel->fn->setScheme(systemErrorScreen_codeTitleLabel, &BlackScheme);
    systemErrorScreen_codeTitleLabel->fn->setBackgroundType(systemErrorScreen_codeTitleLabel, LE_WIDGET_BACKGROUND_NONE);
    systemErrorScreen_codeTitleLabel->fn->setHAlignment(systemErrorScreen_codeTitleLabel, LE_HALIGN_CENTER);
    systemErrorScreen_codeTitleLabel->fn->setString(systemErrorScreen_codeTitleLabel, (leString*)&string_systemErrorCodeTitleStr);
    root0->fn->addChild(root0, (leWidget*)systemErrorScreen_codeTitleLabel);

    systemErrorScreen_codesLabel = leLabelWidget_New();
    systemErrorScreen_codesLabel->fn->setPosition(systemErrorScreen_codesLabel, 194, 160);
    systemErrorScreen_codesLabel->fn->setSize(systemErrorScreen_codesLabel, 200, 27);
    systemErrorScreen_codesLabel->fn->setScheme(systemErrorScreen_codesLabel, &BlackScheme);
    systemErrorScreen_codesLabel->fn->setBackgroundType(systemErrorScreen_codesLabel, LE_WIDGET_BACKGROUND_NONE);
    systemErrorScreen_codesLabel->fn->setHAlignment(systemErrorScreen_codesLabel, LE_HALIGN_CENTER);
    systemErrorScreen_codesLabel->fn->setString(systemErrorScreen_codesLabel, (leString*)&string_systemErrorCodesStr);
    root0->fn->addChild(root0, (leWidget*)systemErrorScreen_codesLabel);

    systemErrorScreen_okButton = leButtonWidget_New();
    systemErrorScreen_okButton->fn->setPosition(systemErrorScreen_okButton, 189, 225);
    systemErrorScreen_okButton->fn->setSize(systemErrorScreen_okButton, 100, 40);
    systemErrorScreen_okButton->fn->setVisible(systemErrorScreen_okButton, LE_FALSE);
    systemErrorScreen_okButton->fn->setScheme(systemErrorScreen_okButton, &BlackScheme);
    systemErrorScreen_okButton->fn->setBackgroundType(systemErrorScreen_okButton, LE_WIDGET_BACKGROUND_NONE);
    systemErrorScreen_okButton->fn->setString(systemErrorScreen_okButton, (leString*)&string_OK_String);
    systemErrorScreen_okButton->fn->setReleasedEventCallback(systemErrorScreen_okButton, event_systemErrorScreen_okButton_OnReleased);
    root0->fn->addChild(root0, (leWidget*)systemErrorScreen_okButton);

    leAddRootWidget(root0, 0);
    leSetLayerColorMode(0, LE_COLOR_MODE_RGB_565);

    systemErrorScreen_OnShow(); // raise event

    showing = LE_TRUE;

    return LE_SUCCESS;
}

void screenUpdate_systemErrorScreen(void)
{
    root0->fn->setSize(root0, root0->rect.width, root0->rect.height);
}

void screenHide_systemErrorScreen(void)
{

    leRemoveRootWidget(root0, 0);
    leWidget_Delete(root0);
    root0 = NULL;

    systemErrorScreen_backGroundPanel = NULL;
    systemErrorScreen_line1Label = NULL;
    systemErrorScreen_titleLabel = NULL;
    systemErrorScreen_line2Label = NULL;
    systemErrorScreen_codeTitleLabel = NULL;
    systemErrorScreen_codesLabel = NULL;
    systemErrorScreen_okButton = NULL;


    showing = LE_FALSE;
}

void screenDestroy_systemErrorScreen(void)
{
    if(initialized == LE_FALSE)
        return;

    initialized = LE_FALSE;
}

leWidget* screenGetRoot_systemErrorScreen(uint32_t lyrIdx)
{
    if(lyrIdx >= LE_LAYER_COUNT)
        return NULL;

    switch(lyrIdx)
    {
        case 0:
        {
            return root0;
        }
        default:
        {
            return NULL;
        }
    }
}

