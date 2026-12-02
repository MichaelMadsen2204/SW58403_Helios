/*
 * svc_usb.c — USB-servicestickens transport (se svc_usb.h).
 *
 * [D333] svc_usb.c @ fe1787d med Helios' filnavne og uden DDR-kanten (#23). Kommentarerne om
 * fejlvejene er [D333]'s, og issue-numrene i dem (#2xx, #4xx) er [D333]'s.
 */
#include "svc_usb.h"

#include <stddef.h>

#include "drv/drv_usbmsd.h"
#include "drv/drv_dbglog.h"   /* tværgående diagnostisk udgang, jf. CONVENTIONS §1 */
#include "drv/drv_time.h"

/* Filnavnene er Helios 1.0's (app_usb_cmd.c:40-41, PRD §4.14) og kontrakten mod servicevejledningen.
   Stien sættes sammen på compile-time af driverens mountnavn, så mountnavnet kun står ét sted. */
#define SVCUSB_CMDFILE_NAME   "584_CMD.TXT"
#define SVCUSB_CMDFILE_PATH   DRVUSBMSD_MOUNT_PATH "/" SVCUSB_CMDFILE_NAME
#define SVCUSB_ACKFILE_NAME   "584_ACK.RTF"
#define SVCUSB_ACKFILE_PATH   DRVUSBMSD_MOUNT_PATH "/" SVCUSB_ACKFILE_NAME

/* Præfiks på hver ekkoet linje, så kommandofilens indhold kan skelnes fra servicens egne
   [USB]-linjer i en UART-log, hvor også $..;-protokollen løber. */
#define SVCUSB_ECHO_PREFIX    "[USB] > "

/* Den mount-generation, der sidst blev behandlet. Driveren tæller sin op ved hvert mount; er de to
   forskellige, sidder der en ny stick. Et bool-flag kunne ikke skelne "samme stick stadig i" fra
   "trukket ud og sat i igen" inden for ét tick. */
static uint32_t s_lastMountGen;

/* Kommandofilens tekst. Statisk, ikke på stakken: 1 KB i et superloop-tick ville være uforsvarligt.
   Plads til nul-terminatoren oven i driverens maksimum. */
static char s_cmdText[DRVUSBMSD_TEXTFILE_MAX + 1u];

/* Kvitteringsteksten, som handleren bygger. Statisk af samme grund; driveren kopierer den selv til
   sin USB_ALIGN-buffer. Fejlkanal (CONVENTIONS §6, "produceret artefakt"): handlerens fejl står i
   denne tekst, så den må ikke kunne trunkeres væk. Worst case for app_usbcmd er under 400 B (titel
   3 × 42, FIRMWARE VERSION, VOLTAGE SETTING, BOOT COUNTER, STATUS, en ERROR-linje med højst
   APPUSBCMD_LINE_MAX tegn, ACTION), godt under de 1 KB. */
static char s_ackText[DRVUSBMSD_TEXTFILE_MAX + 1u];

static SvcUsb_CmdHandler_t s_handler;
static bool                s_processingAllowed;

/* "[USB] behandling " + decimaltal + " ms\r\n" + NUL (de to sizeof'er giver én byte i overskud). */
#define SVCUSB_PROCESS_LOG_PREFIX  "[USB] behandling "
#define SVCUSB_PROCESS_LOG_SUFFIX  " ms\r\n"
#define SVCUSB_PROCESS_LOG_CAP     (sizeof(SVCUSB_PROCESS_LOG_PREFIX) + DRVDBGLOG_U32_DEC_DIGITS \
                                    + sizeof(SVCUSB_PROCESS_LOG_SUFFIX))

SvcUsb_Status_t SvcUsb_Init(void)
{
    s_lastMountGen = 0u;
    s_cmdText[0] = '\0';
    s_ackText[0] = '\0';
    s_handler = NULL;
    s_processingAllowed = false;

    if (DrvUsbmsd_Init() != DRVUSBMSD_OK)
    {
        /* accepteret-tab: eneste fejlmode er, at USB-host-laget afviser handler-registreringen; så
           tabes host-event-flagene for resten af boot'en, uden fangst (loglinjen er en trace, ikke en
           fangst, §1/§6). Tabet er afgrænset: bussen enables stadig, og mount/unmount kommer via
           SYS_FS-handleren, som ikke kan afvises. */
        DrvDbglog_Puts("[USB] host handler-registrering afvist\r\n");
        return SVCUSB_ERR_HOST;
    }
    return SVCUSB_OK;
}

void SvcUsb_RequestBusEnable(void)
{
    DrvUsbmsd_RequestBusEnable();
}

void SvcUsb_RegisterCmdHandler(SvcUsb_CmdHandler_t handler)
{
    s_handler = handler;
}

