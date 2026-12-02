/*
 * app_audio_ctrl.h — Application Layer: audio-sekvensering og politik for mute, volumen og input
 * (PRD §4.2, §4.3, §4.6; FR-200–207, FR-305, FR-310, FR-314, FR-355, FR-404; NFR-002, NFR-004,
 * NFR-005; TST-01, TST-03, TST-04).
 *
 * Mekanismen er D333's `app_audio_ctrl` (@ fe1787d, bænkbevist D333 #54, #170, #174, #175, #366).
 * Modulet binder svc_mute, svc_volume, svc_input og svc_dac sammen (NFR-002: servicerne kender
 * ikke hinanden). Det ejer det brugersynlige input og politikken; relæ- og registerarbejdet ligger
 * i servicerne, og rækkefølgen håndhæves af svc_mute.
 *
 * Alle kilder (touch, IR, UART) går gennem samme funktioner (FR-207, §9.23). Før SetReady(true)
 * afvises alt fra brugeren (svc_power ON8, §9.22).
 *
 * Forskelle fra D333:
 *   - Inputs 1–11, −6 dB på 4 og 5, maxInp 5/6/11 og AV på input 3 og/eller 4 (Helios 1.0).
 *   - Et digitalt skift (digital → digital) holder også (FR-202), og DAC-kanalen unmutes kun af
 *     svc_mute gennem gaten her (§9.13, FR-404). Der er ingen monitor.
 *   - Modulerne (phono, DAC) og indstillingerne (AV, level match, digital gain) gives udefra med
 *     SetModules og SetSettings, indtil svc_iostatus (#15) og cfg_settings (#10) er flettet.
 *   - Fejl rapporteres opad som en hændelse (TakeFault, NFR-005), som App sender til app_health.
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "cfg/cfg_product.h"
#include "cfg/cfg_settings.h"

typedef enum
{
    APPAUDIO_OK = 0,
    APPAUDIO_REJECTED,     /* afvist af politik: ikke klar, findes ikke, hold, AV, grænse */
} AppAudioCtrl_Status_t;

/* AV-masken har 1.0's EEPROM-kodning. Én kilde: cfg_settings (#10). */
#define APPAUDIO_AV_INP3   CFG_SETTINGS_AV_INP3
#define APPAUDIO_AV_INP4   CFG_SETTINGS_AV_INP4
#define APPAUDIO_AV_MASK   CFG_SETTINGS_AV_MASK

/* Level match findes for de analoge inputs 1–6 (FR-860). */
#define APPAUDIO_LVLMATCH_COUNT  ((uint8_t)(CFG_PRODUCT_FIRST_DIGITAL_INP - 1u))

/* Brugerindstillinger, som audio-politikken læser. */
typedef struct
{
    uint8_t avMask;                              /* APPAUDIO_AV_* (FR-355) */
    uint8_t levelMatch[APPAUDIO_LVLMATCH_COUNT]; /* 0–8 relæ-trin pr. input 1–6 (FR-860) */
    bool    digitalGain;                         /* digital gain slået til (FR-302) */
} AppAudioCtrl_Settings_t;

/* Snapshot til GUI og IR-kontekst. */
typedef struct
{
    uint8_t input;          /* aktuelt input 1–11 (0 før første skift) */
    uint8_t volume;         /* senest bestilte niveau */
    uint8_t maxInp;         /* 5, 6 eller 11 ud fra modulerne (FR-200) */
    bool    isAv;
    bool    isDigital;
    bool    userMuted;
    bool    autoMuted;      /* auto-mute ved niveau 0 (FR-305): mute-knappen deaktiveres */
    bool    muteIndicated;  /* user-mute og (niveau > 0 eller AV), som D333 #174 */
    bool    inputMuted;     /* et inputskift venter eller holder: volumentrin ignoreres */
} AppAudioCtrl_State_t;

/* Nulstil og wire svc_mute's operationer (initialiserer svc_mute). Ikke klar bagefter. Ingen
   moduler og ingen AV, level match 0, digital gain til. */
void AppAudioCtrl_Init(void);

/* Auto-mute-politikken (D333 #75/#83), svc_dac's gen-forsøg og fejlopsamling. Main-loop: efter
   SvcVolume_Tick og SvcMute_Tick. */
void AppAudioCtrl_Tick(void);

/*
 * Brugeren må styre (ON8). false ved STOPPING-indgangen (samme kant som SvcMute_Abort) nulstiller
 * menu-gaten og et ventende inputskift (D333 #205).
 *
 * Kontrakt ved tænding: app.c kalder SetReady(true) og straks derefter SetInput med det gemte og
 * validerede input (SvcInput_ValidateAtPowerOn) i samme main-loop-skridt, før næste
 * AppAudioCtrl_Tick. SetInput afvises før SetReady(true). Indtil et input er valgt, unmutes der
 * ikke: relæet kan ikke lukkes (OpCloseRelay med input 0 skriver intet og giver ingen fejl).
 */
void AppAudioCtrl_SetReady(bool ready);

/* Modul-detektionen fra ON5 (FR-407). Moduler kan ikke skiftes, mens enheden er tændt. */
void AppAudioCtrl_SetModules(bool phonoPresent, bool dacPresent);

/*
 * Indstillingerne (AV, level match, digital gain). Genberegner volumen-konteksten for det
 * aktuelle input uden at skrive; auto-mute-politikken retter muten, hvis inputtet bliver eller
 * holder op med at være AV. Afvises, hvis avMask har andre bit end APPAUDIO_AV_MASK.
 */
AppAudioCtrl_Status_t AppAudioCtrl_SetSettings(const AppAudioCtrl_Settings_t *settings);

/*
 * Skift input (FR-202, FR-207). Et input, der ikke findes i modul-konfigurationen, afvises, og et
 * genvalg gør intet (§9.23). Ellers bestilles en transition i svc_mute: analog mute, når det gamle
 * eller det nye input er analogt, og altid hold bagefter. Latest wins (NFR-004).
 */
AppAudioCtrl_Status_t AppAudioCtrl_SetInput(uint8_t inp);

/* Ét volumentrin (touch, IR, repeat; FR-304, FR-305). Afvises før klar, på AV, under et
   inputskift og ved grænserne. Vol-op fra 0 eller fra user-mute unmuter; vol-ned aldrig. */
AppAudioCtrl_Status_t AppAudioCtrl_VolumeStep(bool up);

/* Absolut niveau (UART). Samme regler; over max afvises. */
AppAudioCtrl_Status_t AppAudioCtrl_SetVolume(uint8_t level);

/* User-mute til/fra (FR-310): kun når niveauet er over 0 eller inputtet er AV. */
AppAudioCtrl_Status_t AppAudioCtrl_ToggleUserMute(void);

/* Menu (FR-314). Entry muter; exit genberegner konteksten og unmuter, hvis brugeren ikke selv
   var mutet ved entry. Begge er idempotente (D333 #234, #392). */
void AppAudioCtrl_MenuEntry(void);
void AppAudioCtrl_MenuExit(void);

void AppAudioCtrl_GetState(AppAudioCtrl_State_t *state);

/* Fejlhændelse (NFR-005), læs og ryd: true, hvis en audio-skrivning er fejlet siden sidste kald
   (volumen via SvcVolume_TakeFault, input-relæer, −6 dB, output-mute-låsen eller DAC-kanalens
   mute). */
bool AppAudioCtrl_TakeFault(void);

/* Dirty-flag til GUI: egen ændring eller svc_mute's. */
bool AppAudioCtrl_GetDirtyFlag(void);
void AppAudioCtrl_ClearDirtyFlag(void);
