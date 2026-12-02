/*
 * test_app_health.c — TST-50: app_health (FR-830, PRD §6; #14).
 *
 * Dækker latch, undertrykkelse, højst 5 koder, kvittering og navigation med Helios' kodetabel,
 * og låser tidskriterierne i cfg_health.h, som app_health.c's _Static_assert bygger på.
 * Testene er [D333]'s test_app_health.c (@ fe1787d) oversat til Helios: kilderne findes endnu
 * ikke i App2, så de sættes direkte i AppHealth_Sources_t i stedet for at blive drevet ad
 * deres egen vej. Ingen mocks.
 */
#include <string.h>

#include "unity.h"
#include "app/app_health.h"
#include "cfg/cfg_health.h"

/* ---------------------------------------------------------------- hjælpere */

static AppHealth_Sources_t s_src;
static char                s_text[APPHEALTH_TEXT_SIZE];

void setUp(void)
{
    memset(&s_src, 0, sizeof s_src);
    memset(s_text, 'x', sizeof s_text);
    AppHealth_Init();
}

void tearDown(void) {}

/* Send kildernes tilstand ind, som kompositionsroden gør hvert tick. */
static void Tick(void)
{
    TEST_ASSERT_EQUAL(APPHEALTH_OK, AppHealth_Update(&s_src));
}

static AppHealth_Status_t Format(void)
{
    return AppHealth_FormatCodes(s_text, sizeof s_text);
}

static void EscalateDac(void)
{
    s_src.dacSelectEscalated = true;
    s_src.dacEscalationCount++;
    Tick();
}

/* ---------------------------------------------------------------- ingen fejl */

void test_AppHealth_NoFault_NotShownAndEmptyText(void)
{
    Tick();

    TEST_ASSERT_FALSE(AppHealth_ShouldShow());
    TEST_ASSERT_FALSE(AppHealth_IsBlocking());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("", s_text);
}

/* CONVENTIONS §6: et ugyldigt kald meldes, og tilstanden røres ikke. */
void test_AppHealth_NullSources_ErrParamAndStateUntouched(void)
{
    s_src.expanderDeadL = true;
    Tick();
    AppHealth_ClearDirtyFlag();

    TEST_ASSERT_EQUAL(APPHEALTH_ERR_PARAM, AppHealth_Update(NULL));
    TEST_ASSERT_FALSE(AppHealth_GetDirtyFlag());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E21", s_text);
}

/* ---------------------------------------------------------------- E1x: I2C2 og U26 */

void test_AppHealth_I2c2SdaStuck_ShowsE11Blocking(void)
{
    s_src.i2c2 = APPHEALTH_BUS_STUCK_SDA;
    Tick();

    TEST_ASSERT_TRUE(AppHealth_ShouldShow());
    TEST_ASSERT_TRUE(AppHealth_IsBlocking());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E11", s_text);
}

void test_AppHealth_I2c2SclStuck_ShowsE12Blocking(void)
{
    s_src.i2c2 = APPHEALTH_BUS_STUCK_SCL;
    Tick();

    TEST_ASSERT_TRUE(AppHealth_IsBlocking());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E12", s_text);
}

void test_AppHealth_U26Unresponsive_ShowsE13Blocking(void)
{
    s_src.u26Unresponsive = true;
    Tick();

    TEST_ASSERT_TRUE(AppHealth_ShouldShow());
    TEST_ASSERT_TRUE(AppHealth_IsBlocking());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E13", s_text);
}

/* En låst I2C2 fejler også U26-læsningerne: årsagen vises, følgen undertrykkes (FR-830). */
void test_AppHealth_I2c2Stuck_SuppressesE13(void)
{
    s_src.u26Unresponsive = true;
    Tick();
    s_src.i2c2 = APPHEALTH_BUS_STUCK_SDA;
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E11", s_text);
}

void test_AppHealth_I2c2SclStuck_AlsoSuppressesE13(void)
{
    s_src.u26Unresponsive = true;
    s_src.i2c2            = APPHEALTH_BUS_STUCK_SCL;
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E12", s_text);
}

/* ---------------------------------------------------------------- latch */

