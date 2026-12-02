/*
 * test_svc_usb.c — USB-servicestickens transport (svc_usb, #16, TST-56, PRD §4.14).
 *
 * [D333] tests/test_svc_usb.c @ fe1787d med Helios' filnavne (584_CMD.TXT og 584_ACK.RTF). [D333]'s
 * tests af DDR-genkalibreringen og omtegnings-anmodningen hører til #23 og er ikke med. Issue-numrene
 * i kommentarerne (#225, #227, #228, #417 osv.) er [D333]'s.
 *
 * Kører den rigtige svc_usb.c mod mock_drv_usbmsd, mock_drv_dbglog og mock_drv_time. Hvad politikken
 * skal holde:
 *   - én læsning af 584_CMD.TXT pr. mount (mount-generationen, ikke et flag), og linjerne ekkoet
 *     ordret til loggen, uanset CRLF eller LF (FR-1300),
 *   - behandlingen er gatet: et mount under lukket gate venter og behandles én gang, når den åbner
 *     (§9.52); handleren får filteksten, og kvitteringen skrives til 584_ACK.RTF (FR-1302),
 *   - en gammel 584_ACK.RTF fjernes, før kommandofilen læses (§9.57),
 *   - hver behandling måles og logges i ms (FR-1300).
 * Hvad der står i kvitteringen, testes i test_app_usbcmd.c.
 */
#include "unity.h"

#include "svc/svc_usb.h"
#include "mock_drv_usbmsd.h"
#include "mock_drv_dbglog.h"
#include "mock_drv_time.h"

#include <stdio.h>
#include <string.h>

void setUp(void)
{
    MockDrvUsbmsd_Reset();
    MockDrvDbglog_Reset();
    MockDrvTime_Reset();
    TEST_ASSERT_EQUAL(SVCUSB_OK, SvcUsb_Init());
    /* De fleste tests handler om læsning og ekko, ikke om gaten. Åbn den her; gate-testene lukker
       den selv. */
    SvcUsb_SetProcessingAllowed(true);
}

void tearDown(void) {}

/* Log-assertions er sekundære: hver test påstår først på en rigtig observable (statuskode eller
   mock-kaldstal) og bruger kun loggen som bekræftelse (CONVENTIONS §11, sekundær log-assertion).
   Undtagelser med markør ved gruppen: ekkoet af kommandofilen og behandlingstiden, hvor loglinjen ER
   adfærden. */
static bool LogHas(const char* needle)
{
    return strstr(MockDrvDbglog_GetText(), needle) != NULL;
}

static size_t LogCount(const char* needle)
{
    size_t n = 0u;
    const size_t len = strlen(needle);
    for (const char* p = MockDrvDbglog_GetText(); (p = strstr(p, needle)) != NULL; p += len)
    {
        ++n;
    }
    return n;
}

/* Sæt en stick i, og lad servicen behandle den. */
static void MountOgTick(void)
{
    MockDrvUsbmsd_SimulateMount();
    SvcUsb_Tick();
}

/* ===== Init ============================================================== */

void test_Init_ViderefoererDriverensAfvisning(void)
{
    MockDrvUsbmsd_SetInitStatus(DRVUSBMSD_ERR_HOST);
    TEST_ASSERT_EQUAL(SVCUSB_ERR_HOST, SvcUsb_Init());
    TEST_ASSERT_TRUE(LogHas("[USB] host handler-registrering afvist"));
}

/* ===== #225 fase 2: kommandofilen læses én gang pr. mount ================= */

void test_UdenMount_LaeserAldrigKommandofilen(void)
{
    for (int i = 0; i < 20; ++i)
    {
        SvcUsb_Tick();
    }
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUsbmsd_GetReadCount());
}

void test_Mount_LaeserKommandofilenPraecisEnGang(void)
{
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);

    MountOgTick();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetReadCount());

    /* Mount-generationen står stille indtil en NY stick sættes i; ellers ville sticken blive
       genlæst hvert eneste tick — en blokerende SYS_FS-tur i hver runde af superloopen. */
    for (int i = 0; i < 50; ++i)
    {
        SvcUsb_Tick();
    }
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetReadCount());
}

