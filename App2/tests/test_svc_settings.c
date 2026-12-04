/*
 * test_svc_settings.c — EEPROM-persistens (TST-06, #10): pack og unpack af Helios 1.0's layout,
 * defaults ved tom EEPROM, validering, update-semantik, persist-guards, fabriksreset med rollback
 * og fejl ved mock-NACK. PRD §4.11, FR-1000–1012, §9.37, §9.41–9.43.
 */
#include "unity.h"
#include "mock_drv_eeprom.h"
#include "svc/svc_settings.h"
#include "cfg/cfg_settings.h"
#include "cfg/cfg_name_keyboard.h"

#include <string.h>

/* Page0, som 1.0's write_default_block0 skriver den (eeProm_Functions.c:394-415), med pickup MM. */
static const uint8_t k_DefaultPage0[16] = { 1u, 0u, 84u, 6u, 0x85u, 1u, 0u, 4u,
                                            3u, 0u, 1u, 1u, 0u, 0u, 0u, 0u };

/* En EEPROM, som 1.0 har skrevet efter brugerens ændringer. 0x0D og 0x0E er 0 fra 1.0's defaults. */
static const uint8_t k_V10Page0[16] = { 3u, 10u, 70u, 5u, 0x82u, 0u, 0x02u, 6u,
                                        3u, 1u, 0u, 0u, 1u, 0u, 0u, 0u };
static const uint8_t k_V10LvlMatch[16] = { 1u, 2u, 3u, 4u, 5u, 8u, 0u, 0u,
                                           0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u };

static void SeedV10Names(void)
{
    char names[11][8];
    memset(names, 0, sizeof(names));
    for (uint8_t i = 0u; i < 11u; ++i)
    {
        names[i][0] = 'N';
        names[i][1] = (char)('A' + i);
    }
    MockDrvEeprom_Seed(0x20u, names, sizeof(names));
}

static void SeedV10(void)
{
    MockDrvEeprom_Seed(0x00u, k_V10Page0, sizeof(k_V10Page0));
    MockDrvEeprom_Seed(0x10u, k_V10LvlMatch, sizeof(k_V10LvlMatch));
    SeedV10Names();
}

static uint8_t PeekByte(uint16_t addr)
{
    uint8_t b = 0u;
    MockDrvEeprom_Peek(addr, &b, 1u);
    return b;
}

static void InitAndLoadV10(void)
{
    SeedV10();
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
}

void setUp(void)
{
    MockDrvEeprom_Reset();
    CfgSettings_Init();
}

void tearDown(void) {}

/* ===== Init og load ===== */

void test_SvcSettings_InitPropagatesEepromError(void)
{
    MockDrvEeprom_SetReturnValue(DRVEEPROM_ERR_NACK);
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_Init());
}

void test_SvcSettings_LoadBlankEepromWritesDefaultsLike10(void)
{
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());

    uint8_t page0[16];
    MockDrvEeprom_Peek(0x00u, page0, sizeof(page0));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(k_DefaultPage0, page0, 16);

    uint8_t lvl[16];
    const uint8_t zeros[16] = { 0u };
    MockDrvEeprom_Peek(0x10u, lvl, sizeof(lvl));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(zeros, lvl, 16);

    char name[8];
    const char input1[8] = { 'I', 'N', 'P', 'U', 'T', '1', 0, 0 };
    const char toslink[8] = { 'T', 'O', 'S', 'L', 'I', 'N', 'K', 0 };
    MockDrvEeprom_Peek(0x20u, name, sizeof(name));
    TEST_ASSERT_EQUAL_MEMORY(input1, name, 8);
    MockDrvEeprom_Peek(0x70u, name, sizeof(name));
    TEST_ASSERT_EQUAL_MEMORY(toslink, name, 8);

    /* Uden for layoutet røres intet. */
    TEST_ASSERT_EQUAL_HEX8(0xFFu, PeekByte(0x78u));
    TEST_ASSERT_EQUAL_HEX8(0xFFu, PeekByte(0x84u));
    TEST_ASSERT_EQUAL_HEX8(0xFFu, PeekByte(0x86u));
}

void test_SvcSettings_LoadBlankEepromLoadsDefaultsIntoCfg(void)
{
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());

    const CfgSettings_t* s = CfgSettings_GetAll();
    TEST_ASSERT_TRUE(CfgSettings_IsLoaded());
    TEST_ASSERT_EQUAL_UINT8(1u, s->curInp);
    TEST_ASSERT_EQUAL_UINT8(84u, s->maxLvl);
    TEST_ASSERT_EQUAL_UINT8(6u, s->balance);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_DISPMODE_DIM, s->dispMode);
    TEST_ASSERT_TRUE(s->simpleView);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_PICKUP_MM, s->pickupSel);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AUTOSTBY_OFF, s->autoStandbyHours);
}

void test_SvcSettings_LoadEepromWrittenBy10ReadsAllFields(void)
{
    InitAndLoadV10();

    const CfgSettings_t* s = CfgSettings_GetAll();
    TEST_ASSERT_TRUE(CfgSettings_IsLoaded());
    TEST_ASSERT_EQUAL_UINT8(3u, s->curInp);
    TEST_ASSERT_EQUAL_UINT8(10u, s->startLvl);
    TEST_ASSERT_EQUAL_UINT8(70u, s->maxLvl);
    TEST_ASSERT_EQUAL_UINT8(5u, s->balance);
    TEST_ASSERT_EQUAL_UINT8(2u, s->dispMode);
    TEST_ASSERT_TRUE(s->simpleView);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_IR_REAR, s->irSource);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AV_INP4, s->avInp);
    TEST_ASSERT_EQUAL_UINT8(6u, s->pcmFilter);
    TEST_ASSERT_EQUAL_UINT8(1u, s->dsdLpFilter);
    TEST_ASSERT_EQUAL_UINT8(0u, s->digiGain);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_PICKUP_MC, s->pickupSel);
    TEST_ASSERT_EQUAL_UINT8(1u, s->greenBias);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AUTOSTBY_OFF, s->autoStandbyHours);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(k_V10LvlMatch, s->inpLvlMatch, 6);
    TEST_ASSERT_EQUAL_CHAR('N', s->inputNames[0][0]);
    TEST_ASSERT_EQUAL_CHAR('A', s->inputNames[0][1]);
    TEST_ASSERT_EQUAL_CHAR('K', s->inputNames[10][1]);
}

