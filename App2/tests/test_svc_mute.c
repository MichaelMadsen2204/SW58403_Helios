/*
 * test_svc_mute.c — TST-01 (svc_mute, #12).
 *
 * Dækker rækkefølgen (§9.11: niveau 0 før relæer og DAC, relæer og DAC før niveauet), prioritet
 * og spærrer i IDLE, transition med post-action og hold (FR-202) både analogt og digitalt,
 * generationstælleren (et forældet hold ignoreres), user-mute på tværs af digitale skift (§9.13),
 * DAC-gaten (FR-404), failsafe ved volumenfejl (NFR-005), mute-låsen (§9.32) og Abort.
 * Skabelon: D333 `tests/test_svc_mute.c` @ fe1787d. Operationerne injiceres som fakes, der
 * skriver hvert kald i en log; tiden mockes.
 *
 * Loggens tegn: Z = niveau 0, R = gendan niveau, O = åbn relæer, C = luk relæ, M = DAC mute,
 * U = DAC unmute, L = output-mute-lås, P = post-action.
 */
#include "unity.h"
#include "svc/svc_mute.h"
#include "mock_drv_time.h"
#include <string.h>

/* ---------------------------------------------------------------- fakes */

static char              s_log[128];
static uint32_t          s_logLen;
static uint32_t          s_volBusyTicks;     /* antal busy-svar efter en volumen-request */
static uint32_t          s_volBusyLeft;
static bool              s_volFaulted;
static bool              s_willAutoMute;
static SvcMute_DacGate_t s_gate;
static bool              s_postRestartHold;
static uint32_t          s_postHoldMs;
static void             *s_postCtxSeen;
static uint32_t          s_now;
static bool              s_closeOk;         /* closeInputRelay lykkes */
static bool              s_dacOk;           /* setDacMute lykkes */

static void Log(char c)
{
    if (s_logLen < (sizeof(s_log) - 1u))
    {
        s_log[s_logLen++] = c;
        s_log[s_logLen] = '\0';
    }
}

static void FakeVolZero(void)    { Log('Z'); s_volBusyLeft = s_volBusyTicks; }
static void FakeVolRestore(void) { Log('R'); s_volBusyLeft = s_volBusyTicks; }
static bool FakeVolBusy(void)
{
    if (s_volBusyLeft > 0u)
    {
        s_volBusyLeft--;
        return true;
    }
    return false;
}
static bool FakeVolFaulted(void)        { return s_volFaulted; }
static bool FakeWillAutoMute(void)      { return s_willAutoMute; }
static void FakeOpenRelays(void)        { Log('O'); }
static bool FakeCloseRelay(void)        { Log('C'); return s_closeOk; }
static bool FakeSetDacMute(bool m)      { Log(m ? 'M' : 'U'); return s_dacOk; }
static SvcMute_DacGate_t FakeGate(void) { return s_gate; }
static void FakeLockOutput(void)        { Log('L'); }

static const SvcMute_Ops_t k_ops =
{
    FakeVolZero, FakeVolRestore, FakeVolBusy, FakeVolFaulted, FakeWillAutoMute,
    FakeOpenRelays, FakeCloseRelay, FakeSetDacMute, FakeGate, FakeLockOutput
};

static void PostAction(void *ctx)
{
    Log('P');
    s_postCtxSeen = ctx;
    if (s_postRestartHold)
    {
        SvcMute_RestartTransitionHold(s_postHoldMs);
    }
}

/* Kør ms millisekunder med ét tick pr. ms. */
static void RunMs(uint32_t ms)
{
    for (uint32_t i = 0u; i < ms; i++)
    {
        MockDrvTime_SetMs(s_now);
        SvcMute_Tick();
        s_now++;
    }
}

/* Ét tick uden at tiden går. */
static void TickNow(void)
{
    MockDrvTime_SetMs(s_now);
    SvcMute_Tick();
}

static void ClearLog(void)
{
    s_logLen = 0u;
    s_log[0] = '\0';
}

void setUp(void)
{
    ClearLog();
    s_volBusyTicks    = 0u;
    s_volBusyLeft     = 0u;
    s_volFaulted      = false;
    s_willAutoMute    = false;
    s_gate            = SVCMUTE_DAC_NONE;
    s_postRestartHold = false;
    s_postHoldMs      = 0u;
    s_postCtxSeen     = NULL;
    s_now             = 1000u;
    s_closeOk         = true;
    s_dacOk           = true;
    MockDrvTime_Reset();
    MockDrvTime_SetMs(s_now);
    SvcMute_Init(&k_ops);
}

void tearDown(void) {}

/* Bring servicen i user-mute og ryd loggen. */
static void UserMuted(void)
{
    SvcMute_RequestUserMute();
    RunMs(50u);
    TEST_ASSERT_TRUE(SvcMute_IsUserMuted());
    ClearLog();
}

/* ---------------------------------------------------------------- init */