void test_Mount_LaeserDenAftalteSti(void)
{
    MockDrvUsbmsd_SetFile("", DRVUSBMSD_OK);
    MountOgTick();

    /* Filnavnet er Helios 1.0's (app_usb_cmd.c:40, PRD §4.14). */
    TEST_ASSERT_EQUAL_STRING("/mnt/myDrive1/584_CMD.TXT", MockDrvUsbmsd_GetLastReadPath());
}

void test_NytMount_LaeserIgen(void)
{
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);

    MountOgTick();
    SvcUsb_Tick();
    MountOgTick();

    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvUsbmsd_GetReadCount());
}

void test_TyveMountCyklusser_GiverPraecisEnLaesningHver(void)
{
    /* #225's bænk-liste: 20 mount-cyklusser uden tegnfejl. Her fastholdes den halvdel der kan
       afgøres på host — at hver cyklus giver præcis én læsning og ét ekko. */
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);

    for (uint32_t n = 1u; n <= 20u; ++n)
    {
        MountOgTick();
        SvcUsb_Tick();
        TEST_ASSERT_EQUAL_UINT32(n, MockDrvUsbmsd_GetReadCount());
    }
    TEST_ASSERT_EQUAL_size_t(20u, LogCount("[USB] > FW\r\n"));
}

void test_Init_NulstillerMountBogfoeringen(void)
{
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);
    MountOgTick();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetReadCount());

    /* Efter en Init står driverens generation på 0 igen (den ægte DrvUsbmsd_Init nulstiller den).
       Servicens egen bogføring skal følge med, ellers ville det første mount efter en re-init
       blive sprunget over, fordi servicen huskede et højere tal. */
    MockDrvUsbmsd_Reset();
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);
    TEST_ASSERT_EQUAL(SVCUSB_OK, SvcUsb_Init());
    SvcUsb_SetProcessingAllowed(true);   /* Init lukker gaten (#227) */

    MountOgTick();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetReadCount());
}

/* ===== #225 fase 2: linjerne ekkoes ordret ================================ */
/* loglinjen ER adfærden: ekkoet til fritekst-kontakten er hele leverancen (PRD §9.57, logteksterne
   følger [D333]). Den rigtige observable for den underliggende tilstand er læsningen
   (MockDrvUsbmsd_GetReadCount), som påstås i gruppen ovenfor. */

void test_CRLFFil_EkkoesLinjeForLinjeUdenCR(void)
{
    MockDrvUsbmsd_SetFile("FW\r\nVOLTAGE=HIGH\r\nBOOT\r\n", DRVUSBMSD_OK);
    MountOgTick();

    TEST_ASSERT_TRUE(LogHas("[USB] 584_CMD.TXT:\r\n"));
    TEST_ASSERT_TRUE(LogHas("[USB] > FW\r\n"));
    TEST_ASSERT_TRUE(LogHas("[USB] > VOLTAGE=HIGH\r\n"));
    TEST_ASSERT_TRUE(LogHas("[USB] > BOOT\r\n"));

    /* Filens eget CR må ikke slippe med ud — ellers ville linjen ende på "\r\r\n" på terminalen. */
    TEST_ASSERT_FALSE(LogHas("FW\r\r\n"));
}

void test_LFFil_EkkoesPraecisSomCRLFFilen(void)
{
    MockDrvUsbmsd_SetFile("FW\nVOLTAGE=HIGH\nBOOT\n", DRVUSBMSD_OK);
    MountOgTick();

    /* En stick skrevet på Linux/Mac skal give præcis samme UART-udskrift som en fra Windows. */
    TEST_ASSERT_TRUE(LogHas("[USB] > FW\r\n"));
    TEST_ASSERT_TRUE(LogHas("[USB] > VOLTAGE=HIGH\r\n"));
    TEST_ASSERT_TRUE(LogHas("[USB] > BOOT\r\n"));
}

