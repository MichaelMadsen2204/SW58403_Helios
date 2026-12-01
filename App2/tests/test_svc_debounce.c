/*
 * test_svc_debounce.c — generisk tick-debouncer (#8; genbruges af TST-57, bootloader-pinnen)
 *
 * Mønstret er D333 U12 svc_debounce (#371, SW_U12_REBUILD @ fe1787d) med Helios' tider fra
 * PRD §5 (TIM-22, TIM-55, TIM-56) og én tilpasning: separat tid for stigende og faldende flanke,
 * fordi 12V-linket debounces 20 ms den ene vej og 30 ms den anden (TIM-55/56).
 *
 * Dækker:
 *   - startniveau samplet uden hændelse (begge niveauer)
 *   - stabil i N ms ⇒ hændelse ved N, ikke ved N-1 — for begge flanker
 *   - puls < N ⇒ ingen hændelse; prel nulstiller målingen fra seneste skift
 *   - flanke-filter; det stabile niveau følger altid indgangen
 *   - sparsomme samples, NowMs-wrap, uafhængige instanser og TIM-konstanterne
 * Ingen mocks: tid og niveau gives som parametre.
 */
#include "unity.h"
#include "svc/svc_debounce.h"

#define N_MS         SVCDEBOUNCE_T_BUTTON_MS   /* generisk N i de fleste tests */
#define T_WRAP_START (0xFFFFFFFFu - 4u)        /* første afvigende sample 5 ms før wrap */
#define T_HOLD_MS    1000u                     /* "lang tid" for holdt niveau */

static SvcDebounce_t s_d;

void setUp(void) {}
void tearDown(void) {}

/* Sample `level` hvert ms fra fromMs til og med toMs og påstå NONE hele vejen. `!=` så wrap virker. */
static void SampleNone(SvcDebounce_t *d, bool level, uint32_t fromMs, uint32_t toMs)
{
    for (uint32_t t = fromMs; t != toMs + 1u; t++)
    {
        TEST_ASSERT_EQUAL_MESSAGE(SVCDEBOUNCE_NONE, SvcDebounce_Update(d, level, t),
                                  "uventet hændelse under stabil fase");
    }
}

/* Niveau `level` fra fromMs: NONE i n-1 ms, derefter den forventede flanke ved fromMs + n. */
static void SampleUntilEvent(SvcDebounce_t *d, bool level, uint32_t fromMs, uint32_t n,
                             SvcDebounce_Event_t expected)
{
    SampleNone(d, level, fromMs, fromMs + n - 1u);
    TEST_ASSERT_EQUAL(expected, SvcDebounce_Update(d, level, fromMs + n));
    TEST_ASSERT_EQUAL(level, SvcDebounce_GetLevel(d));
}

/* ===================== starttilstand ===================== */

void test_SvcDebounce_InitActive_NoEventEvenWhenHeld(void)
{
    SvcDebounce_Init(&s_d, N_MS, N_MS, SVCDEBOUNCE_EDGE_BOTH, true, 0u);
    TEST_ASSERT_TRUE(SvcDebounce_GetLevel(&s_d));
    SampleNone(&s_d, true, 1u, T_HOLD_MS);
    TEST_ASSERT_TRUE(SvcDebounce_GetLevel(&s_d));
}

void test_SvcDebounce_InitInactive_NoEventAndLevelFalse(void)
{
    SvcDebounce_Init(&s_d, N_MS, N_MS, SVCDEBOUNCE_EDGE_BOTH, false, 0u);
    TEST_ASSERT_FALSE(SvcDebounce_GetLevel(&s_d));
    SampleNone(&s_d, false, 1u, T_HOLD_MS);
    TEST_ASSERT_FALSE(SvcDebounce_GetLevel(&s_d));
}

/* ===================== stabil i N, begge flanker ===================== */

