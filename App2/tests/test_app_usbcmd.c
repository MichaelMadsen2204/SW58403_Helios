/*
 * test_app_usbcmd.c — servicestickens kommandofil: parser, udførelse og kvittering (app_usbcmd, #16,
 * TST-56, PRD §4.14, FR-1301–1303, §9.40, §9.53–9.58).
 *
 * [D333] tests/test_app_usbcmd.c @ fe1787d med Helios' tekster (§9.56). [D333]'s tests af ERROR,
 * ERROR=CLEAR og BOOTLOADER er erstattet af tests for, at Helios afviser dem (§9.58, §9.56).
 *
 * Kører den rigtige app_usbcmd.c mod den rigtige svc_settings (og cfg) og mock_drv_eeprom, så både
 * kvitteringen byte for byte og EEPROM-sideeffekterne (eller fraværet af dem) kan påstås. Den sidste
 * gruppe kører registreringen gennem den rigtige svc_usb mod mock_drv_usbmsd: fil ind, kvittering ud.
 *
 * Regler, der fastholdes (FR-1301):
 *   - parse alt, før noget udføres: én ugyldig linje giver STATUS: ERROR med linjenummer og ingen
 *     skrivninger,
 *   - tomme linjer ignoreres, men tæller med i linjenumrene,
 *   - ingen skel på store og små bogstaver, `=` og `:` gælder begge, mellemrum og tab trimmes,
 *   - VOLTAGE skrives kun, når værdien ændres, og kun da kommer ACTION-linjen.
 */
#include "unity.h"
#include "app/app_usbcmd.h"
#include "app/app_core.h"
#include "svc/svc_settings.h"
#include "svc/svc_usb.h"
#include "cfg/cfg_product.h"
#include "cfg/cfg_settings.h"
#include "drv/drv_eeprom.h"
#include "mock_drv_eeprom.h"
#include "mock_drv_usbmsd.h"
#include "mock_drv_dbglog.h"
#include "mock_drv_time.h"
#include "mock_drv_sysio.h"
#include <string.h>

/* Literaler i stedet for CFG_PRODUCT_*, så en utilsigtet ændring af 1.0's tekster fanges. */
#define EXPECTED_TITLE_LINE   "****      THE GRYPHON HELIOS       *****"
#define TEST_FW_VERSION       "2.0"

static char s_ack[1025];

void setUp(void)
{
    MockDrvEeprom_Reset();
    MockDrvUsbmsd_Reset();
    MockDrvDbglog_Reset();
    MockDrvTime_Reset();
    MockDrvSysio_Reset();
    AppCore_Init();
    CfgSettings_Init();
    (void)SvcSettings_Init();
    (void)SvcUsb_Init();
    AppUsbcmd_Init(TEST_FW_VERSION);
    memset(s_ack, 'Z', sizeof s_ack);
}

void tearDown(void) {}

static void SeedVoltage(uint8_t v)  { MockDrvEeprom_Seed(DRV_EEPROM_ADDR_VOLTAGE, &v, 1u); }
static uint8_t PeekVoltage(void)    { uint8_t v = 0u; MockDrvEeprom_Peek(DRV_EEPROM_ADDR_VOLTAGE, &v, 1u); return v; }

static void SeedBootCount(uint16_t n)
{
    const uint8_t raw[2] = { (uint8_t)n, (uint8_t)(n >> 8) };
    MockDrvEeprom_Seed(DRV_EEPROM_ADDR_BOOTCOUNT, raw, sizeof raw);
}

static uint16_t PeekBootCount(void)
{
    uint8_t raw[2] = { 0u, 0u };
    MockDrvEeprom_Peek(DRV_EEPROM_ADDR_BOOTCOUNT, raw, sizeof raw);
    return (uint16_t)((uint16_t)raw[0] | ((uint16_t)raw[1] << 8));
}

static void Run(const char* cmdText)
{
    AppUsbcmd_HandleCmdFile(cmdText, strlen(cmdText), s_ack, sizeof s_ack);
}

/* Som Run, men med eksplicit længde, til filer med NUL-bytes i indholdet. */
static void RunBytes(const char* cmdText, size_t len)
{
    AppUsbcmd_HandleCmdFile(cmdText, len, s_ack, sizeof s_ack);
}

