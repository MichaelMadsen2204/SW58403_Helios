/*
 * svc_dac.h — Service Layer: DAC-modulet (PRD §4.6; FR-203, FR-400–406; §9.13, §9.15, §9.16,
 * §9.19; NFR-004, NFR-005, NFR-011; TST-04, TST-55).
 *
 * Mekanismen er D333's `svc/svc_dac` (@ fe1787d, bænkbevist D333 #53; retry host-verificeret i
 * #234, #245, #408). Servicen orkestrerer drv_es9039, drv_ak4118 og drv_dacexp: init, valg af
 * digitalt input, filtre, status fra den delte poll, retry med eskalering (E31) og helbreds-gaten
 * (D333 #97). Registerværdierne ligger i driverne.
 *
 * Forskelle fra D333:
 *   - Inputs: USB er 7, S/PDIF er 8–11 (D333: 6 og 7–10). SPDIF_SEL = inp − 2, RX = inp − 8.
 *   - SelectInput efterlader DAC-kanalen MUTET (§9.13). Kanalen unmutes kun af svc_mute via
 *     SetChannelMute, når App's gate er åben (FR-404). D333's SelectInput unmuter selv efter
 *     S/PDIF-sekvensen, og D333's ApplyLockGate muter og unmuter. Her skriver svc_dac kun
 *     receiver og filtre ved en statusændring (FR-405), aldrig kanalens mute.
 *   - FR-203 blokerer ikke (NFR-011): SelectInput muter kanalen og starter sekvensen, og
 *     SvcDac_Tick kører resten med ventetiderne som tilstande (TIM-76: 75 + 100 ms efter mute,
 *     5 ms mellem BCK-skrivningerne, 5 + 30 ms før sekvensen er færdig). Mens sekvensen kører,
 *     er valget "ventende" (IsSelectPending), så App holder gaten lukket. D333 blokerer i 30 ms.
 *   - Status anvendes i SvcDac_Tick, når en ny prøve er kommet (UpdateFromRaw). D333 har et
 *     separat ApplyLockGate-kald fra App.
 *   - S/PDIF-Fs kommer fra Helios' egen tilstandsmaskine i SvcDac_Tick (§9.15, TIM-78/79), ikke
 *     fra D333's SvcDac_GetSpdifFsHz.
 *   - En ugyldig PCM-filterværdi giver filter 4 (FR-401). D333 afviser den.
 *   - Init venter med en ventefunktion fra kalderen (FR-400). Bænk-hooks (D333 #392) er ikke med.
 *
 * Retry-kontrakt (§9.19, D333 #234/#245/#408): Fejler en skrivning i FR-203 eller ved en
 * statusændring, huskes det ønskede input, og hele DAC-delen prøves igen hver
 * SVCDAC_SELECT_RETRY_MS, højst SVCDAC_SELECT_RETRIES gange. Budgettet gælder transiente fejl og
 * NACK. ERR_PARAM fra en driver (programmeringsfejl) eskalerer straks. En eskalering holder til
 * næste SelectInput, CancelSelect eller Init. Mens helbreds-gaten er lukket, bruges budgettet ikke.
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "cfg/cfg_product.h"
#include "drv/drv_dacexp.h"   /* DrvDacexp_Status_t: læseudfaldet i UpdateFromRaw (D333 #312) */

#define SVCDAC_INPUT_USB          CFG_PRODUCT_FIRST_DIGITAL_INP            /* 7 */
#define SVCDAC_INPUT_SPDIF_FIRST  ((uint8_t)(CFG_PRODUCT_FIRST_DIGITAL_INP + 1u))   /* 8 */
#define SVCDAC_INPUT_SPDIF_LAST   CFG_PRODUCT_INPUT_COUNT                  /* 11 */
#define SVCDAC_INPUT_NONE         0u
/* S/PDIF-kilden i ES9039 register 89 er inp − 2 (1.0 `(curInp − 2) · 16 + 4`). */
#define SVCDAC_SPDIF_SEL_OFFSET   2u

/* PCM-filter (FR-401): 1–7, en ugyldig værdi giver 4 (1.0 `Dac_Control.c:339-382`). */
#define SVCDAC_PCM_FILTER_DEFAULT 4u

