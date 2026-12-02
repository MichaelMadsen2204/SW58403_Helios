/*
 * app_usbcmd.c — servicestickens kommandofil: parser, udførelse og kvittering (se app_usbcmd.h).
 *
 * [D333] app_usbcmd.c @ fe1787d med Helios' tekster (§9.56) og uden ERROR, ERROR=CLEAR og
 * BOOTLOADER (§9.58, §9.56). Boot-tælleren er 16 bit (§9.40).
 *
 * To faser, adskilt med vilje: ParseAll samler hele filen i en AppUsbcmd_Request_t uden at røre noget;
 * først når den er gyldig, udfører Execute de skrivninger, den beder om. En ugyldig linje 40 kan
 * derfor ikke efterlade en ændret spænding fra linje 1 (FR-1301).
 */
#include "app_usbcmd.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app_core.h"
#include "svc/svc_usb.h"
#include "svc/svc_settings.h"
#include "cfg/cfg_product.h"

#define APPUSBCMD_ACK_STARS   "****************************************"

/* firmwareVersion, når kompositionsroden ikke har givet en (SVC-007: hellere ukendt end forkert). */
#define APPUSBCMD_FW_UNKNOWN  "UNKNOWN"

/* Erstatning for et ikke-printbart tegn (NUL, BOM-bytes, kontroltegn), når en fejllinje gengives i
   kvitteringen: filen er ren tekst, og teknikeren skal kunne se, at der står noget på linjen. */
#define APPUSBCMD_NONPRINT_CHAR   '?'

/* Hvad filen beder om. Udfyldt af ParseAll, udført af Execute. */
typedef struct
{
    uint32_t cmdCount;
    bool     boot;
    bool     voltageSet;
    uint8_t  voltage;      /* CFG_PRODUCT_VOLTAGE_HIGH/LOW, når voltageSet */
} AppUsbcmd_Request_t;

typedef enum
{
    APPUSBCMD_PARSE_OK = 0,
    APPUSBCMD_PARSE_EMPTY,       /* ingen kommandoer i filen */
    APPUSBCMD_PARSE_INVALID,     /* ukendt kommando eller ugyldig værdi */
    APPUSBCMD_PARSE_TOO_LONG,    /* linje over APPUSBCMD_LINE_MAX */
    APPUSBCMD_PARSE_CONFLICT,    /* VOLTAGE med to forskellige værdier */
} AppUsbcmd_ParseResult_t;

typedef struct
{
    AppUsbcmd_ParseResult_t result;
    uint32_t                line;                           /* 1-baseret linjenummer for fejlen */
    char                    text[APPUSBCMD_LINE_MAX + 1u];  /* den trimmede linje, ikke-printbare som '?' */
} AppUsbcmd_ParseError_t;

static const char* s_fwVersion = APPUSBCMD_FW_UNKNOWN;

/* ===== Små tekst-hjælpere ================================================= */

static bool IsBlank(char c)
{
    return (c == ' ') || (c == '\t');
}

/* Trim [*start, *start+*len) for mellemrum og tab i begge ender. */
static void Trim(const char** start, size_t* len)
{
    while ((*len > 0u) && IsBlank(**start))
    {
        ++(*start);
        --(*len);
    }
    while ((*len > 0u) && IsBlank((*start)[*len - 1u]))
    {
        --(*len);
    }
}

/* Sammenligning af [s, s+len) mod en konstant med store bogstaver, uden skel på store og små. */
static bool EqualsUpper(const char* s, size_t len, const char* upper)
{
    if (strlen(upper) != len)
    {
        return false;
    }
    for (size_t i = 0u; i < len; ++i)
    {
        if ((char)toupper((unsigned char)s[i]) != upper[i])
        {
            return false;
        }
    }
    return true;
}

/* Kopiér linjen til fejlteksten med ikke-printbare tegn erstattet (len <= APPUSBCMD_LINE_MAX). */
static void CopyPrintable(char* dst, const char* s, size_t len)
{
    for (size_t i = 0u; i < len; ++i)
    {
        dst[i] = isprint((unsigned char)s[i]) ? s[i] : APPUSBCMD_NONPRINT_CHAR;
    }
    dst[len] = '\0';
}

/* ===== Fase 1: parse ====================================================== */

