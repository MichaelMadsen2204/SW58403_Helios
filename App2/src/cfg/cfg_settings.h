/*
 * cfg_settings.h — Configuration Layer: RAM-model af brugerindstillingerne (PRD §4.11).
 *
 * Holder en RAM-kopi af Page0, level match og inputnavne. Ingen logik og ingen EEPROM-kald: dem
 * ejer svc_settings (CONVENTIONS §1). Felterne og defaults er Helios 1.0's (FR-1000, §9.42).
 * Mekanismen er [D333] cfg_settings @ fe1787d: snapshot (GetAll), settere der kun skriver RAM,
 * defaults-bygger og persist-guarden (IsLoaded, FR-1002).
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "cfg/cfg_product.h"
#include "cfg/cfg_volume.h"

/* Én kilde (#27, beslutning på #9): antal input kommer fra cfg_product, og volumen-, balance- og
   level match-grænserne fra cfg_volume. Startniveau og max-niveau klemmes med CFG_VOLUME_* direkte. */
#define CFG_SETTINGS_INPUT_COUNT      CFG_PRODUCT_INPUT_COUNT   /* input 1–11 (curInp) */
#define CFG_SETTINGS_NAME_LEN         8u    /* bytes pr. navn i EEPROM, uden NUL-terminering */
#define CFG_SETTINGS_LVLMATCH_COUNT   (CFG_PRODUCT_FIRST_DIGITAL_INP - 1u) /* input 1–6 (FR-860) */

/* Grænser (§9.41). */
#define CFG_SETTINGS_BALANCE_MAX      (CFG_VOLUME_BALANCE_STEPS - 1u)   /* 13 trin, 6 = midten */
#define CFG_SETTINGS_DISPMODE_MAX     5u
#define CFG_SETTINGS_PCMFILTER_MIN    1u
#define CFG_SETTINGS_PCMFILTER_MAX    7u
#define CFG_SETTINGS_LVLMATCH_MAX     CFG_VOLUME_LEVEL_MATCH_MAX
#define CFG_SETTINGS_AUTOSTBY_OFF     0u    /* FR-815, TIM-24 */
#define CFG_SETTINGS_AUTOSTBY_MAX_H   10u

/* Display-mode (1.0's app.h: modeOff = 4, modeDim = 5) og den pakkede byte 0x04. */
#define CFG_SETTINGS_DISPMODE_DIM         5u
#define CFG_SETTINGS_DISP_MODE_MASK       0x7Fu
#define CFG_SETTINGS_DISP_SIMPLEVIEW_BIT  0x80u

/* Mode-koderne i byte 0x04 er cfg_product's display-modes (1.0 app.h:141-146, #17). */
_Static_assert(CFG_SETTINGS_DISPMODE_DIM == CFG_PRODUCT_DISPMODE_AUTO_DIM,
               "default-moden er AUTO DIM, samme 1.0-kode (5) som i cfg_product");
_Static_assert(CFG_SETTINGS_DISPMODE_MAX == (CFG_PRODUCT_DISPMODE_COUNT - 1u),
               "load-grænsen for dispMode skal dække netop cfg_product's modes");

/* EEPROM-kodninger fra 1.0 (app.h). Bemærk: UART-linjen har den modsatte IR-kodning (§9). */
#define CFG_SETTINGS_IR_REAR          0u
#define CFG_SETTINGS_IR_FRONT         1u
#define CFG_SETTINGS_PICKUP_MC        0u
#define CFG_SETTINGS_PICKUP_MM        1u
#define CFG_SETTINGS_AV_NONE          0u
#define CFG_SETTINGS_AV_INP3          0x01u  /* bit 0 = input 3 (FR-855) */
#define CFG_SETTINGS_AV_INP4          0x02u  /* bit 1 = input 4 */
#define CFG_SETTINGS_AV_MASK          (CFG_SETTINGS_AV_INP3 | CFG_SETTINGS_AV_INP4)

