/*
 * cfg_product.h — Configuration Layer: Helios' produktparametre (#27, CONVENTIONS §1).
 *
 * Kun data: ingen logik og ingen hardware-kald. Værdierne er Helios 1.0's (tag v1.0) og PRD 2.0's.
 * Skabelonen er [D333] SW_U3_REBUILD/firmware/src/cfg/cfg_product.h @ fe1787d, men kun de
 * parametre, Helios bruger, er taget med.
 *
 * Én kilde: Andre Cfg-headere, der har brug for samme tal (fx første digitale input i cfg_volume
 * eller inputantallet i cfg_settings), definerer deres konstant UD FRA denne header i stedet for
 * at gentage tallet.
 */
#pragma once

/* --- Fritekst-kontakten (§9.44) ---
 * Tændt ved boot og ikke persistent, ellers kan [BOOT]-linjen aldrig ses (HIL-003). `$D` skifter. */
#define CFG_PRODUCT_DBGLOG_DEFAULT     true

/* --- Inputs (FR-200, PRD §4.9) ---
 * 1–5 analoge, 6 phono (kun med phono-modul), 7 USB (kun med DAC-modul, DSD mulig), 8–11 S/PDIF
 * (kun med DAC-modul). 1.0: screen_Action.c:473-484 (maxInp), Dac_Control.c:139, :357 og :916. */
#define CFG_PRODUCT_INPUT_COUNT        11u
#define CFG_PRODUCT_INPUT_PHONO        6u
#define CFG_PRODUCT_FIRST_DIGITAL_INP  7u
#define CFG_PRODUCT_INPUT_DSD          7u   /* DSD findes kun på USB-inputtet */

_Static_assert(CFG_PRODUCT_INPUT_PHONO < CFG_PRODUCT_FIRST_DIGITAL_INP,
               "phono-inputtet skal ligge før de digitale input");
_Static_assert(CFG_PRODUCT_FIRST_DIGITAL_INP <= CFG_PRODUCT_INPUT_COUNT,
               "første digitale input skal ligge inden for inputantallet");
_Static_assert(CFG_PRODUCT_INPUT_DSD == CFG_PRODUCT_FIRST_DIGITAL_INP,
               "DSD-inputtet er USB, som er første digitale input");

/* --- −6 dB og AV (FR-204, FR-355) ---
 * −6 dB-relæet er til på input 4 og 5 (1.0 MB_IOexp_U26_Control.c:477). Input 3 og/eller 4 kan
 * udpeges som AV (1.0 ScreenAV_Setup.h:7-16). [D333: −6 dB på 3/4 og AV på 2/3.] Begge par er
 * analoge input; AV-bitmasken i cfg_settings har bit 0 = første AV-input. */
#define CFG_PRODUCT_MINUS6DB_INP_A     4u
#define CFG_PRODUCT_MINUS6DB_INP_B     5u
#define CFG_PRODUCT_AV_INP_FIRST       3u
#define CFG_PRODUCT_AV_INP_LAST        4u

_Static_assert((CFG_PRODUCT_MINUS6DB_INP_A >= 1u) &&
               (CFG_PRODUCT_MINUS6DB_INP_A < CFG_PRODUCT_INPUT_PHONO) &&
               (CFG_PRODUCT_MINUS6DB_INP_B >= 1u) &&
               (CFG_PRODUCT_MINUS6DB_INP_B < CFG_PRODUCT_INPUT_PHONO),
               "-6 dB-inputtene skal være analoge line-input");
_Static_assert(CFG_PRODUCT_MINUS6DB_INP_A != CFG_PRODUCT_MINUS6DB_INP_B,
               "de to -6 dB-input skal være forskellige");
_Static_assert((CFG_PRODUCT_AV_INP_FIRST >= 1u) &&
               (CFG_PRODUCT_AV_INP_LAST < CFG_PRODUCT_INPUT_PHONO) &&
               (CFG_PRODUCT_AV_INP_FIRST <= CFG_PRODUCT_AV_INP_LAST),
               "AV-inputtene skal være analoge line-input");
_Static_assert(CFG_PRODUCT_INPUT_PHONO < CFG_PRODUCT_INPUT_COUNT,
               "phono-inputtet skal ligge inden for inputantallet");

/* --- Servicestick (FR-1302, §9.56) ---
 * Titellinjen i kvitteringen 584_ACK.RTF, mellem to linjer med 40 stjerner. Teksten er 1.0's tegn
 * for tegn (app_usb_cmd.c:167). */
#define CFG_PRODUCT_ACK_TITLE_LINE     "****      THE GRYPHON HELIOS       *****"

_Static_assert(sizeof(CFG_PRODUCT_ACK_TITLE_LINE) - 1u == 40u,
               "titellinjen er lige så bred som stjernelinjerne (1.0)");