/* Blokerende koder står til næste tænding, også når kilden slipper (FR-830, [D333] #391). */
void test_AppHealth_BlockingCodes_LatchUntilInit(void)
{
    s_src.i2c2          = APPHEALTH_BUS_STUCK_SDA;
    s_src.expanderDeadL = true;
    Tick();
    memset(&s_src, 0, sizeof s_src);
    Tick();

    TEST_ASSERT_TRUE(AppHealth_IsBlocking());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E11 E21", s_text);

    AppHealth_Init();
    Tick();
    TEST_ASSERT_FALSE(AppHealth_ShouldShow());
}

/* Slagsen fastfryses ved latch ([D333] svc_system): E11 bliver ikke til E12. */
void test_AppHealth_BusFaultKind_FrozenAtLatch(void)
{
    s_src.i2c2 = APPHEALTH_BUS_STUCK_SDA;
    s_src.i2c3 = APPHEALTH_BUS_STUCK_SCL;
    Tick();
    s_src.i2c2 = APPHEALTH_BUS_STUCK_SCL;
    s_src.i2c3 = APPHEALTH_BUS_STUCK_SDA;
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E11 E24", s_text);
}

/* E13 latcher selv, når I2C2 er fri: den vises stadig, når U26 begynder at svare. */
void test_AppHealth_E13_Latches(void)
{
    s_src.u26Unresponsive = true;
    Tick();
    s_src.u26Unresponsive = false;
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E13", s_text);
}

void test_AppHealth_Acknowledge_DoesNotClearE1x(void)
{
    s_src.i2c2 = APPHEALTH_BUS_STUCK_SDA;
    Tick();
    AppHealth_AcknowledgeNonBlocking();

    TEST_ASSERT_TRUE(AppHealth_ShouldShow());
    TEST_ASSERT_TRUE(AppHealth_IsBlocking());
}

/* ---------------------------------------------------------------- E2x: expandere og I2C3 */

void test_AppHealth_ExpanderLeftDead_ShowsE21Blocking(void)
{
    s_src.expanderDeadL = true;
    Tick();

    TEST_ASSERT_TRUE(AppHealth_ShouldShow());
    TEST_ASSERT_TRUE(AppHealth_IsBlocking());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E21", s_text);
}

void test_AppHealth_ExpanderRightDead_ShowsE22Blocking(void)
{
    s_src.expanderDeadR = true;
    Tick();

    TEST_ASSERT_TRUE(AppHealth_IsBlocking());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E22", s_text);
}

void test_AppHealth_BothExpandersDead_ShowsE21AndE22(void)
{
    s_src.expanderDeadL = true;
    s_src.expanderDeadR = true;
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E21 E22", s_text);
}

void test_AppHealth_I2c3SdaStuck_ShowsE23Blocking(void)
{
    s_src.i2c3 = APPHEALTH_BUS_STUCK_SDA;
    Tick();

    TEST_ASSERT_TRUE(AppHealth_IsBlocking());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E23", s_text);
}

void test_AppHealth_I2c3SclStuck_ShowsE24Blocking(void)
{
    s_src.i2c3 = APPHEALTH_BUS_STUCK_SCL;
    Tick();

    TEST_ASSERT_TRUE(AppHealth_IsBlocking());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E24", s_text);
}

/* En låst I2C3 fejler begge expanderes budget: årsagen vises, følgen undertrykkes (FR-830). */
void test_AppHealth_I2c3Stuck_SuppressesE21AndE22(void)
{
    s_src.expanderDeadL = true;
    s_src.expanderDeadR = true;
    Tick();
    s_src.i2c3 = APPHEALTH_BUS_STUCK_SCL;
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E24", s_text);
}

/* Undertrykkelsen gælder kun egen bus: en låst I2C2 skjuler ikke E21 (FR-830). */
void test_AppHealth_I2c2Stuck_DoesNotSuppressE21(void)
{
    s_src.i2c2          = APPHEALTH_BUS_STUCK_SDA;
    s_src.expanderDeadL = true;
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E11 E21", s_text);
}

/* ---------------------------------------------------------------- E31: DAC (ikke-blokerende) */

