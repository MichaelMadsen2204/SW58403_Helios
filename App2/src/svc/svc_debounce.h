/*
 * svc_debounce.h — Service Layer: generisk tidsbaseret debouncer (#8).
 *
 * Mønstret er D333 U12 svc_debounce (SW_U12_REBUILD @ fe1787d, #371). Én instans pr. indgang:
 * on/off-knappen og 12V-linket (TIM-55/56, FR-121) og bootloader-pinnen (TIM-22, FR-1100,
 * TST-57). App sampler indgangen i hovedløkken og kalder Update med det aktive niveau og
 * DrvTime_NowMs(). Modulet har ingen hardware-, tids- eller statisk tilstand; alt ligger i
 * instansen. Ingen ISR-kald (CONVENTIONS §4).
 *
 * Semantik: et nyt niveau er stabilt, når det er set i ALLE samples i mindst N ms efter første
 * afvigelse fra det gamle stabile niveau. Ét sample af det gamle niveau nulstiller målingen
 * (puls < N ⇒ ingen hændelse). N kan være forskellig for stigende og faldende flanke
 * (Helios-tilpasning: 12V-linket har 20 ms op og 30 ms ned). Tiden måles wrap-sikkert.
 *
 * Polaritet håndteres af kalderen: "level" er altid det AKTIVE niveau. RISING = inaktiv → aktiv.
 * Startniveauet gives ved Init og giver ingen hændelse. Kun de ønskede flanker rapporteres, men
 * det stabile niveau følger altid indgangen, så en senere ønsket flanke genkendes.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* PRD §5. */
#define SVCDEBOUNCE_T_BUTTON_MS        20u   /* TIM-55: on/off-knap (On_Off_Control.c:277) */
#define SVCDEBOUNCE_T_LINK12V_RISE_MS  20u   /* TIM-55: 12V-link (On_Off_Control.c:743, :760) */
#define SVCDEBOUNCE_T_LINK12V_FALL_MS  30u   /* TIM-56: 12V-link, faldende flanke (:116) */
#define SVCDEBOUNCE_T_BTLPIN_MS        20u   /* TIM-22: bootloader-pin (FR-1100, §9.59) */

typedef enum
{
    SVCDEBOUNCE_NONE = 0,
    SVCDEBOUNCE_RISING,            /* stabilt inaktiv → aktiv */
    SVCDEBOUNCE_FALLING,           /* stabilt aktiv → inaktiv */
} SvcDebounce_Event_t;

typedef enum
{
    SVCDEBOUNCE_EDGE_RISING = 0,
    SVCDEBOUNCE_EDGE_FALLING,
    SVCDEBOUNCE_EDGE_BOTH,
} SvcDebounce_Edges_t;

/* Instans — kalderen ejer lageret. Felterne er modulets private tilstand; læs via Get. */
typedef struct
{
    uint32_t            riseMs;          /* N for inaktiv → aktiv */
    uint32_t            fallMs;          /* N for aktiv → inaktiv */
    SvcDebounce_Edges_t edges;
    bool                stableLevel;     /* seneste stabile niveau */
    bool                pending;         /* et afvigende niveau er under måling */
    uint32_t            pendingSinceMs;  /* første sample med det afvigende niveau */
} SvcDebounce_t;

/* Sæt instansen op med startniveauet samplet nu. Giver ingen hændelse. */
void SvcDebounce_Init(SvcDebounce_t *d, uint32_t riseMs, uint32_t fallMs,
                      SvcDebounce_Edges_t edges, bool initialLevel, uint32_t nowMs);

/* Main-loop only: ét sample af det aktive niveau. Returnerer flanken, når et nyt niveau er
   blevet stabilt OG retningen er ønsket; ellers NONE. */
SvcDebounce_Event_t SvcDebounce_Update(SvcDebounce_t *d, bool level, uint32_t nowMs);

/* Seneste stabile (aktive) niveau. */
bool SvcDebounce_GetLevel(const SvcDebounce_t *d);