void test_SvcSettings_LoadNeverWritesValidEeprom(void)
{
    InitAndLoadV10();   /* FR-1002: der skrives ikke under opstart */
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetWriteCallCount());
}

void test_SvcSettings_LoadAutoStandbyErasedByteGivesOff(void)
{
    SeedV10();
    const uint8_t erased = 0xFFu;
    MockDrvEeprom_Seed(0x0Eu, &erased, 1u);   /* aldrig skrevet */
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());

    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AUTOSTBY_OFF, CfgSettings_GetAll()->autoStandbyHours);
    TEST_ASSERT_EQUAL_HEX8(0xFFu, PeekByte(0x0Eu));   /* rettes først ved næste gemning */
}

void test_SvcSettings_LoadAutoStandbyValidHoursKept(void)
{
    SeedV10();
    const uint8_t ten = 10u;
    MockDrvEeprom_Seed(0x0Eu, &ten, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    TEST_ASSERT_EQUAL_UINT8(10u, CfgSettings_GetAll()->autoStandbyHours);
}

/* Review af PR #36: nederste gyldige time (1) holdes, og første værdi over 10 (11) giver fra. */
static uint8_t LoadAutoStandbyByte(uint8_t raw)
{
    SeedV10();
    MockDrvEeprom_Seed(0x0Eu, &raw, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    return CfgSettings_GetAll()->autoStandbyHours;
}

void test_SvcSettings_LoadAutoStandbyOneHourKept(void)
{
    TEST_ASSERT_EQUAL_UINT8(1u, LoadAutoStandbyByte(1u));
}

void test_SvcSettings_LoadAutoStandbyElevenGivesOff(void)
{
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AUTOSTBY_OFF, LoadAutoStandbyByte(11u));
    TEST_ASSERT_EQUAL_HEX8(11u, PeekByte(0x0Eu));   /* rettes først ved næste gemning */
}

/* Beslutning på #10: Auto Standby ligger på 0x0E. En firmware fra før 1.0 kan have skrevet
   spændingen (0/1) på 0x0D, og den må ikke give Auto Standby på 1 time. */
void test_SvcSettings_LoadIgnoresOneOn0x0D(void)
{
    SeedV10();
    const uint8_t one = 1u;
    MockDrvEeprom_Seed(0x0Du, &one, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AUTOSTBY_OFF, CfgSettings_GetAll()->autoStandbyHours);

    CfgSettings_SetAutoStandbyHours(3u);   /* 0x0D er reserveret og skrives tilbage uændret */
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SavePage0());
    TEST_ASSERT_EQUAL_HEX8(1u, PeekByte(0x0Du));
    TEST_ASSERT_EQUAL_HEX8(3u, PeekByte(0x0Eu));
}

void test_SvcSettings_LoadCurInpAbove11WritesDefaults(void)
{
    SeedV10();
    const uint8_t twelve = 12u;
    MockDrvEeprom_Seed(0x00u, &twelve, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());

    TEST_ASSERT_EQUAL_UINT8(1u, CfgSettings_GetAll()->curInp);
    TEST_ASSERT_EQUAL_HEX8(1u, PeekByte(0x00u));
    TEST_ASSERT_EQUAL_HEX8(84u, PeekByte(0x02u));
}

void test_SvcSettings_LoadCurInp11IsKept(void)
{
    SeedV10();
    const uint8_t eleven = 11u;
    MockDrvEeprom_Seed(0x00u, &eleven, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    TEST_ASSERT_EQUAL_UINT8(11u, CfgSettings_GetAll()->curInp);
}

void test_SvcSettings_LoadCurInpZeroGivesInput1(void)
{
    SeedV10();
    const uint8_t zero = 0u;
    MockDrvEeprom_Seed(0x00u, &zero, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    TEST_ASSERT_EQUAL_UINT8(1u, CfgSettings_GetAll()->curInp);
    TEST_ASSERT_EQUAL_HEX8(0u, PeekByte(0x00u));
}

void test_SvcSettings_LoadInvalidBytesGiveDefaultsInRamOnly(void)
{
    const uint8_t bad[16] = { 2u, 0u, 84u, 13u, 0x86u, 2u, 0x04u, 0u,
                              3u, 2u, 2u, 2u, 2u, 11u, 0u, 0u };
    const uint8_t badLvl[6] = { 9u, 0xFFu, 8u, 0u, 0u, 0u };
    MockDrvEeprom_Seed(0x00u, bad, sizeof(bad));
    MockDrvEeprom_Seed(0x10u, badLvl, sizeof(badLvl));
    SeedV10Names();
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());

    const CfgSettings_t* s = CfgSettings_GetAll();
    TEST_ASSERT_EQUAL_UINT8(6u, s->balance);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_DISPMODE_DIM, s->dispMode);
    TEST_ASSERT_TRUE(s->simpleView);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_IR_FRONT, s->irSource);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AV_NONE, s->avInp);
    TEST_ASSERT_EQUAL_UINT8(4u, s->pcmFilter);
    TEST_ASSERT_EQUAL_UINT8(0u, s->dsdLpFilter);
    TEST_ASSERT_EQUAL_UINT8(1u, s->digiGain);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_PICKUP_MM, s->pickupSel);
    TEST_ASSERT_EQUAL_UINT8(0u, s->greenBias);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AUTOSTBY_OFF, s->autoStandbyHours);
    TEST_ASSERT_EQUAL_UINT8(0u, s->inpLvlMatch[0]);
    TEST_ASSERT_EQUAL_UINT8(0u, s->inpLvlMatch[1]);
    TEST_ASSERT_EQUAL_UINT8(8u, s->inpLvlMatch[2]);

    uint8_t page0[16];
    MockDrvEeprom_Peek(0x00u, page0, sizeof(page0));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bad, page0, 16);   /* EEPROM rettes først ved næste gemning */
}