/* --- Identitet ---
 * Produktnavnet står i FR-1202's boot-linje. SN-præfikset er Helios' produktnummer i
 * serienummeret ("SN: 584" + fire cifre, 1.0 createSN). Strengliteraler, så forbrugere kan sætte
 * linjer sammen ved oversættelsen. */
#define CFG_PRODUCT_NAME               "Helios"
#define CFG_PRODUCT_SN_PREFIX          "584"

_Static_assert(sizeof(CFG_PRODUCT_SN_PREFIX) - 1u == 3u, "SN-præfikset er tre cifre");

/* --- AC-spændingssetting (FR-108, FR-111, §9.5) ---
 * Værdierne er 1.0's voltage_setting_t (voltageSetting.h:7-11). Settingen ligger i EEPROM på
 * 0x86, og en tom celle er 0xFF (uprogrammeret, seedes ved første boot, §9.5). 1.0's leftMissing
 * (2) er et måleresultat og ikke en setting, så den findes ikke her. */
#define CFG_PRODUCT_VOLTAGE_LOW           0u
#define CFG_PRODUCT_VOLTAGE_HIGH          1u
#define CFG_PRODUCT_VOLTAGE_UNPROGRAMMED  0xFFu

_Static_assert(CFG_PRODUCT_VOLTAGE_LOW != CFG_PRODUCT_VOLTAGE_HIGH,
               "LOW og HIGH skal være forskellige");
_Static_assert((CFG_PRODUCT_VOLTAGE_UNPROGRAMMED != CFG_PRODUCT_VOLTAGE_LOW)
               && (CFG_PRODUCT_VOLTAGE_UNPROGRAMMED != CFG_PRODUCT_VOLTAGE_HIGH),
               "en tom EEPROM-celle må ikke ligne en gyldig setting");

/* --- Display-modes og baglys (FR-811, FR-812, #17) ---
 * Mode-koderne er 1.0's (app.h:141-146) og ligger i Page0-byten 0x04 (cfg_settings). Procenten er
 * PWM-værdien pr. mode (1.0 Screen_Display_Setup.c:14-45, screen_Action.c:336-369). 0–3 er faste.
 * AUTO OFF og AUTO DIM lyser 100 % ved aktivitet og går efter T_DIM til den hvilende værdi her. */
#define CFG_PRODUCT_DISPMODE_100         0u
#define CFG_PRODUCT_DISPMODE_75          1u
#define CFG_PRODUCT_DISPMODE_50          2u
#define CFG_PRODUCT_DISPMODE_25          3u
#define CFG_PRODUCT_DISPMODE_AUTO_OFF    4u
#define CFG_PRODUCT_DISPMODE_AUTO_DIM    5u
#define CFG_PRODUCT_DISPMODE_COUNT       6u

#define CFG_PRODUCT_BACKLIGHT_PCT_100        100u
#define CFG_PRODUCT_BACKLIGHT_PCT_75         60u
#define CFG_PRODUCT_BACKLIGHT_PCT_50         40u
#define CFG_PRODUCT_BACKLIGHT_PCT_25         15u
#define CFG_PRODUCT_BACKLIGHT_PCT_AUTO_OFF   0u
#define CFG_PRODUCT_BACKLIGHT_PCT_AUTO_DIM   15u
#define CFG_PRODUCT_BACKLIGHT_PCT_FULL       100u   /* aktivitet, menu og overlay (FR-882, FR-816) */

/* --- Green bias (FR-410, §4.6, §9.18) ---
 * Tærsklerne for de to tabeller, som settingen 0 eller 1 vælger på skærmen Green Bias (1.0
 * `MB_IOexp_U26_Control.c:365-389`). Niveau op til LOW_MAX giver LOW, op til MID_MAX giver MID, og
 * op til HIGH_MAX giver HIGH. */
#define CFG_PRODUCT_GB_TABLE_COUNT     2u
#define CFG_PRODUCT_GB0_LOW_MAX        26u
#define CFG_PRODUCT_GB0_MID_MAX        46u
#define CFG_PRODUCT_GB1_LOW_MAX        38u
#define CFG_PRODUCT_GB1_MID_MAX        58u
#define CFG_PRODUCT_GB_HIGH_MAX        84u

_Static_assert((CFG_PRODUCT_GB0_LOW_MAX < CFG_PRODUCT_GB0_MID_MAX)
               && (CFG_PRODUCT_GB0_MID_MAX < CFG_PRODUCT_GB_HIGH_MAX)
               && (CFG_PRODUCT_GB1_LOW_MAX < CFG_PRODUCT_GB1_MID_MAX)
               && (CFG_PRODUCT_GB1_MID_MAX < CFG_PRODUCT_GB_HIGH_MAX),
               "green bias-tærsklerne skal stige: LOW < MID < HIGH");
