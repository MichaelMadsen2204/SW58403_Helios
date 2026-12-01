/*
 * app_ircmd.h — Application Layer: IR-kommando → handling (PRD §4.9, FR-701, FR-703, FR-704,
 * FR-706, FR-707; TST-08).
 *
 * Rene funktioner uden tilstand og uden hardware. Kalderen (app_ir) giver kommandoen og et
 * øjebliksbillede af enheden (AppIrcmd_Context_t), og modulet svarer med den handling, der skal
 * udføres. Selve udførelsen (volumen, input, DAC, GUI-overlay, baglys) ligger hos de moduler, der
 * ejer den, og wires i #12, #17 og #18. Mekanismen svarer til D333's app_commands og
 * gui_remote_view (SW_U3_REBUILD @ fe1787d); betingelserne er Helios 1.0's (IR_control.c,
 * PRD §4.9's kommandotabel) med afvigelserne i §9.21–9.24 og §9.26.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "cfg/cfg_product.h"

/* RC5-koder (Helios 1.0 app.h:101-113, PRD §4.9). 64–127 er RC5X. */
#define APPIRCMD_CMD_INPUT10      0u    /* direkte valg af input 10 (kun med DAC-modul) */
#define APPIRCMD_CMD_SELECT_MAX   11u   /* 1..11 = direkte valg af input 1..11 */
#define APPIRCMD_CMD_ON_OFF       12u
#define APPIRCMD_CMD_MUTE         13u
#define APPIRCMD_CMD_DISP         15u
#define APPIRCMD_CMD_VOL_UP       16u
#define APPIRCMD_CMD_VOL_DOWN     17u
#define APPIRCMD_CMD_MONITOR      21u   /* ingen funktion i Helios (§9.26) */
#define APPIRCMD_CMD_INPUT_UP     32u
#define APPIRCMD_CMD_INPUT_DOWN   33u
#define APPIRCMD_CMD_GAIN         36u
#define APPIRCMD_CMD_DSD_LP       48u
#define APPIRCMD_CMD_FILTER       50u
#define APPIRCMD_CMD_POWER_ON     123u  /* RC5X diskret tænd */
#define APPIRCMD_CMD_POWER_OFF    124u  /* RC5X diskret sluk */

/* Inputnumrene (phono, første digitale, DSD) kommer fra cfg_product (#27). Her står kun det, der
 * er IR-semantik (PRD §4.9, IR_control.c:146-158). */
#define APPIRCMD_INPUT_MIN            1u
#define APPIRCMD_INPUT_DIRECT10       10u  /* kode 0 vælger input 10 */

_Static_assert(APPIRCMD_CMD_SELECT_MAX == CFG_PRODUCT_INPUT_COUNT,
               "kode 1..N vælger input 1..N, så N er produktets inputantal");
_Static_assert(APPIRCMD_INPUT_DIRECT10 <= CFG_PRODUCT_INPUT_COUNT,
               "kode 0 skal vælge et input, produktet har");

/* PCM-filtret cykler 1–7 og går fra 7 til 1 (FR-701, §10.2). */
#define APPIRCMD_PCM_FILTER_MIN       1u
#define APPIRCMD_PCM_FILTER_MAX       7u

/* Power-tilstand set fra IR (svc_power's trin, PRD §4.1, §9.21, §9.22). */
typedef enum
{
    APPIRCMD_POWER_STANDBY = 0,     /* kun 12 og 123 */
    APPIRCMD_POWER_STARTING_EARLY,  /* ON1–ON3: ingen IR */
    APPIRCMD_POWER_STARTING_LATE,   /* ON4–ON7: kun 12 og 124 (sluk) */
    APPIRCMD_POWER_ON,              /* ON8 og frem */
    APPIRCMD_POWER_STOPPING,        /* OFF-sekvensen: ingen IR */
} AppIrcmd_Power_t;