void test_AppHealth_DacEscalated_ShowsE31NonBlocking(void)
{
    EscalateDac();

    TEST_ASSERT_TRUE(AppHealth_ShouldShow());
    TEST_ASSERT_FALSE(AppHealth_IsBlocking());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E31", s_text);
}

/* E31 følger kilden ([D333]): en ny anmodning rydder flaget, og så vises intet. */
void test_AppHealth_DacFlagDown_E31NotShown(void)
{
    EscalateDac();
    s_src.dacSelectEscalated = false;
    Tick();

    TEST_ASSERT_FALSE(AppHealth_ShouldShow());
}

void test_AppHealth_Acknowledge_HidesE31WhileSameEscalationLasts(void)
{
    EscalateDac();
    AppHealth_AcknowledgeNonBlocking();
    TEST_ASSERT_FALSE(AppHealth_ShouldShow());

    Tick();                                     /* eskaleringen står stadig */
    TEST_ASSERT_FALSE(AppHealth_ShouldShow());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("", s_text);
}

/* [D333] #244: "E31 vises igen ved næste eskalering". */
void test_AppHealth_Acknowledge_E31ShownAgainOnNewEscalation(void)
{
    EscalateDac();
    AppHealth_AcknowledgeNonBlocking();
    s_src.dacSelectEscalated = false;           /* ny anmodning: flaget nede */
    Tick();
    TEST_ASSERT_FALSE(AppHealth_ShouldShow());

    EscalateDac();
    TEST_ASSERT_TRUE(AppHealth_ShouldShow());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E31", s_text);
}

/* [D333] #392: en eskalering inde i selve anmodningen, hvor flaget aldrig ses nede. Tælleren
   har flyttet sig, så det er en ny eskalering, som brugeren ikke har kvitteret for. */
void test_AppHealth_Acknowledge_E31ShownAgainWithoutFlagSeenDown(void)
{
    EscalateDac();
    AppHealth_AcknowledgeNonBlocking();
    TEST_ASSERT_FALSE(AppHealth_ShouldShow());

    EscalateDac();                              /* flaget var oppe hele tiden */
    TEST_ASSERT_TRUE(AppHealth_ShouldShow());
}

/* ---------------------------------------------------------------- E41/E42: watchdog */

void test_AppHealth_WatchdogReboot_ShowsE42NonBlocking(void)
{
    s_src.watchdogReboot = true;
    Tick();

    TEST_ASSERT_TRUE(AppHealth_ShouldShow());
    TEST_ASSERT_FALSE(AppHealth_IsBlocking());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E42", s_text);
}

/* E41 og E42 udelukker hinanden: en løkke ved loftet er også en watchdog-reset, men det er
   løkken, teknikeren skal se ([D333]). */
void test_AppHealth_RebootLoop_ShowsE41NotE42(void)
{
    s_src.rebootLoop     = true;
    s_src.watchdogReboot = true;
    Tick();

    TEST_ASSERT_FALSE(AppHealth_IsBlocking());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E41", s_text);
}

void test_AppHealth_Acknowledge_E42NotShownAgainThisBoot(void)
{
    s_src.watchdogReboot = true;
    Tick();
    AppHealth_AcknowledgeNonBlocking();
    Tick();

    TEST_ASSERT_FALSE(AppHealth_ShouldShow());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("", s_text);
}

/* ---------------------------------------------------------------- niveauer sammen */

void test_AppHealth_Acknowledge_LeavesBlockingCodes(void)
{
    s_src.expanderDeadL = true;
    Tick();
    EscalateDac();
    AppHealth_AcknowledgeNonBlocking();

    TEST_ASSERT_TRUE(AppHealth_ShouldShow());
    TEST_ASSERT_TRUE(AppHealth_IsBlocking());
    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E21", s_text);
}

/* Init = ny tænd-cyklus: en gammel kvittering må ikke skjule en eskalering, der stadig står. */
void test_AppHealth_Init_ClearsAcknowledge(void)
{
    EscalateDac();
    AppHealth_AcknowledgeNonBlocking();
    TEST_ASSERT_FALSE(AppHealth_ShouldShow());

    AppHealth_Init();
    Tick();
    TEST_ASSERT_TRUE(AppHealth_ShouldShow());
}

