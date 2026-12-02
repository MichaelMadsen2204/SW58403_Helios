/*
 * app_usbcmd.h — Application Layer: servicestickens kommandofil og kvittering (PRD §4.14, #16).
 *
 * Fortolker teksten fra 584_CMD.TXT og bygger teksten til 584_ACK.RTF. svc_usb ejer mount-
 * livscyklussen og fil-I/O og kender ingen kommandoer; dette modul registrerer sig som dens handler.
 * Mekanismen er [D333] app_usbcmd @ fe1787d (bænkbevist), mens titel og etiketter er Helios 1.0's
 * (app_usb_cmd.c:161-188, §9.56).
 *
 * Kommandoer (FR-1301, §9.55): FW, VOLTAGE=HIGH|LOW og BOOT. Ingen SN og ingen ERROR (§9.58), ingen
 * EEPROM-sletning og ingen fabriksreset. 1.0's VOLT, 1 og 0 er ikke med.
 * Parser-regler ([D333]): én kommando pr. linje; tomme linjer ignoreres, men tæller med i
 * linjenumrene; mellemrum og tab trimmes; der skelnes ikke mellem store og små bogstaver; `=` og `:`
 * gælder begge; en linje over APPUSBCMD_LINE_MAX tegn afvises. Hele filen parses, før noget udføres:
 * én ugyldig linje, en UTF-8-BOM eller en modstridende VOLTAGE giver STATUS: ERROR med linjenummer
 * og ingen sideeffekter. En tom fil giver "No commands found".
 *
 * Kvitteringen (FR-1302, §9.56) i [D333]'s rækkefølge med 1.0's tekster, CRLF hele vejen:
 *   titel (3 linjer) og en tom linje, FIRMWARE VERSION, VOLTAGE SETTING (den gemte værdi, §9.54),
 *   BOOT COUNTER (kun ved BOOT), en tom linje, STATUS: OK|ERROR, ved fejl ERROR: <første fejl> og
 *   ved et skift ACTION: Power-cycle required (§9.53). Ingen BOOTLOADER-linje før BTL 2.0 (#2).
 *
 * VOLTAGE skrives kun ved en ændring og slår igennem ved næste tænding; firmwaren resetter aldrig
 * selv (§9.53). Fejl under udførelsen står i kvitteringen, som er den eneste brugerflade (§10.6).
 *
 * Main-loop only (EEPROM over I²C2). Host-testet i test_app_usbcmd.c.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "svc/svc_power.h"

/* Længste tilladte kommandolinje efter trim (FR-1301: over 64 tegn afvises). */
#define APPUSBCMD_LINE_MAX   64u

typedef enum
{
    APPUSBCMD_OK = 0,
    APPUSBCMD_ERR_PERSIST,   /* boot-tælleren kunne ikke læses eller skrives */
} AppUsbcmd_Status_t;

/* Gem firmwareversionen til kvitteringen, og registrér AppUsbcmd_HandleCmdFile hos svc_usb.
 * fwVersion er firmwareVersion-teksten (1.0: app.h), som kompositionsroden giver; den skal leve
 * resten af boot'en. NULL giver "UNKNOWN" (hellere ukendt end forkert, SVC-007).
 * Forudsætning: SvcUsb_Init() er kaldt. */
void AppUsbcmd_Init(const char* fwVersion);

/* Handleren (SvcUsb_CmdHandler_t): parse alle cmdLen bytes af cmdText (en NUL i filen er et
 * ugyldigt tegn, ikke filens slutning), udfør, og skriv kvitteringsteksten (nul-termineret,
 * trunkeret til ackCap) i ack. */
void AppUsbcmd_HandleCmdFile(const char* cmdText, size_t cmdLen, char* ack, size_t ackCap);

/* Gaten (FR-1300, §9.52): kommandofilen behandles i RUNNING (fra ON7, til en OFF-sekvens starter) og
 * på AC-fault-skærmene (FR-108), hvor sticken skal kunne rette en forkert gemt spænding. Ikke under
 * opstart, sluk eller i standby. acFaultScreen er AppCore_IsAcFault() (#13). Kompositionsroden
 * sender resultatet videre til SvcUsb_SetProcessingAllowed hvert tick. */
bool AppUsbcmd_IsProcessingAllowed(SvcPower_State_t pwr, bool acFaultScreen);

/* Boot-tælleren (FR-1303, §9.40): øg tælleren én gang. Kaldes af kompositionsroden én gang pr.
 * godkendt tænding (AC godkendt og ingen boot-fejl), lige før tænd-sekvensen; ikke ved en AC-fejl.
 * Mekanismen er [D333] AppCore_IncrementBootCount (app_core.c:137-154); 1.0 havde den i
 * app_usb_cmd.c (APP_USB_CMD_OnPowerOnIncrement).
 *  - Kan tælleren ikke læses, skrives der ikke (APPUSBCMD_ERR_PERSIST), og opstarten fortsætter.
 *  - Ved SVCSETTINGS_BOOTCOUNT_MAX (0xFFFE) mætter den: ingen skrivning, APPUSBCMD_OK.
 *  - Fejler skrivningen, gives APPUSBCMD_ERR_PERSIST. */
AppUsbcmd_Status_t AppUsbcmd_IncrementBootCount(void);