void test_SidsteLinjeUdenAfsluttendeLinjeskift_EkkoesOgsaa(void)
{
    MockDrvUsbmsd_SetFile("FW\r\nBOOT", DRVUSBMSD_OK);
    MountOgTick();

    /* Mange editorer gemmer uden afsluttende linjeskift; den sidste kommando må ikke tabes. */
    TEST_ASSERT_EQUAL_size_t(1u, LogCount("[USB] > FW\r\n"));
    TEST_ASSERT_EQUAL_size_t(1u, LogCount("[USB] > BOOT\r\n"));
}

void test_TommeLinjer_Bevares(void)
{
    MockDrvUsbmsd_SetFile("FW\r\n\r\nBOOT\r\n", DRVUSBMSD_OK);
    MountOgTick();

    /* Ekkoet er ordret, ikke renset: fase 4's parser afgør at tomme linjer ignoreres, ikke fase 2.
       Ser Michael ikke den tomme linje her, kan han ikke tælle linjenumre i fejlbeskeder. */
    TEST_ASSERT_EQUAL_size_t(3u, LogCount("[USB] > "));
    TEST_ASSERT_TRUE(LogHas("[USB] > \r\n"));
}

void test_TomFil_GiverOverskriftMenIngenLinjer(void)
{
    MockDrvUsbmsd_SetFile("", DRVUSBMSD_OK);
    MountOgTick();

    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetReadCount());
    TEST_ASSERT_TRUE(LogHas("[USB] 584_CMD.TXT:\r\n"));
    TEST_ASSERT_EQUAL_size_t(0u, LogCount("[USB] > "));
}

/* ===== #225 fase 2: fejludfaldene ======================================== */

void test_ManglendeFil_GiverPraecisEnRenLinje(void)
{
    MockDrvUsbmsd_SetFile(NULL, DRVUSBMSD_ERR_NO_FILE);

    MountOgTick();
    for (int i = 0; i < 20; ++i)
    {
        SvcUsb_Tick();
    }

    /* #225: "manglende fil → én ren [USB] no 584_CMD.TXT-linje". Én — ikke én pr. tick: en stick
       uden kommandofil er det normale tilfælde (musik-stick, bootloader-stick), og den må ikke
       oversvømme UART'en. */
    TEST_ASSERT_EQUAL_size_t(1u, LogCount("[USB] no 584_CMD.TXT"));
    TEST_ASSERT_EQUAL_size_t(0u, LogCount("[USB] > "));
}

void test_ForStorFil_AfvisesMedLogOgIngenLinjer(void)
{
    MockDrvUsbmsd_SetFile(NULL, DRVUSBMSD_ERR_TOO_LARGE);
    MountOgTick();

    TEST_ASSERT_EQUAL_size_t(1u, LogCount("[USB] 584_CMD.TXT for stor"));
    TEST_ASSERT_EQUAL_size_t(0u, LogCount("[USB] > "));
}

void test_Laesefejl_LoggesOgGiverIngenLinjer(void)
{
    MockDrvUsbmsd_SetFile(NULL, DRVUSBMSD_ERR_IO);
    MountOgTick();

    TEST_ASSERT_EQUAL_size_t(1u, LogCount("[USB] 584_CMD.TXT laesefejl"));
    TEST_ASSERT_EQUAL_size_t(0u, LogCount("[USB] > "));
}

void test_MountForsvandtFoerLaesningen_Logges(void)
{
    /* Sticken trukket i samme tick som mountet blev behandlet: driveren melder NOT_MOUNTED.
       Mountet er stadig brugt op — der kommer ikke et nyt forsøg uden et nyt mount. */
    MockDrvUsbmsd_SetFile(NULL, DRVUSBMSD_ERR_NOT_MOUNTED);
    MountOgTick();

    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetReadCount());
    TEST_ASSERT_TRUE(LogHas("[USB] 584_CMD.TXT: ingen mount"));

    for (int i = 0; i < 10; ++i)
    {
        SvcUsb_Tick();
    }
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetReadCount());
}