void test_SvcDebounce_Rising_EventAtNNotAtNMinus1(void)
{
    SvcDebounce_Init(&s_d, N_MS, N_MS, SVCDEBOUNCE_EDGE_BOTH, false, 0u);
    SampleNone(&s_d, true, 10u, 10u + N_MS - 1u);        /* første høje sample ved 10 */
    TEST_ASSERT_FALSE(SvcDebounce_GetLevel(&s_d));
    TEST_ASSERT_EQUAL(SVCDEBOUNCE_RISING, SvcDebounce_Update(&s_d, true, 10u + N_MS));
    TEST_ASSERT_TRUE(SvcDebounce_GetLevel(&s_d));
}

void test_SvcDebounce_Falling_EventAtNNotAtNMinus1(void)
{
    SvcDebounce_Init(&s_d, N_MS, N_MS, SVCDEBOUNCE_EDGE_BOTH, true, 0u);
    SampleNone(&s_d, false, 10u, 10u + N_MS - 1u);
    TEST_ASSERT_TRUE(SvcDebounce_GetLevel(&s_d));
    TEST_ASSERT_EQUAL(SVCDEBOUNCE_FALLING, SvcDebounce_Update(&s_d, false, 10u + N_MS));
    TEST_ASSERT_FALSE(SvcDebounce_GetLevel(&s_d));
}

void test_SvcDebounce_HeldAfterEvent_NoRepeat(void)
{
    SvcDebounce_Init(&s_d, N_MS, N_MS, SVCDEBOUNCE_EDGE_RISING, false, 0u);
    SampleUntilEvent(&s_d, true, 1u, N_MS, SVCDEBOUNCE_RISING);
    SampleNone(&s_d, true, 1u + N_MS + 1u, 1u + N_MS + T_HOLD_MS);
    TEST_ASSERT_TRUE(SvcDebounce_GetLevel(&s_d));
}

void test_SvcDebounce_PulseShorterThanN_NoEventAndLevelUnchanged(void)
{
    SvcDebounce_Init(&s_d, N_MS, N_MS, SVCDEBOUNCE_EDGE_BOTH, false, 0u);
    SampleNone(&s_d, true, 1u, N_MS - 1u);               /* høj i N-1 samples (1..N-1) */
    SampleNone(&s_d, false, N_MS, N_MS + T_HOLD_MS);     /* lav igen præcis ved N */
    TEST_ASSERT_FALSE(SvcDebounce_GetLevel(&s_d));
}

void test_SvcDebounce_FallingPulseShorterThanN_NoEvent(void)
{
    SvcDebounce_Init(&s_d, N_MS, N_MS, SVCDEBOUNCE_EDGE_BOTH, true, 0u);
    SampleNone(&s_d, false, 1u, N_MS - 1u);
    SampleNone(&s_d, true, N_MS, N_MS + T_HOLD_MS);
    TEST_ASSERT_TRUE(SvcDebounce_GetLevel(&s_d));
}

void test_SvcDebounce_Bounce_RestartsMeasurementFromLastChange(void)
{
    SvcDebounce_Init(&s_d, N_MS, N_MS, SVCDEBOUNCE_EDGE_RISING, false, 0u);
    SampleNone(&s_d, true, 1u, 5u);                      /* prel: høj 1..5 */
    SampleNone(&s_d, false, 6u, 6u);                     /* ét lavt sample nulstiller */
    SampleUntilEvent(&s_d, true, 7u, N_MS, SVCDEBOUNCE_RISING);   /* ikke ved 1+N, men 7+N */
}

/* ===================== asymmetriske tider (Helios: 12V-link, TIM-55/56) ===================== */