void test_SvcSettings_LoadPcmFilterAboveRangeGivesDefault(void)
{
    SeedV10();
    const uint8_t eight = 8u;
    MockDrvEeprom_Seed(0x07u, &eight, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    TEST_ASSERT_EQUAL_UINT8(4u, CfgSettings_GetAll()->pcmFilter);
}

/* Øverste gyldige værdi skal holdes, ikke defaultes (review #10, skridt 5). */
void test_SvcSettings_LoadBalanceAtMaxIsKept(void)
{
    SeedV10();
    const uint8_t twelve = 12u;
    MockDrvEeprom_Seed(0x03u, &twelve, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_BALANCE_MAX, CfgSettings_GetAll()->balance);
    TEST_ASSERT_EQUAL_UINT8(12u, CfgSettings_GetAll()->balance);
}

void test_SvcSettings_LoadPcmFilterAtMaxIsKept(void)
{
    SeedV10();
    const uint8_t seven = 7u;
    MockDrvEeprom_Seed(0x07u, &seven, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_PCMFILTER_MAX, CfgSettings_GetAll()->pcmFilter);
    TEST_ASSERT_EQUAL_UINT8(7u, CfgSettings_GetAll()->pcmFilter);
}

/* Review af PR #36: Et navn med et tegn uden for inputnavnenes fonte (0x20–0x7E, 0xC5–0xD8,
   PRD GUI-002), fx en slettet byte 0xFF, bliver til default-navnet. Kun tegnene før første NUL
   tæller, for Legato stopper dér. ÆØÅ fra 1.0's tastatur er gyldige. */
void test_SvcSettings_LoadInvalidNameGivesDefaultName(void)
{
    SeedV10();
    const char erased[8] = { 'N', (char)0xFF, (char)0xFF, (char)0xFF,
                             (char)0xFF, (char)0xFF, (char)0xFF, (char)0xFF };
    const char control[8] = { 'A', 0x01, 'B', 0, 0, 0, 0, 0 };
    const char danish[8] = { (char)0xC6, (char)0xD8, (char)0xC5, ' ', '~', 0, (char)0xFF, 0 };
    MockDrvEeprom_Seed(0x20u + (2u * 8u), erased, sizeof(erased));
    MockDrvEeprom_Seed(0x20u + (6u * 8u), control, sizeof(control));
    MockDrvEeprom_Seed(0x20u + (9u * 8u), danish, sizeof(danish));
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());

    const CfgSettings_t* s = CfgSettings_GetAll();
    const char input3[8] = { 'I', 'N', 'P', 'U', 'T', '3', 0, 0 };
    const char usb[8] = { 'U', 'S', 'B', 0, 0, 0, 0, 0 };
    TEST_ASSERT_EQUAL_MEMORY(input3, s->inputNames[2], 8);
    TEST_ASSERT_EQUAL_MEMORY(usb, s->inputNames[6], 8);
    TEST_ASSERT_EQUAL_MEMORY(danish, s->inputNames[9], 8);
    TEST_ASSERT_EQUAL_CHAR('N', s->inputNames[0][0]);
    TEST_ASSERT_EQUAL_CHAR('B', s->inputNames[1][1]);
    TEST_ASSERT_EQUAL_HEX8(0xFFu, PeekByte(0x31u));   /* EEPROM rettes først ved næste gemning */
}

/* #10 (svar 2026-12-02): tastaturets tegnsæt er sandheden. Et tegn, som tastaturet ikke kan lave,
   er korrupt EEPROM, også når navnefonten kunne vise det (små bogstaver, '@', '{', Ç). Backspace
   står i tastaturtabellen, men er ikke et tegn. */
void test_SvcSettings_LoadNameOutsideKeyboardGivesDefaultName(void)
{
    SeedV10();
    const char lower[8]   = { 'a', 'b', 0, 0, 0, 0, 0, 0 };
    const char at[8]      = { 'A', '@', 0, 0, 0, 0, 0, 0 };
    const char star[8]    = { '*', 0, 0, 0, 0, 0, 0, 0 };
    const char cedilla[8] = { (char)0xC7, 0, 0, 0, 0, 0, 0, 0 };
    const char backsp[8]  = { 'A', 0x08, 0, 0, 0, 0, 0, 0 };
    const char brace[8]   = { 'B', '{', 0, 0, 0, 0, 0, 0 };
    MockDrvEeprom_Seed(0x20u + (0u * 8u), lower, sizeof(lower));
    MockDrvEeprom_Seed(0x20u + (1u * 8u), at, sizeof(at));
    MockDrvEeprom_Seed(0x20u + (2u * 8u), star, sizeof(star));
    MockDrvEeprom_Seed(0x20u + (3u * 8u), cedilla, sizeof(cedilla));
    MockDrvEeprom_Seed(0x20u + (4u * 8u), backsp, sizeof(backsp));
    MockDrvEeprom_Seed(0x20u + (5u * 8u), brace, sizeof(brace));
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());

    const CfgSettings_t* s = CfgSettings_GetAll();
    const char input1[8] = { 'I', 'N', 'P', 'U', 'T', '1', 0, 0 };
    const char input2[8] = { 'I', 'N', 'P', 'U', 'T', '2', 0, 0 };
    const char input3[8] = { 'I', 'N', 'P', 'U', 'T', '3', 0, 0 };
    const char input4[8] = { 'I', 'N', 'P', 'U', 'T', '4', 0, 0 };
    const char input5[8] = { 'I', 'N', 'P', 'U', 'T', '5', 0, 0 };
    const char phono[8]  = { 'P', 'H', 'O', 'N', 'O', 0, 0, 0 };
    TEST_ASSERT_EQUAL_MEMORY(input1, s->inputNames[0], 8);
    TEST_ASSERT_EQUAL_MEMORY(input2, s->inputNames[1], 8);
    TEST_ASSERT_EQUAL_MEMORY(input3, s->inputNames[2], 8);
    TEST_ASSERT_EQUAL_MEMORY(input4, s->inputNames[3], 8);
    TEST_ASSERT_EQUAL_MEMORY(input5, s->inputNames[4], 8);
    TEST_ASSERT_EQUAL_MEMORY(phono, s->inputNames[5], 8);
    TEST_ASSERT_EQUAL_CHAR('G', s->inputNames[6][1]);   /* "NG" fra SeedV10 er urørt */
}

