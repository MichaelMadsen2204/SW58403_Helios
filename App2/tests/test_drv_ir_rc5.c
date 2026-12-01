/*
 * test_drv_ir_rc5.c — TST-08, dekoderen (#8, FR-700, §9.20, TIM-23)
 *
 * Den rene kerne i drv_ir_rc5: DrvIrRc5_DecodeHalfBits (Manchester → kommando, toggle, RC5X og
 * system 16) og DrvIrRc5_SampleTimeUs (sample-skemaet fra TIM-23). Kernen er D333's
 * (SW_U3_REBUILD @ fe1787d, test_drv_ir_rc5.c) med Helios' RC5X-koder og Helios 1.0's tider.
 *
 * Grænsetiderne (§9.20) testes ved at simulere modtagerens udgang for en hel frame med en given
 * halvbit-længde og ISR-latens og sample den med produktionens skema. Det beviser skemaets
 * tolerance, ikke modtagerens — den bevises på bænken (BNK-11, #25).
 */
#include "unity.h"
#include "drv/drv_ir_rc5.h"

/* Testlokale tider (µs). Grænserne er udledt af skemaet: sample k ligger ved
 * 1333 + (k-2)·889 µs fra den faldende flanke og skal ramme halvbit k = [(k-1)·H, k·H).
 * Den sidste sample (k = 27, 23558 µs) er den, der binder: H ∈ (872,5; 906,08]. */
#define T_NOMINAL_US      889u
#define T_HB_MIN_OK_US    873u   /* lige inden for */
#define T_HB_TOO_SHORT_US 872u   /* lige uden for: sidste sample falder efter framen */
#define T_HB_MAX_OK_US    906u   /* lige inden for */
#define T_HB_TOO_LONG_US  907u   /* lige uden for: sidste sample falder i halvbit 26 */
#define T_LAT_MAX_OK_US   444u   /* ISR-latens lige inden for (halv halvbit) */
#define T_LAT_TOO_LATE_US 445u   /* lige uden for: hver sample rammer næste halvbit */

void setUp(void) {}
void tearDown(void) {}

/* Byg et 14-bit RC5-ord: S1=1, S2, toggle, 5-bit system, 6-bit kommando. */
static uint16_t BuildCode(bool s2, bool toggle, uint8_t sys5, uint8_t cmd6)
{
    uint16_t c = 0u;
    c |= (uint16_t)(1u << 13);
    c |= (uint16_t)((s2 ? 1u : 0u) << 12);
    c |= (uint16_t)((toggle ? 1u : 0u) << 11);
    c |= (uint16_t)((uint16_t)(sys5 & 0x1Fu) << 6);
    c |= (uint16_t)(cmd6 & 0x3Fu);
    return c;
}

/* RC5/RC5X-ord for kommando 0..127 på system 16: S2 er den inverterede kommando-bit 6. */
static uint16_t BuildFrame(uint8_t cmd7, bool toggle)
{
    return BuildCode((cmd7 & 0x40u) == 0u, toggle, DRV_IR_RC5_SYSTEM_ADDR, (uint8_t)(cmd7 & 0x3Fu));
}

/* Udvid 14-bit ord til 28 halvbit (MSB først): bit 1 → (1,0), bit 0 → (0,1). Niveauerne er
 * modtagerens udgang (TSOP: hvile = 1, burst = 0). */
static void Expand(uint16_t code, uint8_t hb[DRV_IR_RC5_HALFBITS])
{
    for (uint8_t i = 0u; i < DRV_IR_RC5_BITS; ++i)
    {
        uint8_t bit = (uint8_t)((code >> (DRV_IR_RC5_BITS - 1u - i)) & 1u);
        hb[2u * i]        = (uint8_t)(bit ? 1u : 0u);
        hb[(2u * i) + 1u] = (uint8_t)(bit ? 0u : 1u);
    }
}

