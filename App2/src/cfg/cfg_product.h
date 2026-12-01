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

/* --- Identitet ---
 * Produktnavnet står i FR-1202's boot-linje. SN-præfikset er Helios' produktnummer i
 * serienummeret ("SN: 584" + fire cifre, 1.0 createSN). Strengliteraler, så forbrugere kan sætte
 * linjer sammen ved oversættelsen. */
#define CFG_PRODUCT_NAME               "Helios"
#define CFG_PRODUCT_SN_PREFIX          "584"

_Static_assert(sizeof(CFG_PRODUCT_SN_PREFIX) - 1u == 3u, "SN-præfikset er tre cifre");