static bool AckHas(const char* needle)
{
    return strstr(s_ack, needle) != NULL;
}

/* ===== Kvitteringen byte for byte (FR-1302, §9.56) ======================= */

void test_Fw_GiverTitelVersionSpaendingOgStatusOkSom10(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    Run("FW\r\n");

    const char expected[] =
        "****************************************\r\n"
        EXPECTED_TITLE_LINE "\r\n"
        "****************************************\r\n"
        "\r\n"
        "FIRMWARE VERSION: " TEST_FW_VERSION "\r\n"
        "VOLTAGE SETTING: HIGH\r\n"
        "\r\n"
        "STATUS: OK\r\n";
    TEST_ASSERT_EQUAL_STRING(expected, s_ack);
}

void test_IngenBootloaderLinje(void)
{
    Run("FW\r\n");
    TEST_ASSERT_FALSE(AckHas("BOOTLOADER"));   /* først med BTL 2.0 (#2, §9.56) */
}

void test_UkendtFirmwareversion_VisesSomUnknown(void)
{
    AppUsbcmd_Init(NULL);
    Run("FW\r\n");
    TEST_ASSERT_TRUE(AckHas("FIRMWARE VERSION: UNKNOWN\r\n"));
}

void test_UprogrammeretSpaending_VisesSomUnprogrammed(void)
{
    Run("FW");
    TEST_ASSERT_TRUE(AckHas("VOLTAGE SETTING: UNPROGRAMMED\r\n"));
}

void test_UkendtSpaendingsbyte_VisesMedVaerdi(void)
{
    SeedVoltage(0x07u);
    Run("FW");
    TEST_ASSERT_TRUE(AckHas("VOLTAGE SETTING: UNKNOWN (0x07)\r\n"));
}

/* ===== VOLTAGE (FR-1301, §9.53, §9.54) ==================================== */

void test_VoltageLow_SkriverOgBederOmPowerCycle(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    Run("VOLTAGE=LOW\r\n");

    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, PeekVoltage());
    const char tail[] =
        "VOLTAGE SETTING: LOW\r\n"
        "\r\n"
        "STATUS: OK\r\n"
        "ACTION: Power-cycle required\r\n";
    TEST_ASSERT_TRUE(AckHas(tail));
    TEST_ASSERT_FALSE(AckHas("Rebooting"));   /* 1.0's reset er væk (§9.53) */
}

void test_Voltage_SmaaBogstaverOgKolonOgMellemrum_Accepteres(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    Run("  voltage : low \t\r\n");

    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, PeekVoltage());
    TEST_ASSERT_TRUE(AckHas("STATUS: OK\r\n"));
}

void test_VoltageUaendret_IngenSkrivningOgIngenAction(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    const uint32_t before = MockDrvEeprom_GetUpdateCallCount();

    Run("VOLTAGE=HIGH\r\n");

    TEST_ASSERT_EQUAL_UINT32(before, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_TRUE(AckHas("STATUS: OK\r\n"));
    TEST_ASSERT_FALSE(AckHas("ACTION"));
}

void test_VoltageUprogrammeret_SkrivesOgBederOmPowerCycle(void)
{
    Run("VOLTAGE=HIGH\r\n");
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, PeekVoltage());
    TEST_ASSERT_TRUE(AckHas("VOLTAGE SETTING: HIGH\r\n\r\nSTATUS: OK\r\nACTION: Power-cycle required\r\n"));
}

void test_VoltageUkendtVaerdi_ErUgyldigLinje(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    Run("VOLTAGE=MEDIUM\r\n");

    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, PeekVoltage());
    TEST_ASSERT_TRUE(AckHas("STATUS: ERROR\r\n"));
    TEST_ASSERT_TRUE(AckHas("ERROR: Invalid command at line 1: VOLTAGE=MEDIUM\r\n"));
}