/* Modtagerens niveau t µs efter den faldende flanke midt i S1 (start af halvbit 1), når
 * fjernbetjeningens halvbit varer hbUs. Efter framen står linjen i hvile (1). */
static uint8_t LevelAt(const uint8_t hb[DRV_IR_RC5_HALFBITS], uint32_t hbUs, uint32_t tUs)
{
    uint32_t k = (tUs / hbUs) + 1u;
    return (k < DRV_IR_RC5_HALFBITS) ? hb[k] : 1u;
}

/* Sample en simuleret frame med produktionens skema plus ISR-latens, og afkod den.
 * hb[0] og hb[1] er givne af, at vi kaldes på den faldende flanke (S1 = 1), som på target. */
static bool SampleAndDecode(uint8_t cmd7, bool toggle, uint32_t hbUs, uint32_t latencyUs,
                            uint8_t* cmd, bool* tg)
{
    uint8_t wave[DRV_IR_RC5_HALFBITS];
    uint8_t sampled[DRV_IR_RC5_HALFBITS];
    Expand(BuildFrame(cmd7, toggle), wave);

    sampled[0] = DRV_IR_RC5_IDLE_LEVEL;            /* S1-kontrakten i drv_ir_rc5.h */
    sampled[1] = (uint8_t)!DRV_IR_RC5_IDLE_LEVEL;
    for (uint8_t k = DRV_IR_RC5_FIRST_SAMPLED_HALFBIT; k < DRV_IR_RC5_HALFBITS; ++k)
    {
        sampled[k] = LevelAt(wave, hbUs, DrvIrRc5_SampleTimeUs(k) + latencyUs);
    }
    return DrvIrRc5_DecodeHalfBits(sampled, DRV_IR_RC5_HALFBITS, cmd, tg);
}

/* Sandt, hvis den simulerede frame afkodes til præcis det sendte. */
static bool DecodesAsSent(uint8_t cmd7, bool toggle, uint32_t hbUs, uint32_t latencyUs)
{
    uint8_t cmd = 0xFFu;
    bool    tg  = !toggle;
    bool    ok  = SampleAndDecode(cmd7, toggle, hbUs, latencyUs, &cmd, &tg);
    return ok && (cmd == cmd7) && (tg == toggle);
}

/* ============================ DecodeHalfBits ============================ */

void test_DrvIrRc5_DecodeHalfBits_ValidCommandSystem16(void)
{
    uint8_t hb[DRV_IR_RC5_HALFBITS];
    Expand(BuildCode(true, true, DRV_IR_RC5_SYSTEM_ADDR, 13u), hb);

    uint8_t cmd = 0u;
    bool tg = false;
    TEST_ASSERT_TRUE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, &tg));
    TEST_ASSERT_EQUAL_UINT8(13u, cmd);
    TEST_ASSERT_TRUE(tg);
}

void test_DrvIrRc5_DecodeHalfBits_ToggleBitCleared(void)
{
    uint8_t hb[DRV_IR_RC5_HALFBITS];
    Expand(BuildFrame(16u, false), hb);

    uint8_t cmd = 0u;
    bool tg = true;
    TEST_ASSERT_TRUE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, &tg));
    TEST_ASSERT_EQUAL_UINT8(16u, cmd);
    TEST_ASSERT_FALSE(tg);
}

/* FR-700 / §9.20: RC5X-feltbitten (S2 = 0) giver 64–127, og de sendes videre (Helios). */
void test_DrvIrRc5_DecodeHalfBits_Rc5xPowerOn123Decoded(void)
{
    uint8_t hb[DRV_IR_RC5_HALFBITS];
    Expand(BuildFrame(123u, false), hb);

    uint8_t cmd = 0u;
    bool tg = true;
    TEST_ASSERT_TRUE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, &tg));
    TEST_ASSERT_EQUAL_UINT8(123u, cmd);
}

