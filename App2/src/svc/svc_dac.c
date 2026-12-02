/*
 * svc_dac.c — DAC-modulet (se svc_dac.h).
 *
 * Politik, rækkefølge og tilstand. Registerværdierne ligger i driverne. Retry, eskalering og
 * helbreds-gaten er D333's (`svc/svc_dac.c` @ fe1787d); FR-203-sekvensen er her en
 * tilstandsmaskine med 1.0's ventetider, og S/PDIF-Fs er 1.0's DIR_FS_AcqTask (§9.15).
 */
#include "svc_dac.h"
#include "drv/drv_es9039.h"
#include "drv/drv_ak4118.h"
#include "drv/drv_dacexp.h"
#include "drv/drv_time.h"
#include <stddef.h>

/* HW-udfald inde i modulet (D333 #245, #408). Udadtil bliver alle fejl SVCDAC_ERR_DRIVER. */
typedef enum
{
    SVCDAC_HW_OK = 0,
    SVCDAC_HW_ERR_TRANSIENT,   /* nyt forsøg giver mening (inden for budgettet) */
    SVCDAC_HW_ERR_NACK,        /* fraværende chip eller et glitch: bruger også budgettet */
    SVCDAC_HW_ERR_PERMANENT,   /* ERR_PARAM eller ukendt: programmeringsfejl, eskalér straks */
} SvcDac_Hw_t;

/* FR-203-sekvensen (NFR-011: ventetider er tilstande). */
typedef enum
{
    SVCDAC_SEQ_IDLE = 0,
    SVCDAC_SEQ_RETRY_WAIT,     /* et forsøg fejlede; næste om SVCDAC_SELECT_RETRY_MS */
    SVCDAC_SEQ_WAIT_MUTE,      /* kanalen er mutet; 75 + 100 ms før omkonfigurationen */
    SVCDAC_SEQ_WAIT_BCK,       /* S/PDIF: BCK-invert er sat; 5 ms før den slås fra */
    SVCDAC_SEQ_WAIT_SETTLE,    /* S/PDIF: 5 + 30 ms før sekvensen er færdig */
} SvcDac_Seq_t;

/* S/PDIF-Fs (§9.15). */
typedef enum
{
    SVCDAC_FS_IDLE = 0,
    SVCDAC_FS_WAIT_FIRST,
    SVCDAC_FS_RETRY,
    SVCDAC_FS_MONITOR,
} SvcDac_Fs_t;

static bool            s_installed;
static bool            s_responsive;        /* helbreds-gaten (D333 #97) */
static uint8_t         s_consecPollFails;
static bool            s_active;            /* et digitalt input er valgt (ikke annulleret) */
static uint8_t         s_curInp;            /* det input, DAC'en sidst blev færdig med */
static uint8_t         s_pcmFilter;
static bool            s_dsdLpFilter;
static SvcDac_Status_t s_status;

/* Delta-gate for statusændringer (D333 #162): skriv kun, når noget relevant har ændret sig. */
static bool            s_applyValid;
static uint8_t         s_applyInp;
static bool            s_applyPlugged;
static bool            s_applyDsdOn;

/* Valg og retry (§9.19). */
static uint8_t         s_selInp;            /* SVCDAC_INPUT_NONE = intet ventende */
static SvcDac_Seq_t    s_seq;
static uint32_t        s_seqStartMs;
static uint32_t        s_seqWaitMs;
static bool            s_attemptIsRetry;    /* et fejlet forsøg bruger budgettet */
static uint32_t        s_retriesLeft;
static bool            s_escalated;
static uint32_t        s_escalationCount;   /* monoton; nulstilles bevidst ikke af Init (D333 #392) */

/* S/PDIF-Fs. */
static SvcDac_Fs_t     s_fs;
static bool            s_fsPrevLock;
static uint8_t         s_fsCode;
static uint32_t        s_fsStartMs;
static uint32_t        s_fsWaitMs;
static uint8_t         s_fsRetries;
static uint8_t         s_fsRounds;
static uint8_t         s_fsReinits;
static uint32_t        s_fsLastReinitMs;
static uint8_t         s_fsBad;

/* Fejlet init (review af PR #43): vises som E31 til næste Init. CancelSelect rydder den ikke. */
static bool            s_initFailed;
/* Gaten lukkede midt i en sekvens; den starter forfra fra kanal-mute, når gaten åbner. */
static bool            s_seqRestart;