/* #10: hvert tegn, tastaturtabellen kan give, er gyldigt i et gemt navn, også som otte tegn uden
   NUL. Tabellen i cfg er den eneste kilde for både tastatur og validering. */
void test_SvcSettings_LoadAcceptsEveryKeyboardCharacter(void)
{
    uint32_t checked = 0u;
    for (uint32_t row = 0u; row < CFG_NAME_KEYBOARD_ROWS; ++row)
    {
        for (uint32_t col = 0u; col < CFG_NAME_KEYBOARD_COLS; ++col)
        {
            const char c = k_CfgNameKeyboard_Layout[row][col];
            if ((c == '\0') || (c == CFG_NAME_KEYBOARD_BACKSPACE))
            {
                continue;
            }
            MockDrvEeprom_Reset();
            CfgSettings_Init();
            SeedV10();
            const char name[8] = { c, c, c, c, c, c, c, c };
            MockDrvEeprom_Seed(0x20u, name, sizeof(name));
            TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
            TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
            TEST_ASSERT_EQUAL_MEMORY_MESSAGE(name, CfgSettings_GetAll()->inputNames[0], 8,
                                             "tastaturtegn afvist ved load");
            checked++;
        }
    }
    TEST_ASSERT_TRUE(checked >= 60u);   /* 26 + 10 + 3 + mellemrum + 21 symboler, nogle gentaget */
}

void test_SvcSettings_LoadClampsVolumeLikeLegacy(void)
{
    SeedV10();
    const uint8_t vol[2] = { 70u, 50u };   /* startLvl over 66, maxLvl under startLvl */
    MockDrvEeprom_Seed(0x01u, vol, sizeof(vol));
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    TEST_ASSERT_EQUAL_UINT8(66u, CfgSettings_GetAll()->startLvl);
    TEST_ASSERT_EQUAL_UINT8(66u, CfgSettings_GetAll()->maxLvl);

    CfgSettings_Init();
    const uint8_t vol2[2] = { 0u, 90u };   /* maxLvl over 84 */
    MockDrvEeprom_Seed(0x01u, vol2, sizeof(vol2));
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    TEST_ASSERT_EQUAL_UINT8(84u, CfgSettings_GetAll()->maxLvl);
}

/* Beslutning på #9: én kilde i cfg_volume.h, og load klemmer til start 0–66, max 20–84 og
   max ≥ start (FR-303). */
static void LoadVolume(uint8_t start, uint8_t max)
{
    const uint8_t vol[2] = { start, max };
    CfgSettings_Init();
    MockDrvEeprom_Seed(0x01u, vol, sizeof(vol));
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
}

void test_SvcSettings_LoadClampsVolumeToCfgVolumeLimits(void)
{
    SeedV10();
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());

    LoadVolume(0u, 10u);     /* max under 20 → 20 */
    TEST_ASSERT_EQUAL_UINT8(0u, CfgSettings_GetAll()->startLvl);
    TEST_ASSERT_EQUAL_UINT8(20u, CfgSettings_GetAll()->maxLvl);

    LoadVolume(66u, 10u);    /* max under 20 og under start → start */
    TEST_ASSERT_EQUAL_UINT8(66u, CfgSettings_GetAll()->startLvl);
    TEST_ASSERT_EQUAL_UINT8(66u, CfgSettings_GetAll()->maxLvl);

    LoadVolume(66u, 20u);    /* grænserne selv går igennem, men max ≥ start */
    TEST_ASSERT_EQUAL_UINT8(66u, CfgSettings_GetAll()->maxLvl);

    LoadVolume(0u, 20u);     /* nedre grænse for max */
    TEST_ASSERT_EQUAL_UINT8(20u, CfgSettings_GetAll()->maxLvl);

    LoadVolume(66u, 84u);    /* øvre grænser */
    TEST_ASSERT_EQUAL_UINT8(66u, CfgSettings_GetAll()->startLvl);
    TEST_ASSERT_EQUAL_UINT8(84u, CfgSettings_GetAll()->maxLvl);

    LoadVolume(0xFFu, 0xFFu); /* slettede bytes → loftet */
    TEST_ASSERT_EQUAL_UINT8(66u, CfgSettings_GetAll()->startLvl);
    TEST_ASSERT_EQUAL_UINT8(84u, CfgSettings_GetAll()->maxLvl);
}

void test_SvcSettings_LoadReadErrorLeavesNotLoaded(void)
{
    SeedV10();
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    MockDrvEeprom_SetReturnValue(DRVEEPROM_ERR_NACK);
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_Load());
    TEST_ASSERT_FALSE(CfgSettings_IsLoaded());
}

void test_SvcSettings_LoadNamesReadErrorLeavesCfgUntouched(void)
{
    SeedV10();
    MockDrvEeprom_FailReadsAtAddr(0x20u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_Load());
    TEST_ASSERT_FALSE(CfgSettings_IsLoaded());
    TEST_ASSERT_EQUAL_UINT8(0u, CfgSettings_GetAll()->curInp);
}

