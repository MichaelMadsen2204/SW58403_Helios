/*
 * drv_time.h — monoton ms-tidskilde for Helios 2.0 (PRD NFR-014, CONVENTIONS §1 "Tværgående
 * primitiver").
 *
 * Én fælles tidskilde for hele firmwaren. Alle ventetider er state-machine-tilstande, der
 * sammenligner tidsstempler (NFR-011), aldrig blokerende delays.
 *
 * Seam: Produktionskoden kalder DrvTime_NowMs() gennem denne header. På target leveres
 * funktionen af drv_time.c (bygget på SYS_TIME, MCC-006). På host linkes tests/mocks/
 * mock_drv_time.c i stedet, så testen styrer tiden. Headeren må derfor ikke inkludere
 * Harmony.
 *
 * Wrap: Værdien er uint32_t og løber rundt efter ca. 49,7 døgn. Mål altid en varighed som
 * (uint32_t)(nu - start), aldrig som en sammenligning af to absolutte tidsstempler.
 */
#pragma once

#include <stdint.h>

/* Millisekunder siden opstart (monoton, wrapper ved 2^32). */
uint32_t DrvTime_NowMs(void);
