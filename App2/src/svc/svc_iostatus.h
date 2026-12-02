/*
 * svc_iostatus.h — Service Layer: I/O-status fra mainboardets og DAC-modulets expandere (PRD §3.1,
 * §4.6; FR-403, FR-407, FR-830 E13; §9.63; TST-55).
 *
 * Mekanismen er D333's `svc/svc_ampstatus` (@ fe1787d, D333 #165, #276, #312, #391) uden
 * effekttrinnets fejlbit (FR-500/501 gælder ikke Helios):
 *   - Poll af U26 (drv_mbexp, input-byte 1) og, når der er DAC-modul og et digitalt input,
 *     DAC-modulets statusord (drv_dacexp). Ved en hændelse (IO_EXP_INT lav) polles hver TIM-10,
 *     til der er gået TIM-13 efter sidste INT. Uden hændelse er der et hjerteslag med én læsning
 *     hver TIM-80 (FR-403, §9.63). D333 lægger hjerteslaget i app.c; her ejer servicen det.
 *   - E13: U26 har ikke svaret OK i CFG_HEALTH_T_E13_MS (kørsel af fejlede læsninger, D333 #391).
 *     Latcher til Init.
 *   - Moduldetektion i ON5 ud fra U26 byte 1, bit 0 og 1, og modul-LED'erne (FR-407). Moduler kan
 *     ikke skiftes, mens enheden er tændt; senere læsninger ændrer ikke detektionen.
 *   - DAC-modulets læsning gives videre til svc_dac via App (TakeDacSample) med driverens eget
 *     læseudfald (D333 #312). Servicen fortolker ikke statusordet (CONVENTIONS §1, peer-service
 *     dataoverdrag).
 *
 * Alle funktioner er main-loop only (NFR-003).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "drv/drv_dacexp.h"   /* DrvDacexp_Status_t: læseudfaldet bæres uændret videre */

#define SVCIOSTATUS_T_POLL_MS            50u     /* TIM-10 */
#define SVCIOSTATUS_T_POLL_IDLE_STOP_MS  400u    /* TIM-13 */
#define SVCIOSTATUS_T_HEARTBEAT_MS       1000u   /* TIM-80 */

typedef enum
{
    SVCIOSTATUS_OK = 0,
    SVCIOSTATUS_ERR_DRIVER,   /* U26 kunne ikke læses eller LED'erne ikke skrives */
} SvcIostatus_Status_t;

/* Ny tænd-cyklus: ingen moduler, ingen prøve, E13 ryddet, pollen stoppet. */
void SvcIostatus_Init(void);

/*
 * ON5 (FR-407): læs U26 byte 1, gem modulerne og sæt LED'erne. Kan U26 ikke læses, regnes begge
 * moduler som fraværende (ingen DAC-skrivninger), LED'erne slukkes, og E13-kørslen tæller
 * læsningen. Returnerer fejlen opad.
 */
SvcIostatus_Status_t SvcIostatus_DetectModules(void);

bool SvcIostatus_IsPhonoPresent(void);
bool SvcIostatus_IsDacPresent(void);

/* Start pollen (ON). Hjerteslaget kører fra nu, og en INT åbner vinduet. */
void SvcIostatus_Start(void);

/* Stop al poll straks (STOPPING-indgangen, som D333 #276). Status og E13 bevares. */
void SvcIostatus_StopPolling(void);

/* App: et digitalt input er valgt. Kun da læses DAC-modulets expander (FR-403, 1.0 `:197`). */
void SvcIostatus_SetDigitalInputActive(bool active);

/* Poll efter TIM-10/13/80. Main-loop only. */
void SvcIostatus_Tick(void);

/* Seneste læsning af DAC-modulet, hvis der er en ny siden sidste kald (forbruger den). Ved en
   fejlet læsning er raw den sidst gyldige værdi. */
bool SvcIostatus_TakeDacSample(uint16_t *raw, DrvDacexp_Status_t *readStatus);

/* E13: U26 har ikke svaret OK i CFG_HEALTH_T_E13_MS. Kun Init rydder. */
bool SvcIostatus_IsU26Unresponsive(void);