/* ---------------------------------------------------------------- formatering */

/* FR-830's eksempel: den største samtidige mængde er fem koder og passer i tekstbufferen. */
void test_AppHealth_Format_FiveCodesAscendingFitTextSize(void)
{
    s_src.i2c2           = APPHEALTH_BUS_STUCK_SDA;
    s_src.expanderDeadL  = true;
    s_src.expanderDeadR  = true;
    s_src.rebootLoop     = true;
    s_src.watchdogReboot = true;
    EscalateDac();

    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E11 E21 E22 E31 E41", s_text);
    TEST_ASSERT_EQUAL_size_t(APPHEALTH_TEXT_SIZE, strlen(s_text) + 1u);
}

/* Alle kilder på én gang: undertrykkelse og udelukkelse holder mængden på fem. */
void test_AppHealth_Format_AllSourcesAtOnce_AtMostFiveCodes(void)
{
    s_src.i2c2            = APPHEALTH_BUS_STUCK_SCL;
    s_src.u26Unresponsive = true;
    s_src.expanderDeadL   = true;
    s_src.expanderDeadR   = true;
    s_src.i2c3            = APPHEALTH_BUS_STUCK_SDA;
    s_src.rebootLoop      = true;
    s_src.watchdogReboot  = true;
    EscalateDac();

    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E12 E23 E31 E41", s_text);
}

void test_AppHealth_Format_BufferTooSmall_TruncatesAtCodeBoundary(void)
{
    s_src.expanderDeadL = true;
    EscalateDac();
    char small[2u * APPHEALTH_CODE_TEXT_LEN - 1u];   /* én byte for lidt til "E21 E31" */

    TEST_ASSERT_EQUAL(APPHEALTH_ERR_BUFFER, AppHealth_FormatCodes(small, sizeof small));
    TEST_ASSERT_EQUAL_STRING("E21", small);
}

void test_AppHealth_Format_ExactRoom_IsOk(void)
{
    s_src.expanderDeadL = true;
    EscalateDac();
    char exact[2u * APPHEALTH_CODE_TEXT_LEN];

    TEST_ASSERT_EQUAL(APPHEALTH_OK, AppHealth_FormatCodes(exact, sizeof exact));
    TEST_ASSERT_EQUAL_STRING("E21 E31", exact);
}

void test_AppHealth_Format_NullBufferOrZeroLength_ErrParam(void)
{
    TEST_ASSERT_EQUAL(APPHEALTH_ERR_PARAM, AppHealth_FormatCodes(NULL, sizeof s_text));
    TEST_ASSERT_EQUAL(APPHEALTH_ERR_PARAM, AppHealth_FormatCodes(s_text, 0u));
}

/* ---------------------------------------------------------------- dirty-flag */

void test_AppHealth_Dirty_SetOnNewCode_ClearedByClear_NotSetWithoutChange(void)
{
    Tick();
    TEST_ASSERT_FALSE(AppHealth_GetDirtyFlag());

    EscalateDac();
    TEST_ASSERT_TRUE(AppHealth_GetDirtyFlag());
    AppHealth_ClearDirtyFlag();
    TEST_ASSERT_FALSE(AppHealth_GetDirtyFlag());

    Tick();                                     /* samme mængde → ikke dirty igen */
    TEST_ASSERT_FALSE(AppHealth_GetDirtyFlag());
}

void test_AppHealth_Dirty_SetWhenAcknowledgeHidesCode(void)
{
    EscalateDac();
    AppHealth_ClearDirtyFlag();

    AppHealth_AcknowledgeNonBlocking();
    TEST_ASSERT_TRUE(AppHealth_GetDirtyFlag());
}

/* Undertrykkelse ændrer den viste mængde (E13 → E11), selvom antallet er det samme. */
void test_AppHealth_Dirty_SetWhenSuppressionChangesShownSet(void)
{
    s_src.u26Unresponsive = true;
    Tick();
    AppHealth_ClearDirtyFlag();

    s_src.i2c2 = APPHEALTH_BUS_STUCK_SDA;
    Tick();
    TEST_ASSERT_TRUE(AppHealth_GetDirtyFlag());
}

