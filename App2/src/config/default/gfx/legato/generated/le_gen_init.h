#ifndef LEGATO_INIT_H
#define LEGATO_INIT_H

#include "gfx/legato/legato.h"

#include "gfx/legato/generated/le_gen_scheme.h"
#include "gfx/legato/generated/le_gen_assets.h"

#include "gfx/legato/generated/screen/le_gen_screen_leftPowerMissingScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_actionScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_avInputScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_dacGainSimpleView.h"
#include "gfx/legato/generated/screen/le_gen_screen_digitalSetupScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_displayIntensityScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_displaySimpleView.h"
#include "gfx/legato/generated/screen/le_gen_screen_dsdLpSimpleView.h"
#include "gfx/legato/generated/screen/le_gen_screen_systemErrorScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_filterSimpleView.h"
#include "gfx/legato/generated/screen/le_gen_screen_greenBiasScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_inpLvlMatchScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_irSourceScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_mainMenuScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_pickupSelectScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_qwertyScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_renameInputsScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_restoreSettingScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_simpleViewScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_splashScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_volSettingsScreen.h"
#include "gfx/legato/generated/screen/le_gen_screen_wrongAcVoltageScreen.h"

// DOM-IGNORE-BEGIN
#ifdef __cplusplus  // Provide C++ Compatibility
extern "C" {
#endif
// DOM-IGNORE-END

// screen IDs
#define screenID_leftPowerMissingScreen    0
#define screenID_actionScreen    1
#define screenID_avInputScreen    2
#define screenID_dacGainSimpleView    3
#define screenID_digitalSetupScreen    4
#define screenID_displayIntensityScreen    5
#define screenID_displaySimpleView    6
#define screenID_dsdLpSimpleView    7
#define screenID_systemErrorScreen    8
#define screenID_filterSimpleView    9
#define screenID_greenBiasScreen    10
#define screenID_inpLvlMatchScreen    11
#define screenID_irSourceScreen    12
#define screenID_mainMenuScreen    13
#define screenID_pickupSelectScreen    14
#define screenID_qwertyScreen    15
#define screenID_renameInputsScreen    16
#define screenID_restoreSettingScreen    17
#define screenID_simpleViewScreen    18
#define screenID_splashScreen    19
#define screenID_volSettingsScreen    20
#define screenID_wrongAcVoltageScreen    21

void legato_initializeScreenState(void);

// global screen control functions
uint32_t legato_getCurrentScreen(void);
void legato_showScreen(uint32_t id);
void legato_updateScreenState(void);

// do not do anything in the application if this returns true
leBool legato_isChangingScreens(void);


//DOM-IGNORE-BEGIN

#ifdef __cplusplus
}
#endif
//DOM-IGNORE-END

#endif // LEGATO_INIT_H