void test_10sStavemaader_AfvisesSynligt(void)
{
    /* §9.55: VOLT, 1 og 0 var 1.0's ekstra stavemåder. De afvises nu synligt og skriver intet. */
    static const char* const k_files[] = { "VOLT=LOW\r\n", "VOLTAGE=0\r\n", "VOLTAGE=1\r\n" };
    for (size_t i = 0u; i < (sizeof k_files / sizeof k_files[0]); ++i)
    {
        SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
        const uint32_t before = MockDrvEeprom_GetUpdateCallCount();
        Run(k_files[i]);
        TEST_ASSERT_EQUAL_UINT32(before, MockDrvEeprom_GetUpdateCallCount());
        TEST_ASSERT_TRUE(AckHas("STATUS: ERROR\r\nERROR: Invalid command at line 1: "));
    }
}

void test_ModstridendeVoltage_AfvisesUdenSkrivning(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    const uint32_t before = MockDrvEeprom_GetUpdateCallCount();

    Run("VOLTAGE=LOW\r\nVOLTAGE=HIGH\r\n");

    TEST_ASSERT_EQUAL_UINT32(before, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_TRUE(AckHas("ERROR: Conflicting VOLTAGE at line 2\r\n"));
}

void test_EnsVoltageToGange_ErIngenKonflikt(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    Run("VOLTAGE=LOW\r\nvoltage:low\r\n");
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, PeekVoltage());
    TEST_ASSERT_TRUE(AckHas("STATUS: OK\r\n"));
}

void test_VoltageSkrivefejl_GiverErrorUdenAction(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    MockDrvEeprom_FailWriteAtAddrHit(DRV_EEPROM_ADDR_VOLTAGE, 1u);

    Run("VOLTAGE=LOW\r\n");

    TEST_ASSERT_TRUE(AckHas("VOLTAGE SETTING: HIGH\r\n"));   /* den gemte værdi, ikke den læste (§9.54) */
    TEST_ASSERT_TRUE(AckHas("STATUS: ERROR\r\n"));
    TEST_ASSERT_TRUE(AckHas("ERROR: EEPROM write failed: VOLTAGE\r\n"));
    TEST_ASSERT_FALSE(AckHas("ACTION"));
}

void test_VoltageTavstIkkeSkrevet_GiverErrorOgViserDenLaesteVaerdi(void)
{
    /* SVC-004: kvitteringen siger aldrig en værdi, der ikke er gemt. En celle, der melder OK uden at
       tage imod data, opdages ved tilbagelæsningen. */
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    MockDrvEeprom_IgnoreWritesAtAddr(DRV_EEPROM_ADDR_VOLTAGE);

    Run("VOLTAGE=LOW\r\n");

    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, PeekVoltage());
    TEST_ASSERT_TRUE(AckHas("VOLTAGE SETTING: HIGH\r\n"));
    TEST_ASSERT_TRUE(AckHas("STATUS: ERROR\r\nERROR: EEPROM verify failed: VOLTAGE\r\n"));
    TEST_ASSERT_FALSE(AckHas("ACTION"));
}

void test_VoltageTilbagelaestAndenVaerdi_VisesOgGiverError(void)
{
    /* Tilbagelæsningen giver hverken den gamle eller den ønskede værdi: kvitteringen viser den læste. */
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    MockDrvEeprom_IgnoreWritesAtAddr(DRV_EEPROM_ADDR_VOLTAGE);
    MockDrvEeprom_SetByteAfterReadHit(DRV_EEPROM_ADDR_VOLTAGE, 1u, 0x5Au);   /* ændrer sig efter 1. læsning */

    Run("VOLTAGE=LOW\r\n");

    TEST_ASSERT_TRUE(AckHas("VOLTAGE SETTING: UNKNOWN (0x5A)\r\n"));
    TEST_ASSERT_TRUE(AckHas("STATUS: ERROR\r\nERROR: EEPROM verify failed: VOLTAGE\r\n"));
    TEST_ASSERT_FALSE(AckHas("ACTION"));
}

