/*
 * svc_usb.h — Service Layer: USB-servicestickens transport (PRD §4.14, FR-1300, FR-1302, #16).
 *
 * Mekanismen er [D333] svc_usb @ fe1787d (bænkbevist 2026-10-23 og 2026-11-03). Filnavnene er
 * Helios 1.0's: 584_CMD.TXT læses, og 584_ACK.RTF skrives (app_usb_cmd.c:40-41).
 *
 * Servicen ejer mount-livscyklussen og fil-I/O og kender ingen kommandoer. Ved hvert nyt mount, og
 * kun når gaten er åben:
 *   1. fjernes en gammel 584_ACK.RTF, før kommandofilen læses (PRD §9.57, [D333] #417),
 *   2. læses 584_CMD.TXT (højst 1 KB), og linjerne ekkoes til fritekst-kontakten (§9.44),
 *   3. får den registrerede handler (app_usbcmd) teksten og bygger kvitteringen, og
 *   4. skrives kvitteringen med fjern, opret, skriv og luk.
 * Et mount, der sker, mens gaten er lukket (opstart, sluk, standby), venter og behandles én gang,
 * når gaten åbner (§9.52). Hele behandlingen sker i ét tick, og varigheden logges som
 * "[USB] behandling <N> ms" (FR-1300: bevises igen på Helios' bænk). Loglinjen er bænkdiagnostik
 * og har bevidst ingen getter (CONVENTIONS §6).
 *
 * Ikke her endnu (#23, target): [D333]'s DDR-genkalibrering efter USB-PHY-starten og den tilhørende
 * omtegnings-anmodning, VBUS-overvågningen (FR-1304) og selve drv_usbmsd.c.
 *
 * Kun main-loop. Host-testet mod mock_drv_usbmsd, mock_drv_dbglog og mock_drv_time (test_svc_usb).
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum
{
    SVCUSB_OK = 0,
    SVCUSB_ERR_HOST,   /* USB-host-laget afviste handler-registreringen (se SvcUsb_Init) */
} SvcUsb_Status_t;

/* Kommandofil-handleren: får kommandofilens tekst og sande længde (cmdText[cmdLen] == NUL, men
 * filen kan selv rumme NUL-bytes) og skriver kvitteringsteksten (nul-termineret, højst ackCap inkl.
 * NUL). void, fordi handlerens fejl er kvitteringsteksten, som er den eneste brugerflade (§10.6). */
typedef void (*SvcUsb_CmdHandler_t)(const char* cmdText, size_t cmdLen, char* ack, size_t ackCap);

/* Registrér USB- og filsystem-handlers, og nulstil politik-tilstanden: ingen handler, gaten lukket,
 * ingen mount behandlet. SVCUSB_ERR_HOST: host-event-flagene tabes for resten af boot'en; bussen
 * kan stadig enables, og mount/unmount kommer via SYS_FS. */
SvcUsb_Status_t SvcUsb_Init(void);

/* Bed om, at bussen enables. Kaldes på første main-loop-tick. VBUS er altid tændt (FR-1300). */
void SvcUsb_RequestBusEnable(void);

/* Main-loop only: driv driveren, og behandl et nyt mount, hvis gaten er åben. */
void SvcUsb_Tick(void);

/* Registrér handleren (NULL = ingen: filen ekkoes kun, og der skrives ingen kvittering). Init
 * rydder den. */
void SvcUsb_RegisterCmdHandler(SvcUsb_CmdHandler_t handler);

/* Må et nyt mount behandles nu? Sættes af kompositionsroden hvert tick ud fra
 * AppUsbcmd_IsProcessingAllowed (gaten ligger i Application Layer, NFR-015). Et mount, der sker,
 * mens det ikke er tilladt, forbruges ikke og behandles først, når det bliver tilladt. Init sætter
 * false. */
void SvcUsb_SetProcessingAllowed(bool allowed);
