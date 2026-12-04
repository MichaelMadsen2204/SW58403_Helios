/*
 * app_uartfmt.h — linjeformaterne på UART-testinterfacet (Application Layer, PRD §4.12).
 *
 * Rene, tilstandsløse formatterere for kvitteringer, statuslinjer, boot-linjen og 1.0's tekster
 * (#11: "Resultat- og hændelseslinjer som rene formatter-funktioner"). Ingen printf: boot-linjen
 * skrives, før noget andet kan hænge (FR-1202), og tal formateres af drv_dbglog's primitiv.
 *
 * Kontrakt for alle Format-funktioner (som DrvDbglog_FormatU32): skriver nul-termineret tekst i dst
 * og returnerer antal tegn uden '\0'. Er cap for lille til HELE linjen + '\0', skrives "" og 0
 * returneres, for en afkortet kvittering er en falsk aflæsning. NULL dst eller cap 0 giver 0.
 * Hvor en tekstparameter er NULL, gives "" og 0.
 *
 * Linjeslut er "\r\n" overalt, som 1.0 (`uart_control.c:282`).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "svc/svc_system.h"   /* SvcSystem_ResetCause_t */

/* 1.0's fejlsvar (PRD §10.5, `uart_control.c:334`, `:483`). Går ikke gennem fritekst-kontakten. */
#define APPUARTFMT_TEXT_READ_ERROR    "uart read error\r\n"
#define APPUARTFMT_TEXT_PARSE_ERROR   "uart parse error\r\n"

/* Antal SN-cifre efter præfikset (`Screen_SN_Setup.c`, createSN: tusinder, hundreder, tiere, enere). */
#define APPUARTFMT_SN_DIGITS          4u

/* Plads, der altid rækker til en kvittering, statuslinje, fejlsvar og rx-fejl-linjen. */
#define APPUARTFMT_LINE_CAP           48u

/* "#<c>:<vv>;\r\n" med mindst to decimale cifre (`%02d`, `uart_control.c:282`). FR-1200. */
size_t AppUartfmt_FormatAck(char* dst, size_t cap, char cmd, uint8_t value);

/* "#<c>:<XX>;\r\n" med to store hex-cifre (`$C`, PRD §6: `%02X` som [D333]). */
size_t AppUartfmt_FormatAckHex(char* dst, size_t cap, char cmd, uint8_t value);

/* FR-1201: "#0:01;\r\n" når tændsekvensen er færdig, "#0:00;\r\n" ved sluk. */
size_t AppUartfmt_FormatPowerStatus(char* dst, size_t cap, bool on);

/* FR-1202: "[BOOT] <CFG_PRODUCT_NAME> <fw>  build <date> <time>\r\n" (to mellemrum før "build"). fw er
 * versionsteksten: firmwareVersion i en release, og med testmærke i et testbyg, fx
 * "2.0 (test 0.431 0123abc+)". date og time er __DATE__ og __TIME__. Går gennem fritekst-kontakten. */
size_t AppUartfmt_FormatBootLine(char* dst, size_t cap, const char* fw, const char* date,
                                 const char* time);

/* FR-1202, §4.12: efter en watchdog-reset følger denne linje reset-linjen ([D333] NFR-013). */
#define APPUARTFMT_TEXT_WDT_REBOOT    "[WDT] watchdog-reboot\r\n"

/* Plads, der altid rækker til reset-linjen (den længste årsagstekst og 8 hex-cifre). */
#define APPUARTFMT_RESET_LINE_CAP     48u

/* §4.1, §4.12: "[BOOT] reset RCON=0x<8 store hex-cifre> (<årsag>)\r\n". Årsagen er "watchdog",
 * "deep sleep", "POR", "MCLR", "software" eller "ukendt" (også for en ugyldig værdi). Den rå RCON
 * vises altid, for tolkningen er ikke bænkbevist (BNK-04). Går gennem fritekst-kontakten. */
size_t AppUartfmt_FormatResetLine(char* dst, size_t cap, uint32_t rcon, SvcSystem_ResetCause_t cause);

/* `$8:00;`: "<fw>  -  Voltage Setting = High\r\n" eller "... = Low\r\n" (`uart_control.c:421-422`). */
size_t AppUartfmt_FormatFwLine(char* dst, size_t cap, const char* fw, bool voltageHigh);

/* `$9:00;` og `$S`: "SN: <CFG_PRODUCT_SN_PREFIX><d0><d1><d2><d3>\r\n" (createSN,
 * `uart_control.c:432`). Hvert ciffer skal være 0–9; ellers gives "" og 0. */
size_t AppUartfmt_FormatSerialLine(char* dst, size_t cap, const uint8_t digits[APPUARTFMT_SN_DIGITS]);

/* "uart unknown command '<c>'\r\n" (PRD §10.5, `uart_control.c:477`). */
size_t AppUartfmt_FormatUnknownCmd(char* dst, size_t cap, char cmd);

/* "[UART] rx-fejl <n>\r\n" (PRD §6, §9.46). Fri tekst gennem kontakten. */
size_t AppUartfmt_FormatRxErrorLine(char* dst, size_t cap, uint32_t n);
