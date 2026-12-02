/*
 * app_audio_ctrl.c — audio-sekvensering og politik (se app_audio_ctrl.h).
 *
 * Politik-laget over svc_mute, svc_volume, svc_input og svc_dac. Rækkefølgen (niveau 0 før
 * relæerne, post-actionen mutet, relæerne før niveauet) håndhæves af svc_mute; her vælges kun,
 * hvilken sekvens der gælder. svc_mute's operationer wires til servicerne her (NFR-002).
 */
#include "app_audio_ctrl.h"
#include "svc/svc_mute.h"
#include "svc/svc_volume.h"
#include "svc/svc_input.h"
#include "svc/svc_dac.h"
#include "svc/svc_iostatus.h"
#include <stddef.h>

/* AV kan kun udpeges på input 3 og 4 (FR-355). Én kilde: cfg_product. */
#define APPAUDIO_AV_FIRST_INP   CFG_PRODUCT_AV_INP_FIRST
#define APPAUDIO_AV_LAST_INP    CFG_PRODUCT_AV_INP_LAST

_Static_assert(APPAUDIO_AV_MASK == ((1u << (APPAUDIO_AV_LAST_INP - APPAUDIO_AV_FIRST_INP + 1u)) - 1u),
               "AV-masken skal have én bit pr. AV-input, bit 0 = første AV-input");

static uint8_t s_curInp;           /* aktuelt input 1–11 (0 før første skift) */
static uint8_t s_pendingInput;     /* mål for det igangværende skift (latest wins) */
static bool    s_switchPending;    /* et skift er bestilt, men post-actionen er ikke kørt */
static bool    s_pendingAnalog;    /* det ventende skift kræver analog mute */
static bool    s_menuUserMutedAtEntry;
static bool    s_inMenu;
static bool    s_ready;
static bool    s_dirty;
static bool    s_fault;            /* læs og ryd, se AppAudioCtrl_TakeFault */
static bool    s_minus6Failed;     /* −6 dB for s_curInp er ikke skrevet (D333 #231) */
/* gæld: #10 — indstillingerne er en RAM-kopi, som app.c giver med SetSettings. Når app.c læser
   cfg_settings (#10), læses de derfra, og kopien udgår (én kilde). Modulerne læses fra
   svc_iostatus (#15). */
static AppAudioCtrl_Settings_t s_settings;

/* ---------------------------------------------------------------- hjælpere */

static bool IsAv(uint8_t inp)
{
    if ((inp < APPAUDIO_AV_FIRST_INP) || (inp > APPAUDIO_AV_LAST_INP))
    {
        return false;
    }
    const uint8_t bit = (uint8_t)(1u << (inp - APPAUDIO_AV_FIRST_INP));
    return (s_settings.avMask & bit) != 0u;
}

/* Volumen-konteksten for et input (FR-302). Gemmer kun; skrives ved næste gendannelse. */
static void ApplyVolumeContext(uint8_t inp)
{
    SvcVolume_Context_t ctx;
    ctx.inp        = inp;
    ctx.avActive   = IsAv(inp);
    ctx.levelMatch = ((inp >= 1u) && (inp <= APPAUDIO_LVLMATCH_COUNT))
                     ? s_settings.levelMatch[inp - 1u] : 0u;
    ctx.digiGain   = s_settings.digitalGain;
    SvcVolume_SetContext(&ctx);
}

/* Hold efter et skift (FR-202, TIM-08): langt ved niveau > 0 eller AV, ellers kort. */
static uint32_t TransitionHoldMs(uint8_t inp)
{
    return ((SvcVolume_GetLevel() > 0u) || IsAv(inp)) ? SVCMUTE_T_HOLD_LONG_MS
                                                      : SVCMUTE_T_HOLD_SHORT_MS;
}

/* ---------------------------------------------------------------- svc_mute-operationer */

static bool OpVolumeFaulted(void)
{
    return SvcVolume_GetStatus() != SVCVOLUME_OK;
}