void test_SvcMute_InitStartsIdleUnmuted(void)
{
    TEST_ASSERT_TRUE(SvcMute_IsIdle());
    TEST_ASSERT_FALSE(SvcMute_IsUserMuted());
    TEST_ASSERT_FALSE(SvcMute_IsRelayMuted());
    TEST_ASSERT_FALSE(SvcMute_IsAutoMutedAtZero());
    TEST_ASSERT_FALSE(SvcMute_IsTransitionHoldActive());
    TEST_ASSERT_FALSE(SvcMute_IsFailsafeMuted());
    TEST_ASSERT_FALSE(SvcMute_IsLockedMuted());
    RunMs(10u);
    TEST_ASSERT_EQUAL_STRING("", s_log);    /* intet skrives uden en request */
}

/* ---------------------------------------------------------------- rækkefølge (§9.11) */

void test_SvcMute_UserMuteZeroesVolumeBeforeRelaysOnAnalog(void)
{
    SvcMute_RequestUserMute();
    RunMs(50u);

    TEST_ASSERT_EQUAL_STRING("ZO", s_log);  /* analogt input: DAC-kanalen røres ikke */
    TEST_ASSERT_TRUE(SvcMute_IsUserMuted());
    TEST_ASSERT_TRUE(SvcMute_IsRelayMuted());
    TEST_ASSERT_TRUE(SvcMute_IsIdle());
}

void test_SvcMute_UserMuteOnDigitalAlsoMutesDacAfterRelays(void)
{
    s_gate = SVCMUTE_DAC_GATE_OPEN;
    TickNow();                              /* gaten åbner kanalen (antaget mutet ved boot) */
    ClearLog();

    SvcMute_RequestUserMute();
    RunMs(50u);

    TEST_ASSERT_EQUAL_STRING("ZOM", s_log);
    TEST_ASSERT_TRUE(SvcMute_IsDacMuted());
}

void test_SvcMute_RelaysWaitForVolumeSequenceAndExactVol0Settle(void)
{
    s_volBusyTicks = 5u;
    SvcMute_RequestUserMute();
    TickNow();                              /* IDLE → SET_VOL0 */
    TickNow();                              /* Z */
    TEST_ASSERT_EQUAL_STRING("Z", s_log);

    for (uint32_t i = 0u; i < 5u; i++)
    {
        TickNow();                          /* svc_volume kører stadig */
    }
    TickNow();                              /* færdig: ventetiden starter nu */
    const uint32_t settleStart = s_now;

    s_now = settleStart + SVCMUTE_T_VOL0_SETTLE_MS - 1u;
    TickNow();
    TickNow();
    TEST_ASSERT_EQUAL_STRING("Z", s_log);   /* −1 ms: relæerne er stadig lukkede */

    s_now = settleStart + SVCMUTE_T_VOL0_SETTLE_MS;
    TickNow();
    TickNow();
    TEST_ASSERT_EQUAL_STRING("ZO", s_log);
}

void test_SvcMute_MuteSettleIs20MsBeforeFinalize(void)
{
    SvcMute_RequestUserMute();
    for (uint32_t i = 0u; (i < 20u) && (s_logLen < 2u); i++)
    {
        RunMs(1u);
    }
    TEST_ASSERT_EQUAL_STRING("ZO", s_log);
    const uint32_t openedAt = s_now - 1u;

    s_now = openedAt + SVCMUTE_T_MUTE_SETTLE_MS - 1u;
    TickNow();
    TEST_ASSERT_FALSE(SvcMute_IsUserMuted());
    s_now = openedAt + SVCMUTE_T_MUTE_SETTLE_MS;
    TickNow();
    TEST_ASSERT_TRUE(SvcMute_IsUserMuted());
    TEST_ASSERT_EQUAL_UINT32(20u, SVCMUTE_T_MUTE_SETTLE_MS);   /* 1.0 TIM-70 */
}

void test_SvcMute_UserUnmuteClosesRelayAndDacBeforeRestore(void)
{
    s_gate = SVCMUTE_DAC_GATE_OPEN;
    UserMuted();

    SvcMute_RequestUserUnmute();
    RunMs(SVCMUTE_T_UNMUTE_SETTLE_MS);
    TEST_ASSERT_EQUAL_STRING("CU", s_log);  /* niveauet er endnu ikke gendannet */

    RunMs(5u);
    TEST_ASSERT_EQUAL_STRING("CUR", s_log);
    TEST_ASSERT_FALSE(SvcMute_IsUserMuted());
    TEST_ASSERT_FALSE(SvcMute_IsRelayMuted());
    TEST_ASSERT_FALSE(SvcMute_IsDacMuted());
    TEST_ASSERT_TRUE(SvcMute_IsIdle());
}

/* ---------------------------------------------------------------- auto-mute (FR-305) */

