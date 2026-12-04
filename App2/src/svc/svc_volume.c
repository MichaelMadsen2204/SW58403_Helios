/*
 * svc_volume.c — relæ-volumen med level match og make-before-break (se svc_volume.h).
 *
 * Tilstandsmaskine (CONVENTIONS §3, én pr. modul):
 *   IDLE   — intet kører. En ventende anmodning startes i næste Tick.
 *   MBB    — make-before-break i gang. Undertilstanden s_mbbStep (0–6) er antal udførte
 *            skrivninger; den nulstilles ved indgang og drives kun herfra (§3, hierarkisk).
 *            Skrivning k er fase k/2 + 1 på kanal k % 2 (L, R, L, R, L, R), og efter hver
 *            skrivning ventes TIM-09 (legacy `Level_Control.c:125-165`).
 *   SETTLE — efter en fejlet skrivning ventes TIM-09, før failsafe-sekvensen starter.
 *
 * Genforsøg af failsafe (s_retryArmed, budgettet pr. expander, #14) er en udskudt anmodning med
 * timer, ikke en egen tilstand (CONVENTIONS §3 form 3a):
 *   sættes  — i EnterFault, når den fejlede sekvens selv var failsafe, og ingen kanal er død,
 *   ryddes  — af Init, af FinishSequence (en sekvens lykkedes) og af EnterFault ved en fejl i en
 *             anden sekvens (så er failsafe allerede ventende),
 *   forbruges — i Tick, når maskinen er i IDLE, og CFG_HEALTH_EXPANDER_RETRY_MS er gået siden
 *             den seneste talte fejl. Det bliver til s_failsafePending.
 *   Den tæller ikke i IsBusy, så svc_mute ikke venter på kadencen.
 *
 * IR slås ikke fra under sekvensen (FR-301, §9.12): bus-guarden ligger i IR-driveren.
 */
#include "svc_volume.h"
#include "cfg/cfg_volume.h"
#include "cfg/cfg_health.h"
#include "drv/drv_volctl.h"
#include "drv/drv_time.h"

/* Fase 1 tager ikke de to laveste bits i byte 1 fra det nye indeks med
   (legacy `Level_Control.c:128`: `(ny & 0xFC) | gammel`). */
#define SVCVOLUME_PHASE1_BYTE1_MASK  0xFCu
#define SVCVOLUME_RELAY_BYTES        3u

typedef enum
{
    SVCVOLUME_STATE_IDLE = 0,
    SVCVOLUME_STATE_MBB,
    SVCVOLUME_STATE_SETTLE
} SvcVolume_State_t;

/* Hvad en sekvens skriver. */
typedef enum
{
    SVCVOLUME_REQ_NONE = 0,
    SVCVOLUME_REQ_APPLY,      /* niveau + kontekst + balance */
    SVCVOLUME_REQ_ZERO,       /* indeks 0, niveauet bevares (mute, §9.11) */
    SVCVOLUME_REQ_FAILSAFE    /* indeks 0 efter en fejl (NFR-005) */
} SvcVolume_Req_t;

static SvcVolume_State_t s_state;
static uint8_t           s_mbbStep;
static uint32_t          s_lastWriteMs;

/* Ventende anmodning fra Request*(); seneste vinder (NFR-004). Ryddes af Init, af en fejl
   (forældet anmodning droppes) og når den startes i Tick. */
static SvcVolume_Req_t   s_pending;
/* Failsafe har forrang for s_pending. Sættes ved en fejl i en sekvens, der ikke selv er
   failsafe, og af et genforsøg, når kadencen er gået (s_retryArmed); ryddes af Init og når den
   startes. */
static bool              s_failsafePending;
static SvcVolume_Req_t   s_running;

static uint8_t s_curBytes[SVCVOLUME_CH_COUNT][SVCVOLUME_RELAY_BYTES];  /* hvad relæerne står på */
static uint8_t s_newBytes[SVCVOLUME_CH_COUNT][SVCVOLUME_RELAY_BYTES];  /* målet for sekvensen */
static uint8_t s_curIndex[SVCVOLUME_CH_COUNT];   /* sidst bekræftede indeks */
static uint8_t s_newIndex[SVCVOLUME_CH_COUNT];