static void OpOpenRelays(void)
{
    /* best-effort: drv_mbexp's shadow sættes før skrivningen uden rollback, så næste vellykkede
       skrivning til byte 0 (relæ, unmute eller output-mute) flusher åbne relæer ud. Niveauet står
       allerede på indeks 0 (§9.11), og fejlen rapporteres opad (TakeFault, NFR-005). svc_mute
       spejler derfor relæerne som åbne. */
    if (SvcInput_OpenRelays() != SVCINPUT_OK)
    {
        s_fault = true;
    }
}

/* Unmute-punktet for relæerne. Returnerer false, så svc_mute forbliver mutet uden at gendanne
   niveauet (NFR-005), når:
     - intet input er valgt endnu (s_curInp == 0, før første SetInput): ingen skrivning, ingen fejl,
     - −6 dB for inputtet ikke er skrevet (D333 #231): det skrives igen først, og fejler det
       stadig, lukkes relæet ikke, ellers spiller input 4 og 5 6 dB for højt,
     - lukningen fejler. Shadowen i drv_mbexp står da på lukket, men svc_mute regner relæerne for
       åbne og niveauet for 0, så brugerens næste unmute skriver relæet igen.
   Fejlene rapporteres opad (TakeFault). */
static bool OpCloseRelay(void)
{
    if (s_curInp == 0u)
    {
        return false;
    }
    if (s_minus6Failed)
    {
        if (SvcInput_Select(s_curInp) != SVCINPUT_OK)
        {
            s_fault = true;
            return false;
        }
        s_minus6Failed = false;
    }
    if (SvcInput_CloseRelay(s_curInp) != SVCINPUT_OK)
    {
        s_fault = true;
        return false;
    }
    return true;
}

/* DAC-kanalen (kontrakten i svc_dac.h). En fejl rapporteres; svc_mute spejler den ikke og prøver
   igen tidligst efter SVCMUTE_T_DAC_RETRY_MS. */
static bool OpSetDacMute(bool mute)
{
    if (!SvcDac_IsInstalled())   /* intet modul, eller init fejlede (E31 fra svc_dac) */
    {
        return true;
    }
    if (SvcDac_SetChannelMute(mute) != SVCDAC_OK)
    {
        s_fault = true;
        return false;
    }
    return true;
}

/* FR-404: på USB unmutes kanalen kun med kabel og lock. S/PDIF gates ikke (DAC'ens automute).
   Mens et valg venter eller er eskaleret, er DAC'en konfigureret til det gamle input (§9.19). */
static SvcMute_DacGate_t OpDacGate(void)
{
    if (!SvcIostatus_IsDacPresent() || !SvcInput_IsDigital(s_curInp))
    {
        return SVCMUTE_DAC_NONE;
    }
    if (!SvcDac_IsInstalled() || SvcDac_IsSelectPending() || SvcDac_IsSelectEscalated())
    {
        return SVCMUTE_DAC_GATE_CLOSED;
    }
    if (s_curInp == SVCDAC_INPUT_USB)
    {
        const SvcDac_Status_t *st = SvcDac_GetStatus();
        return (st->usbPlugged && st->signalLock) ? SVCMUTE_DAC_GATE_OPEN : SVCMUTE_DAC_GATE_CLOSED;
    }
    return SVCMUTE_DAC_GATE_OPEN;
}

static void OpLockOutput(void)
{
    /* best-effort: svc_mute åbner også input-relæerne ved låsen (D333 #366), så lyden er væk,
       selvom denne skrivning fejler; bit 7 står i drv_mbexp's shadow og skrives med næste
       vellykkede skrivning til byte 0 (relæerne). Fejlen rapporteres opad (TakeFault). */
    if (SvcInput_LockOutputMute() != SVCINPUT_OK)
    {
        s_fault = true;
    }
}

/* ---------------------------------------------------------------- inputskift */

/* Selve skiftet, udført af svc_mute som post-action: −6 dB, volumen-kontekst og DAC-valget.
   Relæet lukkes af svc_mute's unmute efter holdet. */