void test_LaesefejlBlokererIkkeNaesteMount(void)
{
    MockDrvUsbmsd_SetFile(NULL, DRVUSBMSD_ERR_IO);
    MountOgTick();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetReadCount());

    /* En dårlig stick må ikke sætte servicen ud af drift: den næste skal læses som normalt. */
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);
    MountOgTick();

    TEST_ASSERT_EQUAL_UINT32(2u, MockDrvUsbmsd_GetReadCount());
    TEST_ASSERT_TRUE(LogHas("[USB] > FW\r\n"));
}

/* ===== #227 fase 4: gate, handler og ACK-fil ============================== */

static uint32_t s_handlerCalls;
static char     s_handlerSaw[64];
static size_t   s_handlerSawLen;

/* Test-handler: noterer hvad den fik og svarer med en fast ACK. */
static void FakeHandler(const char* cmdText, size_t cmdLen, char* ack, size_t ackCap)
{
    ++s_handlerCalls;
    (void)snprintf(s_handlerSaw, sizeof s_handlerSaw, "%s", cmdText);
    s_handlerSawLen = cmdLen;
    (void)snprintf(ack, ackCap, "STATUS: OK\r\n");
}

static void MedHandler(void)
{
    s_handlerCalls = 0u;
    s_handlerSaw[0] = '\0';
    s_handlerSawLen = 0u;
    SvcUsb_RegisterCmdHandler(FakeHandler);
}

void test_Handler_FaarFilensSandeLaengde_OgsaaMedNulBytes(void)
{
    /* #227-review (fund 3): driveren tillader NUL i indholdet og melder den sande længde. Smider
       servicen længden væk, kan handleren ikke se at filen fortsætter efter en NUL. */
    MedHandler();
    static const char k_text[] = "FW\r\n\0BOOT\r\n";
    MockDrvUsbmsd_SetFileBytes(k_text, sizeof k_text - 1u, DRVUSBMSD_OK);

    MountOgTick();

    TEST_ASSERT_EQUAL_UINT32(1u, s_handlerCalls);
    TEST_ASSERT_EQUAL_size_t(sizeof k_text - 1u, s_handlerSawLen);
}

void test_Handler_FaarFilteksten_OgAckSkrivesTilAftaltSti(void)
{
    MedHandler();
    MockDrvUsbmsd_SetFile("VOLTAGE=LOW\r\n", DRVUSBMSD_OK);

    MountOgTick();

    TEST_ASSERT_EQUAL_UINT32(1u, s_handlerCalls);
    TEST_ASSERT_EQUAL_STRING("VOLTAGE=LOW\r\n", s_handlerSaw);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetWriteCount());
    /* Filnavnet er Helios 1.0's (app_usb_cmd.c:41, PRD §4.14). */
    TEST_ASSERT_EQUAL_STRING("/mnt/myDrive1/584_ACK.RTF", MockDrvUsbmsd_GetLastWritePath());
    TEST_ASSERT_EQUAL_STRING("STATUS: OK\r\n", MockDrvUsbmsd_GetLastWrittenText());
    TEST_ASSERT_TRUE(LogHas("[USB] 584_ACK.RTF skrevet"));
}

void test_Handler_EnGangPrMount(void)
{
    /* test_SvcUsb_CmdFileReportedOnlyOncePerMount (plan §6 fase 4): kommandoer med sideeffekter må
       ikke udføres igen bare fordi sticken bliver siddende. */
    MedHandler();
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);

    MountOgTick();
    for (int i = 0; i < 50; ++i)
    {
        SvcUsb_Tick();
    }
    TEST_ASSERT_EQUAL_UINT32(1u, s_handlerCalls);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetWriteCount());

    MountOgTick();   /* ny stick → ny behandling */
    TEST_ASSERT_EQUAL_UINT32(2u, s_handlerCalls);
}

void test_UdenHandler_IngenAckFil(void)
{
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);
    MountOgTick();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetReadCount());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUsbmsd_GetWriteCount());
}

void test_Laesefejl_HandlerKaldesIkkeOgIngenAck(void)
{
    MedHandler();
    MockDrvUsbmsd_SetFile(NULL, DRVUSBMSD_ERR_IO);
    MountOgTick();
    TEST_ASSERT_EQUAL_UINT32(0u, s_handlerCalls);
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUsbmsd_GetWriteCount());
}