/* Fortolk én trimmet, ikke-tom linje ind i req. En NUL eller anden ikke-printbar byte matcher
   ingen kommando og giver derfor APPUSBCMD_PARSE_INVALID. Det gælder også en UTF-8-BOM. */
static AppUsbcmd_ParseResult_t ParseLine(const char* s, size_t len, AppUsbcmd_Request_t* req)
{
    /* Første '=' eller ':' skiller nøgle fra værdi (de to gælder begge). Uden dem skiller første
       mellemrum eller tab, som i 1.0's parse_kv (v1.0 app_usb_cmd.c:87-96), så "VOLTAGE LOW" fra en
       1.0-skabelon virker. */
    size_t sep = 0u;
    while ((sep < len) && (s[sep] != '=') && (s[sep] != ':'))
    {
        ++sep;
    }
    if (sep == len)
    {
        sep = 0u;
        while ((sep < len) && !IsBlank(s[sep]))
        {
            ++sep;
        }
    }

    const char* key = s;
    size_t keyLen = sep;
    Trim(&key, &keyLen);

    const char* val = (sep < len) ? &s[sep + 1u] : s;
    size_t valLen = (sep < len) ? (len - sep - 1u) : 0u;
    Trim(&val, &valLen);

    /* FW og BOOT har ingen værdi. En tom værdi ("FW:", "BOOT=") er 1.0's skabelon og gælder; en
       værdi er en fejl, for hvad skulle den betyde? */
    if (valLen == 0u)
    {
        if (EqualsUpper(key, keyLen, "FW"))   { return APPUSBCMD_PARSE_OK; }   /* FW står altid i kvitteringen */
        if (EqualsUpper(key, keyLen, "BOOT")) { req->boot = true; return APPUSBCMD_PARSE_OK; }
        return APPUSBCMD_PARSE_INVALID;
    }

    if (EqualsUpper(key, keyLen, "VOLTAGE"))
    {
        uint8_t v;
        if (EqualsUpper(val, valLen, "HIGH"))     { v = CFG_PRODUCT_VOLTAGE_HIGH; }
        else if (EqualsUpper(val, valLen, "LOW")) { v = CFG_PRODUCT_VOLTAGE_LOW; }
        else                                      { return APPUSBCMD_PARSE_INVALID; }

        if (req->voltageSet && (req->voltage != v))
        {
            return APPUSBCMD_PARSE_CONFLICT;   /* hvilken af dem mente brugeren? Gæt ikke. */
        }
        req->voltageSet = true;
        req->voltage = v;
        return APPUSBCMD_PARSE_OK;
    }
    return APPUSBCMD_PARSE_INVALID;
}

/* Gå hele filen igennem, alle textLen bytes, også efter en NUL (ellers ville en NUL afkorte filen
   tavst og omgå "hel fil eller intet"). Stopper ved første fejl og rører intet uden for req/err. */
static void ParseAll(const char* text, size_t textLen, AppUsbcmd_Request_t* req, AppUsbcmd_ParseError_t* err)
{
    memset(req, 0, sizeof *req);
    memset(err, 0, sizeof *err);

    const char* p = text;
    const char* const end = &text[textLen];
    uint32_t lineNo = 0u;
    while (p < end)
    {
        ++lineNo;
        const char* eol = p;
        while ((eol < end) && (*eol != '\n'))
        {
            ++eol;
        }

        const char* s = p;
        size_t len = (size_t)(eol - p);
        if ((len > 0u) && (s[len - 1u] == '\r'))
        {
            --len;
        }
        Trim(&s, &len);

        /* Kommentarlinjer ('#' eller ';' som første tegn) ignoreres som i 1.0 (parse_kv), uanset
           længde. De tæller med i linjenumrene, men ikke som kommandoer. */
        const bool isComment = (len > 0u) && ((s[0] == '#') || (s[0] == ';'));

        if ((len > 0u) && !isComment)
        {
            AppUsbcmd_ParseResult_t r = APPUSBCMD_PARSE_TOO_LONG;
            err->text[0] = '\0';   /* TOO_LONG må ikke arve forrige linjes tekst */
            if (len <= APPUSBCMD_LINE_MAX)
            {
                CopyPrintable(err->text, s, len);
                r = ParseLine(s, len, req);
            }
            if (r != APPUSBCMD_PARSE_OK)
            {
                err->result = r;
                err->line = lineNo;
                return;
            }
            ++req->cmdCount;
        }

        if (eol == end)
        {
            break;   /* sidste linje uden afsluttende linjeskift er behandlet */
        }
        p = eol + 1;
    }

    if (req->cmdCount == 0u)
    {
        err->result = APPUSBCMD_PARSE_EMPTY;
    }
}