void test_AppHealth_Init_ClearsDirty(void)
{
    EscalateDac();
    AppHealth_Init();

    TEST_ASSERT_FALSE(AppHealth_GetDirtyFlag());
}

/* ---------------------------------------------------------------- navigation */

#define RUNNING      true
#define NOT_RUNNING  false
#define ACTIVE       true
#define INACTIVE     false

void test_AppHealth_Nav_NoFaultRunning_None(void)
{
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_NAV_NONE, AppHealth_DecideNav(RUNNING, INACTIVE, INACTIVE));
}

void test_AppHealth_Nav_BlockingFaultRunning_Show(void)
{
    s_src.expanderDeadR = true;
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_NAV_SHOW, AppHealth_DecideNav(RUNNING, INACTIVE, INACTIVE));
}

void test_AppHealth_Nav_NonBlockingFaultRunning_Show(void)
{
    EscalateDac();

    TEST_ASSERT_EQUAL(APPHEALTH_NAV_SHOW, AppHealth_DecideNav(RUNNING, INACTIVE, INACTIVE));
}

/* Uden for normal drift ejer opstart, standby og AC-fejlskærmene skærmen (FR-830, FR-108). */
void test_AppHealth_Nav_FaultNotRunning_None(void)
{
    s_src.expanderDeadL = true;
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_NAV_NONE, AppHealth_DecideNav(NOT_RUNNING, INACTIVE, INACTIVE));
}

void test_AppHealth_Nav_FaultScreenAlreadyActive_None(void)
{
    s_src.expanderDeadL = true;
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_NAV_NONE, AppHealth_DecideNav(RUNNING, ACTIVE, INACTIVE));
}

/* Auto Standby-overlayet har forrang ([D333], beslutning 2026-11-02). */
void test_AppHealth_Nav_FaultOverlayActive_None(void)
{
    s_src.expanderDeadL = true;
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_NAV_NONE, AppHealth_DecideNav(RUNNING, INACTIVE, ACTIVE));
}

void test_AppHealth_Nav_AcknowledgedNonBlocking_None(void)
{
    EscalateDac();
    AppHealth_AcknowledgeNonBlocking();

    TEST_ASSERT_EQUAL(APPHEALTH_NAV_NONE, AppHealth_DecideNav(RUNNING, INACTIVE, INACTIVE));
}

void test_AppHealth_Nav_AcknowledgeLeavesBlocking_StillShow(void)
{
    s_src.expanderDeadL = true;
    Tick();
    EscalateDac();
    AppHealth_AcknowledgeNonBlocking();

    TEST_ASSERT_EQUAL(APPHEALTH_NAV_SHOW, AppHealth_DecideNav(RUNNING, INACTIVE, INACTIVE));
}

/* En ikke-blokerende kode, der forsvinder, må ikke efterlade en tom skærm. */
void test_AppHealth_Nav_FaultGoneScreenActive_Leave(void)
{
    EscalateDac();
    s_src.dacSelectEscalated = false;
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_NAV_LEAVE, AppHealth_DecideNav(RUNNING, ACTIVE, INACTIVE));
}

/* OK-stien: GUI'en kvitterer og skifter selv; afvises skiftet, fanger LEAVE det næste tick. */
void test_AppHealth_Nav_AcknowledgedWhileScreenActive_Leave(void)
{
    s_src.watchdogReboot = true;
    Tick();
    AppHealth_AcknowledgeNonBlocking();

    TEST_ASSERT_EQUAL(APPHEALTH_NAV_LEAVE, AppHealth_DecideNav(RUNNING, ACTIVE, INACTIVE));
}

void test_AppHealth_Nav_NothingToShowNotRunning_DoesNotLeave(void)
{
    Tick();

    TEST_ASSERT_EQUAL(APPHEALTH_NAV_NONE, AppHealth_DecideNav(NOT_RUNNING, ACTIVE, INACTIVE));
}