void test_VoltageLaesefejl_IntetUdfoeres(void)
{
    /* Kan den gemte værdi ikke læses, kan "kun ved ændring" ikke afgøres, så intet skrives (§9.54). */
    MockDrvEeprom_FailReadsAtAddr(DRV_EEPROM_ADDR_VOLTAGE);
    const uint32_t before = MockDrvEeprom_GetUpdateCallCount();

    Run("VOLTAGE=LOW\r\n");

    TEST_ASSERT_EQUAL_UINT32(before, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_TRUE(AckHas("VOLTAGE SETTING: READ ERROR\r\n"));
    TEST_ASSERT_TRUE(AckHas("STATUS: ERROR\r\nERROR: EEPROM read failed: VOLTAGE\r\n"));
    TEST_ASSERT_FALSE(AckHas("ACTION"));
}

void test_HeaderLaesefejl_GiverErrorOgReadErrorLinje(void)
{
    /* Succes-stien: kommandoen udførte intet, men headerens VOLTAGE-læsning fejler. */
    MockDrvEeprom_FailReadsAtAddr(DRV_EEPROM_ADDR_VOLTAGE);

    Run("FW\r\n");

    TEST_ASSERT_TRUE(AckHas("VOLTAGE SETTING: READ ERROR\r\n"));
    TEST_ASSERT_TRUE(AckHas("STATUS: ERROR\r\nERROR: EEPROM read failed: VOLTAGE\r\n"));
}

/* ===== BOOT (FR-1303, §9.40) ============================================= */

void test_Boot_ViserTaelleren(void)
{
    SeedBootCount(42u);
    Run("BOOT\r\n");
    TEST_ASSERT_TRUE(AckHas("VOLTAGE SETTING: UNPROGRAMMED\r\nBOOT COUNTER: 42\r\n\r\nSTATUS: OK\r\n"));
}

void test_Boot_16BitFraSvcSettingsLayoutet(void)
{
    SeedBootCount(0xFFFEu);
    Run("BOOT\r\n");
    TEST_ASSERT_TRUE(AckHas("BOOT COUNTER: 65534\r\n"));
}

void test_Boot_TomTaellerVisesSomNul(void)
{
    Run("BOOT\r\n");   /* 0xFFFF på 0x84–0x85 */
    TEST_ASSERT_TRUE(AckHas("BOOT COUNTER: 0\r\n"));
}

void test_Boot_ErEnLaesningUdenSkrivning(void)
{
    SeedBootCount(5u);
    Run("BOOT\r\n");
    TEST_ASSERT_EQUAL_UINT16(5u, PeekBootCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetWriteCallCount());
}

void test_BootLaesefejl_GiverReadErrorOgStatusError(void)
{
    MockDrvEeprom_FailReadsAtAddr(DRV_EEPROM_ADDR_BOOTCOUNT);

    Run("BOOT\r\n");

    TEST_ASSERT_TRUE(AckHas("BOOT COUNTER: READ ERROR\r\n"));
    TEST_ASSERT_TRUE(AckHas("STATUS: ERROR\r\nERROR: EEPROM read failed: BOOT\r\n"));
}

void test_UdenBoot_IngenBootLinje(void)
{
    Run("FW\r\n");
    TEST_ASSERT_FALSE(AckHas("BOOT COUNTER"));
}

/* ===== SN og ERROR afvises (§9.58) ======================================= */

void test_SnOgError_ErUgyldigeLinjerUdenSideeffekter(void)
{
    static const char* const k_files[] = { "SN:5841234\r\n", "ERROR\r\n", "ERROR=CLEAR\r\n" };
    for (size_t i = 0u; i < (sizeof k_files / sizeof k_files[0]); ++i)
    {
        Run(k_files[i]);
        TEST_ASSERT_TRUE(AckHas("STATUS: ERROR\r\nERROR: Invalid command at line 1: "));
        TEST_ASSERT_FALSE(AckHas("SERIAL"));
    }
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvEeprom_GetWriteCallCount());
}

/* ===== Parser: parse alt, før noget udføres (FR-1301, §9.55) ============== */

void test_UkendtLinje_IngenSideeffekterOgLinjenummer(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    const uint32_t before = MockDrvEeprom_GetUpdateCallCount();

    Run("VOLTAGE=LOW\r\nBOOT\r\nfoo bar\r\n");

    TEST_ASSERT_EQUAL_UINT32(before, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, PeekVoltage());
    TEST_ASSERT_TRUE(AckHas("STATUS: ERROR\r\n"));
    TEST_ASSERT_TRUE(AckHas("ERROR: Invalid command at line 3: foo bar\r\n"));
    TEST_ASSERT_FALSE(AckHas("ACTION"));
}

