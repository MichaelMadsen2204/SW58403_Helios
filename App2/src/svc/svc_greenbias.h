/*
 * svc_greenbias.h — Service Layer: green bias på U26 (PRD §4.6 "Legacy: green bias", FR-410,
 * §9.18, §10.3; TST-54). Helios-specifik; findes ikke i D333.
 *
 * Tre bit på U26 byte 2 (GB0–GB2, bit 4–6) sætter en spænding, der styrer bias på en
 * effektforstærker. Mønstrene på GB2..GB0 er 1.0's (`MB_IOexp_U26_Control.c:342-361`), og de virker
 * i 1.0. Kommentarerne i 1.0 tager fejl (PRD §4.6):
 *   OFF = 001, MID = 010, LOW = 100, HIGH = 000.
 *
 * Trinnet beregnes ud fra curLvl (det bestilte niveau, ikke det effektive relæ-indeks: digital
 * gain, level match og balance flytter det ikke, §10.3). På et AV-input bruges det faste indeks 66
 * (§9.18). Tærskeltabellen vælges med settingen 0 eller 1 (EEPROM 0x0C). En anden setting giver
 * OFF, som 1.0's failsafe.
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

/* gæld: #18 — kompositionsroden skal kalde SvcGreenBias_Update ved hver volumenændring og i ON4,
   og SvcGreenBias_SetOff i ON1 (FR-410). Power-wiringen findes ikke endnu. */

#include <stdbool.h>
#include <stdint.h>

#define SVCGB_PATTERN_OFF   0x1u   /* 001 */
#define SVCGB_PATTERN_MID   0x2u   /* 010 */
#define SVCGB_PATTERN_LOW   0x4u   /* 100 */
#define SVCGB_PATTERN_HIGH  0x0u   /* 000 */

typedef enum
{
    SVCGB_OK = 0,
    SVCGB_ERR_DRIVER,   /* skrivningen fejlede; næste Update prøver igen */
} SvcGreenBias_Status_t;

/* Mønstret for et niveau (ren funktion, FR-410). */
uint8_t SvcGreenBias_PatternFor(uint8_t level, bool isAv, uint8_t setting);

/* Ny tænd-cyklus: intet mønster er skrevet. */
void SvcGreenBias_Init(void);

/* Skriv mønstret, hvis det er ændret siden sidste vellykkede skrivning. Efter en fejl skrives
   igen ved næste kald. */
SvcGreenBias_Status_t SvcGreenBias_Update(uint8_t level, bool isAv, uint8_t setting);

/* OFF-mønstret (ON1). Skrives altid. */
SvcGreenBias_Status_t SvcGreenBias_SetOff(void);