static uint8_t s_level;         /* bekræftet niveau */
static uint8_t s_targetLevel;   /* senest bestilte niveau */
static uint8_t s_runLevel;      /* niveauet, den kørende APPLY-sekvens skriver */

static SvcVolume_Context_t s_ctx;
static uint8_t             s_balance;
static uint8_t             s_startLevel;
static uint8_t             s_maxLevel;
static SvcVolume_Status_t  s_status;
static bool                s_faultEvent;   /* læs og ryd, se SvcVolume_TakeFault */

/* Budgettet pr. expander (FR-830, #14, D333 #235). En fejlet skrivning tæller for den kanal,
   der fejlede, men højst én gang pr. CFG_HEALTH_EXPANDER_RETRY_MS, så hurtige brugertrin ikke
   bruger budgettet før tid (T_bus < budgettet, app_health). Tællingen nulstilles først, når
   kanalens sidste skrivning i en sekvens (fase 3) lykkes, så en expander, der ACK'er fase 1 og
   NAK'er fase 2, stadig dør (review A1 på PR #46). Ved CFG_HEALTH_EXPANDER_ATTEMPTS er kanalen død til Init. */
_Static_assert((CFG_HEALTH_EXPANDER_ATTEMPTS >= 2u) && (CFG_HEALTH_EXPANDER_ATTEMPTS <= UINT8_MAX),
               "svc_volume: expander-budgettet skal passe i uint8_t og give mindst ét genforsøg");
static uint8_t  s_failCount[SVCVOLUME_CH_COUNT];
static uint32_t s_failCountedMs[SVCVOLUME_CH_COUNT];   /* seneste talte fejl */
static bool     s_dead[SVCVOLUME_CH_COUNT];
/* Genforsøg af en fejlet failsafe: næste forsøg ved s_retryBaseMs + CFG_HEALTH_EXPANDER_RETRY_MS,
   hvor basen er den seneste talte fejl. Tæller ikke i IsBusy (svc_mute venter på IsBusy). */
static bool     s_retryArmed;
static uint32_t s_retryBaseMs;
/* Kanalens expander har fået udgangstilstand og portretning siden Init (SvcVolume_InitExpanders).
   Ryddes af Init, for U16 og U20 mister forsyningen i standby. */
static bool     s_expanderReady[SVCVOLUME_CH_COUNT];

