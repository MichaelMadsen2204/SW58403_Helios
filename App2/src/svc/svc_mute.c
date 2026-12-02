/*
 * svc_mute.c — pop-fri mute-tilstandsmaskine (se svc_mute.h).
 *
 * Rækkefølgen er ufravigelig (§9.11): niveau 0 før relæerne, relæerne lukkes før niveauet
 * gendannes. IDLE vælger den ventende request efter prioritet (D333 FR-312): failsafe >
 * auto-mute > auto-unmute > transition > user-mute > transition-unmute > user-unmute. Derefter
 * frigives en failsafe-mute, når volumen-servicen er OK igen, og DAC-gaten evalueres, mens der
 * spilles (FR-404).
 *
 * Tilstandsmaskine (CONVENTIONS §3): IDLE, SET_VOL0, WAIT_VOL0 (sekvensen kører), VOL0_SETTLE,
 * SET_RELAY_MUTE, MUTE_SETTLE, DO_POST_ACTION, SET_RELAY_UNMUTE, UNMUTE_SETTLE, RESTORE_VOLUME,
 * WAIT_RESTORE. Ventetider er tidsstempler fra DrvTime_NowMs() (NFR-011).
 */
#include "svc_mute.h"
#include "drv/drv_time.h"
#include <stddef.h>

typedef enum
{
    SVCMUTE_ST_IDLE = 0,
    SVCMUTE_ST_SET_VOL0,
    SVCMUTE_ST_WAIT_VOL0,
    SVCMUTE_ST_VOL0_SETTLE,
    SVCMUTE_ST_SET_RELAY_MUTE,
    SVCMUTE_ST_MUTE_SETTLE,
    SVCMUTE_ST_DO_POST_ACTION,
    SVCMUTE_ST_SET_RELAY_UNMUTE,
    SVCMUTE_ST_UNMUTE_SETTLE,
    SVCMUTE_ST_RESTORE_VOLUME,
    SVCMUTE_ST_WAIT_RESTORE,
} SvcMute_State_t;

/* Hvad der startede den igangværende mute-sekvens (afgør sluttilstanden). */
typedef enum
{
    SVCMUTE_SEQ_NONE = 0,
    SVCMUTE_SEQ_USER,
    SVCMUTE_SEQ_AUTO,
    SVCMUTE_SEQ_TRANSITION,
    SVCMUTE_SEQ_FAILSAFE,
} SvcMute_SeqKind_t;

static SvcMute_Ops_t     s_ops;
static SvcMute_State_t   s_state;
static SvcMute_SeqKind_t s_seqKind;

/* Ventende requests. */
static bool s_reqUserMute;
static bool s_reqUserUnmute;
static bool s_reqTransitionMute;
static bool s_reqTransitionAnalog;
static bool s_reqTransitionUnmute;
static bool s_reqAutoMuteAtZero;
static bool s_reqAutoUnmute;

/* Tilstand. */
static bool s_userMuted;
static bool s_autoMutedAtZero;
static bool s_failsafeMuted;
static bool s_relayMuted;
static bool s_dacMuted;
static bool s_lockedMuted;    /* ryddes kun af Init */
static bool s_unmuteFailed;   /* relæet kunne ikke lukkes; ny unmute-request prøver igen */
static bool     s_dacRetryWait;   /* en DAC-skrivning fejlede; vent før næste forsøg */
static uint32_t s_dacFailMs;
static bool s_applyBusy;
static bool s_dirty;

/* Post-action: pending = næste transition, active = den, der udføres nu. */
static SvcMute_PostAction_t s_pendingAction;
static void                *s_pendingCtx;
static SvcMute_PostAction_t s_activeAction;
static void                *s_activeCtx;

static uint32_t s_stateTickMs;
static bool     s_holdActive;
static uint32_t s_holdStartMs;
static uint32_t s_holdDurationMs;
static uint32_t s_holdGeneration;

#ifdef UNIT_TEST
uint32_t SvcMute_GetHoldGeneration(void) { return s_holdGeneration; }
#endif

/* ---------------------------------------------------------------- ops (NULL springes over) */