/* --- Fabriksdefaults (FR-1000-tabellen, §9.42) --- */
#define CFG_SETTINGS_DEFAULT_CURINP       1u
#define CFG_SETTINGS_DEFAULT_STARTLVL     CFG_VOLUME_START_LEVEL_DEF
#define CFG_SETTINGS_DEFAULT_MAXLVL       CFG_VOLUME_MAX_LEVEL_DEF
#define CFG_SETTINGS_DEFAULT_BALANCE      CFG_VOLUME_BALANCE_CENTER
#define CFG_SETTINGS_DEFAULT_DISPMODE     CFG_SETTINGS_DISPMODE_DIM
#define CFG_SETTINGS_DEFAULT_SIMPLEVIEW   true
#define CFG_SETTINGS_DEFAULT_IRSOURCE     CFG_SETTINGS_IR_FRONT
#define CFG_SETTINGS_DEFAULT_AVINP        CFG_SETTINGS_AV_NONE
#define CFG_SETTINGS_DEFAULT_PCMFILTER    4u
#define CFG_SETTINGS_DEFAULT_DSDLPFILTER  0u
#define CFG_SETTINGS_DEFAULT_DIGIGAIN     1u
#define CFG_SETTINGS_DEFAULT_PICKUPSEL    CFG_SETTINGS_PICKUP_MM   /* §9.37 */
#define CFG_SETTINGS_DEFAULT_GREENBIAS    0u
#define CFG_SETTINGS_DEFAULT_AUTOSTBY     CFG_SETTINGS_AUTOSTBY_OFF
#define CFG_SETTINGS_DEFAULT_LVLMATCH     0u

typedef struct
{
    uint8_t curInp;           /* aktuelt input 1–11 */
    uint8_t startLvl;         /* startniveau ved tænd */
    uint8_t maxLvl;           /* maksimalt niveau */
    uint8_t balance;          /* 0–12, 6 = midten */
    uint8_t dispMode;         /* 0–5 */
    bool    simpleView;       /* simple view slået til */
    uint8_t irSource;         /* CFG_SETTINGS_IR_* */
    uint8_t avInp;            /* bitmaske CFG_SETTINGS_AV_* */
    uint8_t pcmFilter;        /* 1–7 */
    uint8_t dsdLpFilter;      /* 0 og 1 */
    uint8_t digiGain;         /* 0 og 1 */
    uint8_t pickupSel;        /* CFG_SETTINGS_PICKUP_* */
    uint8_t greenBias;        /* green bias-tabel 0 og 1 */
    uint8_t autoStandbyHours; /* CFG_SETTINGS_AUTOSTBY_OFF eller 1–10 */
    uint8_t inpLvlMatch[CFG_SETTINGS_LVLMATCH_COUNT];                   /* input 1–6, 0–8 */
    char    inputNames[CFG_SETTINGS_INPUT_COUNT][CFG_SETTINGS_NAME_LEN]; /* input 1–11 */
} CfgSettings_t;

/* Nulstil hele modellen til 0 og loaded = false. */
void CfgSettings_Init(void);

/* Fyld en kalder-ejet model med fabriksdefaults uden at røre RAM-modellen. dst == NULL ignoreres.
 * Pickup sættes til default (MM); fabriksreset, der bevarer valget, overskriver feltet bagefter. */
void CfgSettings_BuildDefaults(CfgSettings_t* dst);

/* Erstat hele modellen (svc_settings efter load eller fabriksreset). src == NULL ignoreres. */
void CfgSettings_LoadModel(const CfgSettings_t* src);

/* Read-only snapshot af modellen. */
const CfgSettings_t* CfgSettings_GetAll(void);

/* Persist-guard (FR-1002): true, når første vellykkede load eller fabriksreset er kørt. */
bool CfgSettings_IsLoaded(void);
void CfgSettings_SetLoaded(bool loaded);

/* --- Settere (kun RAM). Værdien valideres af kalderen (App-laget). Settere for de øvrige felter
 *     kommer med deres App-moduler. --- */
void CfgSettings_SetAutoStandbyHours(uint8_t v);