/* Init (FR-400, TIM-20): settling efter async, og efter mux'en før automute (1.0 dacSetup). */
#define SVCDAC_T_INIT_SETTLE_MS   500u
#define SVCDAC_T_MUX_SETTLE_MS    1u

/* FR-203 (TIM-76): efter kanal-mute (75 + 100 ms), mellem BCK-skrivningerne og før færdig. */
#define SVCDAC_T_MUTE_SETTLE_MS   175u
#define SVCDAC_T_BCK_MS           5u
#define SVCDAC_T_SPDIF_SETTLE_MS  30u

/* Retry (§9.19, TIM-77). */
#define SVCDAC_SELECT_RETRY_MS    500u
#define SVCDAC_SELECT_RETRIES     10u

/* Helbreds-gaten (D333 #97, #312): så mange transiente læsefejl i træk lukker den. NACK lukker
   straks. Første OK-læsning åbner igen. */
#define SVCDAC_UNRESPONSIVE_AFTER 3u

/* S/PDIF-Fs (§9.15, TIM-78/79; 1.0 `screen_Action.c:1142-1301`). */
/* Første læsning efter (re)init: 30 ms efter TIM-78. 1.0's kode venter kun 20 ms efter
   re-init ved lock-flanken (DIR_FS_LOCK_EDGE_REINIT_DELAY_MS) og 30 ms ved en ny runde; 2.0
   bruger PRD'ens 30 ms begge steder. */
#define SVCDAC_FS_T_FIRST_MS        30u
#define SVCDAC_FS_T_RETRY_MS        20u    /* ny læsning efter en ugyldig */
#define SVCDAC_FS_RETRIES           10u    /* ugyldige læsninger pr. runde */
#define SVCDAC_FS_ROUNDS_BEFORE_REINIT 3u  /* fejlede runder før DIR'en initialiseres igen */
#define SVCDAC_FS_REINIT_MAX        3u     /* re-init pr. lock */
#define SVCDAC_FS_T_REINIT_GAP_MS   600u   /* mindste afstand mellem to re-init */
#define SVCDAC_FS_T_MONITOR_MS      200u   /* overvågning under lock */
#define SVCDAC_FS_MONITOR_BAD       3u     /* ugyldige i træk under overvågning før "intet Fs" */
#define SVCDAC_FS_INVALID           1u     /* DIR'ens kode for "intet gyldigt Fs" (1.0 dacFsTabel[1]) */

typedef enum
{
    SVCDAC_OK = 0,
    SVCDAC_ERR_PARAM,
    SVCDAC_ERR_DRIVER,          /* en underliggende driver fejlede */
    SVCDAC_ERR_NOT_INSTALLED,   /* intet DAC-modul, eller init er ikke lykkedes */
    SVCDAC_ERR_NOT_RESPONDING,  /* helbreds-gaten er lukket; ingen I²C forsøgt */
} SvcDac_Result_t;

/* DAC-modulets status fra seneste OK-læsning af expanderen (FR-403, bittene fra §4.6). */
typedef struct
{
    uint8_t usbFsCode;    /* bit 0–3 */
    bool    signalLock;   /* bit 8 */
    bool    dirInt;       /* bit 10 */
    bool    usbCharging;  /* bit 11 */
    bool    dsdOn;        /* bit 12 */
    bool    usbPlugged;   /* bit 13 */
    bool    dacMute;      /* bit 14 */
} SvcDac_Status_t;

/* Ventefunktion til init. Kompositionsroden giver en, der venter og stryger watchdoggen. */
typedef void (*SvcDac_SettleFn_t)(uint32_t ms);

/*
 * Init (FR-400), kun når DAC-modulet er detekteret i ON5 (FR-407): expanderen, async, 500 ms,
 * dacSetup (2 × 150 ms efter volume-rate), mux til DIR, 1 ms, automute til og dirSetup.
 * Blokerer i ca. 800 ms gennem settle. Det er undtagelsen fra NFR-011 for område 4. Nulstiller al
 * tilstand først, så en fejlet init efterlader modulet ikke-installeret. dsdLpFilter er settingen.
 * En fejlet init vises som E31 (IsSelectEscalated, ny eskaleringstælling) til næste Init. D333
 * kalder init best-effort uden returkanal; Helios gør fejlen synlig (review af PR #43).
 */