/* ---------------------------------------------------------------- hjælpere */

static bool Elapsed(uint32_t startMs, uint32_t waitMs)
{
    return (uint32_t)(DrvTime_NowMs() - startMs) >= waitMs;
}

static bool IsSpdif(uint8_t inp)
{
    return (inp >= SVCDAC_INPUT_SPDIF_FIRST) && (inp <= SVCDAC_INPUT_SPDIF_LAST);
}

static bool IsDigital(uint8_t inp)
{
    return (inp == SVCDAC_INPUT_USB) || IsSpdif(inp);
}

static uint8_t ValidFilter(uint8_t filter)
{
    return ((filter >= DRV_ES9039_PCM_FILTER_MIN) && (filter <= DRV_ES9039_PCM_FILTER_MAX))
           ? filter : SVCDAC_PCM_FILTER_DEFAULT;
}

static SvcDac_Hw_t HwEs(DrvEs9039_Status_t s)
{
    if (s == DRVES9039_OK)                { return SVCDAC_HW_OK; }
    if (s == DRVES9039_ERR_I2C_TRANSIENT) { return SVCDAC_HW_ERR_TRANSIENT; }
    if (s == DRVES9039_ERR_I2C_PERMANENT) { return SVCDAC_HW_ERR_NACK; }
    return SVCDAC_HW_ERR_PERMANENT;
}

static SvcDac_Hw_t HwAk(DrvAk4118_Status_t s)
{
    if (s == DRVAK4118_OK)                { return SVCDAC_HW_OK; }
    if (s == DRVAK4118_ERR_I2C_TRANSIENT) { return SVCDAC_HW_ERR_TRANSIENT; }
    if (s == DRVAK4118_ERR_I2C_PERMANENT) { return SVCDAC_HW_ERR_NACK; }
    return SVCDAC_HW_ERR_PERMANENT;
}

static SvcDac_Hw_t HwExp(DrvDacexp_Status_t s)
{
    if (s == DRVDACEXP_OK)                { return SVCDAC_HW_OK; }
    if (s == DRVDACEXP_ERR_I2C_TRANSIENT) { return SVCDAC_HW_ERR_TRANSIENT; }
    if (s == DRVDACEXP_ERR_I2C_PERMANENT) { return SVCDAC_HW_ERR_NACK; }
    return SVCDAC_HW_ERR_PERMANENT;
}

static void StartSeqWait(SvcDac_Seq_t next, uint32_t waitMs)
{
    s_seq        = next;
    s_seqStartMs = DrvTime_NowMs();
    s_seqWaitMs  = waitMs;
}

/* ---------------------------------------------------------------- S/PDIF-Fs (§9.15) */

static void FsReset(void)
{
    s_fs          = SVCDAC_FS_IDLE;
    s_fsPrevLock  = false;
    s_fsCode      = SVCDAC_FS_INVALID;
    s_fsRetries   = 0u;
    s_fsRounds    = 0u;
    s_fsReinits   = 0u;
    s_fsBad       = 0u;
}

static void FsWait(SvcDac_Fs_t next, uint32_t waitMs)
{
    s_fs        = next;
    s_fsStartMs = DrvTime_NowMs();
    s_fsWaitMs  = waitMs;
}

/* DIR'en igen fra bunden (1.0 dirReset, dirSetup, setDirInput). */
static void FsReinitDir(void)
{
    /* best-effort: DIR'en bruges kun til Fs-visningen. Fejler en skrivning, giver næste læsning
       "intet Fs", og runden prøver igen; en død DAC-modul-bus fanges af helbreds-gaten. */
    (void)DrvAk4118_Reset();
    (void)DrvAk4118_Init();
    (void)DrvAk4118_SetRxInput((uint8_t)(s_curInp - SVCDAC_INPUT_SPDIF_FIRST));
}

static uint8_t FsRead(void)
{
    uint8_t code = SVCDAC_FS_INVALID;
    if (DrvAk4118_GetFs(&code) != DRVAK4118_OK)
    {
        return SVCDAC_FS_INVALID;   /* en fejlet læsning er "intet Fs", ikke 1.0's kode 0 */
    }
    return code;
}

