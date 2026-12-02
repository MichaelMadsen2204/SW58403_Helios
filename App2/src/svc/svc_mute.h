/*
 * svc_mute.h — Service Layer: pop-fri mute-tilstandsmaskine (PRD §4.2, §4.3, §9.11, §9.13,
 * §9.32; FR-202, FR-305, FR-310, FR-314, FR-404; NFR-002, NFR-005, NFR-011; TST-01).
 *
 * Mekanismen er D333's `svc_mute` (@ fe1787d, bænkbevist D333 #54, #170, #174, #366):
 * prioritet mellem requests i IDLE, transition-mute med post-action og hold, generationstæller,
 * user-mute, auto-mute ved niveau 0, mute-lås og Abort.
 *
 * Helios' aktuatorer (§9.11) i stedet for D333's udgangsrelæ:
 *   - Mute:   niveauet sættes til 0, derefter åbnes input-relæerne, og DAC-kanalen mutes, når et
 *             digitalt input er valgt.
 *   - Unmute: relæet for det aktuelle input lukkes, DAC-kanalen unmutes (kun gennem lock-gaten),
 *             og niveauet gendannes.
 * Output-mute-bitten (U26 bit 7) bruges kun af power-sekvenserne og af mute-låsen (§9.32).
 *
 * DAC-kanalen unmutes kun her (§9.13, FR-404). Det sker, når der ikke er user-mute, auto-mute,
 * hold eller lås, og gaten (SvcMute_Ops_t.dacGate) er åben: på USB kræver den kabel og lock, på
 * S/PDIF er den altid åben. Gaten evalueres i hvert IDLE-tick, mens der spilles, så en
 * statusændring (lock tabt eller fundet, kabel ud eller i) slår igennem uden en ny request. Der
 * skrives kun ved ændring.
 *
 * Forskelle fra D333 (ud over aktuatorerne):
 *   - Transition-mute har et analog-flag. Ved digital → digital (FR-202) springes niveau 0 og
 *     relæerne over, men post-actionen og holdet gælder stadig. D333 skifter direkte uden hold.
 *   - Genvejen "allerede muted nok" kræver, at input-relæerne faktisk er åbne. Under et hold efter
 *     et digitalt skift er de lukkede, så et nyt analogt skift kører hele sekvensen.
 *   - svc_volume er asynkron i Helios (#9). Volumen-ops er derfor request + busy i stedet for
 *     D333's synkrone kald, og ventetiden efter niveau 0 starter først, når sekvensen er færdig.
 *   - Failsafe (NFR-005): Er volumen-servicen i fejl, mens der spilles, mutes der med relæer og
 *     DAC-kanal uden niveau 0 (svc_volume kører selv sin failsafe til indeks 0). Det samme sker,
 *     hvis gendannelsen af niveauet fejler. Unmute-vejene er spærret, så længe fejlen står. Når
 *     svc_volume igen er OK (en senere sekvens er lykkedes), unmutes der automatisk, medmindre
 *     user-mute, auto-mute, hold eller lås holder muten. Fejlen rapporteres opad af App
 *     (SvcVolume_TakeFault via app_audio_ctrl), ikke herfra.
 *
 * Servicen kender hverken svc_volume, svc_input eller svc_dac (NFR-002). App-laget
 * (app_audio_ctrl) wirer dem ind som callbacks i SvcMute_Ops_t.
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Ventetider. Efter niveau 0 og efter unmute er D333's (TIM-06/07, bænktestes på Helios, §9.11).
   Efter relæ-mute er 1.0's 20 ms (TIM-70, `MB_IOexp_U26_Control.c:464`), nu som tilstand. */
#define SVCMUTE_T_VOL0_SETTLE_MS     3u
#define SVCMUTE_T_MUTE_SETTLE_MS     20u
#define SVCMUTE_T_UNMUTE_SETTLE_MS   15u
/* Hold efter et inputskift (TIM-08, FR-202): langt ved niveau > 0 eller AV, ellers kort. */
#define SVCMUTE_T_HOLD_SHORT_MS      200u
#define SVCMUTE_T_HOLD_LONG_MS       2000u
/* Mindste afstand mellem to forsøg på at skrive DAC-kanalen efter en fejl (samme kadence som
   svc_dac's gen-forsøg, §9.19). */
#define SVCMUTE_T_DAC_RETRY_MS       500u

/* DAC-kanalens gate (FR-404), set fra App. */
typedef enum
{
    SVCMUTE_DAC_NONE = 0,       /* analogt input: DAC-kanalen røres ikke */
    SVCMUTE_DAC_GATE_CLOSED,    /* digitalt input, men kanalen må ikke unmutes (USB uden lock) */
    SVCMUTE_DAC_GATE_OPEN,      /* digitalt input, og kanalen må unmutes */
} SvcMute_DacGate_t;