void test_NulIFilen_ErUgyldigLinjeUdenSideeffekter(void)
{
    /* Driveren leverer hele filen inkl. NUL-bytes. Stoppede parseren ved første NUL, ville
       "VOLTAGE=LOW" blive udført og resten tavst ignoreret. */
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    const char text[] = "VOLTAGE=LOW\r\n\0VOLTAGE=HIGH\r\n";
    const uint32_t before = MockDrvEeprom_GetUpdateCallCount();

    RunBytes(text, sizeof text - 1u);

    TEST_ASSERT_EQUAL_UINT32(before, MockDrvEeprom_GetUpdateCallCount());
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, PeekVoltage());
    /* Ikke-printbare tegn vises som '?', så kvitteringen forbliver ren tekst. */
    TEST_ASSERT_TRUE(AckHas("ERROR: Invalid command at line 2: ?VOLTAGE=HIGH\r\n"));
}

void test_Utf8Bom_AfvisesSomUgyldigLinje1(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    Run("\xEF\xBB\xBF" "VOLTAGE=LOW\r\n");
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, PeekVoltage());
    TEST_ASSERT_TRUE(AckHas("ERROR: Invalid command at line 1: ???VOLTAGE=LOW\r\n"));
}

/* 1.0-kompatibilitet (review af PR #41): eksisterende 1.0-skabeloner skal virke. 1.0's parse_kv
   (v1.0 app_usb_cmd.c:87-96) springer linjer over, der starter med '#' eller ';', skiller nøgle og
   værdi ved ':', '=' eller mellemrum, og giver en tom værdi til FW:. */
void test_10Kommentarlinjer_IgnoreresMenTaellerMed(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    Run("# Helios service\r\n  ; spænding\r\nVOLTAGE=LOW\r\nBAD\r\n");
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, PeekVoltage());
    TEST_ASSERT_TRUE(AckHas("ERROR: Invalid command at line 4: BAD\r\n"));
}

void test_10Kommentarlinjer_FilMedKunKommentarer_GiverNoCommandsFound(void)
{
    Run("# kun en kommentar\r\n;og en til\r\n");
    TEST_ASSERT_TRUE(AckHas("ERROR: No commands found\r\n"));
}

void test_10MellemrumSomSkilletegn_Accepteres(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    Run("VOLTAGE LOW\r\nFW\r\n");
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, PeekVoltage());
    TEST_ASSERT_TRUE(AckHas("STATUS: OK\r\nACTION: Power-cycle required\r\n"));
}

void test_10TabSomSkilletegn_Accepteres(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_LOW);
    Run("voltage\thigh\r\n");
    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, PeekVoltage());
    TEST_ASSERT_TRUE(AckHas("STATUS: OK\r\n"));
}

void test_10FwOgBootMedTomVaerdi_Accepteres(void)
{
    SeedBootCount(4u);
    Run("FW:\r\nBOOT=\r\nFW :  \r\n");
    TEST_ASSERT_TRUE(AckHas("BOOT COUNTER: 4\r\n"));
    TEST_ASSERT_TRUE(AckHas("STATUS: OK\r\n"));
}

void test_FwMedVaerdi_ErStadigUgyldig(void)
{
    Run("FW: 1.0\r\n");
    TEST_ASSERT_TRUE(AckHas("ERROR: Invalid command at line 1: FW: 1.0\r\n"));
}

void test_TommeLinjerTaellerMedILinjenumre(void)
{
    Run("FW\r\n\r\n   \r\nBAD\r\n");
    TEST_ASSERT_TRUE(AckHas("ERROR: Invalid command at line 4: BAD\r\n"));
}

void test_LFFil_ParsesSomCRLF(void)
{
    SeedBootCount(3u);
    Run("FW\nBOOT\n");
    TEST_ASSERT_TRUE(AckHas("BOOT COUNTER: 3\r\n"));
    TEST_ASSERT_TRUE(AckHas("STATUS: OK\r\n"));
}