/* ---------------------------------------------------------------- $C's bitmaske (PRD §6) */

static uint8_t FaultByte(uint8_t page)
{
    uint8_t out = 0xA5u;
    TEST_ASSERT_EQUAL(APPHEALTH_OK, AppHealth_GetFaultByte(page, &out));
    return out;
}

void test_AppHealth_FaultByte_NoFault_BothPagesZero(void)
{
    Tick();

    TEST_ASSERT_EQUAL_HEX8(0x00u, FaultByte(APPHEALTH_FAULT_PAGE_CODES));
    TEST_ASSERT_EQUAL_HEX8(0x00u, FaultByte(APPHEALTH_FAULT_PAGE_BOOT));
}

/* Side 0: E11 E12 E13 E21 E22 E23 E24 E31 = bit 0–7. Én kilde ad gangen. */
void test_AppHealth_FaultByte_Page0_BitPerCode(void)
{
    s_src.i2c2 = APPHEALTH_BUS_STUCK_SDA;
    Tick();
    TEST_ASSERT_EQUAL_HEX8(0x01u, FaultByte(APPHEALTH_FAULT_PAGE_CODES));

    AppHealth_Init();
    memset(&s_src, 0, sizeof s_src);
    s_src.i2c2 = APPHEALTH_BUS_STUCK_SCL;
    Tick();
    TEST_ASSERT_EQUAL_HEX8(0x02u, FaultByte(APPHEALTH_FAULT_PAGE_CODES));

    AppHealth_Init();
    memset(&s_src, 0, sizeof s_src);
    s_src.u26Unresponsive = true;
    s_src.expanderDeadL   = true;
    s_src.expanderDeadR   = true;
    Tick();
    TEST_ASSERT_EQUAL_HEX8(0x1Cu, FaultByte(APPHEALTH_FAULT_PAGE_CODES));

    AppHealth_Init();
    memset(&s_src, 0, sizeof s_src);
    s_src.i2c3 = APPHEALTH_BUS_STUCK_SDA;
    Tick();
    TEST_ASSERT_EQUAL_HEX8(0x20u, FaultByte(APPHEALTH_FAULT_PAGE_CODES));

    AppHealth_Init();
    memset(&s_src, 0, sizeof s_src);
    s_src.i2c3 = APPHEALTH_BUS_STUCK_SCL;
    EscalateDac();
    TEST_ASSERT_EQUAL_HEX8(0xC0u, FaultByte(APPHEALTH_FAULT_PAGE_CODES));
    TEST_ASSERT_EQUAL_HEX8(0x00u, FaultByte(APPHEALTH_FAULT_PAGE_BOOT));
}

/* Side 1: E41 = bit 0, E42 = bit 1. Kildens flag, før E41 udelukker E42. */
void test_AppHealth_FaultByte_Page1_BootBitsBeforeExclusion(void)
{
    s_src.watchdogReboot = true;
    Tick();
    TEST_ASSERT_EQUAL_HEX8(0x02u, FaultByte(APPHEALTH_FAULT_PAGE_BOOT));

    s_src.rebootLoop = true;
    Tick();
    TEST_ASSERT_EQUAL_HEX8(0x03u, FaultByte(APPHEALTH_FAULT_PAGE_BOOT));
    TEST_ASSERT_EQUAL_HEX8(0x00u, FaultByte(APPHEALTH_FAULT_PAGE_CODES));
}

/* PRD §6: bitmasken viser E13 sammen med E11 og en kvitteret E31, som skærmen ikke viser. */
void test_AppHealth_FaultByte_BeforeSuppressionAndAcknowledge(void)
{
    s_src.u26Unresponsive = true;
    s_src.i2c2            = APPHEALTH_BUS_STUCK_SDA;
    s_src.expanderDeadL   = true;
    s_src.i2c3            = APPHEALTH_BUS_STUCK_SDA;
    s_src.watchdogReboot  = true;
    EscalateDac();
    AppHealth_AcknowledgeNonBlocking();

    TEST_ASSERT_EQUAL(APPHEALTH_OK, Format());
    TEST_ASSERT_EQUAL_STRING("E11 E23", s_text);
    TEST_ASSERT_EQUAL_HEX8(0xADu, FaultByte(APPHEALTH_FAULT_PAGE_CODES));
    TEST_ASSERT_EQUAL_HEX8(0x02u, FaultByte(APPHEALTH_FAULT_PAGE_BOOT));
}