void test_ManglendeKommandofil_IngenAck(void)
{
    /* En musik- eller bootloader-stick uden 584_CMD.TXT må ikke få en ACK-fil skrevet på sig. */
    MedHandler();
    MockDrvUsbmsd_SetFile(NULL, DRVUSBMSD_ERR_NO_FILE);
    MountOgTick();
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUsbmsd_GetWriteCount());
}

void test_UnmountMidtIProcess_LoggesOgGentagesIkke(void)
{
    MedHandler();
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);
    MockDrvUsbmsd_SetWriteStatus(DRVUSBMSD_ERR_NOT_MOUNTED);

    MountOgTick();
    for (int i = 0; i < 10; ++i)
    {
        SvcUsb_Tick();
    }

    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetWriteCount());
    TEST_ASSERT_EQUAL_UINT32(1u, s_handlerCalls);
    TEST_ASSERT_TRUE(LogHas("[USB] 584_ACK.RTF: ingen mount"));
}

void test_AckSkrivefejl_Logges(void)
{
    MedHandler();
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);
    MockDrvUsbmsd_SetWriteStatus(DRVUSBMSD_ERR_IO);
    MountOgTick();
    TEST_ASSERT_TRUE(LogHas("[USB] 584_ACK.RTF skrivefejl"));
}

/* ===== #417: gammel ACK fjernes før kommandofilen læses ===================
 *
 * En 584_ACK.RTF fra en tidligere kørsel — typisk fra en ANDEN forstærker, når teknikeren bruger
 * samme stick — må ikke blive liggende, når denne kørsel ikke når frem til en ny ACK. Ellers kan
 * dens STATUS: OK forveksles med svaret (CONVENTIONS §6 spærre 3). */

#define ACK_PATH  "/mnt/myDrive1/584_ACK.RTF"

void test_Mount_FjernerGammelAckFoerKommandofilenLaeses(void)
{
    MedHandler();
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);

    MountOgTick();

    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetRemoveCount());
    TEST_ASSERT_EQUAL_STRING(ACK_PATH, MockDrvUsbmsd_GetLastRemovePath());
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUsbmsd_GetReadCountAtLastRemove());
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetWriteCount());
}

void test_KommandofilenNaasIkke_GammelAckErFjernetOgIntetSkrives(void)
{
    /* Én læsefejl alene (ikke en dobbeltfejl) var nok til at efterlade en gammel STATUS: OK. */
    static const DrvUsbmsd_Status_t k_status[] =
    {
        DRVUSBMSD_ERR_IO, DRVUSBMSD_ERR_TOO_LARGE, DRVUSBMSD_ERR_NO_FILE,
    };
    MedHandler();
    for (size_t i = 0u; i < (sizeof k_status / sizeof k_status[0]); ++i)
    {
        MockDrvUsbmsd_SetFile(NULL, k_status[i]);
        MountOgTick();
        TEST_ASSERT_EQUAL_UINT32((uint32_t)(i + 1u), MockDrvUsbmsd_GetRemoveCount());
    }
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUsbmsd_GetWriteCount());
    TEST_ASSERT_EQUAL_UINT32(0u, s_handlerCalls);
}

void test_IngenGammelAck_IngenLogOgBehandlingenFortsaetter(void)
{
    /* Det normale for enhver stick uden ACK — må hverken stoppe noget eller give en fejl-linje. */
    MedHandler();
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);
    MockDrvUsbmsd_SetRemoveStatus(DRVUSBMSD_ERR_NO_FILE);

    MountOgTick();

    TEST_ASSERT_EQUAL_UINT32(1u, s_handlerCalls);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetWriteCount());
    TEST_ASSERT_FALSE(LogHas("kunne ikke fjernes"));
}

void test_AckFjernelsesfejl_LoggesOgBehandlingenFortsaetter(void)
{
    /* WriteTextFile fjerner selv igen og afgør udfaldet; en fejlet forhånds-fjernelse må ikke
       stoppe en kommandofil, der ellers kan behandles. */
    MedHandler();
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);
    MockDrvUsbmsd_SetRemoveStatus(DRVUSBMSD_ERR_IO);

    MountOgTick();

    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetReadCount());
    TEST_ASSERT_EQUAL_UINT32(1u, s_handlerCalls);
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetWriteCount());
    TEST_ASSERT_TRUE(LogHas("[USB] gammel 584_ACK.RTF kunne ikke fjernes"));
}