static void DoInputSwitch(uint8_t inp)
{
    /* −6 dB skal være skrevet, før relæet lukkes (D333 #231). Fejler skrivningen, prøver
       OpCloseRelay igen ved unmuten og holder muten, hvis det stadig fejler. */
    s_minus6Failed = (SvcInput_Select(inp) != SVCINPUT_OK);
    if (s_minus6Failed)
    {
        s_fault = true;
    }
    ApplyVolumeContext(inp);

    if (SvcInput_IsDigital(inp))
    {
        /* best-effort: et fejlet valg huskes af svc_dac og prøves igen fra SvcDac_Tick (§9.19);
           gaten er lukket imens, og en eskalering vises som E31. NOT_INSTALLED (fejlet init)
           er allerede E31 fra SvcDac_Init, og gaten er lukket (OpDacGate). */
        (void)SvcDac_SelectInput(inp);
    }
    else
    {
        SvcDac_CancelSelect();   /* et digitalt ønske er forældet (NFR-004) */
    }

    s_curInp = inp;
    s_dirty  = true;
}

static void InputSwitchPostAction(void *ctx)
{
    (void)ctx;
    const uint8_t inp = s_pendingInput;   /* latest wins (NFR-004) */

    /* Kom der et analogt skift, efter at denne transition var startet uden analog mute, venter
       en ny transition med analog mute. Den udfører skiftet; her må relæerne ikke skifte uden
       mute. */
    if (SvcInput_NeedsAnalogMuteSequence(s_curInp, inp) && !SvcMute_IsRelayMuted())
    {
        return;
    }

    s_switchPending = false;
    s_pendingAnalog = false;
    DoInputSwitch(inp);
    SvcMute_RestartTransitionHold(TransitionHoldMs(inp));
}

/* ---------------------------------------------------------------- livscyklus */

void AppAudioCtrl_Init(void)
{
    s_curInp               = 0u;
    s_pendingInput         = 0u;
    s_switchPending        = false;
    s_pendingAnalog        = false;
    s_menuUserMutedAtEntry = false;
    s_inMenu               = false;
    s_ready                = false;
    s_dirty                = false;
    s_fault                = false;
    s_minus6Failed         = false;

    s_settings.avMask = 0u;
    for (uint8_t i = 0u; i < APPAUDIO_LVLMATCH_COUNT; i++)
    {
        s_settings.levelMatch[i] = 0u;
    }
    s_settings.digitalGain = true;   /* 1.0's default: digiGain = 1 */

    static const SvcMute_Ops_t k_ops =
    {
        SvcVolume_RequestZero, SvcVolume_RequestRestore, SvcVolume_IsBusy, OpVolumeFaulted,
        SvcVolume_IsAutoMuteLevel, OpOpenRelays, OpCloseRelay, OpSetDacMute, OpDacGate,
        OpLockOutput
    };
    SvcMute_Init(&k_ops);
}

/* Kontinuerlig auto-mute-politik (D333 #75/#83): niveau 0 på et input, der ikke er AV, giver
   auto-mute, og auto-mute slippes, når niveauet er over 0 eller inputtet er AV. Selvhelende,
   uden at røre user-mute. */
static void RunAutoMutePolicy(void)
{
    if (s_inMenu || s_switchPending || SvcMute_IsUserMuted() || SvcMute_IsTransitionHoldActive()
        || !SvcMute_IsIdle())
    {
        return;
    }

    const bool    av  = IsAv(s_curInp);
    const uint8_t vol = SvcVolume_GetLevel();

    if (!SvcMute_IsAutoMutedAtZero() && (vol == 0u) && !av)
    {
        SvcMute_RequestAutoMuteAtZero();
        return;
    }
    if (SvcMute_IsAutoMutedAtZero() && ((vol > 0u) || av))
    {
        SvcMute_RequestAutoUnmute();
    }
}