/* De blokerende bits er latchen: de står, når kilden slipper, og ryddes af Init. */
void test_AppHealth_FaultByte_BlockingBitsLatchUntilInit(void)
{
    s_src.expanderDeadR = true;
    Tick();
    s_src.expanderDeadR = false;
    Tick();
    TEST_ASSERT_EQUAL_HEX8(0x10u, FaultByte(APPHEALTH_FAULT_PAGE_CODES));

    AppHealth_Init();
    TEST_ASSERT_EQUAL_HEX8(0x00u, FaultByte(APPHEALTH_FAULT_PAGE_CODES));
}

void test_AppHealth_FaultByte_BadPageOrNullOut_ErrParamAndOutUntouched(void)
{
    uint8_t out = 0xA5u;

    TEST_ASSERT_EQUAL(APPHEALTH_ERR_PARAM, AppHealth_GetFaultByte(2u, &out));
    TEST_ASSERT_EQUAL_HEX8(0xA5u, out);
    TEST_ASSERT_EQUAL(APPHEALTH_ERR_PARAM, AppHealth_GetFaultByte(APPHEALTH_FAULT_PAGE_CODES, NULL));
}

/* ---------------------------------------------------------------- tidskriterierne */

/* FR-830's tal. app_health.c's _Static_assert bygger på rækkefølgen; denne test låser tallene,
   så en ændring fejler her og ikke først på bænken. */
void test_AppHealth_Criteria_AreFr830Values(void)
{
    TEST_ASSERT_EQUAL_UINT32(2000u, CFG_HEALTH_T_BUS_MS);
    TEST_ASSERT_EQUAL_UINT32(5000u, CFG_HEALTH_T_E13_MS);
    TEST_ASSERT_EQUAL_UINT32(4500u, CFG_HEALTH_EXPANDER_BUDGET_MS);   /* (10 − 1) × 500 ms */
}

/* Undertrykkelsen kræver, at en låst bus latcher før følgefejlen (FR-830). Samme ulighed som
   _Static_assert'erne i app_health.c, her som kørselstest. */