void test_UdenMountEllerMedLukketGate_FjernesIntet(void)
{
    SvcUsb_Tick();
    SvcUsb_SetProcessingAllowed(false);
    MountOgTick();
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUsbmsd_GetRemoveCount());
}

void test_GateLukket_IngenLaesning(void)
{
    MedHandler();
    SvcUsb_SetProcessingAllowed(false);
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);

    MountOgTick();
    for (int i = 0; i < 20; ++i)
    {
        SvcUsb_Tick();
    }
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUsbmsd_GetReadCount());
    TEST_ASSERT_EQUAL_UINT32(0u, s_handlerCalls);
}

void test_MountUnderStarting_BehandlesFoerstNaarGatenAabner(void)
{
    /* Plan §6 fase 4: "mount under STARTING behandles først når processing er tilladt" — og så
       præcis én gang. */
    MedHandler();
    SvcUsb_SetProcessingAllowed(false);
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);
    MountOgTick();
    SvcUsb_Tick();
    TEST_ASSERT_EQUAL_UINT32(0u, s_handlerCalls);

    SvcUsb_SetProcessingAllowed(true);
    SvcUsb_Tick();
    TEST_ASSERT_EQUAL_UINT32(1u, s_handlerCalls);

    for (int i = 0; i < 20; ++i)
    {
        SvcUsb_Tick();
    }
    TEST_ASSERT_EQUAL_UINT32(1u, s_handlerCalls);
}

void test_Init_LukkerGatenOgFjernerHandleren(void)
{
    MedHandler();
    TEST_ASSERT_EQUAL(SVCUSB_OK, SvcUsb_Init());

    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);
    MountOgTick();
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUsbmsd_GetReadCount());   /* gaten er lukket */

    SvcUsb_SetProcessingAllowed(true);
    SvcUsb_Tick();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetReadCount());
    TEST_ASSERT_EQUAL_UINT32(0u, s_handlerCalls);                 /* handleren er væk */
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUsbmsd_GetWriteCount());
}

/* ===== #228 fase 5: behandlingstid ======================================== */

/* loglinjen ER adfærden: "[USB] behandling <N> ms". Det er bænkdiagnostik (§1 hul C, 0.30) — en
   bruger uden terminal ville ikke savne tallet, og der er bevidst ingen getter (§6: ingen kalderløs
   getter). Den rigtige observable er altså selve linjen, så assertions herunder er primære.

   Hele PROCESS sker i ét tick, så dens varighed er både det længste stræk uden WDT-strobe og den
   ekstra latens en DC/HF-fejl kan få (fejlen ses tidligst i tick'et efter). Målingen skal derfor
   dække hele vejen: læsning, ekko, handler (EEPROM) og ACK-skrivning. Handleren her spoler den
   mockede tid frem, som en EEPROM-skrivning ville bruge tid. */
static uint32_t s_slowHandlerMs;

static void SlowHandler(const char* cmdText, size_t cmdLen, char* ack, size_t ackCap)
{
    (void)cmdText;
    (void)cmdLen;
    MockDrvTime_AdvanceMs(s_slowHandlerMs);
    (void)snprintf(ack, ackCap, "STATUS: OK\r\n");
}

void test_Behandlingstid_DaekkerHandlerOgAck(void)
{
    MockDrvTime_SetMs(1000u);
    s_slowHandlerMs = 37u;
    SvcUsb_RegisterCmdHandler(SlowHandler);
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);

    MountOgTick();

    TEST_ASSERT_EQUAL_size_t(1u, LogCount("[USB] behandling 37 ms\r\n"));
}