/* ===== Persist-guards (FR-1002) ===== */

void test_SvcSettings_SavesBeforeLoadAreRejected(void)
{
    SeedV10();
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_NOT_LOADED, SvcSettings_SavePage0());
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_NOT_LOADED, SvcSettings_SaveLevelMatch());
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_NOT_LOADED, SvcSettings_SaveInputName(0u));
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_NOT_LOADED, SvcSettings_FactoryReset());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetWriteCallCount());
}

void test_SvcSettings_SaveInputNameRejectsBadIndex(void)
{
    InitAndLoadV10();
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_PARAM, SvcSettings_SaveInputName(11u));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
}

/* ===== Pack, update-semantik og rundture ===== */

void test_SvcSettings_SavePage0UnchangedProgramsNothing(void)
{
    InitAndLoadV10();
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SavePage0());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetWriteCallCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetBytesProgrammed());
}

void test_SvcSettings_SavePage0AutoStandbyProgramsOnly0x0E(void)
{
    InitAndLoadV10();
    CfgSettings_SetAutoStandbyHours(7u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SavePage0());

    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvEeprom_GetBytesProgrammed());
    TEST_ASSERT_EQUAL_HEX8(7u, PeekByte(0x0Eu));
}

void test_SvcSettings_SavePage0RoundTripsAllFields(void)
{
    InitAndLoadV10();
    CfgSettings_SetAutoStandbyHours(4u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SavePage0());

    CfgSettings_t before = *CfgSettings_GetAll();
    CfgSettings_Init();
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    TEST_ASSERT_EQUAL_MEMORY(&before, CfgSettings_GetAll(), sizeof(before));

    uint8_t page0[16];
    uint8_t expected[16];
    memcpy(expected, k_V10Page0, sizeof(expected));
    expected[14] = 4u;
    MockDrvEeprom_Peek(0x00u, page0, sizeof(page0));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, page0, 16);
}

void test_SvcSettings_SavePage0KeepsReservedBytes(void)
{
    SeedV10();
    const uint8_t rsv8 = 0x5Au;
    const uint8_t rsvD = 0x11u;
    const uint8_t rsvF = 0x22u;
    MockDrvEeprom_Seed(0x08u, &rsv8, 1u);
    MockDrvEeprom_Seed(0x0Du, &rsvD, 1u);
    MockDrvEeprom_Seed(0x0Fu, &rsvF, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());

    CfgSettings_SetAutoStandbyHours(2u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SavePage0());

    TEST_ASSERT_EQUAL_HEX8(0x5Au, PeekByte(0x08u));
    TEST_ASSERT_EQUAL_HEX8(0x11u, PeekByte(0x0Du));
    TEST_ASSERT_EQUAL_HEX8(2u, PeekByte(0x0Eu));
    TEST_ASSERT_EQUAL_HEX8(0x22u, PeekByte(0x0Fu));
}

void test_SvcSettings_SaveLevelMatchWritesOnly0x10To0x15(void)
{
    SeedV10();
    const uint8_t rsv[10] = { 0x77u, 0x77u, 0x77u, 0x77u, 0x77u, 0x77u, 0x77u, 0x77u, 0x77u, 0x77u };
    MockDrvEeprom_Seed(0x16u, rsv, sizeof(rsv));
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());

    CfgSettings_t m = *CfgSettings_GetAll();
    m.inpLvlMatch[5] = 0u;
    CfgSettings_LoadModel(&m);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SaveLevelMatch());

    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvEeprom_GetBytesProgrammed());
    TEST_ASSERT_EQUAL_HEX8(0u, PeekByte(0x15u));
    uint8_t after[10];
    MockDrvEeprom_Peek(0x16u, after, sizeof(after));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(rsv, after, 10);
}

void test_SvcSettings_SaveInputNamePersistsAtLegacyAddress(void)
{
    InitAndLoadV10();
    CfgSettings_t m = *CfgSettings_GetAll();
    memcpy(m.inputNames[10], "OPTICAL", 8u);
    CfgSettings_LoadModel(&m);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SaveInputName(10u));

    char name[8];
    MockDrvEeprom_Peek(0x70u, name, sizeof(name));   /* 0x20 + 8 × (11 − 1) */
    TEST_ASSERT_EQUAL_MEMORY("OPTICAL", name, 8);
    TEST_ASSERT_EQUAL_CHAR('N', PeekByte(0x68u));    /* input 10 urørt */
}

void test_SvcSettings_SavePage0PropagatesNack(void)
{
    InitAndLoadV10();
    CfgSettings_SetAutoStandbyHours(1u);
    MockDrvEeprom_FailWriteAtAddrHit(0x00u, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_SavePage0());
    TEST_ASSERT_EQUAL_HEX8(0u, PeekByte(0x0Eu));
}

/* ===== Fabriksreset (FR-1011, §9.42) ===== */

void test_SvcSettings_FactoryResetWritesDefaultsAndKeepsPickup(void)
{
    InitAndLoadV10();                  /* pickup MC, Auto Standby fra */
    CfgSettings_SetAutoStandbyHours(5u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SavePage0());

    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_FactoryReset());

    uint8_t expected[16];
    memcpy(expected, k_DefaultPage0, sizeof(expected));
    expected[11] = CFG_SETTINGS_PICKUP_MC;   /* restore bevarer pickup (§10.4) */
    uint8_t page0[16];
    MockDrvEeprom_Peek(0x00u, page0, sizeof(page0));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, page0, 16);

    const CfgSettings_t* s = CfgSettings_GetAll();
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_PICKUP_MC, s->pickupSel);
    TEST_ASSERT_EQUAL_UINT8(CFG_SETTINGS_AUTOSTBY_OFF, s->autoStandbyHours);
    TEST_ASSERT_EQUAL_UINT8(1u, s->curInp);
    TEST_ASSERT_EQUAL_MEMORY("INPUT1", s->inputNames[0], 6);
    TEST_ASSERT_EQUAL_UINT8(0u, s->inpLvlMatch[5]);
    TEST_ASSERT_EQUAL_HEX8(0u, PeekByte(0x15u));
}

