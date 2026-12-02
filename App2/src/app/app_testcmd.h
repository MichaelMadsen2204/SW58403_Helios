/*
 * app_testcmd.h — UART-testinterfacets rammeparser (Application Layer, PRD FR-1200, §9.45–9.51).
 *
 * Samler rammer fra UART1-bytes (drv_uart_test) i main-loopet, validerer `$<c>:<vv>;` og giver
 * gyldige rammer videre til én registreret handler (app_uartcmd). Ugyldige rammer besvares med 1.0's
 * fejltekster (§10.5):
 *   - en ramme, der starter med `$`, mangler `:` på plads 2 eller `;` på plads 5 -> "uart read
 *     error",
 *   - et værdi-tegn er ikke 0–9 -> "uart parse error" (§9.45; 1.0 udførte `$1:0X;` som 0).
 * Et `$` starter altid en ny ramme, og bytes uden for en ramme kasseres tavst (§9.65, som [D333]).
 * 1.0 svarede "uart read error" på alt, der ikke var `$`…`:`…`;` i et fast vindue.
 * Kendte og ukendte kommandoer skelnes af handleren. Mekanismen er [D333]'s (`app_testcmd.c`
 * @ fe1787d); kommandoer og format er Helios 1.0's (PRD §1).
 *
 * Vinduet (§9.51): RX tømmes i hvert tick, også uden for vinduet, så der aldrig opstår overrun.
 * Uden for vinduet kasseres bytes uden svar, og en halv ramme bevares ikke. Vinduet er lukket efter
 * Init; kompositionsroden åbner det på actionScreen, simpleView og hovedmenuen efter opstart og i
 * fejltilstand.
 *
 * RX-fejl (§9.46): en ændret fejltæller taber den halve ramme og skrives som "[UART] rx-fejl <n>"
 * gennem fritekst-kontakten. Tælleren gentages ved hver gyldig ramme, så den kan aflæses, efter at
 * en adapter er sat i ([D333] #273).
 *
 * Alle kald er main-loop only. Intet her kaldes fra ISR (#11).
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
    APPTESTCMD_OK = 0,
    APPTESTCMD_ERR_PARAM,   /* NULL-handler */
} AppTestcmd_Status_t;

/* Handler for én gyldig ramme. cmd er det rå kommandotegn, value er 0–99. Handleren udfører
 * kommandoen og kvitterer selv via AppTestcmd_SendStatus. */
typedef void (*AppTestcmd_Handler_t)(char cmd, uint8_t value);

/* Nulstil rammesamleren, ryd handleren, luk vinduet og initialisér drv_uart_test. */
void AppTestcmd_Init(void);

/* Poll RX, saml og validér rammer og kald handleren. Main-loop only, aldrig blokerende. */
void AppTestcmd_Tick(void);

/* Send en kvittering eller statuslinje (FR-1200, FR-1201) uden om fritekst-kontakten. NULL
 * ignoreres. */
void AppTestcmd_SendStatus(const char* status);

/* Åbn eller luk vinduet (§9.51). Lukkes det, tabes en halv ramme. */
void AppTestcmd_SetEnabled(bool enabled);

/* Registrér kommando-handleren. NULL giver APPTESTCMD_ERR_PARAM, og den gamle handler bevares. */
AppTestcmd_Status_t AppTestcmd_RegisterHandler(AppTestcmd_Handler_t fn);