static void FsTick(void)
{
    if (!s_status.signalLock)
    {
        FsReset();
        return;
    }
    if (!s_fsPrevLock)
    {
        /* Lock-flanken: DIR'en initialiseres igen, og første læsning venter. */
        FsReset();
        s_fsPrevLock = true;
        FsReinitDir();
        FsWait(SVCDAC_FS_WAIT_FIRST, SVCDAC_FS_T_FIRST_MS);
        return;
    }
    if (!Elapsed(s_fsStartMs, s_fsWaitMs))
    {
        return;
    }

    const uint8_t code = FsRead();
    if (s_fs == SVCDAC_FS_MONITOR)
    {
        FsWait(SVCDAC_FS_MONITOR, SVCDAC_FS_T_MONITOR_MS);
        if (code == SVCDAC_FS_INVALID)
        {
            if (s_fsBad < SVCDAC_FS_MONITOR_BAD)
            {
                s_fsBad++;
            }
            if (s_fsBad >= SVCDAC_FS_MONITOR_BAD)
            {
                s_fsCode = SVCDAC_FS_INVALID;
            }
            return;
        }
        s_fsBad  = 0u;
        s_fsCode = code;
        return;
    }

    /* WAIT_FIRST og RETRY. */
    if (code != SVCDAC_FS_INVALID)
    {
        s_fsCode    = code;
        s_fsRetries = 0u;
        s_fsRounds  = 0u;
        s_fsBad     = 0u;
        FsWait(SVCDAC_FS_MONITOR, SVCDAC_FS_T_MONITOR_MS);
        return;
    }
    s_fsRetries++;
    if (s_fsRetries < SVCDAC_FS_RETRIES)
    {
        FsWait(SVCDAC_FS_RETRY, SVCDAC_FS_T_RETRY_MS);
        return;
    }
    s_fsRetries = 0u;
    s_fsRounds++;
    FsWait(SVCDAC_FS_WAIT_FIRST, SVCDAC_FS_T_FIRST_MS);
    if ((s_fsRounds >= SVCDAC_FS_ROUNDS_BEFORE_REINIT) && (s_fsReinits < SVCDAC_FS_REINIT_MAX)
        && ((s_fsReinits == 0u) || Elapsed(s_fsLastReinitMs, SVCDAC_FS_T_REINIT_GAP_MS)))
    {
        FsReinitDir();
        s_fsReinits++;
        s_fsLastReinitMs = DrvTime_NowMs();
        s_fsRounds       = 0u;
    }
}

/* ---------------------------------------------------------------- status (FR-405) */

/* Receiver og filtre efter den aktuelle status, kun ved ændring. Rører aldrig kanalens mute. */
static SvcDac_Hw_t ApplyStatusCore(uint8_t inp)
{
    if (!IsDigital(inp))
    {
        return SVCDAC_HW_OK;
    }
    /* På S/PDIF betyder USB-bittene intet; der skrives kun én gang pr. valg. */
    const bool usb = (inp == SVCDAC_INPUT_USB);
    if (s_applyValid && (s_applyInp == inp)
        && (!usb || ((s_applyPlugged == s_status.usbPlugged) && (s_applyDsdOn == s_status.dsdOn))))
    {
        return SVCDAC_HW_OK;
    }

    SvcDac_Hw_t hw;
    if (usb)
    {
        const uint8_t recv = s_status.usbPlugged ? DRV_ES9039_RECV_I2S : DRV_ES9039_RECV_SPDIF;
        hw = HwEs(DrvEs9039_SetReceiver(recv));
        if (hw != SVCDAC_HW_OK) { return hw; }
        if (s_status.dsdOn)
        {
            hw = HwExp(DrvDacexp_SetDsdLpFilter(s_dsdLpFilter));
            if (hw != SVCDAC_HW_OK) { return hw; }
        }
        else
        {
            hw = HwExp(DrvDacexp_SetDsdLpFilter(false));
            if (hw != SVCDAC_HW_OK) { return hw; }
            hw = HwEs(DrvEs9039_SetPcmFilter(s_pcmFilter));
            if (hw != SVCDAC_HW_OK) { return hw; }
        }
    }
    else
    {
        hw = HwEs(DrvEs9039_SetPcmFilter(s_pcmFilter));
        if (hw != SVCDAC_HW_OK) { return hw; }
    }

    s_applyValid   = true;
    s_applyInp     = inp;
    s_applyPlugged = s_status.usbPlugged;
    s_applyDsdOn   = s_status.dsdOn;
    return SVCDAC_HW_OK;
}