static void OpVolumeZero(void)    { if (s_ops.requestVolumeZero != NULL)    { s_ops.requestVolumeZero(); } }
static void OpVolumeRestore(void) { if (s_ops.requestVolumeRestore != NULL) { s_ops.requestVolumeRestore(); } }
static void OpOpenRelays(void)    { if (s_ops.openInputRelays != NULL)      { s_ops.openInputRelays(); } }
static bool OpCloseRelay(void)    { return (s_ops.closeInputRelay == NULL) || s_ops.closeInputRelay(); }
static void OpLockOutput(void)    { if (s_ops.lockOutputMute != NULL)       { s_ops.lockOutputMute(); } }

static bool OpVolumeBusy(void)    { return (s_ops.isVolumeBusy != NULL) && s_ops.isVolumeBusy(); }
static bool OpVolumeFaulted(void) { return (s_ops.isVolumeFaulted != NULL) && s_ops.isVolumeFaulted(); }
static bool OpWillAutoMute(void)
{
    return (s_ops.willAutoMuteAtRestore != NULL) && s_ops.willAutoMuteAtRestore();
}
static SvcMute_DacGate_t OpDacGate(void)
{
    return (s_ops.dacGate != NULL) ? s_ops.dacGate() : SVCMUTE_DAC_NONE;
}

/* DAC-kanalen skrives kun på et digitalt input. Tilstanden spejles kun ved succes. Ved en fejl
   (App rapporterer den) tidsstemples forsøget, og gaten prøver igen tidligst efter
   SVCMUTE_T_DAC_RETRY_MS, så en DAC, der ikke svarer, ikke får I²C i hvert tick. */
static void SetDacMute(bool mute)
{
    if ((s_ops.setDacMute == NULL) || s_ops.setDacMute(mute))
    {
        s_dacMuted     = mute;
        s_dacRetryWait = false;
    }
    else
    {
        s_dacRetryWait = true;
        s_dacFailMs    = DrvTime_NowMs();
    }
}

static bool Elapsed(uint32_t sinceMs, uint32_t durationMs)
{
    return (uint32_t)(DrvTime_NowMs() - sinceMs) >= durationMs;
}

static void EnterState(SvcMute_State_t st)
{
    s_stateTickMs = DrvTime_NowMs();
    s_state = st;
}

/* ---------------------------------------------------------------- livscyklus */