void test_SvcMute_AutoMuteAtZeroSetsAutoNotUser(void)
{
    SvcMute_RequestAutoMuteAtZero();
    RunMs(50u);

    TEST_ASSERT_TRUE(SvcMute_IsAutoMutedAtZero());
    TEST_ASSERT_FALSE(SvcMute_IsUserMuted());
    TEST_ASSERT_TRUE(SvcMute_IsRelayMuted());
}

void test_SvcMute_AutoUnmuteClearsAutoAndRestores(void)
{
    SvcMute_RequestAutoMuteAtZero();
    RunMs(50u);
    ClearLog();

    SvcMute_RequestAutoUnmute();
    RunMs(50u);

    TEST_ASSERT_EQUAL_STRING("CR", s_log);
    TEST_ASSERT_FALSE(SvcMute_IsAutoMutedAtZero());
    TEST_ASSERT_FALSE(SvcMute_IsRelayMuted());
}

/* ---------------------------------------------------------------- transition (FR-202) */

void test_SvcMute_AnalogTransitionRunsPostActionMutedThenHoldUnmutes(void)
{
    int marker = 42;
    s_postRestartHold = true;
    s_postHoldMs      = SVCMUTE_T_HOLD_SHORT_MS;

    SvcMute_RequestTransitionMute(PostAction, &marker, true);
    RunMs(50u);

    TEST_ASSERT_EQUAL_STRING("ZOP", s_log);
    TEST_ASSERT_EQUAL_PTR(&marker, s_postCtxSeen);
    TEST_ASSERT_TRUE(SvcMute_IsTransitionHoldActive());
    TEST_ASSERT_TRUE(SvcMute_IsRelayMuted());
    TEST_ASSERT_FALSE(SvcMute_IsUserMuted());   /* en transition er ikke user-mute */

    RunMs(SVCMUTE_T_HOLD_SHORT_MS);
    RunMs(SVCMUTE_T_UNMUTE_SETTLE_MS + 5u);

    TEST_ASSERT_FALSE(SvcMute_IsTransitionHoldActive());
    TEST_ASSERT_EQUAL_STRING("ZOPCR", s_log);
    TEST_ASSERT_FALSE(SvcMute_IsRelayMuted());
}

void test_SvcMute_HoldIsExactBeforeUnmute(void)
{
    s_postRestartHold = true;
    s_postHoldMs      = SVCMUTE_T_HOLD_LONG_MS;
    SvcMute_RequestTransitionMute(PostAction, NULL, true);
    for (uint32_t i = 0u; (i < 100u) && (strchr(s_log, 'P') == NULL); i++)
    {
        RunMs(1u);
    }
    TEST_ASSERT_NOT_NULL(strchr(s_log, 'P'));
    const uint32_t holdStart = s_now - 1u;

    s_now = holdStart + SVCMUTE_T_HOLD_LONG_MS - 1u;
    TickNow();
    TickNow();
    TEST_ASSERT_TRUE(SvcMute_IsTransitionHoldActive());
    TEST_ASSERT_NULL(strchr(s_log, 'C'));

    s_now = holdStart + SVCMUTE_T_HOLD_LONG_MS;
    TickNow();
    TickNow();
    TEST_ASSERT_FALSE(SvcMute_IsTransitionHoldActive());
    TEST_ASSERT_NOT_NULL(strchr(s_log, 'C'));
}

/* FR-202: digital → digital springer niveau 0 og relæerne over, men holdet gælder stadig. */
void test_SvcMute_DigitalTransitionSkipsMuteButKeepsHold(void)
{
    s_gate = SVCMUTE_DAC_GATE_OPEN;
    TickNow();
    ClearLog();
    s_postRestartHold = true;
    s_postHoldMs      = SVCMUTE_T_HOLD_SHORT_MS;

    SvcMute_RequestTransitionMute(PostAction, NULL, false);
    RunMs(5u);

    TEST_ASSERT_EQUAL_STRING("P", s_log);
    TEST_ASSERT_FALSE(SvcMute_IsRelayMuted());
    TEST_ASSERT_TRUE(SvcMute_IsTransitionHoldActive());
    TEST_ASSERT_TRUE(SvcMute_IsDacMuted());          /* svc_dac's valg efterlader kanalen mutet */

    RunMs(SVCMUTE_T_HOLD_SHORT_MS + SVCMUTE_T_UNMUTE_SETTLE_MS + 5u);
    TEST_ASSERT_EQUAL_STRING("PCUR", s_log);         /* DAC unmutes først efter holdet */
    TEST_ASSERT_FALSE(SvcMute_IsDacMuted());
}

/* Et analogt skift under holdet efter et digitalt skift: relæerne er lukkede, så hele sekvensen
   skal køre, ikke genvejen for "allerede mutet". */