void test_Behandlingstid_EnLinjePrBehandlingMedEgenVaerdi(void)
{
    SvcUsb_RegisterCmdHandler(SlowHandler);
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);

    s_slowHandlerMs = 12u;
    MountOgTick();
    s_slowHandlerMs = 899u;
    MountOgTick();

    /* Målingen starter forfra pr. mount — ikke en akkumuleret eller gammel værdi. */
    TEST_ASSERT_EQUAL_size_t(2u, LogCount("[USB] behandling "));
    TEST_ASSERT_EQUAL_size_t(1u, LogCount("[USB] behandling 12 ms\r\n"));
    TEST_ASSERT_EQUAL_size_t(1u, LogCount("[USB] behandling 899 ms\r\n"));
}

void test_Behandlingstid_MaalesOgsaaUdenKommandofil(void)
{
    /* Også en stick uden kommandofil koster en SYS_FS-tur i tick'et — den skal med i målingen. */
    MockDrvUsbmsd_SetFile(NULL, DRVUSBMSD_ERR_NO_FILE);
    MountOgTick();

    TEST_ASSERT_EQUAL_size_t(1u, LogCount("[USB] behandling 0 ms\r\n"));
}

void test_Behandlingstid_OverlevesTidsWrap(void)
{
    MockDrvTime_SetMs(0xFFFFFFF0u);
    s_slowHandlerMs = 0x20u;
    SvcUsb_RegisterCmdHandler(SlowHandler);
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);

    MountOgTick();

    TEST_ASSERT_EQUAL_size_t(1u, LogCount("[USB] behandling 32 ms\r\n"));
}

void test_Behandlingstid_IngenLinjeUdenBehandling(void)
{
    /* Én rigtig behandling først, så "ingen ny linje" ikke kan forveksles med "måler aldrig". */
    SvcUsb_RegisterCmdHandler(SlowHandler);
    s_slowHandlerMs = 5u;
    MockDrvUsbmsd_SetFile("FW\r\n", DRVUSBMSD_OK);
    MountOgTick();
    TEST_ASSERT_EQUAL_size_t(1u, LogCount("[USB] behandling "));

    /* Ticks uden nyt mount, og et mount mens gaten er lukket, er ingen behandling. */
    for (int i = 0; i < 5; ++i)
    {
        SvcUsb_Tick();
    }
    SvcUsb_SetProcessingAllowed(false);
    MountOgTick();
    for (int i = 0; i < 5; ++i)
    {
        SvcUsb_Tick();
    }

    TEST_ASSERT_EQUAL_size_t(1u, LogCount("[USB] behandling "));
}

/* ===== Mockens kontrakt (review af PR #41) ================================ */

void test_MockWriteTextFile_ForStorTekst_GiverTooLargeUdenAtTrunkere(void)
{
    /* Som den rigtige driver (drv_usbmsd.h): over DRVUSBMSD_TEXTFILE_MAX afvises, før sticken røres.
       En mock, der trunkerer tavst, kunne skjule en for lang kvittering. */
    static char s_big[DRVUSBMSD_TEXTFILE_MAX + 2u];
    memset(s_big, 'A', DRVUSBMSD_TEXTFILE_MAX + 1u);
    s_big[DRVUSBMSD_TEXTFILE_MAX + 1u] = '\0';

    TEST_ASSERT_EQUAL(DRVUSBMSD_ERR_TOO_LARGE, DrvUsbmsd_WriteTextFile("/mnt/myDrive1/584_ACK.RTF", s_big));
    TEST_ASSERT_EQUAL_STRING("", MockDrvUsbmsd_GetLastWrittenText());

    s_big[DRVUSBMSD_TEXTFILE_MAX] = '\0';   /* præcis maks. er tilladt */
    TEST_ASSERT_EQUAL(DRVUSBMSD_OK, DrvUsbmsd_WriteTextFile("/mnt/myDrive1/584_ACK.RTF", s_big));
    TEST_ASSERT_EQUAL_size_t(DRVUSBMSD_TEXTFILE_MAX, strlen(MockDrvUsbmsd_GetLastWrittenText()));
}

/* ===== Videreførsel til driveren ========================================= */

void test_RequestBusEnable_NaarDriveren(void)
{
    TEST_ASSERT_EQUAL_UINT32(0u, MockDrvUsbmsd_GetRequestBusEnableCount());
    SvcUsb_RequestBusEnable();
    TEST_ASSERT_EQUAL_UINT32(1u, MockDrvUsbmsd_GetRequestBusEnableCount());
}