void test_SvcSettings_FactoryResetNameFailureRollsBackAndKeepsCfg(void)
{
    InitAndLoadV10();
    CfgSettings_t before = *CfgSettings_GetAll();
    MockDrvEeprom_FailWriteAtAddrHit(0x20u, 1u);

    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_FactoryReset());

    TEST_ASSERT_EQUAL_MEMORY(&before, CfgSettings_GetAll(), sizeof(before));
    uint8_t page0[16];
    MockDrvEeprom_Peek(0x00u, page0, sizeof(page0));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(k_V10Page0, page0, 16);
    uint8_t lvl[6];
    MockDrvEeprom_Peek(0x10u, lvl, sizeof(lvl));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(k_V10LvlMatch, lvl, 6);
}

void test_SvcSettings_FactoryResetPage0FailureAfterDataRollsBack(void)
{
    InitAndLoadV10();
    MockDrvEeprom_FailWriteAfterDataAtAddrHit(0x00u, 1u);

    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_FactoryReset());

    uint8_t page0[16];
    MockDrvEeprom_Peek(0x00u, page0, sizeof(page0));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(k_V10Page0, page0, 16);
    TEST_ASSERT_EQUAL_UINT8(3u, CfgSettings_GetAll()->curInp);
}

/* Review-fund på #10: Fejler rollbackens Page0-skrivning, må defaults' reserverede bytes ikke
   blive hængende i den cachede Page0. Næste gemning skal skrive de oprindelige tilbage (§9.17). */
void test_SvcSettings_FactoryResetRollbackPage0FailureKeepsOldReserved(void)
{
    SeedV10();
    const uint8_t rsv8 = 0x5Au;
    const uint8_t rsvD = 0x11u;
    const uint8_t rsvF = 0x22u;
    MockDrvEeprom_Seed(0x08u, &rsv8, 1u);
    MockDrvEeprom_Seed(0x0Du, &rsvD, 1u);
    MockDrvEeprom_Seed(0x0Fu, &rsvF, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());

    MockDrvEeprom_FailWriteAfterDataAtAddrHit(0x00u, 1u);   /* defaults' Page0 fejler → rollback */
    MockDrvEeprom_FailWriteAtAddrHit(0x00u, 2u);            /* rollbackens Page0 fejler også */
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_ROLLBACK, SvcSettings_FactoryReset());

    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SavePage0());
    TEST_ASSERT_EQUAL_HEX8(0x5Au, PeekByte(0x08u));
    TEST_ASSERT_EQUAL_HEX8(0x11u, PeekByte(0x0Du));
    TEST_ASSERT_EQUAL_HEX8(0x22u, PeekByte(0x0Fu));
}

/* Review-fund på #10: Defaults skriver hele level match-siden 0x10–0x1F, så rollback skal
   gendanne hele siden, ikke kun 0x10–0x15. */
void test_SvcSettings_FactoryResetRollbackRestoresWholeLevelMatchPage(void)
{
    SeedV10();
    const uint8_t rsv[10] = { 0x77u, 0x77u, 0x77u, 0x77u, 0x77u, 0x77u, 0x77u, 0x77u, 0x77u, 0x77u };
    MockDrvEeprom_Seed(0x16u, rsv, sizeof(rsv));
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());

    MockDrvEeprom_FailWriteAtAddrHit(0x20u, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_FactoryReset());

    uint8_t lvl[6];
    MockDrvEeprom_Peek(0x10u, lvl, sizeof(lvl));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(k_V10LvlMatch, lvl, 6);
    uint8_t after[10];
    MockDrvEeprom_Peek(0x16u, after, sizeof(after));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(rsv, after, 10);
}

void test_SvcSettings_FactoryResetLevelMatchReadFailureWritesNothing(void)
{
    InitAndLoadV10();
    CfgSettings_t before = *CfgSettings_GetAll();
    MockDrvEeprom_FailReadsAtAddr(0x10u);

    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_FactoryReset());

    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetWriteCallCount());
    TEST_ASSERT_EQUAL_MEMORY(&before, CfgSettings_GetAll(), sizeof(before));
}

void test_SvcSettings_BlankChipDefaultsFailureLeavesBlankForRetry(void)
{
    MockDrvEeprom_FailWriteAtAddrHit(0x20u, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());

    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_Load());

    TEST_ASSERT_FALSE(CfgSettings_IsLoaded());
    TEST_ASSERT_EQUAL_HEX8(0xFFu, PeekByte(0x00u));   /* næste opstart rammer defaults igen */
}

/* Review af PR #36: På en tom chip må en fejlet defaults-sekvens aldrig efterlade en gyldig curInp
   foran slettede navne, heller ikke når rollbacken fejler eller strømmen går. Page0 skrives derfor
   sidst, og næste boot ender på default-navnene. */
void test_SvcSettings_BlankChipRollbackFailureNeverLoadsErasedNames(void)
{
    MockDrvEeprom_FailWriteAtAddrHit(0x20u, 1u);   /* navnene fejler */
    MockDrvEeprom_FailWriteAtAddrHit(0x00u, 2u);   /* og den anden skrivning til 0x00 fejler */
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_NOT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    TEST_ASSERT_FALSE(CfgSettings_IsLoaded());

    /* Næste boot. */
    MockDrvEeprom_ClearWriteFails();
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    const char input1[8] = { 'I', 'N', 'P', 'U', 'T', '1', 0, 0 };
    TEST_ASSERT_EQUAL_MEMORY(input1, CfgSettings_GetAll()->inputNames[0], 8);
}

/* Review af PR #36: Navne og level match skrives før Page0, så en tom chip står med curInp =
   0xFF, indtil alt andet er skrevet. */
