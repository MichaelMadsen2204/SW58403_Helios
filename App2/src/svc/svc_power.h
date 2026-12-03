/*
 * svc_power.h — Service Layer: tænd/sluk-tilstandsmaskine for Helios 2.0 (#7).
 *
 * Mekanismen er D333's svc_power (SW_U3_REBUILD @ fe1787d, PRD §8): STANDBY → STARTING →
 * RUNNING → STOPPING → STANDBY, ét tidsstempel pr. trin, og Tick fremfører, når trinnets tid er
 * udløbet. Ingen blokerende delays (NFR-011). Trin, rækkefølge og tider er Helios 1.0's
 * (PRD §4.1, FR-100, FR-101, FR-105, §5 TIM-04, TIM-50–53).
 *
 * Ansvarsdeling (som D333): svc_power skriver kun de power-GPIO'er, drv_sysio ejer. Resten af
 * trinenes handlinger udføres af Application Layer, som observerer GetState/GetStep:
 *   ON1  green bias fra, backlight-PWM           ON2  Legato_Initialize
 *   ON3  backlight fader ind                     ON4  indstillinger, IR til, U20/U16/U26-init,
 *   ON5  moduldetektion, DAC-init, inputvalidering    tællere
 *        (kalder SvcPower_SetPhonoStabilization)  ON6  backlight fader ud
 *   ON7  skærm, unmute, setInput, "#0:01;"        ON8  setDisplayIntensity
 *   OFF1 mute + output-mute, gem (§9.8, ShouldSaveOnOff), backlight 0
 *   OFF3 "#0:00;", USB-kommandotilstand ryddes    OFF4 (IR og INT0 ejes af app_boot/drv_sysio)
 *   STOPPING → STANDBY: sleep efter FR-120 (app_core).
 * AC-checket (FR-108, SP_RELAY) ligger i app_core (AppCore_AcCheck, #13). Ved match kalder
 * kompositionsroden SvcPower_RequestOn(), efter boot-beslutningen i app_boot.
 *
 * Tilstand og trin (GetStep):
 *   STANDBY  0
 *   STARTING 1..6  (ON1..ON6, startupFlg = 1)
 *   RUNNING  7, 8  (7 = ON7 holder sine 500 ms, 8 = ON8 udført; forbliver 8 til sluk)
 *   STOPPING 1..4  (OFF-trin 1..4)
 * Trinnummeret er kun entydigt sammen med tilstanden: læs altid GetState() først (som D333).
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* ON-sekvensens ventetider efter hvert trin (TIM-50, TIM-51; On_Off_Control.c:900-1092). */
#define SVCPOWER_T_ON1_MS          500u
#define SVCPOWER_T_ON2_MS          500u
#define SVCPOWER_T_ON3_MS          1500u
#define SVCPOWER_T_ON4_MS          3000u
#define SVCPOWER_T_STAB_MS         18000u   /* ON5, TIM-04 (FR-101) */
#define SVCPOWER_T_STAB_PHONO_MS   23000u   /* ON5 med phono-modul og valideret input 6 */
#define SVCPOWER_T_ON6_MS          1000u
#define SVCPOWER_T_ON7_MS          500u

/* Logo-blink under opstart (TIM-52, On_Off_Control.c:898). */
#define SVCPOWER_LOGO_BLINK_MS     250u

/* OFF-sekvensens ventetider efter hvert trin (TIM-53, On_Off_Control.c:1112-1179). */
#define SVCPOWER_T_OFF1_MS         5u       /* mute → forsyninger af */
#define SVCPOWER_T_OFF2_MS         700u     /* forsyninger af → "#0:00;" */
#define SVCPOWER_T_OFF3_MS         50u      /* "#0:00;" → IR fra */
#define SVCPOWER_T_OFF4_MS         50u      /* IR fra → sleep */

/* Trin, hvorfra on/off-knap og IR KeyOnOff må slukke (powerOnFlg sættes i ON4; §9.22). */
#define SVCPOWER_STEP_POWER_ON     4u
/* Trinnet med stabiliseringsventetiden (ON5). */
#define SVCPOWER_STEP_STABILIZE    5u
/* Første trin i RUNNING (ON7: startupFlg = 0, FR-107's RUNNING begynder). */
#define SVCPOWER_STEP_RUN_FIRST    7u
/* Trinnet, hvorfra brugeren må styre volumen, input, mute m.m. (ON8; §9.22, #7). */
#define SVCPOWER_STEP_USER_CONTROL 8u
/* OFF-trinnet, hvor "#0:00;" sendes ved indgangen (OFF3, FR-1201). */
#define SVCPOWER_STEP_OFF_STATUS   3u