void test_Tick_DriverAltidDriverensTick(void)
{
    for (uint32_t i = 1u; i <= 5u; ++i)
    {
        SvcUsb_Tick();
        TEST_ASSERT_EQUAL_UINT32(i, MockDrvUsbmsd_GetTickCount());
    }
}
int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_Init_ViderefoererDriverensAfvisning);
    RUN_TEST(test_UdenMount_LaeserAldrigKommandofilen);
    RUN_TEST(test_Mount_LaeserKommandofilenPraecisEnGang);
    RUN_TEST(test_Mount_LaeserDenAftalteSti);
    RUN_TEST(test_NytMount_LaeserIgen);
    RUN_TEST(test_TyveMountCyklusser_GiverPraecisEnLaesningHver);
    RUN_TEST(test_Init_NulstillerMountBogfoeringen);
    RUN_TEST(test_CRLFFil_EkkoesLinjeForLinjeUdenCR);
    RUN_TEST(test_LFFil_EkkoesPraecisSomCRLFFilen);
    RUN_TEST(test_SidsteLinjeUdenAfsluttendeLinjeskift_EkkoesOgsaa);
    RUN_TEST(test_TommeLinjer_Bevares);
    RUN_TEST(test_TomFil_GiverOverskriftMenIngenLinjer);
    RUN_TEST(test_ManglendeFil_GiverPraecisEnRenLinje);
    RUN_TEST(test_ForStorFil_AfvisesMedLogOgIngenLinjer);
    RUN_TEST(test_Laesefejl_LoggesOgGiverIngenLinjer);
    RUN_TEST(test_MountForsvandtFoerLaesningen_Logges);
    RUN_TEST(test_LaesefejlBlokererIkkeNaesteMount);
    RUN_TEST(test_Handler_FaarFilensSandeLaengde_OgsaaMedNulBytes);
    RUN_TEST(test_Handler_FaarFilteksten_OgAckSkrivesTilAftaltSti);
    RUN_TEST(test_Handler_EnGangPrMount);
    RUN_TEST(test_UdenHandler_IngenAckFil);
    RUN_TEST(test_Laesefejl_HandlerKaldesIkkeOgIngenAck);
    RUN_TEST(test_ManglendeKommandofil_IngenAck);
    RUN_TEST(test_UnmountMidtIProcess_LoggesOgGentagesIkke);
    RUN_TEST(test_AckSkrivefejl_Logges);
    RUN_TEST(test_Mount_FjernerGammelAckFoerKommandofilenLaeses);
    RUN_TEST(test_KommandofilenNaasIkke_GammelAckErFjernetOgIntetSkrives);
    RUN_TEST(test_IngenGammelAck_IngenLogOgBehandlingenFortsaetter);
    RUN_TEST(test_AckFjernelsesfejl_LoggesOgBehandlingenFortsaetter);
    RUN_TEST(test_UdenMountEllerMedLukketGate_FjernesIntet);
    RUN_TEST(test_GateLukket_IngenLaesning);
    RUN_TEST(test_MountUnderStarting_BehandlesFoerstNaarGatenAabner);
    RUN_TEST(test_Init_LukkerGatenOgFjernerHandleren);
    RUN_TEST(test_Behandlingstid_DaekkerHandlerOgAck);
    RUN_TEST(test_Behandlingstid_EnLinjePrBehandlingMedEgenVaerdi);
    RUN_TEST(test_Behandlingstid_MaalesOgsaaUdenKommandofil);
    RUN_TEST(test_Behandlingstid_OverlevesTidsWrap);
    RUN_TEST(test_Behandlingstid_IngenLinjeUdenBehandling);
    RUN_TEST(test_RequestBusEnable_NaarDriveren);
    RUN_TEST(test_Tick_DriverAltidDriverensTick);
    RUN_TEST(test_MockWriteTextFile_ForStorTekst_GiverTooLargeUdenAtTrunkere);
    return UNITY_END();
}
