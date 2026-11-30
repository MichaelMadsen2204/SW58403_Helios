/*
 * drv_dbglog.h — fritekst-kontakten: fri udviklertekst på UART1, kun når den er tændt (Hardware
 * Layer, tværgående diagnostisk udgang, CONVENTIONS §1 "Tværgående primitiver"; PRD §9.44).
 *
 * Ét sted, hvor al fri tekst ([BOOT], [WDT], [UART], [I2C2] ...) går ud, så `$D:00;`/`$D:01;`
 * (app_uartcmd) kan tie den. Kvitteringer og statuslinjer (`#..;`) og 1.0's fejlsvar går IKKE
 * herigennem og påvirkes aldrig af kontakten (FR-1200, §10.5). Begge strømme deler UART1, som ejes
 * af drv_uart1. Mekanismen er [D333]'s (`drv_dbglog.h` @ fe1787d, #224, #304).
 *
 * Udgangen er bundet (drv_uart1's pr.-byte-timeout) og kan ikke hænge opstarten (PRD §9.44). Må
 * kaldes fra Hardware, Service og Application Layer samt app.c, aldrig fra GUI og aldrig fra ISR.
 * Må aldrig bruges som fangst-mekanisme (§6). Host-testet mod mock_drv_uart1 (test_drv_dbglog).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Kontaktens starttilstand. Kaldes kun fra app.c. Helios: tændt ved boot, ellers kan [BOOT] aldrig
 * ses (PRD §9.44, HIL-003). Kontakten er ikke persistent. */
void DrvDbglog_Init(bool enabledDefault);

/* Kontakten. SetEnabled kaldes kun fra `$D` i app_uartcmd. IsEnabled bruges kun til kvitteringen
 * `#D:xx;`, aldrig til at forgrene funktionel adfærd (CONVENTIONS §1). */
void DrvDbglog_SetEnabled(bool enabled);
bool DrvDbglog_IsEnabled(void);

/* Skriv en nul-termineret streng, kun når kontakten er tændt. NULL ignoreres. Ingen returkode: en
 * trace, der ikke kom ud, er ikke en fejl i produktet (§6). */
void DrvDbglog_Puts(const char* s);

/* Tal-formatering til loglinjer (#304 i [D333]). Rene formatterere uden printf. Skriver
 * nul-termineret tekst i dst og returnerer antal tegn uden '\0'. Er cap for lille til hele tallet
 * + '\0', skrives "" og 0 returneres: et afkortet tal er en falsk aflæsning. NULL dst eller cap 0
 * giver 0. Ikke gated af kontakten. */
#define DRVDBGLOG_U32_DEC_DIGITS   10u   /* UINT32_MAX = 4294967295 */
#define DRVDBGLOG_HEX32_LEN        10u   /* "0x" + 8 hex-cifre, fast bredde */
size_t DrvDbglog_FormatU32(char* dst, size_t cap, uint32_t v);     /* decimal, ingen foranstillede nuller */
size_t DrvDbglog_FormatHex32(char* dst, size_t cap, uint32_t v);   /* "0x" + 8 store hex-cifre */