/* DAC-modulets status fra svc_iostatus' poll til svc_dac (FR-403; peer-service dataoverdrag,
   CONVENTIONS §1). Expanderen læses kun på et digitalt input. */
static void ForwardDacStatus(void)
{
    SvcIostatus_SetDigitalInputActive(SvcInput_IsDigital(s_curInp));

    uint16_t           raw = 0u;
    DrvDacexp_Status_t readStatus = DRVDACEXP_ERR_I2C_TRANSIENT;
    if (SvcIostatus_TakeDacSample(&raw, &readStatus))
    {
        SvcDac_UpdateFromRaw(raw, readStatus);
    }
}

void AppAudioCtrl_Tick(void)
{
    if (SvcVolume_TakeFault())
    {
        s_fault = true;   /* NFR-005: rapportér opad; svc_mute har allerede mutet */
    }
    ForwardDacStatus();
    if (s_ready)
    {
        RunAutoMutePolicy();
        SvcDac_Tick();
    }
}

void AppAudioCtrl_SetReady(bool ready)
{
    if (!ready && s_ready)
    {
        /* Et sluk midt i en åben menu giver intet MenuExit (D333 #205). På samme måde kan et sluk
           ramme mellem SetInput og post-actionen: SvcMute_Abort (samme STOPPING-kant) dropper
           transitionen, så det ventende skift skal ryddes her, ellers spærrer det volumen og
           auto-politikken efter næste tænding. Det gemte input er s_curInp. */
        s_inMenu               = false;
        s_menuUserMutedAtEntry = false;
        s_switchPending        = false;
        s_pendingAnalog        = false;
        s_pendingInput         = s_curInp;
    }
    s_ready = ready;
}

AppAudioCtrl_Status_t AppAudioCtrl_SetSettings(const AppAudioCtrl_Settings_t *settings)
{
    if ((settings == NULL) || ((settings->avMask & (uint8_t)~APPAUDIO_AV_MASK) != 0u))
    {
        return APPAUDIO_REJECTED;
    }
    s_settings = *settings;
    if (s_curInp != 0u)
    {
        ApplyVolumeContext(s_curInp);
    }
    s_dirty = true;
    return APPAUDIO_OK;
}

/* ---------------------------------------------------------------- input */

AppAudioCtrl_Status_t AppAudioCtrl_SetInput(uint8_t inp)
{
    if (!s_ready || !SvcInput_IsAvailable(inp, SvcIostatus_IsPhonoPresent(),
                                                SvcIostatus_IsDacPresent()))
    {
        return APPAUDIO_REJECTED;                          /* §9.22, §9.23 */
    }
    if ((inp == s_curInp) && !s_switchPending)
    {
        return APPAUDIO_OK;                                /* genvalg gør intet (§9.23) */
    }

    s_pendingAnalog = s_pendingAnalog || SvcInput_NeedsAnalogMuteSequence(s_curInp, inp);
    s_pendingInput  = inp;
    s_switchPending = true;
    SvcMute_RequestTransitionMute(InputSwitchPostAction, NULL, s_pendingAnalog);
    return APPAUDIO_OK;
}

/* ---------------------------------------------------------------- volumen */

static bool VolumeAllowed(void)
{
    return s_ready && !IsAv(s_curInp) && !s_switchPending
           && !SvcMute_IsTransitionHoldActive();             /* FR-202, FR-355 */
}

/* FR-305: niveau 0 auto-muter; vol-op fra 0 eller fra user-mute unmuter; vol-ned aldrig. */
static void AfterVolumeChange(uint8_t prev, uint8_t now)
{
    s_dirty = true;
    if (now == 0u)
    {
        SvcMute_RequestAutoMuteAtZero();
    }
    else if (now > prev)
    {
        if (SvcMute_IsUserMuted() || SvcMute_IsUnmuteFailed())
        {
            SvcMute_RequestUserUnmute();             /* også et nyt forsøg efter en fejlet unmute */
        }
        if (SvcMute_IsAutoMutedAtZero())
        {
            SvcMute_RequestAutoUnmute();
        }
    }
    else
    {
        /* vol-ned unmuter aldrig */
    }
}

