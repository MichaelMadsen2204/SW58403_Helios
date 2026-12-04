/*
 * svc_volume.h — Service Layer: relæ-volumen pr. kanal med balance, level match, AV og
 * make-before-break (PRD §4.3: FR-300–305, FR-320, FR-355, FR-860; TIM-09; NFR-004, NFR-005).
 *
 * Mekanismen er D333's `svc_volume` (@ fe1787d, bænkbevist D333 #54, #169). Tabeller, grænser,
 * faser og tider er Helios 1.0's (PRD §1): indeks 0–84, to expandere (U16 venstre, U20 højre),
 * tre MBB-faser skiftevis L og R med 2 ms efter hver skrivning (`Level_Control.c:125-165`).
 *
 * Forskel fra D333: make-before-break er en ikke-blokerende tilstandsmaskine. Request-
 * funktionerne sætter kun en ventende anmodning (CONVENTIONS §3 form 1, udskudt anmodning);
 * SvcVolume_Tick() udfører skrivningerne og venter med tidsstempler fra DrvTime_NowMs()
 * (NFR-011, TIM-09). En ny anmodning erstatter en ventende (latest wins, NFR-004). En sekvens,
 * der er i gang, afbrydes aldrig, for relæerne står i overlap midt i den.
 *
 * Fejlvej (NFR-005): Fejler en skrivning, afbrydes sekvensen, fejltilstanden sættes
 * (GetStatus), en fejlhændelse gemmes (TakeFault), den ventende anmodning droppes, og en
 * failsafe-sekvens kører relæerne til indeks 0 efter TIM-09. Fejler failsafe også, prøves den
 * igen hvert CFG_HEALTH_EXPANDER_RETRY_MS, indtil en sekvens lykkes, eller en kanal er død.
 * Selve muten (input-relæerne) ejes ikke af dette modul; kalderen mutes på
 * SvcVolume_GetStatus() og rapporterer SvcVolume_TakeFault() opad.
 *
 * Budget pr. expander (FR-830, #14, som D333 #235): Hver fejlet skrivning tæller for den kanal,
 * der fejlede (U16 venstre, U20 højre), højst én gang pr. CFG_HEALTH_EXPANDER_RETRY_MS.
 * Tællingen nulstilles, når kanalens sidste skrivning i en sekvens (fase 3) lykkes. Ved CFG_HEALTH_EXPANDER_ATTEMPTS talte fejl i
 * træk er kanalen død (IsExpanderDead), tidligst CFG_HEALTH_EXPANDER_BUDGET_MS efter første fejl,
 * og genforsøgene stopper. Brugerens anmodninger skrives stadig. Kun Init rydder den døde kanal.
 * Kendt begrænsning (beslutning 2026-12-02): Sekvensen skriver U16 først og afbrydes ved første
 * fejl, så er begge expandere døde, bliver kun U16 talt, og kun E21 vises (FR-830).
 * Audio-sekvensernes fejl (input-relæer, −6 dB, output-mute på U26) tæller ikke her; U26 er E13
 * (beslutning 2026-12-02 på #14).
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* TIM-09: ventetid efter hver skrivning i make-before-break (`Level_Control.c:133-164`). */
#define SVCVOLUME_T_MBB_WRITE_MS  2u
/* Tre faser × to kanaler (FR-301). */
#define SVCVOLUME_MBB_WRITES      6u

typedef enum
{
    SVCVOLUME_OK = 0,
    SVCVOLUME_ERR_I2C,        /* en skrivning fejlede; låst til en sekvens lykkes */
    SVCVOLUME_ERR_BUSY,       /* kun fra InitExpanders: en sekvens kører eller venter */
} SvcVolume_Status_t;

typedef enum
{
    SVCVOLUME_CH_LEFT = 0,
    SVCVOLUME_CH_RIGHT,
    SVCVOLUME_CH_COUNT
} SvcVolume_Channel_t;

/* Kontekst for indeks-beregningen (FR-302). Sættes af App ved input-skift. */
typedef struct
{
    uint8_t inp;          /* aktuelt input 1–11; 1–6 analoge, 7 og op digitale */
    bool    avActive;     /* inputtet er udpeget AV (FR-355) */
    uint8_t levelMatch;   /* level match for inputtet, 0–8 relæ-trin (FR-860) */
    bool    digiGain;     /* digital gain er slået til (kun digitale inputs) */
} SvcVolume_Context_t;

/* Nulstil alt: niveau 0, balance midt, defaults for start/max, kontekst analogt input 1. */
void SvcVolume_Init(void);

/*
 * Sæt begge expandere i en kendt udgangstilstand og gør portene til outputs (D333 #211, #235).
 *
 * U16 og U20 vågner med alle ben i høj-Z, og de mister forsyningen i standby. Ved hver tænding
 * kaldes derfor SvcVolume_Init() og derefter denne funktion, når expanderne har forsyning, og før
 * den første anmodning. Udgangstilstanden er tabellens indeks 0, så den første sekvens bliver en
 * ægte make-before-break fra et kendt punkt. Venstre først. Der stoppes ved første fejl.
 *
 *   SVCVOLUME_OK        begge kanaler er klar. Flere kald rører ikke bussen, før næste Init.
 *   SVCVOLUME_ERR_I2C   mindst én kanal er ikke klar. Kalderen spørger igen (gerne hvert tick)
 *                       og må ikke aktivere lyden imens: en expander i høj-Z giver fuld output
 *                       (PRD §9.32).
 *   SVCVOLUME_ERR_BUSY  en sekvens kører eller venter. Intet er skrevet.
 *
 * En fejlet init tæller i kanalens budget som en fejlet skrivning, og funktionen holder selv
 * kadencen: en kanal prøves højst én gang pr. CFG_HEALTH_EXPANDER_RETRY_MS. Er budgettet brugt,
 * er kanalen død (IsExpanderDead), og den prøves ikke igen før Init. Fejlen sætter hverken
 * GetStatus eller TakeFault, for returværdien er meldingen. Synkron: højst fire skrivninger pr.
 * kald. Hver har tre forsøg à 5 ms i drv_volctl, og der stoppes ved den første, der opgives: i
 * værste fald tre skrivninger, der lykkes i tredje forsøg (3 × 10 ms), og én, der opgives
 * (15 ms), altså ca. 45 ms. Uden fejl under 1 ms.
 */