/* ===== Kvitteringsbygger ================================================== */

typedef struct
{
    char*  buf;
    size_t cap;
    size_t pos;
} AppUsbcmd_Ack_t;

/* Tilføj formateret tekst; trunkerer stille ved cap (bufferen er altid nul-termineret). */
static void Appendf(AppUsbcmd_Ack_t* a, const char* fmt, ...)
{
    if ((a->cap == 0u) || (a->pos >= (a->cap - 1u)))
    {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(&a->buf[a->pos], a->cap - a->pos, fmt, ap);
    va_end(ap);
    if (n > 0)
    {
        const size_t room = a->cap - 1u - a->pos;
        a->pos += ((size_t)n < room) ? (size_t)n : room;
    }
}

static const char* VoltageLabel(uint8_t v)
{
    if (v == CFG_PRODUCT_VOLTAGE_HIGH)          { return "HIGH"; }
    if (v == CFG_PRODUCT_VOLTAGE_LOW)           { return "LOW"; }
    if (v == CFG_PRODUCT_VOLTAGE_UNPROGRAMMED)  { return "UNPROGRAMMED"; }
    return NULL;
}

/* Titel, FIRMWARE VERSION og VOLTAGE SETTING (den gemte værdi efter en eventuel skrivning, §9.54).
   Returnerer false ved læsefejl. */
static bool AppendHeader(AppUsbcmd_Ack_t* a)
{
    Appendf(a, APPUSBCMD_ACK_STARS "\r\n" CFG_PRODUCT_ACK_TITLE_LINE "\r\n" APPUSBCMD_ACK_STARS "\r\n\r\n");
    Appendf(a, "FIRMWARE VERSION: %s\r\n", s_fwVersion);

    uint8_t stored = CFG_PRODUCT_VOLTAGE_UNPROGRAMMED;
    if (SvcSettings_LoadVoltageSetting(&stored) != SVCSETTINGS_OK)
    {
        Appendf(a, "VOLTAGE SETTING: READ ERROR\r\n");
        return false;
    }
    const char* label = VoltageLabel(stored);
    if (label != NULL)
    {
        Appendf(a, "VOLTAGE SETTING: %s\r\n", label);
    }
    else
    {
        Appendf(a, "VOLTAGE SETTING: UNKNOWN (0x%02X)\r\n", (unsigned)stored);
    }
    return true;
}

/* ===== Fase 2: udfør ====================================================== */

/* Udfør skrivningerne. Returnerer NULL ved succes, ellers en beskrivelse af fejlen. Det, der kan
   afgøres på forhånd (læsningen af den gemte spænding), afgøres før første skrivning (§9.54). */
static const char* Execute(const AppUsbcmd_Request_t* req, bool* voltageChanged)
{
    *voltageChanged = false;

    uint8_t stored = CFG_PRODUCT_VOLTAGE_UNPROGRAMMED;
    if (req->voltageSet && (SvcSettings_LoadVoltageSetting(&stored) != SVCSETTINGS_OK))
    {
        return "EEPROM read failed: VOLTAGE";
    }
    if (req->voltageSet && (stored != req->voltage))   /* kun ved ændring: intet slid, ingen unødig power-cycle */
    {
        if (SvcSettings_SaveVoltageSetting(req->voltage) != SVCSETTINGS_OK)
        {
            return "EEPROM write failed: VOLTAGE";
        }
        /* Læs tilbage (SVC-004): kvitteringen må aldrig sige en værdi, der ikke er gemt. En celle,
           der melder OK uden at tage imod data, giver ERROR, og headeren viser den læste værdi. */
        uint8_t readBack = CFG_PRODUCT_VOLTAGE_UNPROGRAMMED;
        if ((SvcSettings_LoadVoltageSetting(&readBack) != SVCSETTINGS_OK) || (readBack != req->voltage))
        {
            return "EEPROM verify failed: VOLTAGE";
        }
        *voltageChanged = true;
    }
    return NULL;
}

/* ===== API ================================================================ */

/* Parsefejl: intet er udført. Headeren viser stadig den gemte tilstand, så teknikeren ser, hvad
   der står. */
static void AppendParseError(AppUsbcmd_Ack_t* a, const AppUsbcmd_ParseError_t* perr)
{
    (void)AppendHeader(a);   /* best-effort: en læsefejl vises i VOLTAGE-linjen; STATUS er ERROR uanset */
    Appendf(a, "\r\nSTATUS: ERROR\r\n");
    switch (perr->result)
    {
        case APPUSBCMD_PARSE_EMPTY:
            Appendf(a, "ERROR: No commands found\r\n");
            break;
        case APPUSBCMD_PARSE_TOO_LONG:
            Appendf(a, "ERROR: Line too long at line %lu\r\n", (unsigned long)perr->line);
            break;
        case APPUSBCMD_PARSE_CONFLICT:
            Appendf(a, "ERROR: Conflicting VOLTAGE at line %lu\r\n", (unsigned long)perr->line);
            break;
        case APPUSBCMD_PARSE_OK:   /* kaldes kun ved fejl */
        case APPUSBCMD_PARSE_INVALID:
        default:
            Appendf(a, "ERROR: Invalid command at line %lu: %s\r\n", (unsigned long)perr->line, perr->text);
            break;
    }
}

void AppUsbcmd_HandleCmdFile(const char* cmdText, size_t cmdLen, char* ack, size_t ackCap)
{
    if ((ack == NULL) || (ackCap == 0u))
    {
        return;   /* ingen-fejlsti: svc_usb giver altid sin egen statiske buffer */
    }
    ack[0] = '\0';
    AppUsbcmd_Ack_t a = { ack, ackCap, 0u };

    AppUsbcmd_Request_t req;
    AppUsbcmd_ParseError_t perr;
    ParseAll((cmdText != NULL) ? cmdText : "", (cmdText != NULL) ? cmdLen : 0u, &req, &perr);

    if (perr.result != APPUSBCMD_PARSE_OK)
    {
        AppendParseError(&a, &perr);
        return;
    }

    bool voltageChanged = false;
    const char* failure = Execute(&req, &voltageChanged);

    if (!AppendHeader(&a) && (failure == NULL))
    {
        failure = "EEPROM read failed: VOLTAGE";
    }
    if (req.boot)
    {
        uint16_t count = 0u;
        if (SvcSettings_LoadBootCount(&count) == SVCSETTINGS_OK)
        {
            Appendf(&a, "BOOT COUNTER: %u\r\n", (unsigned)count);
        }
        else
        {
            Appendf(&a, "BOOT COUNTER: READ ERROR\r\n");
            if (failure == NULL) { failure = "EEPROM read failed: BOOT"; }
        }
    }

    if (failure == NULL)
    {
        Appendf(&a, "\r\nSTATUS: OK\r\n");
    }
    else
    {
        Appendf(&a, "\r\nSTATUS: ERROR\r\nERROR: %s\r\n", failure);
    }
    if (voltageChanged)
    {
        /* Værdien slår først igennem ved næste tænding (FR-108, FR-111). Intet reset herfra (§9.53).
           Accepteret undtagelse (review af PR #47, punkt 3): står app_core på fejlskærmen for ulæselig
           setting og har gentjekket endnu ikke læst EEPROM igen, læser det den nye værdi og laver
           reset, når den matcher nettet (test_AcFaultUnreadable_StickVoltageFoerGentjek_GiverSelvReset).
           Er EEPROM først læst igen, bruges den læste værdi, og der kommer intet selv-reset. */
        Appendf(&a, "ACTION: Power-cycle required\r\n");
    }
}

void AppUsbcmd_Init(const char* fwVersion)
{
    s_fwVersion = (fwVersion != NULL) ? fwVersion : APPUSBCMD_FW_UNKNOWN;
    SvcUsb_RegisterCmdHandler(AppUsbcmd_HandleCmdFile);
}

bool AppUsbcmd_IsProcessingAllowed(SvcPower_State_t pwr)
{
    return (pwr == SVCPOWER_RUNNING) || AppCore_IsAcFault();
}