void test_SvcMute_AnalogTransitionDuringDigitalHoldRunsFullSequence(void)
{
    s_postRestartHold = true;
    s_postHoldMs      = SVCMUTE_T_HOLD_LONG_MS;
    SvcMute_RequestTransitionMute(PostAction, NULL, false);
    RunMs(5u);
    ClearLog();

    SvcMute_RequestTransitionMute(PostAction, NULL, true);
    RunMs(50u);

    TEST_ASSERT_EQUAL_STRING("ZOP", s_log);
    TEST_ASSERT_TRUE(SvcMute_IsRelayMuted());
}

void test_SvcMute_TransitionWhenAlreadyUserMutedRunsPostActionDirect(void)
{
    UserMuted();

    SvcMute_RequestTransitionMute(PostAction, NULL, true);
    RunMs(5u);

    TEST_ASSERT_EQUAL_STRING("P", s_log);   /* intet nyt niveau 0 */
    TEST_ASSERT_TRUE(SvcMute_IsUserMuted());
}

/* D333 #170: destinationen auto-muter (niveau 0, ikke AV). Relæerne holdes åbne. */
void test_SvcMute_HoldExpirySkipsUnmuteWhenDestinationAutoMutes(void)
{
    s_postRestartHold = true;
    s_postHoldMs      = SVCMUTE_T_HOLD_SHORT_MS;
    s_willAutoMute    = true;

    SvcMute_RequestTransitionMute(PostAction, NULL, true);
    RunMs(50u + SVCMUTE_T_HOLD_SHORT_MS + SVCMUTE_T_UNMUTE_SETTLE_MS);

    TEST_ASSERT_EQUAL_STRING("ZOP", s_log); /* intet C: intet relæ-klik */
    TEST_ASSERT_TRUE(SvcMute_IsAutoMutedAtZero());
    TEST_ASSERT_TRUE(SvcMute_IsRelayMuted());
}

void test_SvcMute_TransitionUnmuteBlockedWhileUserMuted(void)
{
    UserMuted();

    SvcMute_RequestTransitionUnmute();
    RunMs(50u);

    TEST_ASSERT_EQUAL_STRING("", s_log);
    TEST_ASSERT_TRUE(SvcMute_IsUserMuted());
}

/* §9.13: user-mute holder på tværs af et digitalt skift. Kanalen forbliver mutet efter holdet. */
void test_SvcMute_UserMuteHoldsAcrossDigitalSwitch(void)
{
    s_gate = SVCMUTE_DAC_GATE_OPEN;
    TickNow();
    UserMuted();
    s_postRestartHold = true;
    s_postHoldMs      = SVCMUTE_T_HOLD_SHORT_MS;

    SvcMute_RequestTransitionMute(PostAction, NULL, false);
    RunMs(SVCMUTE_T_HOLD_SHORT_MS + 100u);

    TEST_ASSERT_EQUAL_STRING("P", s_log);   /* ingen C og ingen U */
    TEST_ASSERT_TRUE(SvcMute_IsUserMuted());
    TEST_ASSERT_TRUE(SvcMute_IsDacMuted());
}

void test_SvcMute_AutoUnmuteBlockedDuringHold(void)
{
    s_postRestartHold = true;
    s_postHoldMs      = SVCMUTE_T_HOLD_LONG_MS;
    SvcMute_RequestAutoMuteAtZero();
    RunMs(50u);
    SvcMute_RequestTransitionMute(PostAction, NULL, true);
    RunMs(5u);
    ClearLog();

    SvcMute_RequestAutoUnmute();
    RunMs(100u);

    TEST_ASSERT_EQUAL_STRING("", s_log);
    TEST_ASSERT_TRUE(SvcMute_IsTransitionHoldActive());
}

/* Generationstælleren: et nyt hold midt i et gammelt forlænger perioden. */
void test_SvcMute_HoldRestartExtendsPeriodAndBumpsGeneration(void)
{
    s_postRestartHold = true;
    s_postHoldMs      = SVCMUTE_T_HOLD_SHORT_MS;
    SvcMute_RequestTransitionMute(PostAction, NULL, true);
    RunMs(50u);
    const uint32_t gen1 = SvcMute_GetHoldGeneration();

    RunMs(100u);                            /* 100 ms inde i det første hold */
    SvcMute_RequestTransitionMute(PostAction, NULL, true);
    RunMs(5u);
    TEST_ASSERT_TRUE(SvcMute_GetHoldGeneration() > gen1);

    RunMs(150u);                            /* det første hold ville være udløbet nu */
    TEST_ASSERT_TRUE(SvcMute_IsTransitionHoldActive());
    TEST_ASSERT_NULL(strchr(s_log, 'C'));

    RunMs(100u);
    TEST_ASSERT_FALSE(SvcMute_IsTransitionHoldActive());
}