/* ---------------------------------------------------------------- valg og retry (§9.19) */

static void Escalate(void)
{
    s_selInp         = SVCDAC_INPUT_NONE;
    s_seq            = SVCDAC_SEQ_IDLE;
    s_retriesLeft    = 0u;
    s_attemptIsRetry = false;
    s_escalated      = true;
    s_escalationCount++;
}

/* Et forsøg fejlede. Første forsøg efter en ny anmodning bruger ikke budgettet (D333 #234). */
static void AttemptFailed(SvcDac_Hw_t hw)
{
    if (hw == SVCDAC_HW_ERR_PERMANENT)
    {
        Escalate();
        return;
    }
    if (s_attemptIsRetry)
    {
        if (s_retriesLeft > 0u)
        {
            s_retriesLeft--;
        }
        if (s_retriesLeft == 0u)
        {
            Escalate();
            return;
        }
    }
    s_attemptIsRetry = true;
    StartSeqWait(SVCDAC_SEQ_RETRY_WAIT, SVCDAC_SELECT_RETRY_MS);
}

/* Trin 1: kanalen mutes (register 86), så 75 + 100 ms. */
static void StartAttempt(void)
{
    const SvcDac_Hw_t hw = HwEs(DrvEs9039_SetChannelMute(true));
    if (hw != SVCDAC_HW_OK)
    {
        AttemptFailed(hw);
        return;
    }
    StartSeqWait(SVCDAC_SEQ_WAIT_MUTE, SVCDAC_T_MUTE_SETTLE_MS);
}

/* Trin 2 og 3: receiver, format og kilde på begge chips. */
static void Reconfigure(void)
{
    const uint8_t inp = s_selInp;
    SvcDac_Hw_t hw;

    if (inp == SVCDAC_INPUT_USB)
    {
        hw = HwEs(DrvEs9039_SetReceiver(DRV_ES9039_RECV_I2S));
        if (hw == SVCDAC_HW_OK) { hw = HwEs(DrvEs9039_SetSpdifSel(0u)); }
        if (hw == SVCDAC_HW_OK) { hw = HwEs(DrvEs9039_SetFormat(DRV_ES9039_FMT_I2S_PCM)); }
        /* BCK normal eksplicit: et S/PDIF-skift, der blev afbrudt i WAIT_BCK, kan have
           efterladt den inverteret (review af PR #43). */
        if (hw == SVCDAC_HW_OK) { hw = HwEs(DrvEs9039_SetBckInvert(false)); }
        if (hw != SVCDAC_HW_OK)
        {
            AttemptFailed(hw);
            return;
        }
        s_seq = SVCDAC_SEQ_IDLE;   /* færdig; Finish i samme tick */
        return;
    }

    /* S/PDIF: register 89 = (inp − 2) · 16 + 4, DIR register 3 = 0x48 + inp − 8. */
    hw = HwEs(DrvEs9039_SetReceiver(DRV_ES9039_RECV_SPDIF));
    if (hw == SVCDAC_HW_OK) { hw = HwEs(DrvEs9039_SetSpdifSel((uint8_t)(inp - SVCDAC_SPDIF_SEL_OFFSET))); }
    if (hw == SVCDAC_HW_OK) { hw = HwEs(DrvEs9039_SetFormat(DRV_ES9039_FMT_SPDIF)); }
    if (hw == SVCDAC_HW_OK)
    {
        hw = HwAk(DrvAk4118_SetRxInput((uint8_t)(inp - SVCDAC_INPUT_SPDIF_FIRST)));
    }
    if (hw == SVCDAC_HW_OK) { hw = HwEs(DrvEs9039_SetBckInvert(true)); }
    if (hw != SVCDAC_HW_OK)
    {
        AttemptFailed(hw);
        return;
    }
    StartSeqWait(SVCDAC_SEQ_WAIT_BCK, SVCDAC_T_BCK_MS);
}