void test_SvcDebounce_Link12V_RiseUsesRiseTimeFallUsesFallTime(void)
{
    SvcDebounce_Init(&s_d, SVCDEBOUNCE_T_LINK12V_RISE_MS, SVCDEBOUNCE_T_LINK12V_FALL_MS,
                     SVCDEBOUNCE_EDGE_BOTH, false, 0u);
    SampleUntilEvent(&s_d, true, 1u, SVCDEBOUNCE_T_LINK12V_RISE_MS, SVCDEBOUNCE_RISING);

    uint32_t t = 1u + SVCDEBOUNCE_T_LINK12V_RISE_MS + 1u;
    /* Faldet er stadig ikke stabilt efter stigetiden — først efter faldtiden. */
    SampleUntilEvent(&s_d, false, t, SVCDEBOUNCE_T_LINK12V_FALL_MS, SVCDEBOUNCE_FALLING);
}

/* ===================== flanke-filter ===================== */

void test_SvcDebounce_EdgeRising_ReleaseNotReportedButLevelFollows(void)
{
    SvcDebounce_Init(&s_d, N_MS, N_MS, SVCDEBOUNCE_EDGE_RISING, false, 0u);
    SampleUntilEvent(&s_d, true, 1u, N_MS, SVCDEBOUNCE_RISING);

    uint32_t t = 1u + N_MS + 1u;
    SampleNone(&s_d, false, t, t + N_MS + T_HOLD_MS);   /* slip: ingen hændelse ... */
    TEST_ASSERT_FALSE(SvcDebounce_GetLevel(&s_d));      /* ... men niveauet følger med */

    t += N_MS + T_HOLD_MS + 1u;
    SampleUntilEvent(&s_d, true, t, N_MS, SVCDEBOUNCE_RISING);   /* næste tryk genkendes */
}

void test_SvcDebounce_EdgeFalling_OnlyFallingReported(void)
{
    SvcDebounce_Init(&s_d, N_MS, N_MS, SVCDEBOUNCE_EDGE_FALLING, false, 0u);
    SampleNone(&s_d, true, 1u, 1u + N_MS + T_HOLD_MS);  /* stigende: ikke rapporteret */
    TEST_ASSERT_TRUE(SvcDebounce_GetLevel(&s_d));

    uint32_t t = 1u + N_MS + T_HOLD_MS + 1u;
    SampleUntilEvent(&s_d, false, t, N_MS, SVCDEBOUNCE_FALLING);
}

/* ===================== sparsomme samples (blokerende hovedløkke) ===================== */

void test_SvcDebounce_SparseSamples_EventAtFirstSampleAtOrAfterN(void)
{
    SvcDebounce_Init(&s_d, N_MS, N_MS, SVCDEBOUNCE_EDGE_RISING, false, 0u);
    TEST_ASSERT_EQUAL(SVCDEBOUNCE_NONE,   SvcDebounce_Update(&s_d, true, 0u));
    TEST_ASSERT_EQUAL(SVCDEBOUNCE_RISING, SvcDebounce_Update(&s_d, true, 2u * N_MS));
    TEST_ASSERT_TRUE(SvcDebounce_GetLevel(&s_d));
}

void test_SvcDebounce_SparseSamples_RevertBeforeN_RestartsFromNextHigh(void)
{
    SvcDebounce_Init(&s_d, N_MS, N_MS, SVCDEBOUNCE_EDGE_RISING, false, 0u);
    TEST_ASSERT_EQUAL(SVCDEBOUNCE_NONE,   SvcDebounce_Update(&s_d, true,  0u));
    TEST_ASSERT_EQUAL(SVCDEBOUNCE_NONE,   SvcDebounce_Update(&s_d, false, N_MS - 1u));
    TEST_ASSERT_EQUAL(SVCDEBOUNCE_NONE,   SvcDebounce_Update(&s_d, true,  N_MS + 1u));
    TEST_ASSERT_EQUAL(SVCDEBOUNCE_NONE,   SvcDebounce_Update(&s_d, true,  2u * N_MS));
    TEST_ASSERT_EQUAL(SVCDEBOUNCE_RISING, SvcDebounce_Update(&s_d, true,  2u * N_MS + 1u));
}

/* ===================== NowMs-wrap ===================== */