SvcDac_Result_t SvcDac_Init(uint8_t pcmFilter, bool dsdLpFilter, SvcDac_SettleFn_t settle);

/*
 * Vælg digitalt input 7–11 (FR-203). Muter kanalen og starter sekvensen; SvcDac_Tick gør den
 * færdig. Kanalen står mutet bagefter (§9.13). Et nyt valg erstatter et ventende (NFR-004) og får
 * fuldt budget. SVCDAC_OK betyder, at sekvensen er startet.
 */
SvcDac_Result_t SvcDac_SelectInput(uint8_t inp);

/*
 * DAC-kanalens mute (register 86). Kaldes kun af svc_mute via App.
 *
 * Gen-forsøgs-kontrakt (#12): Ved alt andet end SVCDAC_OK regner kalderen kanalen for uændret og
 * prøver igen tidligst efter SVCMUTE_T_DAC_RETRY_MS. Funktionen prøver ikke selv igen. Den returnerer
 * straks uden I²C med SVCDAC_ERR_NOT_RESPONDING, når helbreds-gaten er lukket, og
 * SVCDAC_ERR_NOT_INSTALLED uden DAC-modul.
 */
SvcDac_Result_t SvcDac_SetChannelMute(bool mute);

/* Annullér et ventende eller eskaleret valg uden I²C (skift til et analogt input, NFR-004). Indtil
   næste SelectInput skriver servicen ikke receiver, filtre eller DIR. */
void SvcDac_CancelSelect(void);

/*
 * Kaldes fra main-loopet (AppAudioCtrl_Tick, mens audio er klar): FR-203-sekvensen, retry,
 * statusændringer (FR-405: receiver og filtre på USB, PCM-filtret på S/PDIF; kun ved ændring) og
 * S/PDIF-Fs (§9.15).
 */
void SvcDac_Tick(void);

/*
 * En rå læsning af expanderen fra svc_iostatus' poll (FR-403), med driverens eget læseudfald
 * (D333 #312). OK pakker statusordet ud og åbner helbreds-gaten. En transient fejl tæller mod
 * SVCDAC_UNRESPONSIVE_AFTER, og alt andet lukker gaten straks. Ingen I²C. No-op før init.
 */
void SvcDac_UpdateFromRaw(uint16_t raw, DrvDacexp_Status_t readStatus);

/* PCM-filter 1–7 (FR-401); en ugyldig værdi giver filter 4. Gemmes altid og skrives straks. Er
   gaten lukket, eller fejler skrivningen, skrives den ved næste Tick med åben gate. */
SvcDac_Result_t SvcDac_SetPcmFilter(uint8_t filter);

/* DSD-lavpas (FR-402). Gemmes altid; skrives kun på USB med DSD. Lukket gate eller fejl: som
   SetPcmFilter. */
SvcDac_Result_t SvcDac_SetDsdLpFilter(bool on);

bool    SvcDac_IsInstalled(void);
bool    SvcDac_IsResponsive(void);       /* helbreds-gaten er åben */
bool    SvcDac_IsSelectPending(void);    /* sekvensen kører eller venter på retry */
bool    SvcDac_IsSelectEscalated(void);  /* budgettet er brugt, en driver gav ERR_PARAM, eller init fejlede */
uint32_t SvcDac_GetEscalationCount(void);/* monoton; app_health viser E31 igen ved en ny */
uint8_t SvcDac_GetCurrentInput(void);    /* det input, DAC'en sidst blev færdig med (0 = intet) */
uint8_t SvcDac_GetPcmFilter(void);

/* Seneste status (cachet; ingen I²C). Aldrig NULL. */
const SvcDac_Status_t *SvcDac_GetStatus(void);

/* S/PDIF-Fs-koden fra DIR'en (0–15, §9.15). SVCDAC_FS_INVALID uden gyldigt Fs. */
uint8_t SvcDac_GetSpdifFsCode(void);