void test_DrvIrRc5_DecodeHalfBits_Rc5xPowerOff124Decoded(void)
{
    uint8_t hb[DRV_IR_RC5_HALFBITS];
    Expand(BuildFrame(124u, true), hb);

    uint8_t cmd = 0u;
    bool tg = false;
    TEST_ASSERT_TRUE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, &tg));
    TEST_ASSERT_EQUAL_UINT8(124u, cmd);
    TEST_ASSERT_TRUE(tg);
}

void test_DrvIrRc5_DecodeHalfBits_Rc5xRangeEdges64And127(void)
{
    uint8_t hb[DRV_IR_RC5_HALFBITS];
    uint8_t cmd = 0u;
    bool tg = false;

    Expand(BuildFrame(64u, false), hb);
    TEST_ASSERT_TRUE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, &tg));
    TEST_ASSERT_EQUAL_UINT8(64u, cmd);

    Expand(BuildFrame(127u, false), hb);
    TEST_ASSERT_TRUE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, &tg));
    TEST_ASSERT_EQUAL_UINT8(127u, cmd);

    Expand(BuildFrame(63u, false), hb);
    TEST_ASSERT_TRUE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, &tg));
    TEST_ASSERT_EQUAL_UINT8(63u, cmd);
}

/* FR-700: kun system 16. */
void test_DrvIrRc5_DecodeHalfBits_RejectsForeignSystem(void)
{
    uint8_t hb[DRV_IR_RC5_HALFBITS];
    Expand(BuildCode(true, false, 0x05u, 0x01u), hb);

    uint8_t cmd = 0u;
    bool tg = false;
    TEST_ASSERT_FALSE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, &tg));
}

/* FR-700 / §9.25: en ugyldig frame kasseres (uden ventetid — kernen har ingen). */
void test_DrvIrRc5_DecodeHalfBits_RejectsManchesterError(void)
{
    uint8_t hb[DRV_IR_RC5_HALFBITS];
    Expand(BuildFrame(1u, false), hb);
    hb[4] = 1u;   /* gør et halvbit-par ulovligt: (1,1) */
    hb[5] = 1u;

    uint8_t cmd = 0xAAu;
    bool tg = true;
    TEST_ASSERT_FALSE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, &tg));
    TEST_ASSERT_EQUAL_UINT8(0xAAu, cmd);   /* udparametrene røres ikke ved fejl */
    TEST_ASSERT_TRUE(tg);
}

void test_DrvIrRc5_DecodeHalfBits_RejectsLowLowPair(void)
{
    uint8_t hb[DRV_IR_RC5_HALFBITS];
    Expand(BuildFrame(1u, false), hb);
    hb[26] = 0u;
    hb[27] = 0u;

    uint8_t cmd = 0u;
    bool tg = false;
    TEST_ASSERT_FALSE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, &tg));
}

/* S1-kontrakten (drv_ir_rc5.h): halvbit 0–1 samples ikke, men indgår i Manchester-tjekket.
 * En ISR, der ikke lægger (IDLE, !IDLE) ind, taber frames: (1,1) og (0,0) afvises. */
void test_DrvIrRc5_DecodeHalfBits_S1PairMustBeValidManchester(void)
{
    uint8_t hb[DRV_IR_RC5_HALFBITS];
    uint8_t cmd = 0u;
    bool tg = false;

    Expand(BuildFrame(1u, false), hb);
    TEST_ASSERT_EQUAL_UINT8(DRV_IR_RC5_IDLE_LEVEL, hb[0]);   /* S1 = 1 = (IDLE, !IDLE) */
    TEST_ASSERT_EQUAL_UINT8(!DRV_IR_RC5_IDLE_LEVEL, hb[1]);

    hb[1] = DRV_IR_RC5_IDLE_LEVEL;   /* (1,1) */
    TEST_ASSERT_FALSE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, &tg));

    hb[0] = (uint8_t)!DRV_IR_RC5_IDLE_LEVEL;   /* (0,0) */
    hb[1] = (uint8_t)!DRV_IR_RC5_IDLE_LEVEL;
    TEST_ASSERT_FALSE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, &tg));
}

