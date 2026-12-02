#ifndef LE_GEN_SCREEN_SYSTEMERRORSCREEN_H
#define LE_GEN_SCREEN_SYSTEMERRORSCREEN_H

#include "gfx/legato/legato.h"

#include "gfx/legato/generated/le_gen_scheme.h"
#include "gfx/legato/generated/le_gen_assets.h"

// DOM-IGNORE-BEGIN
#ifdef __cplusplus  // Provide C++ Compatibility
extern "C" {
#endif
// DOM-IGNORE-END

// screen member widget declarations
extern leWidget* systemErrorScreen_backGroundPanel;
extern leLabelWidget* systemErrorScreen_line1Label;
extern leLabelWidget* systemErrorScreen_titleLabel;
extern leLabelWidget* systemErrorScreen_line2Label;
extern leLabelWidget* systemErrorScreen_codeTitleLabel;
extern leLabelWidget* systemErrorScreen_codesLabel;
extern leButtonWidget* systemErrorScreen_okButton;

// event handlers
// !!THESE MUST BE IMPLEMENTED IN THE APPLICATION CODE!!
void event_systemErrorScreen_okButton_OnReleased(leButtonWidget* btn);

// screen lifecycle functions
// DO NOT CALL THESE DIRECTLY
leResult screenInit_systemErrorScreen(void); // called when Legato is initialized
leResult screenShow_systemErrorScreen(void); // called when screen is shown
void screenHide_systemErrorScreen(void); // called when screen is hidden
void screenDestroy_systemErrorScreen(void); // called when Legato is destroyed
void screenUpdate_systemErrorScreen(void); // called when Legato is updating

leWidget* screenGetRoot_systemErrorScreen(uint32_t lyrIdx); // gets a root widget for this screen

// Screen Events:
void systemErrorScreen_OnShow(void); // called when this screen is shown

//DOM-IGNORE-BEGIN
#ifdef __cplusplus
}
#endif
//DOM-IGNORE-END

#endif // LE_GEN_SCREEN_SYSTEMERRORSCREEN_H