void test_SvcSettings_BlankChipWritesPage0Last(void)
{
    MockDrvEeprom_FailWriteAtAddrHit(0x20u, 1u);   /* navnene fejler */
    MockDrvEeprom_FailWriteAtAddrHit(0x00u, 1u);   /* første skrivning til 0x00 fejler */
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_NOT_EQUAL(SVCSETTINGS_OK, SvcSettings_Load());
    uint8_t page0[16];
    uint8_t blank[16];
    memset(blank, 0xFF, sizeof(blank));
    MockDrvEeprom_Peek(0x00u, page0, sizeof(page0));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(blank, page0, 16);
}

/* Review af PR #36: En fabriksreset, der rulles rent tilbage, giver ERR_EEPROM. */
void test_SvcSettings_FactoryResetCleanRollbackGivesErrEeprom(void)
{
    InitAndLoadV10();
    MockDrvEeprom_FailWriteAtAddrHit(0x20u, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_FactoryReset());
}

/* ===================== Spændingssettingen på 0x86 (FR-111, §9.5, #13) ===================== */

void test_SvcSettings_LoadVoltageReadsRawByteAt0x86(void)
{
    const uint8_t v = 1u;
    MockDrvEeprom_Seed(0x86u, &v, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    uint8_t out = 0xEEu;
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_LoadVoltageSetting(&out));
    TEST_ASSERT_EQUAL_UINT8(1u, out);
}

void test_SvcSettings_LoadVoltageBlankGivesErasedByte(void)
{
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    uint8_t out = 0u;
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_LoadVoltageSetting(&out));
    TEST_ASSERT_EQUAL_UINT8(0xFFu, out);
}

void test_SvcSettings_LoadVoltageNullIsParamError(void)
{
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_PARAM, SvcSettings_LoadVoltageSetting(NULL));
}

void test_SvcSettings_LoadVoltageReadFailIsEepromError(void)
{
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    MockDrvEeprom_FailReadsAtAddr(0x86u);
    uint8_t out = 0x5Au;
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_LoadVoltageSetting(&out));
}

/* Ingen persist-guard: seedingen ved første boot sker før Load af resten (§9.5). */
void test_SvcSettings_SaveVoltageWithoutLoadWritesByte(void)
{
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SaveVoltageSetting(0u));
    TEST_ASSERT_EQUAL_UINT8(0u, PeekByte(0x86u));
    TEST_ASSERT_EQUAL_UINT8(0xFFu, PeekByte(0x85u));
    TEST_ASSERT_EQUAL_UINT8(0xFFu, PeekByte(0x87u));
}

void test_SvcSettings_SaveVoltageSameValueProgramsNothing(void)
{
    const uint8_t v = 1u;
    MockDrvEeprom_Seed(0x86u, &v, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SaveVoltageSetting(1u));
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetBytesProgrammed());
}

void test_SvcSettings_SaveVoltageWriteFailIsEepromError(void)
{
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    MockDrvEeprom_FailWriteAtAddrHit(0x86u, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_SaveVoltageSetting(1u));
    TEST_ASSERT_EQUAL_UINT8(0xFFu, PeekByte(0x86u));
}

/* ===== Boot-tæller (§9.40, FR-1303, #16) ===== */

void test_SvcSettings_BootCountReadsLittleEndianAt0x84(void)
{
    const uint8_t raw[2] = { 0x34u, 0x12u };   /* 1.0: LSB på 0x84, MSB på 0x85 */
    MockDrvEeprom_Seed(0x84u, raw, sizeof(raw));
    uint16_t count = 0u;
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_LoadBootCount(&count));
    TEST_ASSERT_EQUAL_HEX16(0x1234u, count);
}

void test_SvcSettings_BootCountErasedReadsAsZero(void)
{
    uint16_t count = 99u;
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_LoadBootCount(&count));
    TEST_ASSERT_EQUAL_UINT16(0u, count);
}

void test_SvcSettings_BootCountSaveWritesLittleEndianAndNothingElse(void)
{
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SaveBootCount(0xABCDu));
    TEST_ASSERT_EQUAL_HEX8(0xCDu, PeekByte(0x84u));
    TEST_ASSERT_EQUAL_HEX8(0xABu, PeekByte(0x85u));
    /* Naboerne: SN (0x83) og spændingssettingen (0x86) er urørt. */
    TEST_ASSERT_EQUAL_HEX8(0xFFu, PeekByte(0x83u));
    TEST_ASSERT_EQUAL_HEX8(0xFFu, PeekByte(0x86u));
    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvEeprom_GetBytesProgrammed());
}

void test_SvcSettings_BootCountSaveNeedsNoLoad(void)
{
    /* Ingen persist-guard: tælleren skrives før/uden Load (selvstændigt felt, som [D333]). */
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SaveBootCount(1u));
    uint16_t count = 0u;
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_LoadBootCount(&count));
    TEST_ASSERT_EQUAL_UINT16(1u, count);
}

void test_SvcSettings_BootCountSaveRejectsErasedValue(void)
{
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_PARAM, SvcSettings_SaveBootCount(0xFFFFu));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetWriteCallCount());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SaveBootCount(SVCSETTINGS_BOOTCOUNT_MAX));
}

void test_SvcSettings_BootCountSaveUsesUpdateSemantics(void)
{
    const uint8_t raw[2] = { 7u, 0u };
    MockDrvEeprom_Seed(0x84u, raw, sizeof(raw));
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_SaveBootCount(7u));
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetBytesProgrammed());
}

void test_SvcSettings_BootCountReadFailureLeavesOutputUntouched(void)
{
    MockDrvEeprom_FailReadsAtAddr(0x84u);
    uint16_t count = 55u;
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_LoadBootCount(&count));
    TEST_ASSERT_EQUAL_UINT16(55u, count);
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_PARAM, SvcSettings_LoadBootCount(NULL));
}