AppAudioCtrl_Status_t AppAudioCtrl_VolumeStep(bool up)
{
    if (!VolumeAllowed())
    {
        return APPAUDIO_REJECTED;
    }
    const uint8_t prev = SvcVolume_GetLevel();
    if (!SvcVolume_RequestStep(up))
    {
        return APPAUDIO_REJECTED;                          /* 0 eller max */
    }
    AfterVolumeChange(prev, SvcVolume_GetLevel());
    return APPAUDIO_OK;
}

AppAudioCtrl_Status_t AppAudioCtrl_SetVolume(uint8_t level)
{
    if (!VolumeAllowed())
    {
        return APPAUDIO_REJECTED;
    }
    const uint8_t prev = SvcVolume_GetLevel();
    if (!SvcVolume_RequestLevel(level))
    {
        return APPAUDIO_REJECTED;                          /* over max */
    }
    AfterVolumeChange(prev, level);
    return APPAUDIO_OK;
}

/* ---------------------------------------------------------------- mute og menu */

AppAudioCtrl_Status_t AppAudioCtrl_ToggleUserMute(void)
{
    if (!s_ready || !((SvcVolume_GetLevel() > 0u) || IsAv(s_curInp)))
    {
        return APPAUDIO_REJECTED;                          /* FR-310 */
    }
    if (SvcMute_IsUserMuted() || SvcMute_IsUnmuteFailed())
    {
        SvcMute_RequestUserUnmute();   /* efter en fejlet unmute er tasten et nyt forsøg */
    }
    else
    {
        SvcMute_RequestUserMute();
    }
    return APPAUDIO_OK;
}

void AppAudioCtrl_MenuEntry(void)
{
    if (s_inMenu)
    {
        return;                                            /* idempotent (D333 #234) */
    }
    s_inMenu               = true;
    s_menuUserMutedAtEntry = SvcMute_IsUserMuted();
    if (!s_menuUserMutedAtEntry)
    {
        SvcMute_RequestUserMute();                         /* FR-314 */
    }
}

void AppAudioCtrl_MenuExit(void)
{
    if (!s_inMenu)
    {
        return;                                            /* idempotent (D333 #392) */
    }
    s_inMenu = false;

    /* Menuen kan have ændret level match eller digital gain (D333 #169). Unmuten gendanner
       niveauet ud fra den nye kontekst; ved niveau 0 uden AV forbliver der auto-mutet. */
    if (s_curInp != 0u)
    {
        ApplyVolumeContext(s_curInp);
    }
    if (!s_menuUserMutedAtEntry)
    {
        SvcMute_RequestUserUnmute();
    }
}

/* ---------------------------------------------------------------- status */

void AppAudioCtrl_GetState(AppAudioCtrl_State_t *state)
{
    if (state == NULL)
    {
        return;
    }
    const bool av = IsAv(s_curInp);
    state->input         = s_curInp;
    state->volume        = SvcVolume_GetLevel();
    state->maxInp        = SvcInput_GetMaxInp(SvcIostatus_IsPhonoPresent(),
                                              SvcIostatus_IsDacPresent());
    state->isAv          = av;
    state->isDigital     = SvcInput_IsDigital(s_curInp);
    state->userMuted     = SvcMute_IsUserMuted();
    state->autoMuted     = SvcMute_IsAutoMutedAtZero();
    state->muteIndicated = state->userMuted && ((state->volume > 0u) || av);
    state->inputMuted    = s_switchPending || SvcMute_IsTransitionHoldActive();
}

bool AppAudioCtrl_TakeFault(void)
{
    const bool ev = s_fault;
    s_fault = false;
    return ev;
}

bool AppAudioCtrl_GetDirtyFlag(void)
{
    return s_dirty || SvcMute_GetDirtyFlag();
}

void AppAudioCtrl_ClearDirtyFlag(void)
{
    s_dirty = false;
    SvcMute_ClearDirtyFlag();
}
