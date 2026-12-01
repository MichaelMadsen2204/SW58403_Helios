/*
 * cfg_volume.h — Configuration Layer: Helios' volumen-attenuator, balance og level match
 * (PRD §4.3, FR-300, FR-303, FR-320, FR-355, FR-860).
 *
 * Kun konstanter (CONVENTIONS §1): relæ-tabellerne, balance-tabellerne og grænserne for
 * niveauerne. Mekanismen (indeks-beregning og make-before-break) ligger i svc/svc_volume.
 * Tabellerne er overført 1:1 fra legacy `ui_globals.c:131-150` (FR-300, FR-320).
 */
#pragma once

#include <stdint.h>

#include "cfg/cfg_product.h"

/* Relæ-indeks 0–84 (FR-300). Indeks 0 er det laveste niveau. */
#define CFG_VOLUME_TABLE_SIZE        85u
#define CFG_VOLUME_MAX_INDEX         84u   /* loft på alle veje (§9.10) */

/* Relæ-bytes pr. indeks til output-port 0–2 (register 0x84 med autoincrement, FR-300). */
extern const uint8_t k_CfgVolume_RelayByte1[CFG_VOLUME_TABLE_SIZE];
extern const uint8_t k_CfgVolume_RelayByte2[CFG_VOLUME_TABLE_SIZE];
extern const uint8_t k_CfgVolume_RelayByte3[CFG_VOLUME_TABLE_SIZE];

/* Balance: 13 trin med midten i trin 6 (FR-320). Den ene kanal hæves op til 6 relæ-trin,
   den anden dæmpes ikke (legacy `leftBal`/`rightBal`). */
#define CFG_VOLUME_BALANCE_STEPS     13u
#define CFG_VOLUME_BALANCE_CENTER    6u
extern const uint8_t k_CfgVolume_BalanceLeft[CFG_VOLUME_BALANCE_STEPS];
extern const uint8_t k_CfgVolume_BalanceRight[CFG_VOLUME_BALANCE_STEPS];

/* Niveau-grænser (FR-303, legacy `Screen_Volume_Settings.c:57-60`). */
#define CFG_VOLUME_START_LEVEL_MIN   0u
#define CFG_VOLUME_START_LEVEL_MAX   66u
#define CFG_VOLUME_MAX_LEVEL_MIN     20u
#define CFG_VOLUME_MAX_LEVEL_MAX     84u
#define CFG_VOLUME_START_LEVEL_DEF   0u
#define CFG_VOLUME_MAX_LEVEL_DEF     84u

/* Level match: 0–8 relæ-trin pr. analogt input 1–6 (FR-860). */
#define CFG_VOLUME_LEVEL_MATCH_MAX   8u

/* Første digitale input. Input 1–6 er analoge (legacy `Level_Control.c:45`: curInp >= 7).
   Én kilde: værdien ejes af cfg_product (#27). */
#define CFG_VOLUME_FIRST_DIGITAL_INP CFG_PRODUCT_FIRST_DIGITAL_INP

/* Digital gain svarer til 6 relæ-trin (FR-302). */
#define CFG_VOLUME_DIGITAL_GAIN_STEPS 6u

/* AV-input: begge kanaler får det faste relæ-indeks 66 (FR-355). */
#define CFG_VOLUME_AV_INDEX          66u