/* Trin 4: DAC'en er på det nye input. Status anvendes straks; kanalen står stadig mutet. */
static void Finish(void)
{
    s_applyValid = false;
    const SvcDac_Hw_t hw = ApplyStatusCore(s_selInp);
    if (hw != SVCDAC_HW_OK)
    {
        AttemptFailed(hw);   /* s_curInp beskriver stadig det, DAC'en sidst blev færdig med */
        return;
    }
    s_curInp         = s_selInp;
    s_selInp         = SVCDAC_INPUT_NONE;
    s_seq            = SVCDAC_SEQ_IDLE;
    s_retriesLeft    = SVCDAC_SELECT_RETRIES;
    s_attemptIsRetry = false;
    FsReset();
}

static void RunSequence(void)
{
    if (!s_responsive)
    {
        /* Helbreds-gaten: ingen I²C, og budgettet røres ikke. Er sekvensen i gang, ved vi ikke,
           hvad DAC'en nåede, så den starter forfra fra kanal-mute, når gaten åbner. */
        if (s_seq != SVCDAC_SEQ_RETRY_WAIT)
        {
            s_seqRestart = true;
        }
        return;
    }
    if (s_seqRestart)
    {
        s_seqRestart = false;
        StartAttempt();
        return;
    }
    if (!Elapsed(s_seqStartMs, s_seqWaitMs))
    {
        return;
    }
    switch (s_seq)
    {
        case SVCDAC_SEQ_RETRY_WAIT:
            StartAttempt();
            break;

        case SVCDAC_SEQ_WAIT_MUTE:
            Reconfigure();
            if ((s_seq == SVCDAC_SEQ_IDLE) && (s_selInp != SVCDAC_INPUT_NONE))
            {
                Finish();   /* USB har ingen BCK-skridt */
            }
            break;

        case SVCDAC_SEQ_WAIT_BCK:
        {
            const SvcDac_Hw_t hw = HwEs(DrvEs9039_SetBckInvert(false));
            if (hw != SVCDAC_HW_OK)
            {
                AttemptFailed(hw);
            }
            else
            {
                StartSeqWait(SVCDAC_SEQ_WAIT_SETTLE, SVCDAC_T_BCK_MS + SVCDAC_T_SPDIF_SETTLE_MS);
            }
            break;
        }

        case SVCDAC_SEQ_WAIT_SETTLE:
            Finish();
            break;

        case SVCDAC_SEQ_IDLE:
        default:
            break;
    }
}

/* ---------------------------------------------------------------- livscyklus */

static SvcDac_Result_t InitSequence(SvcDac_SettleFn_t settle);

SvcDac_Result_t SvcDac_Init(uint8_t pcmFilter, bool dsdLpFilter, SvcDac_SettleFn_t settle)
{
    s_installed       = false;
    s_responsive      = false;
    s_consecPollFails = 0u;
    s_active          = false;
    s_curInp          = SVCDAC_INPUT_NONE;
    s_pcmFilter       = ValidFilter(pcmFilter);
    s_dsdLpFilter     = dsdLpFilter;
    s_status          = (SvcDac_Status_t){ 0 };
    s_applyValid      = false;
    s_selInp          = SVCDAC_INPUT_NONE;
    s_seq             = SVCDAC_SEQ_IDLE;
    s_retriesLeft     = SVCDAC_SELECT_RETRIES;
    s_attemptIsRetry  = false;
    s_escalated       = false;
    s_initFailed      = true;    /* ryddes først, når hele sekvensen er lykkedes */
    s_seqRestart      = false;
    FsReset();

    const SvcDac_Result_t rc = InitSequence(settle);
    if (rc != SVCDAC_OK)
    {
        /* D333 kalder init best-effort uden returkanal. Helios gør fejlen synlig som E31 via
           den eksisterende eskalering (review af PR #43); intet retry før næste tænding. */
        s_escalationCount++;
        return rc;
    }
    s_initFailed = false;
    s_installed  = true;
    s_responsive = true;
    return SVCDAC_OK;
}