SvcVolume_Status_t SvcVolume_InitExpanders(void);

/* Kør tilstandsmaskinen ét skridt. Kaldes fra main-loopet. */
void SvcVolume_Tick(void);

/*
 * Ren beregning af relæ-indekset for én kanal (FR-302, FR-320, FR-355, §9.10):
 *   AV:                      CFG_VOLUME_AV_INDEX (66), uden balance, level match og gain
 *   Analogt input:           niveau + balance + level match
 *   Digitalt med gain:       niveau + 6 + balance
 *   Digitalt uden gain:      niveau + balance
 * Alle veje har loft ved 84. Balance over 12 og level match over 8 klemmes.
 */
uint8_t SvcVolume_CalcIndex(uint8_t level, uint8_t balance, const SvcVolume_Context_t *ctx,
                            SvcVolume_Channel_t ch);

/* Gem konteksten. Skriver intet; kalderen bestiller SvcVolume_RequestRestore(). */
void SvcVolume_SetContext(const SvcVolume_Context_t *ctx);

/* Balance 0–12, midte 6 (FR-320). Klemmes til 12. Skriver intet (som SetContext). */
void    SvcVolume_SetBalance(uint8_t balance);
uint8_t SvcVolume_GetBalance(void);

/*
 * Start- og maxniveau (FR-303): start 0–66, max 20–84. Startniveauet følger maxniveauet ned,
 * og maxniveauet følger startniveauet op. LoadLimits klemmer ved indlæsning (EEPROM).
 */
void    SvcVolume_SetStartLevel(uint8_t start);
void    SvcVolume_SetMaxLevel(uint8_t max);
void    SvcVolume_LoadLimits(uint8_t start, uint8_t max);
uint8_t SvcVolume_GetStartLevel(void);
uint8_t SvcVolume_GetMaxLevel(void);

/*
 * Bestil et absolut niveau (UART, tænding). Afvises (false), hvis niveauet er over max
 * (`uart_control.c:341-344`).
 */
bool SvcVolume_RequestLevel(uint8_t level);

/* Bestil startniveauet (ved tænding, FR-303). */
void SvcVolume_RequestStartLevel(void);

/*
 * Ét trin op eller ned (touch, IR, repeat; FR-304). Afvises (false) på et AV-input (FR-355),
 * ned fra 0 og op fra max. Trinnet regnes fra det senest bestilte niveau.
 */
bool SvcVolume_RequestStep(bool up);

/* Skriv indeks 0 på begge kanaler uden at ændre niveauet (mute, §9.11). */
void SvcVolume_RequestZero(void);

/* Skriv niveauet igen ud fra den aktuelle kontekst og balance (input-skift, unmute, menu). */
void SvcVolume_RequestRestore(void);

/* Det senest bestilte niveau (det GUI viser). Ved en fejl falder det tilbage til det
   bekræftede niveau, så det ikke klatrer, mens relæerne står stille (D333 #182). */
uint8_t SvcVolume_GetLevel(void);

/* Sidst bekræftede relæ-indeks for kanalen (opdateres kun, når alle seks skrivninger lykkedes). */
uint8_t SvcVolume_GetIndex(SvcVolume_Channel_t ch);

/* true, mens en make-before-break-sekvens kører eller en anmodning venter. Et genforsøg af
   failsafe, der venter på kadencen, tæller ikke (svc_mute venter på IsBusy). */
bool SvcVolume_IsBusy(void);

/* Auto-mute-betingelsen (FR-305): niveau 0 på et input, der ikke er AV. */
bool SvcVolume_IsAutoMuteLevel(void);

/* Aktuel fejltilstand (NFR-005). Sættes, når en skrivning fejler, og ryddes af Init og af en
   senere sekvens, der lykkes, så apparatet ikke hænger i mute efter en forbigående fejl. */
SvcVolume_Status_t SvcVolume_GetStatus(void);

/* Fejlhændelse (NFR-005, "rapportér opad"): true, hvis en skrivning er fejlet siden sidste
   kald. Læs og ryd: kun dette kald og Init rydder den, ikke en sekvens, der lykkes (fx muten
   efter fejlen, §9.11). App sender den videre til app_health (FR-830), som låser den, ligesom
   D333 har latchen i app_health. Beslutning 2026-12-01 på #9. */
bool SvcVolume_TakeFault(void);

/* true, når kanalens expander (venstre = U16, højre = U20) har brugt sit budget (se øverst).
   Låst til Init. App sender den til app_health som expanderDeadL/R → E21/E22 (gæld: #19). */
bool SvcVolume_IsExpanderDead(SvcVolume_Channel_t ch);