void test_SidsteLinjeUdenLinjeskift_Udfoeres(void)
{
    SeedBootCount(3u);
    Run("FW\r\nBOOT");
    TEST_ASSERT_TRUE(AckHas("BOOT COUNTER: 3\r\n"));
}

void test_TomFil_GiverNoCommandsFound(void)
{
    Run("");
    TEST_ASSERT_TRUE(AckHas("STATUS: ERROR\r\n"));
    TEST_ASSERT_TRUE(AckHas("ERROR: No commands found\r\n"));
}

void test_KunTommeLinjer_GiverNoCommandsFound(void)
{
    Run("\r\n  \r\n\t\r\n");
    TEST_ASSERT_TRUE(AckHas("ERROR: No commands found\r\n"));
}

void test_OverlangLinje_AfvisesUdenSideeffekter(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    char text[128];
    memset(text, 0, sizeof text);
    strcpy(text, "VOLTAGE=LOW\r\n");
    const size_t at = strlen(text);
    memset(&text[at], 'X', APPUSBCMD_LINE_MAX + 1u);

    Run(text);

    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_HIGH, PeekVoltage());
    TEST_ASSERT_TRUE(AckHas("ERROR: Line too long at line 2\r\n"));
}

void test_LinjePaaPraecisMaks_ErIkkeForLang(void)
{
    char text[APPUSBCMD_LINE_MAX + 1u];
    memset(text, 'X', APPUSBCMD_LINE_MAX);
    text[APPUSBCMD_LINE_MAX] = '\0';

    Run(text);

    /* 64 tegn er en ugyldig kommando, ikke en for lang linje. */
    TEST_ASSERT_TRUE(AckHas("ERROR: Invalid command at line 1: "));
    TEST_ASSERT_FALSE(AckHas("too long"));
}

void test_FlereKommandoer_AlleUdfoeres(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    SeedBootCount(7u);

    Run("FW\r\nVOLTAGE=LOW\r\nBOOT\r\n");

    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, PeekVoltage());
    const char expected[] =
        "****************************************\r\n"
        EXPECTED_TITLE_LINE "\r\n"
        "****************************************\r\n"
        "\r\n"
        "FIRMWARE VERSION: " TEST_FW_VERSION "\r\n"
        "VOLTAGE SETTING: LOW\r\n"
        "BOOT COUNTER: 7\r\n"
        "\r\n"
        "STATUS: OK\r\n"
        "ACTION: Power-cycle required\r\n";
    TEST_ASSERT_EQUAL_STRING(expected, s_ack);
}

void test_LilleAckBuffer_TrunkeresMenErNulTermineret(void)
{
    char small[16];
    memset(small, 'Z', sizeof small);
    AppUsbcmd_HandleCmdFile("FW\r\n", 4u, small, sizeof small);
    TEST_ASSERT_EQUAL_size_t(sizeof small - 1u, strlen(small));
}

/* ===== Gaten (FR-1300, §9.52) ============================================= */

void test_ProcessingAllowed_KunRunningUdenAcFault(void)
{
    TEST_ASSERT_FALSE(AppCore_IsAcFault());
    TEST_ASSERT_TRUE (AppUsbcmd_IsProcessingAllowed(SVCPOWER_RUNNING));
    TEST_ASSERT_FALSE(AppUsbcmd_IsProcessingAllowed(SVCPOWER_STARTING));
    TEST_ASSERT_FALSE(AppUsbcmd_IsProcessingAllowed(SVCPOWER_STOPPING));
    TEST_ASSERT_FALSE(AppUsbcmd_IsProcessingAllowed(SVCPOWER_STANDBY));
}

void test_ProcessingAllowed_PaaAcFaultSkaermen(void)
{
    /* Gemt LOW, målt HIGH (mockens default): app_core går på wrongAcVoltageScreen (FR-108). */
    SeedVoltage(CFG_PRODUCT_VOLTAGE_LOW);
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_WRONG_VOLTAGE, AppCore_AcCheck().verdict);
    TEST_ASSERT_TRUE(AppCore_IsAcFault());
    TEST_ASSERT_TRUE(AppUsbcmd_IsProcessingAllowed(SVCPOWER_STANDBY));
}