void SvcUsb_SetProcessingAllowed(bool allowed)
{
    s_processingAllowed = allowed;
}

/* Kør handleren og skriv kvitteringen. Kun kaldt, når kommandofilen blev læst OK (cmdLen bytes). */
static void WriteAck(size_t cmdLen)
{
    s_ackText[0] = '\0';
    s_handler(s_cmdText, cmdLen, s_ackText, sizeof s_ackText);

    /* accepteret-tab: en fejlet skrivning af kvitteringen ender kun i loggen (§10.6, [D333] #253).
       Kommandoerne er udført (handleren har kørt). Afgrænset efter §6's tre spærrer: én skrivning
       pr. mount (intet akkumulerer), ingen relæ- eller shadow-tilstand og ingen display-flade at
       miste. Fjern før opret gør, at sticken står uden kvittering (bænkbevist i [D333]); symptomet
       er ingen 584_ACK.RTF (§9.57). Restrisiko: fejler både fjernelserne (ProcessNewMount's og
       WriteTextFile's) og oprettelsen, ligger en gammel kvittering tilbage og kan vise STATUS: OK. */
    switch (DrvUsbmsd_WriteTextFile(SVCUSB_ACKFILE_PATH, s_ackText))
    {
        case DRVUSBMSD_OK:
            DrvDbglog_Puts("[USB] " SVCUSB_ACKFILE_NAME " skrevet\r\n");
            break;
        case DRVUSBMSD_ERR_NOT_MOUNTED:
            /* Sticken trukket mellem læsning og skrivning ("unmount midt i behandlingen"). */
            DrvDbglog_Puts("[USB] " SVCUSB_ACKFILE_NAME ": ingen mount\r\n");
            break;
        case DRVUSBMSD_ERR_TOO_LARGE:
        case DRVUSBMSD_ERR_IO:
        case DRVUSBMSD_ERR_PARAM:
        case DRVUSBMSD_ERR_HOST:
        case DRVUSBMSD_ERR_NO_FILE:
        default:
            DrvDbglog_Puts("[USB] " SVCUSB_ACKFILE_NAME " skrivefejl\r\n");
            break;
    }
}

/* Ekko af kommandofilen, linje for linje. Teksten deles op på stedet (bufferen er servicens egen og
   genlæses ved næste mount), så der hverken skal bruges en linjebuffer på stakken eller sættes en
   øvre linjelængde her; parseren i app_usbcmd afviser for lange linjer. CRLF og LF giver samme
   udskrift. En NUL i filen afslutter ekkoet (det er kun en trace); handleren får den sande længde og
   afviser linjen selv. */
static void EchoLines(char* text)
{
    char* p = text;
    while (*p != '\0')
    {
        char* eol = p;
        while ((*eol != '\0') && (*eol != '\n'))
        {
            ++eol;
        }
        const bool moreLines = (*eol == '\n');

        char* end = eol;
        if ((end > p) && (end[-1] == '\r'))
        {
            --end;   /* filens eget CR med ud ville give "\r\r\n" på terminalen */
        }

        const char saved = *end;
        *end = '\0';
        DrvDbglog_Puts(SVCUSB_ECHO_PREFIX);
        DrvDbglog_Puts(p);
        DrvDbglog_Puts("\r\n");
        *end = saved;

        if (!moreLines)
        {
            break;   /* sidste linje uden afsluttende linjeskift må ikke tabes */
        }
        p = eol + 1;
    }
}

/* Én samlet linje, sendt som ét Puts (drv_dbglog-kontrakten). */
static void LogProcessMs(uint32_t ms)
{
    char line[SVCUSB_PROCESS_LOG_CAP];
    size_t pos = 0u;
    for (const char* p = SVCUSB_PROCESS_LOG_PREFIX; *p != '\0'; ++p) { line[pos++] = *p; }
    pos += DrvDbglog_FormatU32(&line[pos], sizeof line - pos, ms);
    for (const char* p = SVCUSB_PROCESS_LOG_SUFFIX; *p != '\0'; ++p) { line[pos++] = *p; }
    line[pos] = '\0';
    DrvDbglog_Puts(line);
}