void test_SvcMute_LatestTransitionRequestWins(void)
{
    int first = 1;
    int second = 2;
    SvcMute_RequestTransitionMute(PostAction, &first, true);
    SvcMute_RequestTransitionMute(PostAction, &second, true);
    RunMs(50u);

    TEST_ASSERT_EQUAL_STRING("ZOP", s_log); /* én sekvens, én post-action */
    TEST_ASSERT_EQUAL_PTR(&second, s_postCtxSeen);
}

/* ---------------------------------------------------------------- DAC-gaten (FR-404) */

void test_SvcMute_GateClosedWhilePlayingMutesDacAndReopenUnmutes(void)
{
    s_gate = SVCMUTE_DAC_GATE_OPEN;
    RunMs(3u);
    TEST_ASSERT_EQUAL_STRING("U", s_log);

    s_gate = SVCMUTE_DAC_GATE_CLOSED;       /* USB: lock tabt eller kabel ud */
    RunMs(3u);
    TEST_ASSERT_EQUAL_STRING("UM", s_log);  /* kun ved ændring */

    s_gate = SVCMUTE_DAC_GATE_OPEN;
    RunMs(3u);
    TEST_ASSERT_EQUAL_STRING("UMU", s_log);
}

void test_SvcMute_GateClosedAtHoldExpiryKeepsDacMutedUntilLock(void)
{
    s_gate            = SVCMUTE_DAC_GATE_CLOSED;
    s_postRestartHold = true;
    s_postHoldMs      = SVCMUTE_T_HOLD_SHORT_MS;
    SvcMute_RequestTransitionMute(PostAction, NULL, true);
    RunMs(50u + SVCMUTE_T_HOLD_SHORT_MS + 30u);

    TEST_ASSERT_EQUAL_STRING("ZOMPCR", s_log);   /* relæet lukkes, kanalen forbliver mutet */
    TEST_ASSERT_TRUE(SvcMute_IsDacMuted());

    s_gate = SVCMUTE_DAC_GATE_OPEN;              /* lock fundet */
    RunMs(2u);
    TEST_ASSERT_EQUAL_STRING("ZOMPCRU", s_log);
}

void test_SvcMute_GateNotEvaluatedWhileMuted(void)
{
    s_gate = SVCMUTE_DAC_GATE_CLOSED;
    UserMuted();

    s_gate = SVCMUTE_DAC_GATE_OPEN;
    RunMs(20u);

    TEST_ASSERT_EQUAL_STRING("", s_log);
}

void test_SvcMute_AnalogInputNeverTouchesDac(void)
{
    s_gate = SVCMUTE_DAC_NONE;
    UserMuted();
    SvcMute_RequestUserUnmute();
    RunMs(50u);

    TEST_ASSERT_EQUAL_STRING("CR", s_log);
}

/* ---------------------------------------------------------------- failsafe (NFR-005) */

void test_SvcMute_VolumeFaultWhilePlayingMutesWithoutVolumeZero(void)
{
    s_gate = SVCMUTE_DAC_GATE_OPEN;
    TickNow();
    ClearLog();

    s_volFaulted = true;
    RunMs(50u);

    TEST_ASSERT_EQUAL_STRING("OM", s_log);
    TEST_ASSERT_TRUE(SvcMute_IsFailsafeMuted());
    TEST_ASSERT_TRUE(SvcMute_IsRelayMuted());
    TEST_ASSERT_FALSE(SvcMute_IsUserMuted());
}

void test_SvcMute_RestoreFaultEndsMuted(void)
{
    UserMuted();
    s_volBusyTicks = 3u;

    SvcMute_RequestUserUnmute();
    RunMs(SVCMUTE_T_UNMUTE_SETTLE_MS + 3u);
    TEST_ASSERT_EQUAL_STRING("CR", s_log);  /* gendannelsen kører (busy) */
    s_volFaulted = true;                    /* gendannelsen fejler */
    RunMs(50u);

    TEST_ASSERT_EQUAL_STRING("CRO", s_log);
    TEST_ASSERT_TRUE(SvcMute_IsFailsafeMuted());
    TEST_ASSERT_TRUE(SvcMute_IsRelayMuted());
}

void test_SvcMute_UnmuteBlockedWhileVolumeFaulted(void)
{
    UserMuted();
    s_volFaulted = true;

    SvcMute_RequestUserUnmute();
    RunMs(50u);

    TEST_ASSERT_EQUAL_STRING("", s_log);
    TEST_ASSERT_TRUE(SvcMute_IsFailsafeMuted());
    TEST_ASSERT_FALSE(SvcMute_IsUserMuted());   /* brugerens hensigt huskes */
}

void test_SvcMute_FailsafeReleasedWhenVolumeIsOkAgain(void)
{
    s_volFaulted = true;
    RunMs(50u);
    TEST_ASSERT_TRUE(SvcMute_IsFailsafeMuted());
    ClearLog();

    RunMs(100u);
    TEST_ASSERT_EQUAL_STRING("", s_log);    /* fejlen står: ingen unmute */

    s_volFaulted = false;                   /* en senere volumensekvens lykkedes */
    RunMs(50u);
    TEST_ASSERT_EQUAL_STRING("CR", s_log);
    TEST_ASSERT_FALSE(SvcMute_IsFailsafeMuted());
    TEST_ASSERT_FALSE(SvcMute_IsRelayMuted());
}