/* Skærmen, der står fremme, set fra IR. Overlays er "simple-lignende" (FR-707). */
typedef enum
{
    APPIRCMD_SCREEN_ACTION = 0,
    APPIRCMD_SCREEN_SIMPLE,
    APPIRCMD_SCREEN_OVERLAY_FILTER,
    APPIRCMD_SCREEN_OVERLAY_DSD_LP,
    APPIRCMD_SCREEN_OVERLAY_GAIN,
    APPIRCMD_SCREEN_OVERLAY_DISPLAY,  /* displaySimpleView */
    APPIRCMD_SCREEN_MENU,             /* enhver menu-skærm */
} AppIrcmd_Screen_t;

typedef enum
{
    APPIRCMD_DISPLAY_ON = 0,
    APPIRCMD_DISPLAY_DIM,
    APPIRCMD_DISPLAY_OFF,
} AppIrcmd_Display_t;

/* Øjebliksbillede af enheden, som betingelserne læser. Kalderen udfylder alle felter. */
typedef struct
{
    AppIrcmd_Power_t   power;
    AppIrcmd_Screen_t  screen;
    AppIrcmd_Display_t display;
    uint8_t curInp;        /* aktuelt input, 1..maxInp */
    uint8_t maxInp;        /* ud fra modulerne (FR-200) */
    bool    phonoPresent;
    uint8_t curLvl;        /* volumenniveau, 0 = bund */
    bool    avInput;       /* aktuelt input er AV (fast niveau) */
    bool    inputMuted;    /* input-mute aktiv (under inputskift, §4.3) */
    bool    dsdActive;     /* USB-input spiller DSD */
} AppIrcmd_Context_t;

typedef enum
{
    APPIRCMD_ACT_NONE = 0,          /* intet at udføre */
    APPIRCMD_ACT_POWER_ON,
    APPIRCMD_ACT_POWER_OFF,
    APPIRCMD_ACT_SELECT_INPUT,      /* param = input */
    APPIRCMD_ACT_MUTE_TOGGLE,
    APPIRCMD_ACT_VOL_UP,            /* ét trin */
    APPIRCMD_ACT_VOL_DOWN,
    APPIRCMD_ACT_GAIN_TOGGLE,
    APPIRCMD_ACT_DSD_LP_TOGGLE,
    APPIRCMD_ACT_FILTER_CYCLE,
    APPIRCMD_ACT_SHOW_OVERLAY,      /* param = AppIrcmd_Screen_t for overlayet; intet ændres */
    APPIRCMD_ACT_SHOW_DISPLAY_VIEW, /* displaySimpleView i TIM-18, retur til forrige skærm */
    APPIRCMD_ACT_DISPLAY_MODE_CYCLE,
    APPIRCMD_ACT_WAKE_DISPLAY,      /* slukket display: tænd kun displayet (FR-707) */
} AppIrcmd_ActionKind_t;

typedef struct
{
    AppIrcmd_ActionKind_t kind;
    uint8_t param;
    bool    wakeDisplay;        /* tænd baglyset (dæmpet display, eller ved skærmskiftet) */
    bool    restartViewTimer;   /* genstart overlayets 3 s-timer (TIM-18, §9.24) */
} AppIrcmd_Action_t;

/* FR-703: må kommandoen behandles i denne tilstand (power, menu, overlay, eksklusivt overlay)? */
bool AppIrcmd_IsAllowed(uint8_t cmd, const AppIrcmd_Context_t* ctx);

/* FR-701, FR-704, FR-706, FR-707: handlingen for en kommando, der har passeret gating og toggle.
 * Kalder selv IsAllowed; en blokeret kommando giver APPIRCMD_ACT_NONE. */
AppIrcmd_Action_t AppIrcmd_Map(uint8_t cmd, const AppIrcmd_Context_t* ctx);

/* Direkte valg: findes input `inp` i denne modul-konfiguration? (FR-200, D333 #91) */
bool AppIrcmd_IsDirectInputAllowed(uint8_t inp, uint8_t maxInp, bool phonoPresent);

/* Input op/ned: ingen wrap, fraværende phono springes over. Returnerer cur ved kanten. */
uint8_t AppIrcmd_NextInput(uint8_t cur, uint8_t maxInp, bool phonoPresent, bool up);

/* Næste PCM-filter: 1→2→…→7→1 (FR-701). */
uint8_t AppIrcmd_NextPcmFilter(uint8_t cur);