/* Behandl kommandofilen, hvis der er kommet en ny stick siden sidst, og gaten er åben. */
static void ProcessNewMount(void)
{
    const uint32_t gen = DrvUsbmsd_MountGeneration();
    if (gen == s_lastMountGen)
    {
        return;
    }
    if (!s_processingAllowed)
    {
        /* Gaten er lukket (opstart, sluk, standby, §9.52). Mountet forbruges ikke; det behandles,
           når gaten åbner. Ingen SYS_FS-tur imens. */
        return;
    }
    /* Mountet er brugt op her, før læsningen, også hvis den fejler. Ellers ville en stick uden
       læsbar 584_CMD.TXT blive forsøgt igen hvert tick, og hvert forsøg er en blokerende SYS_FS-tur
       i en superloop, der skal nå at strobe watchdoggen. */
    s_lastMountGen = gen;

    /* Mål hele behandlingen: den sker i ét tick og er dermed et stræk uden watchdog-strobe og uden
       fejlpoll (FR-1300). Unsigned subtraktion overlever DrvTime_NowMs' wrap. */
    const uint32_t t0 = DrvTime_NowMs();

    /* En 584_ACK.RTF fra en tidligere kørsel, måske fra en anden Helios med samme stick, fjernes,
       før kommandofilen læses (§9.57). Når kørslen ikke frem til en ny kvittering (læsefejl, for
       stor fil, ingen kommandofil, skrivefejl), står sticken uden kvittering i stedet for med en
       gammel STATUS: OK, der ligner svaret (CONVENTIONS §6 spærre 3). Behandlingen fortsætter
       uanset udfaldet: WriteAck fjerner selv igen, og oprettelsen afgør dens udfald. */
    switch (DrvUsbmsd_RemoveFile(SVCUSB_ACKFILE_PATH))
    {
        case DRVUSBMSD_OK:
        case DRVUSBMSD_ERR_NO_FILE:      /* det normale for enhver stick uden kvittering */
        case DRVUSBMSD_ERR_NOT_MOUNTED:  /* læsningen nedenfor melder det selv */
            break;
        case DRVUSBMSD_ERR_IO:
        case DRVUSBMSD_ERR_PARAM:
        case DRVUSBMSD_ERR_TOO_LARGE:
        case DRVUSBMSD_ERR_HOST:
        default:
            /* accepteret-tab: den gamle kvittering kan blive liggende. Ingen fangst, hvis også resten
               af kørslen fejler (dobbeltfejl); så kan dens STATUS: OK forveksles med svaret. Lykkes
               WriteAck, er den overskrevet. Afgrænset efter de tre spærrer: én fjernelse pr. mount,
               ingen relæ- eller shadow-tilstand og ingen display-flade for USB (§10.6). */
            DrvDbglog_Puts("[USB] gammel " SVCUSB_ACKFILE_NAME " kunne ikke fjernes\r\n");
            break;
    }

    size_t len = 0u;
    const DrvUsbmsd_Status_t st =
        DrvUsbmsd_ReadTextFile(SVCUSB_CMDFILE_PATH, s_cmdText, sizeof s_cmdText, &len);

    /* accepteret-tab: udfaldet ender kun i loggen, og en trace er ikke en fangst (§6 krav 2, §10.6).
       Afgrænset efter de tre spærrer: én læsning pr. mount, ingen relæ- eller shadow-tilstand og
       ingen display-flade for USB. Symptom for teknikeren: en ulæselig eller for stor kommandofil
       efterlader sticken uden 584_ACK.RTF (§9.57). Restrisiko: kun ved dobbeltfejl (også
       fjernelsen fejlede) kan en gammel kvittering blive liggende. SvcUsb_Tick har ingen kalder, der
       kunne handle på en statuskode. */
    switch (st)
    {
        case DRVUSBMSD_OK:
            DrvDbglog_Puts("[USB] " SVCUSB_CMDFILE_NAME ":\r\n");
            EchoLines(s_cmdText);
            if (s_handler != NULL)
            {
                WriteAck(len);
            }
            break;

        case DRVUSBMSD_ERR_NO_FILE:
            /* Det normale for enhver anden stick (musik, bootloader): én ren linje (§9.57). */
            DrvDbglog_Puts("[USB] no " SVCUSB_CMDFILE_NAME "\r\n");
            break;

        case DRVUSBMSD_ERR_TOO_LARGE:
            DrvDbglog_Puts("[USB] " SVCUSB_CMDFILE_NAME " for stor - afvist\r\n");
            break;

        case DRVUSBMSD_ERR_NOT_MOUNTED:
            /* Sticken trukket i samme tick, som mountet blev behandlet. */
            DrvDbglog_Puts("[USB] " SVCUSB_CMDFILE_NAME ": ingen mount\r\n");
            break;

        case DRVUSBMSD_ERR_IO:
        case DRVUSBMSD_ERR_PARAM:
        case DRVUSBMSD_ERR_HOST:
        default:
            DrvDbglog_Puts("[USB] " SVCUSB_CMDFILE_NAME " laesefejl\r\n");
            break;
    }

    LogProcessMs(DrvTime_NowMs() - t0);
}

void SvcUsb_Tick(void)
{
    DrvUsbmsd_Tick();

    /* Efter DrvUsbmsd_Tick: et mount fra netop dette tick er allerede bogført i driveren. */
    ProcessNewMount();
}