/* ---------------------------------------------------------------- dirty */

void test_SvcMute_DirtyFlagSetOnMuteAndClearable(void)
{
    TEST_ASSERT_FALSE(SvcMute_GetDirtyFlag());
    SvcMute_RequestUserMute();
    RunMs(50u);
    TEST_ASSERT_TRUE(SvcMute_GetDirtyFlag());

    SvcMute_ClearDirtyFlag();
    TEST_ASSERT_FALSE(SvcMute_GetDirtyFlag());
}

/* ---------------------------------------------------------------- mute-lås (§9.32) */

void test_SvcMute_LockMutedLocksOutputImmediately(void)
{
    SvcMute_LockMuted();

    TEST_ASSERT_EQUAL_STRING("LO", s_log);       /* output-mute og åbne relæer, som D333 */
    TEST_ASSERT_TRUE(SvcMute_IsLockedMuted());
    TEST_ASSERT_TRUE(SvcMute_IsRelayMuted());
    TEST_ASSERT_TRUE(SvcMute_GetDirtyFlag());
}

void test_SvcMute_LockMutedHoldExpiryDoesNotUnmute(void)
{
    s_postRestartHold = true;
    s_postHoldMs      = SVCMUTE_T_HOLD_SHORT_MS;
    SvcMute_LockMuted();
    ClearLog();

    SvcMute_RequestTransitionMute(PostAction, NULL, true);
    RunMs(50u + SVCMUTE_T_HOLD_SHORT_MS + 50u);

    TEST_ASSERT_EQUAL_STRING("P", s_log);   /* låsen har åbnet relæerne; intet C eller R */
    TEST_ASSERT_TRUE(SvcMute_IsIdle());
}

void test_SvcMute_LockMutedUserAndAutoUnmuteDoNotUnmute(void)
{
    UserMuted();
    SvcMute_LockMuted();
    ClearLog();

    SvcMute_RequestUserUnmute();
    RunMs(50u);
    SvcMute_RequestAutoMuteAtZero();
    RunMs(50u);
    SvcMute_RequestAutoUnmute();
    RunMs(50u);

    TEST_ASSERT_NULL(strchr(s_log, 'C'));
    TEST_ASSERT_NULL(strchr(s_log, 'R'));
    TEST_ASSERT_NULL(strchr(s_log, 'U'));
    TEST_ASSERT_FALSE(SvcMute_IsUserMuted());   /* brugerens hensigt registreres stadig */
}

void test_SvcMute_LockMutedNoDacUnmuteWhilePlaying(void)
{
    s_gate = SVCMUTE_DAC_GATE_OPEN;
    TickNow();                                   /* spiller: kanalen er åben */
    ClearLog();
    SvcMute_LockMuted();
    RunMs(20u);

    TEST_ASSERT_EQUAL_STRING("LOM", s_log);      /* relæer og DAC-kanal mutes også */
}

void test_SvcMute_LockMutedSurvivesAbortClearedByInit(void)
{
    SvcMute_LockMuted();
    SvcMute_Abort();
    TEST_ASSERT_TRUE(SvcMute_IsLockedMuted());

    SvcMute_Init(&k_ops);
    TEST_ASSERT_FALSE(SvcMute_IsLockedMuted());
}

/* D333 bænk 2026-10-30: en afvist auto-unmute må ikke udsulte user-mute. */
void test_SvcMute_LockMutedRejectedAutoUnmuteDoesNotStarveUserMute(void)
{
    SvcMute_LockMuted();
    SvcMute_RequestAutoMuteAtZero();
    RunMs(50u);
    TEST_ASSERT_TRUE(SvcMute_IsAutoMutedAtZero());

    SvcMute_RequestUserMute();
    for (uint32_t i = 0u; i < 60u; i++)
    {
        /* App's politik gen-anmoder auto-unmute hvert tick, mens niveauet er > 0. */
        if (SvcMute_IsAutoMutedAtZero() && !SvcMute_IsUserMuted() && SvcMute_IsIdle())
        {
            SvcMute_RequestAutoUnmute();
        }
        RunMs(1u);
    }

    TEST_ASSERT_FALSE(SvcMute_IsAutoMutedAtZero());
    TEST_ASSERT_TRUE(SvcMute_IsUserMuted());
}

/* ---------------------------------------------------------------- fejlet unmute (NFR-005) */

/* Kan relæet ikke lukkes (fx fordi −6 dB ikke kunne skrives), forbliver der mutet uden at
   gendanne niveauet, og der prøves ikke igen af sig selv. En ny unmute-request prøver igen. */