void test_AppHealth_Criteria_TbusShorterThanSuppressedCriteria(void)
{
    TEST_ASSERT_LESS_THAN_UINT32(CFG_HEALTH_T_E13_MS, CFG_HEALTH_T_BUS_MS);
    TEST_ASSERT_LESS_THAN_UINT32(CFG_HEALTH_EXPANDER_BUDGET_MS, CFG_HEALTH_T_BUS_MS);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AppHealth_NoFault_NotShownAndEmptyText);
    RUN_TEST(test_AppHealth_NullSources_ErrParamAndStateUntouched);
    RUN_TEST(test_AppHealth_I2c2SdaStuck_ShowsE11Blocking);
    RUN_TEST(test_AppHealth_I2c2SclStuck_ShowsE12Blocking);
    RUN_TEST(test_AppHealth_U26Unresponsive_ShowsE13Blocking);
    RUN_TEST(test_AppHealth_I2c2Stuck_SuppressesE13);
    RUN_TEST(test_AppHealth_I2c2SclStuck_AlsoSuppressesE13);
    RUN_TEST(test_AppHealth_BlockingCodes_LatchUntilInit);
    RUN_TEST(test_AppHealth_BusFaultKind_FrozenAtLatch);
    RUN_TEST(test_AppHealth_E13_Latches);
    RUN_TEST(test_AppHealth_Acknowledge_DoesNotClearE1x);
    RUN_TEST(test_AppHealth_ExpanderLeftDead_ShowsE21Blocking);
    RUN_TEST(test_AppHealth_ExpanderRightDead_ShowsE22Blocking);
    RUN_TEST(test_AppHealth_BothExpandersDead_ShowsE21AndE22);
    RUN_TEST(test_AppHealth_I2c3SdaStuck_ShowsE23Blocking);
    RUN_TEST(test_AppHealth_I2c3SclStuck_ShowsE24Blocking);
    RUN_TEST(test_AppHealth_I2c3Stuck_SuppressesE21AndE22);
    RUN_TEST(test_AppHealth_I2c2Stuck_DoesNotSuppressE21);
    RUN_TEST(test_AppHealth_DacEscalated_ShowsE31NonBlocking);
    RUN_TEST(test_AppHealth_DacFlagDown_E31NotShown);
    RUN_TEST(test_AppHealth_Acknowledge_HidesE31WhileSameEscalationLasts);
    RUN_TEST(test_AppHealth_Acknowledge_E31ShownAgainOnNewEscalation);
    RUN_TEST(test_AppHealth_Acknowledge_E31ShownAgainWithoutFlagSeenDown);
    RUN_TEST(test_AppHealth_WatchdogReboot_ShowsE42NonBlocking);
    RUN_TEST(test_AppHealth_RebootLoop_ShowsE41NotE42);
    RUN_TEST(test_AppHealth_Acknowledge_E42NotShownAgainThisBoot);
    RUN_TEST(test_AppHealth_Acknowledge_LeavesBlockingCodes);
    RUN_TEST(test_AppHealth_Init_ClearsAcknowledge);
    RUN_TEST(test_AppHealth_Format_FiveCodesAscendingFitTextSize);
    RUN_TEST(test_AppHealth_Format_AllSourcesAtOnce_AtMostFiveCodes);
    RUN_TEST(test_AppHealth_Format_BufferTooSmall_TruncatesAtCodeBoundary);
    RUN_TEST(test_AppHealth_Format_ExactRoom_IsOk);
    RUN_TEST(test_AppHealth_Format_NullBufferOrZeroLength_ErrParam);
    RUN_TEST(test_AppHealth_Dirty_SetOnNewCode_ClearedByClear_NotSetWithoutChange);
    RUN_TEST(test_AppHealth_Dirty_SetWhenAcknowledgeHidesCode);
    RUN_TEST(test_AppHealth_Dirty_SetWhenSuppressionChangesShownSet);
    RUN_TEST(test_AppHealth_Init_ClearsDirty);
    RUN_TEST(test_AppHealth_Nav_NoFaultRunning_None);
    RUN_TEST(test_AppHealth_Nav_BlockingFaultRunning_Show);
    RUN_TEST(test_AppHealth_Nav_NonBlockingFaultRunning_Show);
    RUN_TEST(test_AppHealth_Nav_FaultNotRunning_None);
    RUN_TEST(test_AppHealth_Nav_FaultScreenAlreadyActive_None);
    RUN_TEST(test_AppHealth_Nav_FaultOverlayActive_None);
    RUN_TEST(test_AppHealth_Nav_AcknowledgedNonBlocking_None);
    RUN_TEST(test_AppHealth_Nav_AcknowledgeLeavesBlocking_StillShow);
    RUN_TEST(test_AppHealth_Nav_FaultGoneScreenActive_Leave);
    RUN_TEST(test_AppHealth_Nav_AcknowledgedWhileScreenActive_Leave);
    RUN_TEST(test_AppHealth_Nav_NothingToShowNotRunning_DoesNotLeave);
    RUN_TEST(test_AppHealth_FaultByte_NoFault_BothPagesZero);
    RUN_TEST(test_AppHealth_FaultByte_Page0_BitPerCode);
    RUN_TEST(test_AppHealth_FaultByte_Page1_BootBitsBeforeExclusion);
    RUN_TEST(test_AppHealth_FaultByte_BeforeSuppressionAndAcknowledge);
    RUN_TEST(test_AppHealth_FaultByte_BlockingBitsLatchUntilInit);
    RUN_TEST(test_AppHealth_FaultByte_BadPageOrNullOut_ErrParamAndOutUntouched);
    RUN_TEST(test_AppHealth_Criteria_AreFr830Values);
    RUN_TEST(test_AppHealth_Criteria_TbusShorterThanSuppressedCriteria);
    return UNITY_END();
}