void test_SvcDebounce_Wrap_MeasurementAcrossNowMsWrap(void)
{
    SvcDebounce_Init(&s_d, N_MS, N_MS, SVCDEBOUNCE_EDGE_RISING, false, T_WRAP_START - 1u);
    SampleUntilEvent(&s_d, true, T_WRAP_START, N_MS, SVCDEBOUNCE_RISING);
}

/* ===================== uafhængige instanser ===================== */

void test_SvcDebounce_TwoInstances_Independent(void)
{
    SvcDebounce_t button;
    SvcDebounce_t link;

    SvcDebounce_Init(&button, SVCDEBOUNCE_T_BUTTON_MS, SVCDEBOUNCE_T_BUTTON_MS,
                     SVCDEBOUNCE_EDGE_RISING, false, 0u);
    SvcDebounce_Init(&link, SVCDEBOUNCE_T_LINK12V_RISE_MS, SVCDEBOUNCE_T_LINK12V_FALL_MS,
                     SVCDEBOUNCE_EDGE_BOTH, true, 0u);

    /* Knappen trykkes; linket står stille på sit startniveau. */
    SampleUntilEvent(&button, true, 1u, SVCDEBOUNCE_T_BUTTON_MS, SVCDEBOUNCE_RISING);
    TEST_ASSERT_EQUAL(SVCDEBOUNCE_NONE, SvcDebounce_Update(&link, true, 1u + SVCDEBOUNCE_T_BUTTON_MS));
    TEST_ASSERT_TRUE(SvcDebounce_GetLevel(&button));
    TEST_ASSERT_TRUE(SvcDebounce_GetLevel(&link));
}

/* ===================== PRD §5 ===================== */

void test_SvcDebounce_Constants_MatchPrdTimTable(void)
{
    TEST_ASSERT_EQUAL_UINT32(20u, SVCDEBOUNCE_T_BUTTON_MS);        /* TIM-55 */
    TEST_ASSERT_EQUAL_UINT32(20u, SVCDEBOUNCE_T_LINK12V_RISE_MS);  /* TIM-55 */
    TEST_ASSERT_EQUAL_UINT32(30u, SVCDEBOUNCE_T_LINK12V_FALL_MS);  /* TIM-56 */
    TEST_ASSERT_EQUAL_UINT32(20u, SVCDEBOUNCE_T_BTLPIN_MS);        /* TIM-22 */
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_SvcDebounce_InitActive_NoEventEvenWhenHeld);
    RUN_TEST(test_SvcDebounce_InitInactive_NoEventAndLevelFalse);
    RUN_TEST(test_SvcDebounce_Rising_EventAtNNotAtNMinus1);
    RUN_TEST(test_SvcDebounce_Falling_EventAtNNotAtNMinus1);
    RUN_TEST(test_SvcDebounce_HeldAfterEvent_NoRepeat);
    RUN_TEST(test_SvcDebounce_PulseShorterThanN_NoEventAndLevelUnchanged);
    RUN_TEST(test_SvcDebounce_FallingPulseShorterThanN_NoEvent);
    RUN_TEST(test_SvcDebounce_Bounce_RestartsMeasurementFromLastChange);
    RUN_TEST(test_SvcDebounce_Link12V_RiseUsesRiseTimeFallUsesFallTime);
    RUN_TEST(test_SvcDebounce_EdgeRising_ReleaseNotReportedButLevelFollows);
    RUN_TEST(test_SvcDebounce_EdgeFalling_OnlyFallingReported);
    RUN_TEST(test_SvcDebounce_SparseSamples_EventAtFirstSampleAtOrAfterN);
    RUN_TEST(test_SvcDebounce_SparseSamples_RevertBeforeN_RestartsFromNextHigh);
    RUN_TEST(test_SvcDebounce_Wrap_MeasurementAcrossNowMsWrap);
    RUN_TEST(test_SvcDebounce_TwoInstances_Independent);
    RUN_TEST(test_SvcDebounce_Constants_MatchPrdTimTable);
    return UNITY_END();
}