typedef enum
{
    SVCPOWER_STANDBY = 0,
    SVCPOWER_STARTING,
    SVCPOWER_RUNNING,
    SVCPOWER_STOPPING,
} SvcPower_State_t;

/* Sluk-årsager (FR-106). Guards pr. årsag står ved SvcPower_RequestOff. */
typedef enum
{
    SVCPOWER_OFF_BUTTON = 0,      /* (a) on/off-knap, debounced af kalderen (TIM-55) */
    SVCPOWER_OFF_IR,              /* (b) IR KeyOnOff (12/124) */
    SVCPOWER_OFF_LINK,            /* (c) faldende flanke på 12V-linket, debounced (TIM-56) */
    SVCPOWER_OFF_LEFT_SUPPLY,     /* (d) udfald af venstre forsyning (TIM-57) */
    SVCPOWER_OFF_AUTO_STANDBY,    /* (e) Auto Standby (FR-107) */
} SvcPower_OffReason_t;

/* Nulstil til STANDBY. */
void SvcPower_Init(void);

/* Fremfør sekvensen højst ét trin pr. kald, når trinnets tid er udløbet. Blinker logoet. */
void SvcPower_Tick(void);

/* Start ON-sekvensen (ON1). Kun virksom fra STANDBY; ellers ignoreret (spec'et adfærd). */
void SvcPower_RequestOn(void);

/*
 * Start OFF-sekvensen (OFF1). Hændelses-API med direkte overgang (CONVENTIONS §3 form 2):
 * kalderen skal læse tilstanden igen efter kaldet. En ugyldig anmodning ignoreres:
 *   BUTTON, IR      STARTING fra ON4 og RUNNING (FR-106a/b, §9.22)
 *   LINK            STARTING og RUNNING (FR-106c)
 *   LEFT_SUPPLY     STARTING og RUNNING (FR-106d, også ON1-ON3; PRD §9.7)
 *   AUTO_STANDBY    kun RUNNING (FR-107)
 * Under STOPPING og i STANDBY ignoreres alle.
 */
void SvcPower_RequestOff(SvcPower_OffReason_t reason);

/*
 * ON5's ventetid: true giver SVCPOWER_T_STAB_PHONO_MS i stedet for SVCPOWER_T_STAB_MS
 * (FR-101). App kalder den i ON5, når phono-modulet er monteret og det validerede input er 6.
 * Virker kun i STARTING-trin 5; ellers ignoreret. Nulstilles ved hver ny ON-sekvens.
 */
void SvcPower_SetPhonoStabilization(bool phono);

SvcPower_State_t     SvcPower_GetState(void);
uint8_t              SvcPower_GetStep(void);         /* se tabellen øverst */
bool                 SvcPower_IsStartupActive(void); /* STARTING (legacy startupFlg) */
/*
 * Årsag til seneste accepterede sluk. Kun gyldig efter en accepteret RequestOff (STOPPING og den
 * følgende STANDBY). Før første sluk returneres SVCPOWER_OFF_BUTTON, som Init sætter. Der er
 * bevidst ingen NONE-værdi (som D333, OBS på #7 afgjort 2026-12-01).
 */
SvcPower_OffReason_t SvcPower_GetOffReason(void);

/*
 * Må den igangværende OFF-sekvens gemme indstillinger (§9.8, FR-105)? Kun når OFF startede fra
 * RUNNING, dvs. efter opstarten. Kalderen tjekker desuden selv, at indstillingerne er indlæst.
 */
bool SvcPower_ShouldSaveOnOff(void);

/*
 * Må brugeren styre forstærkeren (volumen, input, mute m.m.), uanset om kommandoen kommer fra
 * IR, UART eller touch? Sand fra ON8, til en OFF-sekvens starter (beslutning 2026-12-01, #7).
 * Den eneste adgangskontrol for brugerkommandoer: RUNNING begynder allerede i ON7, så
 * GetState() == RUNNING må ikke bruges til det (§9.22).
 */
bool SvcPower_IsUserControlAllowed(void);