static uint8_t ClampU8(uint8_t v, uint8_t lo, uint8_t hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static void TableBytes(uint8_t idx, uint8_t out[SVCVOLUME_RELAY_BYTES])
{
    out[0] = k_CfgVolume_RelayByte1[idx];
    out[1] = k_CfgVolume_RelayByte2[idx];
    out[2] = k_CfgVolume_RelayByte3[idx];
}

static DrvVolctl_Channel_t ToDrvChannel(SvcVolume_Channel_t ch)
{
    return (ch == SVCVOLUME_CH_LEFT) ? DRVVOLCTL_CH_LEFT : DRVVOLCTL_CH_RIGHT;
}

void SvcVolume_Init(void)
{
    s_state = SVCVOLUME_STATE_IDLE;
    s_mbbStep = 0u;
    s_lastWriteMs = 0u;
    s_pending = SVCVOLUME_REQ_NONE;
    s_failsafePending = false;
    s_running = SVCVOLUME_REQ_NONE;

    /* Udgangspunktet er indeks 0. SvcVolume_InitExpanders() sætter expanderne dertil, før portene
       gøres til outputs (D333 #211). */
    for (uint8_t ch = 0u; ch < (uint8_t)SVCVOLUME_CH_COUNT; ch++)
    {
        TableBytes(0u, s_curBytes[ch]);
        TableBytes(0u, s_newBytes[ch]);
        s_curIndex[ch] = 0u;
        s_newIndex[ch] = 0u;
    }

    s_level = 0u;
    s_targetLevel = 0u;
    s_runLevel = 0u;
    s_ctx.inp = 1u;
    s_ctx.avActive = false;
    s_ctx.levelMatch = 0u;
    s_ctx.digiGain = false;
    s_balance = CFG_VOLUME_BALANCE_CENTER;
    s_startLevel = CFG_VOLUME_START_LEVEL_DEF;
    s_maxLevel = CFG_VOLUME_MAX_LEVEL_DEF;
    s_status = SVCVOLUME_OK;
    s_faultEvent = false;

    for (uint8_t ch = 0u; ch < (uint8_t)SVCVOLUME_CH_COUNT; ch++)
    {
        s_failCount[ch] = 0u;
        s_failCountedMs[ch] = 0u;
        s_dead[ch] = false;
        s_expanderReady[ch] = false;
    }
    s_retryArmed = false;
    s_retryBaseMs = 0u;
}

uint8_t SvcVolume_CalcIndex(uint8_t level, uint8_t balance, const SvcVolume_Context_t *ctx,
                            SvcVolume_Channel_t ch)
{
    if (ctx->avActive)
    {
        return (uint8_t)CFG_VOLUME_AV_INDEX;   /* FR-355: uden balance, level match og gain */
    }

    const uint8_t bal = ClampU8(balance, 0u, (uint8_t)(CFG_VOLUME_BALANCE_STEPS - 1u));
    const uint32_t balSteps = (ch == SVCVOLUME_CH_LEFT) ? k_CfgVolume_BalanceLeft[bal]
                                                        : k_CfgVolume_BalanceRight[bal];
    uint32_t idx = (uint32_t)level + balSteps;   /* uint32_t: ingen overløb før loftet */

    if (ctx->inp >= CFG_VOLUME_FIRST_DIGITAL_INP)
    {
        if (ctx->digiGain)
        {
            idx += CFG_VOLUME_DIGITAL_GAIN_STEPS;
        }
    }
    else
    {
        idx += ClampU8(ctx->levelMatch, 0u, (uint8_t)CFG_VOLUME_LEVEL_MATCH_MAX);
    }

    /* §9.10: loft ved 84 på alle veje. */
    return (idx > CFG_VOLUME_MAX_INDEX) ? (uint8_t)CFG_VOLUME_MAX_INDEX : (uint8_t)idx;
}

/* ------------------------------------------------------------------ tilstandsmaskinen */

/* Tæl en fejlet skrivning i kanalens budget (se s_failCount). */
static void CountFailure(SvcVolume_Channel_t ch)
{
    const uint32_t now = DrvTime_NowMs();
    if ((s_failCount[ch] < CFG_HEALTH_EXPANDER_ATTEMPTS)
        && ((s_failCount[ch] == 0u)
            || ((uint32_t)(now - s_failCountedMs[ch]) >= CFG_HEALTH_EXPANDER_RETRY_MS)))
    {
        s_failCount[ch]++;
        s_failCountedMs[ch] = now;
        if (s_failCount[ch] >= CFG_HEALTH_EXPANDER_ATTEMPTS)
        {
            s_dead[ch] = true;
        }
    }
    s_retryBaseMs = s_failCountedMs[ch];
}

/* true = kanalen må prøves nu: den er ikke død, og kadencen siden den seneste talte fejl er gået. */
static bool InitAttemptDue(SvcVolume_Channel_t ch)
{
    if (s_dead[ch])
    {
        return false;
    }
    return (s_failCount[ch] == 0u)
           || ((uint32_t)(DrvTime_NowMs() - s_failCountedMs[ch]) >= CFG_HEALTH_EXPANDER_RETRY_MS);
}

SvcVolume_Status_t SvcVolume_InitExpanders(void)
{
    /* Midt i en sekvens står relæerne i overlap. Indeks 0 må ikke skrives hen over den. */
    if (SvcVolume_IsBusy())
    {
        return SVCVOLUME_ERR_BUSY;
    }

    uint8_t zero[SVCVOLUME_RELAY_BYTES];
    TableBytes(0u, zero);

    for (uint8_t i = 0u; i < (uint8_t)SVCVOLUME_CH_COUNT; i++)
    {
        const SvcVolume_Channel_t ch = (SvcVolume_Channel_t)i;

        if (s_expanderReady[ch])
        {
            continue;
        }
        if (!InitAttemptDue(ch))
        {
            return SVCVOLUME_ERR_I2C;   /* død, eller kadencen er ikke gået: bussen røres ikke */
        }
        if (DrvVolctl_Init(ToDrvChannel(ch), zero[0], zero[1], zero[2]) != DRVVOLCTL_OK)
        {
            /* Driveren har ladet benene blive i høj-Z (D333 #211). Skyggen røres ikke: indeks 0
               står ikke i hardwaren. */
            CountFailure(ch);
            return SVCVOLUME_ERR_I2C;
        }

        /* Hardwaren står på indeks 0, og skyggen følger den. En skygge, der strandede i et
           overlap før standby, må ikke bære over i den første sekvens (D333 #211). */
        TableBytes(0u, s_curBytes[ch]);
        s_curIndex[ch] = 0u;
        s_failCount[ch] = 0u;           /* budgettet gælder sammenhængende fejl (D333 #235) */
        s_expanderReady[ch] = true;
    }
    return SVCVOLUME_OK;
}

static void StartSequence(SvcVolume_Req_t req)
{
    s_running = req;
    s_runLevel = s_targetLevel;

    for (uint8_t ch = 0u; ch < (uint8_t)SVCVOLUME_CH_COUNT; ch++)
    {
        uint8_t idx = 0u;
        if (req == SVCVOLUME_REQ_APPLY)
        {
            idx = SvcVolume_CalcIndex(s_runLevel, s_balance, &s_ctx, (SvcVolume_Channel_t)ch);
        }
        s_newIndex[ch] = idx;
        TableBytes(idx, s_newBytes[ch]);
    }

    s_mbbStep = 0u;
    s_state = SVCVOLUME_STATE_MBB;
}

/* En skrivning fejlede: udfaldet er ukendt (D333 #182). Antag supersættet gammel|ny på begge
   kanaler, så failsafe-sekvensens overlap aldrig bryder et relæ, der måske er sluttet. */
static void EnterFault(void)
{
    for (uint8_t ch = 0u; ch < (uint8_t)SVCVOLUME_CH_COUNT; ch++)
    {
        for (uint8_t i = 0u; i < SVCVOLUME_RELAY_BYTES; i++)
        {
            s_curBytes[ch][i] = (uint8_t)(s_curBytes[ch][i] | s_newBytes[ch][i]);
        }
    }

    s_status = SVCVOLUME_ERR_I2C;
    s_faultEvent = true;
    s_targetLevel = s_level;           /* niveauet klatrer ikke under en fejl (D333 #182) */
    s_pending = SVCVOLUME_REQ_NONE;    /* forældet anmodning droppes */
    s_failsafePending = (s_running != SVCVOLUME_REQ_FAILSAFE);
    /* En fejlet failsafe prøves igen med budgettets kadence, så længe ingen kanal er død. */
    s_retryArmed = (s_running == SVCVOLUME_REQ_FAILSAFE)
                   && !s_dead[SVCVOLUME_CH_LEFT] && !s_dead[SVCVOLUME_CH_RIGHT];
    s_state = SVCVOLUME_STATE_SETTLE;
}

static void WriteStep(void)
{
    const uint8_t phase = (uint8_t)(s_mbbStep / SVCVOLUME_CH_COUNT);   /* 0, 1, 2 */
    const SvcVolume_Channel_t ch = (SvcVolume_Channel_t)(s_mbbStep % SVCVOLUME_CH_COUNT);
    const uint8_t *o = s_curBytes[ch];
    const uint8_t *n = s_newBytes[ch];
    uint8_t b[SVCVOLUME_RELAY_BYTES];

    if (phase == 0u)
    {
        b[0] = (uint8_t)((n[0] & SVCVOLUME_PHASE1_BYTE1_MASK) | o[0]);
        b[1] = (uint8_t)(n[1] | o[1]);
        b[2] = (uint8_t)(n[2] | o[2]);
    }
    else if (phase == 1u)
    {
        b[0] = (uint8_t)(n[0] | o[0]);
        b[1] = (uint8_t)(n[1] | o[1]);
        b[2] = (uint8_t)(n[2] | o[2]);
    }
    else
    {
        b[0] = n[0];
        b[1] = n[1];
        b[2] = n[2];
    }

    const DrvVolctl_Status_t st = DrvVolctl_WriteRaw(ToDrvChannel(ch), b[0], b[1], b[2]);
    s_lastWriteMs = DrvTime_NowMs();

    if (st != DRVVOLCTL_OK)
    {
        CountFailure(ch);
        EnterFault();
        return;
    }
    if (phase == 2u)
    {
        s_failCount[ch] = 0u;   /* kanalens sidste skrivning i sekvensen: hele forsøget lykkedes */
    }
    s_mbbStep++;
}

static void FinishSequence(void)
{
    for (uint8_t ch = 0u; ch < (uint8_t)SVCVOLUME_CH_COUNT; ch++)
    {
        for (uint8_t i = 0u; i < SVCVOLUME_RELAY_BYTES; i++)
        {
            s_curBytes[ch][i] = s_newBytes[ch][i];
        }
        s_curIndex[ch] = s_newIndex[ch];
    }

    if (s_running == SVCVOLUME_REQ_APPLY)
    {
        s_level = s_runLevel;
    }
    if (s_running != SVCVOLUME_REQ_FAILSAFE)
    {
        s_status = SVCVOLUME_OK;       /* rydder tilstanden, ikke hændelsen (s_faultEvent) */
    }
    s_running = SVCVOLUME_REQ_NONE;
    s_retryArmed = false;              /* begge kanaler er skrevet */
    s_state = SVCVOLUME_STATE_IDLE;
}

static bool WaitElapsed(void)
{
    return (uint32_t)(DrvTime_NowMs() - s_lastWriteMs) >= SVCVOLUME_T_MBB_WRITE_MS;
}

void SvcVolume_Tick(void)
{
    switch (s_state)
    {
        case SVCVOLUME_STATE_MBB:
            if (!WaitElapsed())
            {
                return;
            }
            if (s_mbbStep < SVCVOLUME_MBB_WRITES)
            {
                WriteStep();
                return;
            }
            FinishSequence();
            break;

        case SVCVOLUME_STATE_SETTLE:
            if (!WaitElapsed())
            {
                return;
            }
            s_state = SVCVOLUME_STATE_IDLE;
            break;

        case SVCVOLUME_STATE_IDLE:
        default:
            break;
    }

    /* IDLE: et ventende genforsøg af failsafe, når kadencen er gået. */
    if (s_retryArmed
        && ((uint32_t)(DrvTime_NowMs() - s_retryBaseMs) >= CFG_HEALTH_EXPANDER_RETRY_MS))
    {
        s_retryArmed = false;
        s_failsafePending = true;
    }

    /* Start den næste sekvens. Den første skrivning sker i samme Tick. */
    if (s_failsafePending)
    {
        s_failsafePending = false;
        StartSequence(SVCVOLUME_REQ_FAILSAFE);
        WriteStep();
    }
    else if (s_pending != SVCVOLUME_REQ_NONE)
    {
        const SvcVolume_Req_t req = s_pending;
        s_pending = SVCVOLUME_REQ_NONE;
        StartSequence(req);
        WriteStep();
    }
    else
    {
        /* intet at gøre */
    }
}

/* ------------------------------------------------------------------ kontekst og grænser */

void SvcVolume_SetContext(const SvcVolume_Context_t *ctx)
{
    s_ctx = *ctx;
    s_ctx.levelMatch = ClampU8(ctx->levelMatch, 0u, (uint8_t)CFG_VOLUME_LEVEL_MATCH_MAX);
}

void SvcVolume_SetBalance(uint8_t balance)
{
    s_balance = ClampU8(balance, 0u, (uint8_t)(CFG_VOLUME_BALANCE_STEPS - 1u));
}

uint8_t SvcVolume_GetBalance(void) { return s_balance; }

void SvcVolume_SetStartLevel(uint8_t start)
{
    s_startLevel = ClampU8(start, CFG_VOLUME_START_LEVEL_MIN, CFG_VOLUME_START_LEVEL_MAX);
    if (s_maxLevel < s_startLevel)
    {
        s_maxLevel = s_startLevel;     /* max følger start op */
    }
}

void SvcVolume_SetMaxLevel(uint8_t max)
{
    s_maxLevel = ClampU8(max, CFG_VOLUME_MAX_LEVEL_MIN, CFG_VOLUME_MAX_LEVEL_MAX);
    if (s_startLevel > s_maxLevel)
    {
        s_startLevel = s_maxLevel;     /* start følger max ned */
    }
}

void SvcVolume_LoadLimits(uint8_t start, uint8_t max)
{
    /* Som legacy `normalizeVolLevels` (`eeProm_Functions.c:47-52`), men max klemmes også
       nedefra til 20 (FR-303: "klemmes ind i grænserne"). */
    s_startLevel = ClampU8(start, CFG_VOLUME_START_LEVEL_MIN, CFG_VOLUME_START_LEVEL_MAX);
    s_maxLevel = ClampU8(max, CFG_VOLUME_MAX_LEVEL_MIN, CFG_VOLUME_MAX_LEVEL_MAX);
    if (s_maxLevel < s_startLevel)
    {
        s_maxLevel = s_startLevel;
    }
}

uint8_t SvcVolume_GetStartLevel(void) { return s_startLevel; }
uint8_t SvcVolume_GetMaxLevel(void)   { return s_maxLevel; }

/* ------------------------------------------------------------------ anmodninger */

bool SvcVolume_RequestLevel(uint8_t level)
{
    if (level > s_maxLevel)
    {
        return false;
    }
    s_targetLevel = level;
    s_pending = SVCVOLUME_REQ_APPLY;
    return true;
}

void SvcVolume_RequestStartLevel(void)
{
    s_targetLevel = s_startLevel;      /* start <= max er invariant (FR-303) */
    s_pending = SVCVOLUME_REQ_APPLY;
}

bool SvcVolume_RequestStep(bool up)
{
    if (s_ctx.avActive)
    {
        return false;                  /* FR-355: volumentrin ignoreres på AV */
    }
    if (up)
    {
        if (s_targetLevel >= s_maxLevel)
        {
            return false;
        }
        s_targetLevel++;
    }
    else
    {
        if (s_targetLevel == 0u)
        {
            return false;
        }
        s_targetLevel--;
    }
    s_pending = SVCVOLUME_REQ_APPLY;
    return true;
}

void SvcVolume_RequestZero(void)    { s_pending = SVCVOLUME_REQ_ZERO; }
void SvcVolume_RequestRestore(void) { s_pending = SVCVOLUME_REQ_APPLY; }

/* ------------------------------------------------------------------ getters */

uint8_t SvcVolume_GetLevel(void) { return s_targetLevel; }

uint8_t SvcVolume_GetIndex(SvcVolume_Channel_t ch)
{
    return (ch < SVCVOLUME_CH_COUNT) ? s_curIndex[ch] : 0u;
}

bool SvcVolume_IsBusy(void)
{
    return (s_state != SVCVOLUME_STATE_IDLE) || s_failsafePending
           || (s_pending != SVCVOLUME_REQ_NONE);
}

bool SvcVolume_IsAutoMuteLevel(void)
{
    return (s_targetLevel == 0u) && !s_ctx.avActive;
}

SvcVolume_Status_t SvcVolume_GetStatus(void) { return s_status; }

bool SvcVolume_TakeFault(void)
{
    const bool ev = s_faultEvent;
    s_faultEvent = false;
    return ev;
}

bool SvcVolume_IsExpanderDead(SvcVolume_Channel_t ch)
{
    return (ch < SVCVOLUME_CH_COUNT) && s_dead[ch];
}