/* Bring app_core på fejlskærmen for ulæselig setting (#13.4) med LOW gemt og et HIGH-net, og lad
   EEPROM svare igen. Næste gentjek er ved APPCORE_AC_FAULT_RECHECK_MS. */
static void EnterUnreadableThenEepromRecovers(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_LOW);
    MockDrvEeprom_FailReadsAtAddr(DRV_EEPROM_ADDR_VOLTAGE);
    MockDrvTime_SetMs(0u);
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_SETTING_UNREADABLE, AppCore_AcCheck().verdict);
    MockDrvEeprom_ClearReadFail();
}

/* Beslutning (review af PR #47, punkt 3, §9.53): skriver en stick VOLTAGE på fejlskærmen for
   ulæselig setting, før gentjekket har læst EEPROM igen, læser gentjekket den nye værdi og laver
   reset, når den matcher nettet. Det accepteres, selvom kvitteringen siger "Power-cycle required". */
void test_AcFaultUnreadable_StickVoltageFoerGentjek_GiverSelvReset(void)
{
    EnterUnreadableThenEepromRecovers();

    Run("VOLTAGE=HIGH\r\n");
    TEST_ASSERT_NOT_NULL(strstr(s_ack, "ACTION: Power-cycle required\r\n"));
    TEST_ASSERT_EQUAL_HEX8(CFG_PRODUCT_VOLTAGE_HIGH, PeekVoltage());

    MockDrvTime_SetMs(APPCORE_AC_FAULT_RECHECK_MS);
    AppCore_Tick();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvSysio_GetSoftwareResetCount());
}

/* Har gentjekket først læst EEPROM igen (WRONG_VOLTAGE, punkt 2), bruger det den læste værdi, og en
   stick-VOLTAGE giver ikke selv-reset: netstikket skal tages som på den almindelige mismatch-skærm. */
void test_AcFaultUnreadable_StickVoltageEfterGentjek_IntetSelvReset(void)
{
    EnterUnreadableThenEepromRecovers();
    MockDrvTime_SetMs(APPCORE_AC_FAULT_RECHECK_MS);
    AppCore_Tick();
    TEST_ASSERT_EQUAL_INT(APPCORE_AC_WRONG_VOLTAGE, AppCore_GetAcVerdict());

    Run("VOLTAGE=HIGH\r\n");
    TEST_ASSERT_EQUAL_HEX8(CFG_PRODUCT_VOLTAGE_HIGH, PeekVoltage());

    MockDrvTime_SetMs(2u * APPCORE_AC_FAULT_RECHECK_MS);
    AppCore_Tick();
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvSysio_GetSoftwareResetCount());
    TEST_ASSERT_TRUE(AppCore_IsAcFault());
}

/* ===== Ende til ende gennem svc_usb ====================================== */