static SvcDac_Result_t InitSequence(SvcDac_SettleFn_t settle)
{
    if (DrvDacexp_Init() != DRVDACEXP_OK)
    {
        return SVCDAC_ERR_DRIVER;
    }
    /* FR-400: async før dacSetup (1.0 asyncOn). Uden den er DAC'en stum ved de højeste rater. */
    if (DrvDacexp_SetAsyncMode(true) != DRVDACEXP_OK)
    {
        return SVCDAC_ERR_DRIVER;
    }
    // CONVENTION-EXCEPTION: NFR-011, område 4 — DAC-init i ON5 blokerer i ca. 800 ms (FR-400).
    // Ventetiderne går gennem kalderens settle, som stryger watchdoggen undervejs (som D333).
    if (settle != NULL)
    {
        settle(SVCDAC_T_INIT_SETTLE_MS);
    }
    if (DrvEs9039_RunInitSequence(s_pcmFilter, settle) != DRVES9039_OK)
    {
        return SVCDAC_ERR_DRIVER;
    }
    /* Mux til DIR (1.0 i2sDirOn), 1 ms, så automute til. */
    if (DrvDacexp_SetI2sMux(false) != DRVDACEXP_OK)
    {
        return SVCDAC_ERR_DRIVER;
    }
    if (settle != NULL)
    {
        settle(SVCDAC_T_MUX_SETTLE_MS);
    }
    if (DrvEs9039_SetAutomute(true) != DRVES9039_OK)
    {
        return SVCDAC_ERR_DRIVER;
    }
    if (DrvAk4118_Init() != DRVAK4118_OK)
    {
        return SVCDAC_ERR_DRIVER;
    }
    return SVCDAC_OK;
}

SvcDac_Result_t SvcDac_SelectInput(uint8_t inp)
{
    if (!s_installed)
    {
        return SVCDAC_ERR_NOT_INSTALLED;
    }
    if (!IsDigital(inp))
    {
        return SVCDAC_ERR_PARAM;   /* programmeringsfejl: aldrig ventende */
    }

    /* Ny anmodning: fuldt budget, og et ventende valg erstattes (NFR-004). */
    s_active         = true;
    s_escalated      = false;
    s_retriesLeft    = SVCDAC_SELECT_RETRIES;
    s_attemptIsRetry = false;
    s_selInp         = inp;
    FsReset();

    if (!s_responsive)
    {
        s_attemptIsRetry = true;   /* som D333: første forsøg sker fra Tick, når gaten åbner */
        StartSeqWait(SVCDAC_SEQ_RETRY_WAIT, SVCDAC_SELECT_RETRY_MS);
        return SVCDAC_ERR_NOT_RESPONDING;
    }
    StartAttempt();
    return (s_seq == SVCDAC_SEQ_WAIT_MUTE) ? SVCDAC_OK : SVCDAC_ERR_DRIVER;
}

SvcDac_Result_t SvcDac_SetChannelMute(bool mute)
{
    if (!s_installed)
    {
        return SVCDAC_ERR_NOT_INSTALLED;
    }
    if (!s_responsive)
    {
        return SVCDAC_ERR_NOT_RESPONDING;
    }
    return (DrvEs9039_SetChannelMute(mute) == DRVES9039_OK) ? SVCDAC_OK : SVCDAC_ERR_DRIVER;
}

void SvcDac_CancelSelect(void)
{
    s_selInp         = SVCDAC_INPUT_NONE;
    s_seq            = SVCDAC_SEQ_IDLE;
    s_retriesLeft    = SVCDAC_SELECT_RETRIES;
    s_attemptIsRetry = false;
    s_escalated      = false;
    s_active         = false;
    FsReset();
}

void SvcDac_Tick(void)
{
    if (!s_installed)
    {
        return;
    }
    if (s_selInp != SVCDAC_INPUT_NONE)
    {
        RunSequence();
        return;
    }
    if (!s_active || s_escalated || !s_responsive)
    {
        return;
    }

    const SvcDac_Hw_t hw = ApplyStatusCore(s_curInp);
    if (hw == SVCDAC_HW_ERR_PERMANENT)
    {
        Escalate();
        return;
    }
    if (hw != SVCDAC_HW_OK)
    {
        /* Anden fejlsti (D333 #234): DAC'en står med forkert receiver eller filter. Hele
           DAC-delen prøves igen; budgettet arves fra seneste anmodning. */
        s_selInp         = s_curInp;
        s_attemptIsRetry = true;
        StartSeqWait(SVCDAC_SEQ_RETRY_WAIT, SVCDAC_SELECT_RETRY_MS);
        return;
    }
    if (IsSpdif(s_curInp))
    {
        FsTick();
    }
}