/*
 * Operationer leveret af App (app_audio_ctrl). Alle skal være sat; et NULL-felt springes over
 * (en bool-operation, der mangler, regnes som lykkedes). App ejer fejlrapporteringen (TakeFault).
 *   - openInputRelays og lockOutputMute er void: mute er best-effort, og niveauet står allerede på
 *     indeks 0 (§9.11).
 *   - closeInputRelay returnerer false, når unmuten ikke må eller ikke kunne gennemføres (fx −6 dB
 *     kunne ikke skrives, eller intet input er valgt). Så forbliver servicen mutet uden at gendanne
 *     niveauet (NFR-005), og SvcMute_IsUnmuteFailed() er true, til en ny unmute-request lykkes.
 *     Der prøves ikke igen af sig selv.
 *   - setDacMute returnerer false ved fejl. Kanalens tilstand antages da uændret, og gaten
 *     prøver igen tidligst efter SVCMUTE_T_DAC_RETRY_MS.
 */
typedef struct
{
    /* Volumen (svc_volume). */
    void              (*requestVolumeZero)(void);      /* indeks 0, niveauet bevares */
    void              (*requestVolumeRestore)(void);   /* niveauet ud fra kontekst og balance */
    bool              (*isVolumeBusy)(void);           /* sekvens kører eller venter */
    bool              (*isVolumeFaulted)(void);        /* svc_volume står i fejl (NFR-005) */
    bool              (*willAutoMuteAtRestore)(void);  /* niveau 0 på et input, der ikke er AV */
    /* Aktuatorer. */
    void              (*openInputRelays)(void);        /* alle input-relæer åbne */
    bool              (*closeInputRelay)(void);        /* relæet for det aktuelle input */
    bool              (*setDacMute)(bool mute);        /* DAC-kanalen */
    SvcMute_DacGate_t (*dacGate)(void);                /* FR-404; læser kun cachet status */
    void              (*lockOutputMute)(void);         /* output-mute på U26 (§9.32) */
} SvcMute_Ops_t;

/* Post-action udført muted under en transition. ctx er uigennemsigtig. */
typedef void (*SvcMute_PostAction_t)(void *ctx);

/* Nulstil tilstandsmaskinen og gem operationerne (kopieres). */
void SvcMute_Init(const SvcMute_Ops_t *ops);

/* Kør tilstandsmaskinen ét skridt og hold-timeren. Main-loop only. */
void SvcMute_Tick(void);

/*
 * Sæt sekvensen i hvile (IDLE) og ryd ventende requests, post-action, apply og hold. Rører
 * bevidst ikke relæer eller DAC og ikke user-, auto- eller låse-tilstanden. Til STOPPING-indgangen
 * (CONVENTIONS §1, "Eksklusivt ejerskab via komposition"), som D333 #193.
 */
void SvcMute_Abort(void);

/*
 * Mute-låsen (§9.32): træk output-mute straks, åbn input-relæerne (og DAC-kanalen på et digitalt
 * input), og hold muten resten af tænd-cyklussen. Ingen unmute-vej slipper den. Niveau 0 springes over i senere sekvenser (en død volumen-expander kan
 * ikke skrives). Overlever Abort; kun Init (ny boot) rydder den.
 */
void SvcMute_LockMuted(void);

/* --- Requests (prioriteten afgøres i IDLE) --- */

void SvcMute_RequestUserMute(void);        /* (4) touch, IR, UART (FR-310) */
void SvcMute_RequestUserUnmute(void);      /* (6) spærret af hold, auto-mute og apply. Prøver
                                              også en fejlet unmute igen (IsUnmuteFailed). */

/*
 * (3) Transition med post-action (FR-202). analogMute = true kører niveau 0 og relæ-mute før
 * post-actionen, medmindre relæerne allerede er åbne. analogMute = false (digital → digital)
 * udfører post-actionen uden at mute. Post-actionen starter selv holdet. En ny request erstatter
 * en ventende (NFR-004).
 */
void SvcMute_RequestTransitionMute(SvcMute_PostAction_t action, void *ctx, bool analogMute);
void SvcMute_RequestTransitionUnmute(void);   /* (5) normalt fra hold-udløbet */

void SvcMute_RequestAutoMuteAtZero(void);  /* (1) niveau 0 på et input, der ikke er AV (FR-305) */
void SvcMute_RequestAutoUnmute(void);      /* (2) niveau > 0 igen, eller inputtet er AV */

/* (Gen)start holdet i durationMs. Øger generationstælleren, så et ældre holds udløb ikke
   afkorter det nye. Kaldes af post-actionen. */
void SvcMute_RestartTransitionHold(uint32_t durationMs);

/* --- Status --- */

bool SvcMute_IsRelayMuted(void);           /* input-relæerne er åbne */
bool SvcMute_IsDacMuted(void);             /* DAC-kanalen er (antaget) mutet */
bool SvcMute_IsUserMuted(void);
bool SvcMute_IsAutoMutedAtZero(void);
bool SvcMute_IsTransitionHoldActive(void);
bool SvcMute_IsFailsafeMuted(void);        /* mutet af en volumenfejl (NFR-005) */
bool SvcMute_IsLockedMuted(void);
bool SvcMute_IsUnmuteFailed(void);         /* sidste unmute kunne ikke lukke relæet */
bool SvcMute_IsIdle(void);

/* Dirty-flag til GUI: sættes, når mute-tilstanden ændrer sig synligt. */
bool SvcMute_GetDirtyFlag(void);
void SvcMute_ClearDirtyFlag(void);

#ifdef UNIT_TEST
uint32_t SvcMute_GetHoldGeneration(void);
#endif