void SvcMute_Init(const SvcMute_Ops_t *ops)
{
    static const SvcMute_Ops_t k_none = { NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
    s_ops = (ops != NULL) ? *ops : k_none;

    s_state   = SVCMUTE_ST_IDLE;
    s_seqKind = SVCMUTE_SEQ_NONE;

    s_reqUserMute         = false;
    s_reqUserUnmute       = false;
    s_reqTransitionMute   = false;
    s_reqTransitionAnalog = false;
    s_reqTransitionUnmute = false;
    s_reqAutoMuteAtZero   = false;
    s_reqAutoUnmute       = false;

    s_userMuted       = false;
    s_autoMutedAtZero = false;
    s_failsafeMuted   = false;
    s_relayMuted      = false;
    s_dacMuted        = true;     /* ukendt ved boot: første åbne gate skriver unmute */
    s_lockedMuted     = false;
    s_unmuteFailed    = false;
    s_dacRetryWait    = false;
    s_dacFailMs       = 0u;
    s_applyBusy       = false;
    s_dirty           = false;

    s_pendingAction = NULL;
    s_pendingCtx    = NULL;
    s_activeAction  = NULL;
    s_activeCtx     = NULL;

    s_stateTickMs    = 0u;
    s_holdActive     = false;
    s_holdStartMs    = 0u;
    s_holdDurationMs = 0u;
    s_holdGeneration = 0u;
}

void SvcMute_Abort(void)
{
    s_state   = SVCMUTE_ST_IDLE;
    s_seqKind = SVCMUTE_SEQ_NONE;

    s_reqUserMute         = false;
    s_reqUserUnmute       = false;
    s_reqTransitionMute   = false;
    s_reqTransitionAnalog = false;
    s_reqTransitionUnmute = false;
    s_reqAutoMuteAtZero   = false;
    s_reqAutoUnmute       = false;

    s_pendingAction = NULL;
    s_pendingCtx    = NULL;
    s_activeAction  = NULL;
    s_activeCtx     = NULL;

    s_applyBusy  = false;
    s_holdActive = false;
}

void SvcMute_LockMuted(void)
{
    /* Som D333 #366: muten trækkes straks, også på relæerne (og DAC-kanalen på et digitalt input),
       så låsen ikke afhænger af én skrivning. App ejer fejlvejen for skrivningerne og rapporterer
       dem (TakeFault). Låsen gælder logisk uanset udfald, så ingen unmute-vej kan slippe muten
       bagefter. */
    OpLockOutput();
    OpOpenRelays();
    s_relayMuted = true;
    if (OpDacGate() != SVCMUTE_DAC_NONE)
    {
        SetDacMute(true);
    }
    s_lockedMuted = true;
    s_dirty       = true;
}

/* ---------------------------------------------------------------- requests */

void SvcMute_RequestUserMute(void)         { s_reqUserMute = true;  s_reqUserUnmute = false; }
void SvcMute_RequestUserUnmute(void)       { s_reqUserUnmute = true; s_reqUserMute = false; }
void SvcMute_RequestTransitionUnmute(void) { s_reqTransitionUnmute = true; }
void SvcMute_RequestAutoMuteAtZero(void)   { s_reqAutoMuteAtZero = true; }
void SvcMute_RequestAutoUnmute(void)       { s_reqAutoUnmute = true; }

void SvcMute_RequestTransitionMute(SvcMute_PostAction_t action, void *ctx, bool analogMute)
{
    s_pendingAction       = action;
    s_pendingCtx          = ctx;
    s_reqTransitionAnalog = analogMute;
    s_reqTransitionMute   = true;
}

void SvcMute_RestartTransitionHold(uint32_t durationMs)
{
    s_holdGeneration++;
    s_holdActive     = true;
    s_holdStartMs    = DrvTime_NowMs();
    s_holdDurationMs = durationMs;
}

/* ---------------------------------------------------------------- sekvenser */

static void BeginMuteSequence(SvcMute_SeqKind_t kind)
{
    s_seqKind = kind;
    /* Failsafe springer niveau 0 over: svc_volume kører selv sin failsafe til indeks 0, og en
       vellykket ZERO-sekvens ville rydde fejltilstanden, før den er set. Under låsen kan en død
       volumen-expander ikke skrives (§9.32, D333 #366). */
    s_state = ((kind == SVCMUTE_SEQ_FAILSAFE) || s_lockedMuted) ? SVCMUTE_ST_SET_RELAY_MUTE
                                                                : SVCMUTE_ST_SET_VOL0;
}

static void FinalizeMute(void)
{
    if (s_seqKind == SVCMUTE_SEQ_USER)
    {
        s_userMuted = true;
    }
    else if (s_seqKind == SVCMUTE_SEQ_AUTO)
    {
        s_autoMutedAtZero = true;
    }
    else if (s_seqKind == SVCMUTE_SEQ_FAILSAFE)
    {
        s_failsafeMuted = true;
    }
    else
    {
        /* transition: tilstanden bæres af holdet */
    }
    s_seqKind = SVCMUTE_SEQ_NONE;
    s_dirty   = true;
    s_state   = SVCMUTE_ST_IDLE;
}

/* Spilles der (ingen mute af nogen art, ingen sekvens)? Så gælder DAC-gaten. En fejlet unmute er
   en mute: efter et digitalt skift står relæet lukket, og kun DAC-kanalen holder stille. */
static bool IsPlaying(void)
{
    return !s_relayMuted && !s_userMuted && !s_autoMutedAtZero && !s_failsafeMuted
           && !s_lockedMuted && !s_unmuteFailed && !s_holdActive && !s_applyBusy;
}

/* IDLE: vælg den ventende request efter prioritet. */
static void HandleIdle(void)
{
    /* (0) failsafe: volumen-servicen fejlede, mens relæerne var lukkede (NFR-005). */
    if (!s_relayMuted && OpVolumeFaulted())
    {
        BeginMuteSequence(SVCMUTE_SEQ_FAILSAFE);
        return;
    }

    /* (1) auto-mute ved niveau 0 */
    if (s_reqAutoMuteAtZero)
    {
        s_reqAutoMuteAtZero = false;
        if (!s_userMuted && !s_holdActive && !s_autoMutedAtZero)
        {
            BeginMuteSequence(SVCMUTE_SEQ_AUTO);
        }
        return;
    }

    /* (2) auto-unmute */
    if (s_reqAutoUnmute)
    {
        s_reqAutoUnmute = false;
        if (s_autoMutedAtZero && !s_userMuted && !s_holdActive)
        {
            s_state = SVCMUTE_ST_SET_RELAY_UNMUTE;
        }
        return;
    }

    /* (3) transition med post-action */
    if (s_reqTransitionMute)
    {
        s_reqTransitionMute = false;
        s_activeAction  = s_pendingAction;
        s_activeCtx     = s_pendingCtx;
        s_pendingAction = NULL;
        s_pendingCtx    = NULL;
        s_seqKind       = SVCMUTE_SEQ_TRANSITION;

        if (!s_reqTransitionAnalog || s_relayMuted)
        {
            /* Digital → digital, eller relæerne er allerede åbne: post-action direkte. */
            s_state = SVCMUTE_ST_DO_POST_ACTION;
        }
        else
        {
            BeginMuteSequence(SVCMUTE_SEQ_TRANSITION);
        }
        return;
    }

    /* (4) user-mute */
    if (s_reqUserMute)
    {
        s_reqUserMute = false;
        if (!s_userMuted)
        {
            BeginMuteSequence(SVCMUTE_SEQ_USER);
        }
        return;
    }

    /* (5) transition-unmute */
    if (s_reqTransitionUnmute)
    {
        s_reqTransitionUnmute = false;
        if (!s_userMuted && !s_autoMutedAtZero && !s_holdActive && !s_applyBusy)
        {
            s_state = SVCMUTE_ST_SET_RELAY_UNMUTE;
        }
        return;
    }

    /* (6) user-unmute */
    if (s_reqUserUnmute)
    {
        s_reqUserUnmute = false;
        if (s_userMuted || s_unmuteFailed)
        {
            s_userMuted = false;
            s_dirty     = true;
            if (!s_holdActive && !s_autoMutedAtZero && !s_applyBusy)
            {
                s_state = SVCMUTE_ST_SET_RELAY_UNMUTE;
            }
        }
        return;
    }

    /* Failsafe frigives, når volumen-servicen er OK igen (en senere sekvens er lykkedes). */
    if (s_failsafeMuted && !OpVolumeFaulted() && !OpVolumeBusy())
    {
        s_failsafeMuted = false;
        s_dirty         = true;
        s_state         = SVCMUTE_ST_SET_RELAY_UNMUTE;
        return;
    }

    /* DAC-gaten (FR-404), mens der spilles. Kun ved ændring, og efter en fejlet skrivning først
       igen efter SVCMUTE_T_DAC_RETRY_MS. */
    if (s_dacRetryWait && !Elapsed(s_dacFailMs, SVCMUTE_T_DAC_RETRY_MS))
    {
        return;
    }
    if (IsPlaying())
    {
        const SvcMute_DacGate_t gate = OpDacGate();
        if ((gate == SVCMUTE_DAC_GATE_OPEN) && s_dacMuted)
        {
            SetDacMute(false);
        }
        else if ((gate == SVCMUTE_DAC_GATE_CLOSED) && !s_dacMuted)
        {
            SetDacMute(true);
        }
        else
        {
            /* analogt input, eller kanalen står allerede rigtigt */
        }
    }
}

/* Unmute-punktet. Alle unmute-veje går herigennem, så alle spærrer sidder ét sted. */
static void HandleRelayUnmute(void)
{
    if (s_lockedMuted)
    {
        /* Låsen holder muten. Auto-mute ved nul er ophævet (niveau > 0 eller AV); uden denne
           rydning gen-anmoder App's politik auto-unmute hvert tick, og prioritet (2) udsulter
           user-mute (4) (D333, bænk 2026-10-30). */
        if (s_autoMutedAtZero)
        {
            s_autoMutedAtZero = false;
            s_dirty           = true;
        }
        s_state = SVCMUTE_ST_IDLE;
        return;
    }
    if (s_userMuted || s_holdActive || s_applyBusy)
    {
        s_state = SVCMUTE_ST_IDLE;
        return;
    }
    if (OpVolumeFaulted())
    {
        /* NFR-005: ingen unmute, mens volumen-servicen står i fejl. Unmutes, når den er OK. */
        s_failsafeMuted = true;
        s_dirty         = true;
        s_state         = SVCMUTE_ST_IDLE;
        return;
    }
    if (OpWillAutoMute())
    {
        /* Destinationen auto-muter (niveau 0, ikke AV). Er relæerne åbne, holdes de åbne og
           konverteres direkte til auto-mute uden et relæ-klik (D333 #170). Er de lukkede (efter
           et digitalt skift uden analog mute), køres auto-mute-sekvensen. */
        if (s_relayMuted)
        {
            s_autoMutedAtZero = true;
            s_dirty           = true;
            s_state           = SVCMUTE_ST_IDLE;
        }
        else
        {
            BeginMuteSequence(SVCMUTE_SEQ_AUTO);
        }
        return;
    }

    s_autoMutedAtZero = false;
    if (!OpCloseRelay())
    {
        /* NFR-005: relæet blev ikke lukket (fx −6 dB kunne ikke skrives, D333 #231). Der forbliver
           mutet uden at gendanne niveauet. Intet automatisk gen-forsøg: auto-mute er ryddet, så
           App's politik ikke gen-anmoder hvert tick. Brugerens næste unmute, vol-op eller
           inputskift prøver igen. App har rapporteret fejlen (TakeFault). */
        s_unmuteFailed = true;
        /* Efter et digitalt skift er relæet lukket hele vejen (FR-202); så er DAC-kanalen den
           eneste mute. Post-actionen efterlod den mutet (§9.13); er den alligevel åben, mutes den. */
        if ((OpDacGate() != SVCMUTE_DAC_NONE) && !s_dacMuted)
        {
            SetDacMute(true);
        }
        s_dirty        = true;
        s_state        = SVCMUTE_ST_IDLE;
        return;
    }
    s_unmuteFailed = false;
    s_relayMuted   = false;
    if (OpDacGate() == SVCMUTE_DAC_GATE_OPEN)
    {
        SetDacMute(false);          /* §9.13: det eneste sted, DAC-kanalen unmutes */
    }
    s_dirty = true;
    EnterState(SVCMUTE_ST_UNMUTE_SETTLE);
}

/* ---------------------------------------------------------------- tick */

void SvcMute_Tick(void)
{
    /* Hold-udløb: bed om transition-unmute, som IDLE behandler. */
    if (s_holdActive && Elapsed(s_holdStartMs, s_holdDurationMs))
    {
        s_holdActive          = false;
        s_reqTransitionUnmute = true;
    }

    switch (s_state)
    {
        case SVCMUTE_ST_IDLE:
            HandleIdle();
            break;

        case SVCMUTE_ST_SET_VOL0:
            OpVolumeZero();
            s_state = SVCMUTE_ST_WAIT_VOL0;
            break;

        case SVCMUTE_ST_WAIT_VOL0:
            /* Fejler ZERO-sekvensen, kører svc_volume selv failsafe til indeks 0 og er busy
               imens. Relæerne åbnes bagefter under alle omstændigheder (NFR-005).
               Ingen egen timeout her eller i WAIT_RESTORE (som D333): svc_volume's busy er bundet
               af konstruktion (højst én sekvens og ét failsafe-forsøg á 6 skrivninger med
               TIM-09, og drv_volctl har timeout, NFR-012). Fejler failsafe, venter svc_volume's
               genforsøg uden at være busy (budgettet pr. expander, #14), så ventetiden her er
               stadig bundet. Et genforsøg kan dog fyre i samme vindue og forlænge det med én
               sekvens. */
            if (!OpVolumeBusy())
            {
                EnterState(SVCMUTE_ST_VOL0_SETTLE);
            }
            break;

        case SVCMUTE_ST_VOL0_SETTLE:
            if (Elapsed(s_stateTickMs, SVCMUTE_T_VOL0_SETTLE_MS))
            {
                s_state = SVCMUTE_ST_SET_RELAY_MUTE;
            }
            break;

        case SVCMUTE_ST_SET_RELAY_MUTE:
            OpOpenRelays();
            s_relayMuted = true;
            if (OpDacGate() != SVCMUTE_DAC_NONE)
            {
                SetDacMute(true);
            }
            EnterState(SVCMUTE_ST_MUTE_SETTLE);
            break;

        case SVCMUTE_ST_MUTE_SETTLE:
            if (Elapsed(s_stateTickMs, SVCMUTE_T_MUTE_SETTLE_MS))
            {
                if ((s_seqKind == SVCMUTE_SEQ_TRANSITION) && (s_activeAction != NULL))
                {
                    s_state = SVCMUTE_ST_DO_POST_ACTION;
                }
                else
                {
                    FinalizeMute();
                }
            }
            break;

        case SVCMUTE_ST_DO_POST_ACTION:
            s_applyBusy = true;
            if (s_activeAction != NULL)
            {
                s_activeAction(s_activeCtx);
            }
            s_applyBusy = false;
            /* Post-actionen kan have valgt et digitalt input. svc_dac's valg efterlader kanalen
               mutet (§9.13), så kanalen antages mutet, til unmuten åbner den igen. */
            s_dacMuted     = true;
            s_activeAction = NULL;
            s_activeCtx    = NULL;
            s_seqKind      = SVCMUTE_SEQ_NONE;
            s_dirty        = true;
            s_state        = SVCMUTE_ST_IDLE;
            break;

        case SVCMUTE_ST_SET_RELAY_UNMUTE:
            HandleRelayUnmute();
            break;

        case SVCMUTE_ST_UNMUTE_SETTLE:
            if (Elapsed(s_stateTickMs, SVCMUTE_T_UNMUTE_SETTLE_MS))
            {
                s_state = SVCMUTE_ST_RESTORE_VOLUME;
            }
            break;

        case SVCMUTE_ST_RESTORE_VOLUME:
            if (s_userMuted || s_holdActive || s_applyBusy || s_lockedMuted)
            {
                /* Mutet igen undervejs: den ventende request muter. Kom låsen i UNMUTE_SETTLE, har
                   den allerede åbnet relæerne, og niveauet må ikke gendannes (§9.32). */
                s_state = SVCMUTE_ST_IDLE;
                break;
            }
            if (OpWillAutoMute())
            {
                BeginMuteSequence(SVCMUTE_SEQ_AUTO);
                break;
            }
            OpVolumeRestore();
            s_state = SVCMUTE_ST_WAIT_RESTORE;
            break;

        case SVCMUTE_ST_WAIT_RESTORE:
            if (OpVolumeBusy())
            {
                break;
            }
            if (OpVolumeFaulted())
            {
                BeginMuteSequence(SVCMUTE_SEQ_FAILSAFE);   /* NFR-005: ende mutet */
            }
            else
            {
                s_dirty = true;
                s_state = SVCMUTE_ST_IDLE;
            }
            break;

        default:
            s_state        = SVCMUTE_ST_IDLE;
            s_activeAction = NULL;
            break;
    }
}

/* ---------------------------------------------------------------- status */

bool SvcMute_IsRelayMuted(void)           { return s_relayMuted; }
bool SvcMute_IsDacMuted(void)             { return s_dacMuted; }
bool SvcMute_IsUserMuted(void)            { return s_userMuted; }
bool SvcMute_IsAutoMutedAtZero(void)      { return s_autoMutedAtZero; }
bool SvcMute_IsTransitionHoldActive(void) { return s_holdActive; }
bool SvcMute_IsFailsafeMuted(void)        { return s_failsafeMuted; }
bool SvcMute_IsLockedMuted(void)          { return s_lockedMuted; }
bool SvcMute_IsUnmuteFailed(void)         { return s_unmuteFailed; }
bool SvcMute_IsIdle(void)                 { return s_state == SVCMUTE_ST_IDLE; }

bool SvcMute_GetDirtyFlag(void)   { return s_dirty; }
void SvcMute_ClearDirtyFlag(void) { s_dirty = false; }