/* Kernen tjekker ikke S1's værdi (som D333 og legacy): S1 = 0 afkodes. Testen låser adfærden,
 * så en ændring er bevidst. */
void test_DrvIrRc5_DecodeHalfBits_S1ValueNotChecked(void)
{
    uint8_t hb[DRV_IR_RC5_HALFBITS];
    uint8_t cmd = 0u;
    bool tg = true;

    Expand(BuildFrame(13u, false), hb);
    hb[0] = 0u;   /* S1 = 0 = (0,1) */
    hb[1] = 1u;
    TEST_ASSERT_TRUE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, &tg));
    TEST_ASSERT_EQUAL_UINT8(13u, cmd);
    TEST_ASSERT_FALSE(tg);
}

void test_DrvIrRc5_DecodeHalfBits_RejectsShortBufferAndNull(void)
{
    uint8_t hb[DRV_IR_RC5_HALFBITS];
    Expand(BuildFrame(1u, false), hb);
    uint8_t cmd = 0u;
    bool tg = false;

    TEST_ASSERT_FALSE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS - 1u, &cmd, &tg));
    TEST_ASSERT_FALSE(DrvIrRc5_DecodeHalfBits(NULL, DRV_IR_RC5_HALFBITS, &cmd, &tg));
    TEST_ASSERT_FALSE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, NULL, &tg));
    TEST_ASSERT_FALSE(DrvIrRc5_DecodeHalfBits(hb, DRV_IR_RC5_HALFBITS, &cmd, NULL));
}

/* ============================ Sample-skemaet (TIM-23) ============================ */

void test_DrvIrRc5_SampleTimeUs_FollowsTim23(void)
{
    TEST_ASSERT_EQUAL_UINT32(1333u, DRV_IR_RC5_T_OFFSET_US);
    TEST_ASSERT_EQUAL_UINT32(889u, DRV_IR_RC5_T_HALFBIT_US);
    TEST_ASSERT_EQUAL_UINT32(1333u, DrvIrRc5_SampleTimeUs(2u));            /* midt i S2's 1. halvbit */
    TEST_ASSERT_EQUAL_UINT32(1333u + 889u, DrvIrRc5_SampleTimeUs(3u));
    TEST_ASSERT_EQUAL_UINT32(1333u + (25u * 889u), DrvIrRc5_SampleTimeUs(27u));   /* ca. 23,6 ms */
}

void test_DrvIrRc5_SampleTimeUs_NominalFrameAllCommandsDecode(void)
{
    for (uint16_t c = 0u; c < 128u; ++c)
    {
        TEST_ASSERT_TRUE_MESSAGE(DecodesAsSent((uint8_t)c, false, T_NOMINAL_US, 0u), "toggle 0");
        TEST_ASSERT_TRUE_MESSAGE(DecodesAsSent((uint8_t)c, true,  T_NOMINAL_US, 0u), "toggle 1");
    }
}

/* ============================ Grænsetider (§9.20) ============================ */

/* Kommando 123 ender på bit 1, så den sidste halvbit er lav, og en sample efter framen (hvile = 1)
 * giver et ulovligt par. Det gør den korte grænse synlig. */
void test_DrvIrRc5_Tolerance_ShortHalfBitJustInside_Decodes(void)
{
    TEST_ASSERT_TRUE(DecodesAsSent(123u, false, T_HB_MIN_OK_US, 0u));
    TEST_ASSERT_TRUE(DecodesAsSent(13u, true, T_HB_MIN_OK_US, 0u));
}

void test_DrvIrRc5_Tolerance_ShortHalfBitJustOutside_Rejected(void)
{
    TEST_ASSERT_FALSE(DecodesAsSent(123u, false, T_HB_TOO_SHORT_US, 0u));
}