void test_SvcMute_FailedRelayCloseStaysMutedUntilNewRequest(void)
{
    UserMuted();
    s_closeOk = false;

    SvcMute_RequestUserUnmute();
    RunMs(50u);
    TEST_ASSERT_EQUAL_STRING("C", s_log);        /* intet R: niveauet forbliver på 0 */
    TEST_ASSERT_TRUE(SvcMute_IsRelayMuted());
    TEST_ASSERT_TRUE(SvcMute_IsUnmuteFailed());

    RunMs(1000u);
    TEST_ASSERT_EQUAL_STRING("C", s_log);        /* intet automatisk gen-forsøg */

    s_closeOk = true;
    SvcMute_RequestUserUnmute();
    RunMs(50u);
    TEST_ASSERT_EQUAL_STRING("CCR", s_log);
    TEST_ASSERT_FALSE(SvcMute_IsRelayMuted());
    TEST_ASSERT_FALSE(SvcMute_IsUnmuteFailed());
}

void test_SvcMute_FailedRelayCloseAtHoldExpiryStaysMuted(void)
{
    s_postRestartHold = true;
    s_postHoldMs      = SVCMUTE_T_HOLD_SHORT_MS;
    s_closeOk         = false;

    SvcMute_RequestTransitionMute(PostAction, NULL, true);
    RunMs(50u + SVCMUTE_T_HOLD_SHORT_MS + 100u);

    TEST_ASSERT_EQUAL_STRING("ZOPC", s_log);
    TEST_ASSERT_TRUE(SvcMute_IsRelayMuted());
    TEST_ASSERT_TRUE(SvcMute_IsUnmuteFailed());
}

/* Digital → digital: relæet er lukket hele vejen. Fejler unmuten ved hold-udløbet, skal
   DAC-kanalen forblive mutet; gaten må ikke unmute den i næste IDLE-tick. */
void test_SvcMute_FailedUnmuteAfterDigitalSwitchKeepsDacMuted(void)
{
    s_gate = SVCMUTE_DAC_GATE_OPEN;
    TickNow();                                   /* spiller: kanalen er åben */
    ClearLog();
    s_postRestartHold = true;
    s_postHoldMs      = SVCMUTE_T_HOLD_SHORT_MS;
    s_closeOk         = false;

    SvcMute_RequestTransitionMute(PostAction, NULL, false);
    RunMs(SVCMUTE_T_HOLD_SHORT_MS + 100u);

    TEST_ASSERT_EQUAL_STRING("PC", s_log);       /* ingen U efter den fejlede unmute */
    TEST_ASSERT_TRUE(SvcMute_IsUnmuteFailed());
    TEST_ASSERT_TRUE(SvcMute_IsDacMuted());

    RunMs(1000u);
    TEST_ASSERT_EQUAL_STRING("PC", s_log);
}

/* Kommer låsen, mens unmuten venter (UNMUTE_SETTLE), må niveauet ikke gendannes. */
void test_SvcMute_LockDuringUnmuteSettleSkipsRestore(void)
{
    UserMuted();
    SvcMute_RequestUserUnmute();
    for (uint32_t i = 0u; (i < 10u) && (strchr(s_log, 'C') == NULL); i++)
    {
        RunMs(1u);
    }
    TEST_ASSERT_EQUAL_STRING("C", s_log);

    SvcMute_LockMuted();                         /* midt i UNMUTE_SETTLE */
    RunMs(50u);

    TEST_ASSERT_NULL(strchr(s_log, 'R'));
    TEST_ASSERT_TRUE(SvcMute_IsRelayMuted());
    TEST_ASSERT_TRUE(SvcMute_IsIdle());
}

/* En fejlet DAC-skrivning spejles ikke, og gaten prøver igen tidligst efter 500 ms. */
void test_SvcMute_FailedDacWriteIsRetriedAfterRetryTime(void)
{
    s_gate = SVCMUTE_DAC_GATE_OPEN;
    TickNow();
    ClearLog();
    s_dacOk = false;
    s_gate  = SVCMUTE_DAC_GATE_CLOSED;            /* lock tabt */

    RunMs(3u);
    TEST_ASSERT_EQUAL_STRING("M", s_log);
    TEST_ASSERT_FALSE(SvcMute_IsDacMuted());      /* ikke spejlet */

    RunMs(SVCMUTE_T_DAC_RETRY_MS - 10u);
    TEST_ASSERT_EQUAL_STRING("M", s_log);         /* ingen I²C hvert tick */

    s_dacOk = true;
    RunMs(20u);
    TEST_ASSERT_EQUAL_STRING("MM", s_log);
    TEST_ASSERT_TRUE(SvcMute_IsDacMuted());

    RunMs(1000u);
    TEST_ASSERT_EQUAL_STRING("MM", s_log);
}

/* ---------------------------------------------------------------- Abort */