void test_Init_RegistrererHosSvcUsb_FilIndKvitteringUd(void)
{
    SeedVoltage(CFG_PRODUCT_VOLTAGE_HIGH);
    SvcUsb_SetProcessingAllowed(true);

    MockDrvUsbmsd_SetFile("VOLTAGE=LOW\r\n", DRVUSBMSD_OK);
    MockDrvUsbmsd_SimulateMount();
    SvcUsb_Tick();

    TEST_ASSERT_EQUAL_UINT8(CFG_PRODUCT_VOLTAGE_LOW, PeekVoltage());
    TEST_ASSERT_EQUAL_STRING("/mnt/myDrive1/584_CMD.TXT", MockDrvUsbmsd_GetLastReadPath());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetWriteCount());
    TEST_ASSERT_EQUAL_STRING("/mnt/myDrive1/584_ACK.RTF", MockDrvUsbmsd_GetLastWritePath());
    TEST_ASSERT_NOT_NULL(strstr(MockDrvUsbmsd_GetLastWrittenText(), "ACTION: Power-cycle required\r\n"));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_Fw_GiverTitelVersionSpaendingOgStatusOkSom10);
    RUN_TEST(test_IngenBootloaderLinje);
    RUN_TEST(test_UkendtFirmwareversion_VisesSomUnknown);
    RUN_TEST(test_UprogrammeretSpaending_VisesSomUnprogrammed);
    RUN_TEST(test_UkendtSpaendingsbyte_VisesMedVaerdi);
    RUN_TEST(test_VoltageLow_SkriverOgBederOmPowerCycle);
    RUN_TEST(test_Voltage_SmaaBogstaverOgKolonOgMellemrum_Accepteres);
    RUN_TEST(test_VoltageUaendret_IngenSkrivningOgIngenAction);
    RUN_TEST(test_VoltageUprogrammeret_SkrivesOgBederOmPowerCycle);
    RUN_TEST(test_VoltageUkendtVaerdi_ErUgyldigLinje);
    RUN_TEST(test_10sStavemaader_AfvisesSynligt);
    RUN_TEST(test_ModstridendeVoltage_AfvisesUdenSkrivning);
    RUN_TEST(test_EnsVoltageToGange_ErIngenKonflikt);
    RUN_TEST(test_VoltageSkrivefejl_GiverErrorUdenAction);
    RUN_TEST(test_VoltageTavstIkkeSkrevet_GiverErrorOgViserDenLaesteVaerdi);
    RUN_TEST(test_VoltageTilbagelaestAndenVaerdi_VisesOgGiverError);
    RUN_TEST(test_VoltageLaesefejl_IntetUdfoeres);
    RUN_TEST(test_HeaderLaesefejl_GiverErrorOgReadErrorLinje);
    RUN_TEST(test_Boot_ViserTaelleren);
    RUN_TEST(test_Boot_16BitFraSvcSettingsLayoutet);
    RUN_TEST(test_Boot_TomTaellerVisesSomNul);
    RUN_TEST(test_Boot_ErEnLaesningUdenSkrivning);
    RUN_TEST(test_BootLaesefejl_GiverReadErrorOgStatusError);
    RUN_TEST(test_UdenBoot_IngenBootLinje);
    RUN_TEST(test_SnOgError_ErUgyldigeLinjerUdenSideeffekter);
    RUN_TEST(test_UkendtLinje_IngenSideeffekterOgLinjenummer);
    RUN_TEST(test_NulIFilen_ErUgyldigLinjeUdenSideeffekter);
    RUN_TEST(test_Utf8Bom_AfvisesSomUgyldigLinje1);
    RUN_TEST(test_10Kommentarlinjer_IgnoreresMenTaellerMed);
    RUN_TEST(test_10Kommentarlinjer_FilMedKunKommentarer_GiverNoCommandsFound);
    RUN_TEST(test_10MellemrumSomSkilletegn_Accepteres);
    RUN_TEST(test_10TabSomSkilletegn_Accepteres);
    RUN_TEST(test_10FwOgBootMedTomVaerdi_Accepteres);
    RUN_TEST(test_FwMedVaerdi_ErStadigUgyldig);
    RUN_TEST(test_TommeLinjerTaellerMedILinjenumre);
    RUN_TEST(test_LFFil_ParsesSomCRLF);
    RUN_TEST(test_SidsteLinjeUdenLinjeskift_Udfoeres);
    RUN_TEST(test_TomFil_GiverNoCommandsFound);
    RUN_TEST(test_KunTommeLinjer_GiverNoCommandsFound);
    RUN_TEST(test_OverlangLinje_AfvisesUdenSideeffekter);
    RUN_TEST(test_LinjePaaPraecisMaks_ErIkkeForLang);
    RUN_TEST(test_FlereKommandoer_AlleUdfoeres);
    RUN_TEST(test_LilleAckBuffer_TrunkeresMenErNulTermineret);
    RUN_TEST(test_ProcessingAllowed_KunRunningUdenAcFault);
    RUN_TEST(test_ProcessingAllowed_PaaAcFaultSkaermen);
    RUN_TEST(test_AcFaultUnreadable_StickVoltageFoerGentjek_GiverSelvReset);
    RUN_TEST(test_AcFaultUnreadable_StickVoltageEfterGentjek_IntetSelvReset);
    RUN_TEST(test_Init_RegistrererHosSvcUsb_FilIndKvitteringUd);
    return UNITY_END();
}