void test_SvcSettings_BootCountWriteFailureIsReported(void)
{
    TEST_ASSERT_EQUAL(SVCSETTINGS_OK, SvcSettings_Init());
    MockDrvEeprom_FailWriteAtAddrHit(0x84u, 1u);
    TEST_ASSERT_EQUAL(SVCSETTINGS_ERR_EEPROM, SvcSettings_SaveBootCount(3u));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_SvcSettings_LoadVoltageReadsRawByteAt0x86);
    RUN_TEST(test_SvcSettings_LoadVoltageBlankGivesErasedByte);
    RUN_TEST(test_SvcSettings_LoadVoltageNullIsParamError);
    RUN_TEST(test_SvcSettings_LoadVoltageReadFailIsEepromError);
    RUN_TEST(test_SvcSettings_SaveVoltageWithoutLoadWritesByte);
    RUN_TEST(test_SvcSettings_SaveVoltageSameValueProgramsNothing);
    RUN_TEST(test_SvcSettings_SaveVoltageWriteFailIsEepromError);
    RUN_TEST(test_SvcSettings_InitPropagatesEepromError);
    RUN_TEST(test_SvcSettings_LoadBlankEepromWritesDefaultsLike10);
    RUN_TEST(test_SvcSettings_LoadBlankEepromLoadsDefaultsIntoCfg);
    RUN_TEST(test_SvcSettings_LoadEepromWrittenBy10ReadsAllFields);
    RUN_TEST(test_SvcSettings_LoadNeverWritesValidEeprom);
    RUN_TEST(test_SvcSettings_LoadAutoStandbyErasedByteGivesOff);
    RUN_TEST(test_SvcSettings_LoadAutoStandbyValidHoursKept);
    RUN_TEST(test_SvcSettings_LoadAutoStandbyOneHourKept);
    RUN_TEST(test_SvcSettings_LoadAutoStandbyElevenGivesOff);
    RUN_TEST(test_SvcSettings_LoadCurInpAbove11WritesDefaults);
    RUN_TEST(test_SvcSettings_LoadCurInp11IsKept);
    RUN_TEST(test_SvcSettings_LoadCurInpZeroGivesInput1);
    RUN_TEST(test_SvcSettings_LoadInvalidBytesGiveDefaultsInRamOnly);
    RUN_TEST(test_SvcSettings_LoadPcmFilterAboveRangeGivesDefault);
    RUN_TEST(test_SvcSettings_LoadBalanceAtMaxIsKept);
    RUN_TEST(test_SvcSettings_LoadPcmFilterAtMaxIsKept);
    RUN_TEST(test_SvcSettings_LoadInvalidNameGivesDefaultName);
    RUN_TEST(test_SvcSettings_LoadNameOutsideKeyboardGivesDefaultName);
    RUN_TEST(test_SvcSettings_LoadAcceptsEveryKeyboardCharacter);
    RUN_TEST(test_SvcSettings_LoadClampsVolumeLikeLegacy);
    RUN_TEST(test_SvcSettings_LoadReadErrorLeavesNotLoaded);
    RUN_TEST(test_SvcSettings_LoadNamesReadErrorLeavesCfgUntouched);
    RUN_TEST(test_SvcSettings_SavesBeforeLoadAreRejected);
    RUN_TEST(test_SvcSettings_SaveInputNameRejectsBadIndex);
    RUN_TEST(test_SvcSettings_SavePage0UnchangedProgramsNothing);
    RUN_TEST(test_SvcSettings_SavePage0AutoStandbyProgramsOnly0x0E);
    RUN_TEST(test_SvcSettings_SavePage0RoundTripsAllFields);
    RUN_TEST(test_SvcSettings_LoadIgnoresOneOn0x0D);
    RUN_TEST(test_SvcSettings_LoadClampsVolumeToCfgVolumeLimits);
    RUN_TEST(test_SvcSettings_SavePage0KeepsReservedBytes);
    RUN_TEST(test_SvcSettings_SaveLevelMatchWritesOnly0x10To0x15);
    RUN_TEST(test_SvcSettings_SaveInputNamePersistsAtLegacyAddress);
    RUN_TEST(test_SvcSettings_SavePage0PropagatesNack);
    RUN_TEST(test_SvcSettings_FactoryResetWritesDefaultsAndKeepsPickup);
    RUN_TEST(test_SvcSettings_FactoryResetNameFailureRollsBackAndKeepsCfg);
    RUN_TEST(test_SvcSettings_FactoryResetPage0FailureAfterDataRollsBack);
    RUN_TEST(test_SvcSettings_FactoryResetRollbackPage0FailureKeepsOldReserved);
    RUN_TEST(test_SvcSettings_FactoryResetRollbackRestoresWholeLevelMatchPage);
    RUN_TEST(test_SvcSettings_FactoryResetLevelMatchReadFailureWritesNothing);
    RUN_TEST(test_SvcSettings_BlankChipDefaultsFailureLeavesBlankForRetry);
    RUN_TEST(test_SvcSettings_BlankChipRollbackFailureNeverLoadsErasedNames);
    RUN_TEST(test_SvcSettings_BlankChipWritesPage0Last);
    RUN_TEST(test_SvcSettings_FactoryResetCleanRollbackGivesErrEeprom);
    RUN_TEST(test_SvcSettings_BootCountReadsLittleEndianAt0x84);
    RUN_TEST(test_SvcSettings_BootCountErasedReadsAsZero);
    RUN_TEST(test_SvcSettings_BootCountSaveWritesLittleEndianAndNothingElse);
    RUN_TEST(test_SvcSettings_BootCountSaveNeedsNoLoad);
    RUN_TEST(test_SvcSettings_BootCountSaveRejectsErasedValue);
    RUN_TEST(test_SvcSettings_BootCountSaveUsesUpdateSemantics);
    RUN_TEST(test_SvcSettings_BootCountReadFailureLeavesOutputUntouched);
    RUN_TEST(test_SvcSettings_BootCountWriteFailureIsReported);
    return UNITY_END();
}