void test_DrvIrRc5_Tolerance_LongHalfBitJustInside_Decodes(void)
{
    TEST_ASSERT_TRUE(DecodesAsSent(123u, false, T_HB_MAX_OK_US, 0u));
    TEST_ASSERT_TRUE(DecodesAsSent(16u, true, T_HB_MAX_OK_US, 0u));
}

/* Lang halvbit: den sidste sample lander i halvbit 26, som altid er modsat halvbit 27 i samme bit,
 * så parret bliver ulovligt uanset kommando. */
void test_DrvIrRc5_Tolerance_LongHalfBitJustOutside_RejectedForAllCommands(void)
{
    for (uint16_t c = 0u; c < 128u; ++c)
    {
        TEST_ASSERT_FALSE(DecodesAsSent((uint8_t)c, false, T_HB_TOO_LONG_US, 0u));
    }
}

void test_DrvIrRc5_Tolerance_IsrLatencyJustInside_Decodes(void)
{
    TEST_ASSERT_TRUE(DecodesAsSent(123u, true, T_NOMINAL_US, T_LAT_MAX_OK_US));
    TEST_ASSERT_TRUE(DecodesAsSent(124u, false, T_NOMINAL_US, T_LAT_MAX_OK_US));
}

void test_DrvIrRc5_Tolerance_IsrLatencyJustOutside_NotDecodedAsSent(void)
{
    TEST_ASSERT_FALSE(DecodesAsSent(123u, true, T_NOMINAL_US, T_LAT_TOO_LATE_US));
    TEST_ASSERT_FALSE(DecodesAsSent(124u, false, T_NOMINAL_US, T_LAT_TOO_LATE_US));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_DrvIrRc5_DecodeHalfBits_ValidCommandSystem16);
    RUN_TEST(test_DrvIrRc5_DecodeHalfBits_ToggleBitCleared);
    RUN_TEST(test_DrvIrRc5_DecodeHalfBits_Rc5xPowerOn123Decoded);
    RUN_TEST(test_DrvIrRc5_DecodeHalfBits_Rc5xPowerOff124Decoded);
    RUN_TEST(test_DrvIrRc5_DecodeHalfBits_Rc5xRangeEdges64And127);
    RUN_TEST(test_DrvIrRc5_DecodeHalfBits_RejectsForeignSystem);
    RUN_TEST(test_DrvIrRc5_DecodeHalfBits_RejectsManchesterError);
    RUN_TEST(test_DrvIrRc5_DecodeHalfBits_RejectsLowLowPair);
    RUN_TEST(test_DrvIrRc5_DecodeHalfBits_S1PairMustBeValidManchester);
    RUN_TEST(test_DrvIrRc5_DecodeHalfBits_S1ValueNotChecked);
    RUN_TEST(test_DrvIrRc5_DecodeHalfBits_RejectsShortBufferAndNull);
    RUN_TEST(test_DrvIrRc5_SampleTimeUs_FollowsTim23);
    RUN_TEST(test_DrvIrRc5_SampleTimeUs_NominalFrameAllCommandsDecode);
    RUN_TEST(test_DrvIrRc5_Tolerance_ShortHalfBitJustInside_Decodes);
    RUN_TEST(test_DrvIrRc5_Tolerance_ShortHalfBitJustOutside_Rejected);
    RUN_TEST(test_DrvIrRc5_Tolerance_LongHalfBitJustInside_Decodes);
    RUN_TEST(test_DrvIrRc5_Tolerance_LongHalfBitJustOutside_RejectedForAllCommands);
    RUN_TEST(test_DrvIrRc5_Tolerance_IsrLatencyJustInside_Decodes);
    RUN_TEST(test_DrvIrRc5_Tolerance_IsrLatencyJustOutside_NotDecodedAsSent);
    return UNITY_END();
}