void SvcDac_UpdateFromRaw(uint16_t raw, DrvDacexp_Status_t readStatus)
{
    if (!s_installed)
    {
        return;
    }
    if (readStatus != DRVDACEXP_OK)
    {
        /* D333 #97/#312: transiente fejl tælles i træk; NACK og alt andet lukker gaten straks. */
        if (HwExp(readStatus) != SVCDAC_HW_ERR_TRANSIENT)
        {
            s_consecPollFails = SVCDAC_UNRESPONSIVE_AFTER;
        }
        else if (s_consecPollFails < SVCDAC_UNRESPONSIVE_AFTER)
        {
            s_consecPollFails++;
        }
        if (s_consecPollFails >= SVCDAC_UNRESPONSIVE_AFTER)
        {
            s_responsive = false;
        }
        return;
    }
    s_consecPollFails    = 0u;
    s_responsive         = true;
    s_status.usbFsCode   = (uint8_t)(raw & DRV_DACEXP_STAT_USB_FS_MASK);
    s_status.signalLock  = (raw & DRV_DACEXP_STAT_SIGNAL_LOCK)  != 0u;
    s_status.dirInt      = (raw & DRV_DACEXP_STAT_DIR_INT)      != 0u;
    s_status.usbCharging = (raw & DRV_DACEXP_STAT_USB_CHARGING) != 0u;
    s_status.dsdOn       = (raw & DRV_DACEXP_STAT_DSD_ON)       != 0u;
    s_status.usbPlugged  = (raw & DRV_DACEXP_STAT_USB_PLUGGED)  != 0u;
    s_status.dacMute     = (raw & DRV_DACEXP_STAT_DAC_MUTE)     != 0u;
}

SvcDac_Result_t SvcDac_SetPcmFilter(uint8_t filter)
{
    /* Værdien gemmes altid (review af PR #43). Kan den ikke skrives nu, markeres status som
       ikke-anvendt, så Tick eller næste Finish skriver den, når gaten er åben. */
    s_pcmFilter = ValidFilter(filter);
    if (!s_installed)
    {
        return SVCDAC_ERR_NOT_INSTALLED;
    }
    if (!s_responsive)
    {
        s_applyValid = false;
        return SVCDAC_ERR_NOT_RESPONDING;
    }
    if (DrvEs9039_SetPcmFilter(s_pcmFilter) != DRVES9039_OK)
    {
        s_applyValid = false;
        return SVCDAC_ERR_DRIVER;
    }
    return SVCDAC_OK;
}

SvcDac_Result_t SvcDac_SetDsdLpFilter(bool on)
{
    s_dsdLpFilter = on;   /* gemmes altid, som PCM-filtret */
    if (!s_installed)
    {
        return SVCDAC_ERR_NOT_INSTALLED;
    }
    if (!s_responsive)
    {
        s_applyValid = false;
        return SVCDAC_ERR_NOT_RESPONDING;
    }
    /* Lavpasset er kun aktivt på USB med DSD (1.0 ApplyDigiAudioState). Ellers gemmes valget. */
    if (s_active && (s_curInp == SVCDAC_INPUT_USB) && s_status.dsdOn)
    {
        if (DrvDacexp_SetDsdLpFilter(on) != DRVDACEXP_OK)
        {
            s_applyValid = false;
            return SVCDAC_ERR_DRIVER;
        }
    }
    return SVCDAC_OK;
}

bool     SvcDac_IsInstalled(void)        { return s_installed; }
bool     SvcDac_IsResponsive(void)       { return s_responsive; }
bool     SvcDac_IsSelectPending(void)    { return s_selInp != SVCDAC_INPUT_NONE; }
bool     SvcDac_IsSelectEscalated(void)  { return s_escalated || s_initFailed; }
uint32_t SvcDac_GetEscalationCount(void) { return s_escalationCount; }
uint8_t  SvcDac_GetCurrentInput(void)    { return s_curInp; }
uint8_t  SvcDac_GetPcmFilter(void)       { return s_pcmFilter; }
uint8_t  SvcDac_GetSpdifFsCode(void)     { return s_fsCode; }

const SvcDac_Status_t *SvcDac_GetStatus(void) { return &s_status; }