void test_SvcMute_AbortMidSequenceStaysIdleAcrossManyTicks(void)
{
    SvcMute_RequestTransitionMute(PostAction, NULL, true);
    RunMs(3u);                              /* midt i sekvensen */
    SvcMute_Abort();
    ClearLog();

    RunMs(3000u);

    TEST_ASSERT_EQUAL_STRING("", s_log);    /* ingen post-action og ingen unmute genoptages */
    TEST_ASSERT_TRUE(SvcMute_IsIdle());
    TEST_ASSERT_FALSE(SvcMute_IsTransitionHoldActive());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_SvcMute_InitStartsIdleUnmuted);
    /* rækkefølge */
    RUN_TEST(test_SvcMute_UserMuteZeroesVolumeBeforeRelaysOnAnalog);
    RUN_TEST(test_SvcMute_UserMuteOnDigitalAlsoMutesDacAfterRelays);
    RUN_TEST(test_SvcMute_RelaysWaitForVolumeSequenceAndExactVol0Settle);
    RUN_TEST(test_SvcMute_MuteSettleIs20MsBeforeFinalize);
    RUN_TEST(test_SvcMute_UserUnmuteClosesRelayAndDacBeforeRestore);
    /* auto-mute */
    RUN_TEST(test_SvcMute_AutoMuteAtZeroSetsAutoNotUser);
    RUN_TEST(test_SvcMute_AutoUnmuteClearsAutoAndRestores);
    /* transition */
    RUN_TEST(test_SvcMute_AnalogTransitionRunsPostActionMutedThenHoldUnmutes);
    RUN_TEST(test_SvcMute_HoldIsExactBeforeUnmute);
    RUN_TEST(test_SvcMute_DigitalTransitionSkipsMuteButKeepsHold);
    RUN_TEST(test_SvcMute_AnalogTransitionDuringDigitalHoldRunsFullSequence);
    RUN_TEST(test_SvcMute_TransitionWhenAlreadyUserMutedRunsPostActionDirect);
    RUN_TEST(test_SvcMute_HoldExpirySkipsUnmuteWhenDestinationAutoMutes);
    RUN_TEST(test_SvcMute_TransitionUnmuteBlockedWhileUserMuted);
    RUN_TEST(test_SvcMute_UserMuteHoldsAcrossDigitalSwitch);
    RUN_TEST(test_SvcMute_AutoUnmuteBlockedDuringHold);
    RUN_TEST(test_SvcMute_HoldRestartExtendsPeriodAndBumpsGeneration);
    RUN_TEST(test_SvcMute_LatestTransitionRequestWins);
    /* DAC-gaten */
    RUN_TEST(test_SvcMute_GateClosedWhilePlayingMutesDacAndReopenUnmutes);
    RUN_TEST(test_SvcMute_GateClosedAtHoldExpiryKeepsDacMutedUntilLock);
    RUN_TEST(test_SvcMute_GateNotEvaluatedWhileMuted);
    RUN_TEST(test_SvcMute_AnalogInputNeverTouchesDac);
    /* failsafe */
    RUN_TEST(test_SvcMute_VolumeFaultWhilePlayingMutesWithoutVolumeZero);
    RUN_TEST(test_SvcMute_RestoreFaultEndsMuted);
    RUN_TEST(test_SvcMute_UnmuteBlockedWhileVolumeFaulted);
    RUN_TEST(test_SvcMute_FailsafeReleasedWhenVolumeIsOkAgain);
    /* dirty */
    RUN_TEST(test_SvcMute_DirtyFlagSetOnMuteAndClearable);
    /* mute-lås */
    RUN_TEST(test_SvcMute_LockMutedLocksOutputImmediately);
    RUN_TEST(test_SvcMute_LockMutedHoldExpiryDoesNotUnmute);
    RUN_TEST(test_SvcMute_LockMutedUserAndAutoUnmuteDoNotUnmute);
    RUN_TEST(test_SvcMute_LockMutedNoDacUnmuteWhilePlaying);
    RUN_TEST(test_SvcMute_LockMutedSurvivesAbortClearedByInit);
    RUN_TEST(test_SvcMute_LockMutedRejectedAutoUnmuteDoesNotStarveUserMute);
    /* fejlet unmute og DAC-skrivning */
    RUN_TEST(test_SvcMute_FailedRelayCloseStaysMutedUntilNewRequest);
    RUN_TEST(test_SvcMute_FailedRelayCloseAtHoldExpiryStaysMuted);
    RUN_TEST(test_SvcMute_FailedUnmuteAfterDigitalSwitchKeepsDacMuted);
    RUN_TEST(test_SvcMute_LockDuringUnmuteSettleSkipsRestore);
    RUN_TEST(test_SvcMute_FailedDacWriteIsRetriedAfterRetryTime);
    /* Abort */
    RUN_TEST(test_SvcMute_AbortMidSequenceStaysIdleAcrossManyTicks);
    return UNITY_END();
}
