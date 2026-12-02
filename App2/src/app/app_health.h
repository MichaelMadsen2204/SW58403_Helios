/*
 * app_health.h — Application Layer: systemfejl til SYSTEM ERROR-skærmen (PRD FR-830, §6; TST-50).
 *
 * Mekanismen er [D333]'s app_health (SW_U3_REBUILD @ fe1787d, host-testet, skærmen bænkbevist i
 * D333 #392): fejlkoder 'E' + undersystem + fejlmåde, to niveauer, undertrykkelse af følgefejl,
 * kvittering af de ikke-blokerende koder og navigation. Kodetabellen er Helios' (FR-830):
 *   1x = I2C2 og U26 (0x23), 2x = volumen-expanderne U16/U20 og I2C3, 3x = DAC, 4x = watchdog.
 * Niveauer:
 *   - blokerende (E11–E24): forforstærkeren kan ikke styres eller er låst i mute. Skærmen står til
 *     standby, uden OK-knap. Koden latcher til næste Init (= næste tænding, FR-830 "Switch off and
 *     on" og §9.32).
 *   - ikke-blokerende (E31, E41, E42): kan kvitteres med OK. En kvitteret E31 vises først igen ved
 *     en ny eskalering, E41/E42 hører til denne boot.
 *
 * Helios-forskel fra [D333]: kilderne findes endnu ikke i App2. Derfor læser modulet ikke
 * Service-gettere selv. E21/E22 kommer fra budgettet pr. expander i svc_volume
 * (SvcVolume_IsExpanderDead, beslutning 2026-12-02 på #14). Kun volumenskrivningerne tæller;
 * audio-sekvensernes fejl på U26 hører til E13. Kompositionsroden sender kildernes tilstand ind
 * med AppHealth_Update() hvert tick (CONVENTIONS §1, App kender Service), og app_health latcher de blokerende koder.
 * Alle funktioner er main-loop only. Host-testbar uden mocks.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum
{
    APPHEALTH_OK = 0,
    APPHEALTH_ERR_PARAM,    /* FormatCodes: buf == NULL eller len == 0. Update: src == NULL.
                               GetFaultByte: page > 1 eller out == NULL */
    APPHEALTH_ERR_BUFFER,   /* bufferen kan ikke rumme alle viste koder (afkortet ved en kodegrænse) */
} AppHealth_Status_t;

/* Fejlkoderne (tallet efter 'E' på skærmen), FR-830. */
#define APPHEALTH_CODE_I2C2_SDA_STUCK        11u   /* blokerende */
#define APPHEALTH_CODE_I2C2_SCL_STUCK        12u   /* blokerende */
#define APPHEALTH_CODE_U26_UNRESPONSIVE      13u   /* blokerende, undertrykt ved E11/E12 */
#define APPHEALTH_CODE_EXPANDER_L_DEAD       21u   /* blokerende, U16 (0x22), undertrykt ved E23/E24 */
#define APPHEALTH_CODE_EXPANDER_R_DEAD       22u   /* blokerende, U20 (0x23), undertrykt ved E23/E24 */
#define APPHEALTH_CODE_I2C3_SDA_STUCK        23u   /* blokerende */
#define APPHEALTH_CODE_I2C3_SCL_STUCK        24u   /* blokerende */
#define APPHEALTH_CODE_DAC_SELECT_ESCALATED  31u   /* ikke-blokerende (§9.19) */
#define APPHEALTH_CODE_REBOOT_LOOP           41u   /* ikke-blokerende (NFR-013) */
#define APPHEALTH_CODE_WATCHDOG_REBOOT       42u   /* ikke-blokerende, udelukket af E41 */

/* Største antal koder, der kan vises samtidig (FR-830): én af E11–E13, E21+E22 eller én af
   E23/E24, E31 og én af E41/E42. */
#define APPHEALTH_CODES_MAX       5u
/* Tekstlængde: hver kode er "Exx" + ét skilletegn (mellemrum eller den afsluttende NUL). */
#define APPHEALTH_CODE_TEXT_LEN   4u
#define APPHEALTH_TEXT_SIZE       (APPHEALTH_CODES_MAX * APPHEALTH_CODE_TEXT_LEN)

/* En bus' latchede fejlslags (I2C2 og I2C3 har samme tællere, FR-830). */
typedef enum
{
    APPHEALTH_BUS_OK = 0,
    APPHEALTH_BUS_STUCK_SDA,
    APPHEALTH_BUS_STUCK_SCL,
} AppHealth_BusFault_t;

/*
 * Kildernes tilstand, som kompositionsroden sender ind hvert tick. Hvert felt er kildens eget,
 * allerede kvalificerede kriterium (tiderne står i cfg_health.h); app_health tæller ikke tid.
 */
typedef struct
{
    AppHealth_BusFault_t i2c2;               /* E11/E12 */
    bool                 u26Unresponsive;    /* E13: T_E13 uden OK-læsning af U26 */
    bool                 expanderDeadL;      /* E21: U16's budget er brugt */
    bool                 expanderDeadR;      /* E22: U20's budget er brugt */
    AppHealth_BusFault_t i2c3;               /* E23/E24 */
    bool                 dacSelectEscalated; /* E31: DAC-indgangsvalgets budget er brugt */
    uint32_t             dacEscalationCount; /* tæller eskaleringer; en ny slipper kvitteringen */
    bool                 rebootLoop;         /* E41: reboot-loftet er nået i denne boot */
    bool                 watchdogReboot;     /* E42: denne boot skyldtes en watchdog-reset */
} AppHealth_Sources_t;

/* Ny tænd-cyklus: ryd latches, kvitteringer, kildernes tilstand og dirty-flaget. */
void AppHealth_Init(void);

/*
 * Kildernes tilstand for dette tick. De blokerende koder latcher: en bus' slags fastfryses ved
 * første latch, og intet ryddes før Init. E31, E41 og E42 følger kilden.
 * src == NULL → ERR_PARAM, og tilstanden røres ikke (CONVENTIONS §6).
 * Kalder: kompositionsroden (app.c). Target-koblingen hører til #18 og #19.
 */
AppHealth_Status_t AppHealth_Update(const AppHealth_Sources_t *src);

/* True når skærmen skal vises: en blokerende kode er aktiv, eller en ikke-blokerende er aktiv og
   ukvitteret. Kalder: gui_system_error (OK-knappen forlader kun, når intet er tilbage). */
bool AppHealth_ShouldShow(void);

/* True når mindst én blokerende kode vises (skærmen står til standby, ingen OK-knap).
   Kalder: gui_system_error skjuler OK-knappen. */
bool AppHealth_IsBlocking(void);

/*
 * Skriv de viste koder som ASCII, fx "E11 E21 E22 E31 E41" (stigende kodeorden, mellemrum imellem,
 * NUL-termineret). Viste koder = de blokerende efter undertrykkelse + de ukvitterede
 * ikke-blokerende, samme mængde som ShouldShow. Ingen viste koder → tom streng og OK. For lille
 * buffer → så mange hele koder, der er plads til, og ERR_BUFFER.
 * Kalder: gui_system_error's kodefelt.
 */
AppHealth_Status_t AppHealth_FormatCodes(char *buf, size_t len);

/* OK-knappen: kvittér de aktive ikke-blokerende koder. E31 vises igen ved næste eskalering
   (dacEscalationCount har flyttet sig), E41/E42 vises ikke igen før Init. Blokerende koder
   påvirkes ikke. Kalder: gui_system_error's OK-knap. */
void AppHealth_AcknowledgeNonBlocking(void);

/* Navigationsbeslutning for SYSTEM ERROR-skærmen ([D333] #392). */
typedef enum
{
    APPHEALTH_NAV_NONE = 0,   /* rør ikke skærmen */
    APPHEALTH_NAV_SHOW,       /* skift til SYSTEM ERROR-skærmen */
    APPHEALTH_NAV_LEAVE,      /* skift til hovedskærmen: skærmen står, men der er intet at vise */
} AppHealth_Nav_t;

/*
 * Kaldes hvert tick af skærmens GUI-modul.
 *   running       — normal drift: tændt, og tænd-skærmskiftet er overstået ([D333]). Sammensat
 *                   i kompositionsroden, for GUI kender ikke svc_power (§1).
 *                   Uden for normal drift ejer opstart, standby og AC-fejlskærmene (FR-108)
 *                   skærmen (FR-830), og den røres aldrig herfra.
 *   screenActive  — SYSTEM ERROR-skærmen er current screen.
 *   overlayActive — Auto Standby-overlayet er current screen. Overlayet har forrang; efter en
 *                   annullering går det selv videre, og næste tick tager fejlskærmen over.
 * SHOW: running, noget at vise (= ShouldShow), skærmen ikke aktiv og overlayet ikke aktivt.
 * LEAVE: running, skærmen aktiv og intet at vise. Ellers NONE.
 * Kalder: gui_system_error's tick.
 */
AppHealth_Nav_t AppHealth_DecideNav(bool running, bool screenActive, bool overlayActive);

/* Dirty-flag: sat når mængden af viste koder har ændret sig siden sidste Clear (Update og
   kvittering). Kalder: gui_system_error opfrisker kodefeltet, mens skærmen er current. */
bool AppHealth_GetDirtyFlag(void);
void AppHealth_ClearDirtyFlag(void);

/* `$C`'s sider (PRD §6). */
#define APPHEALTH_FAULT_PAGE_CODES  0u   /* bit 0–7: E11 E12 E13 E21 E22 E23 E24 E31 */
#define APPHEALTH_FAULT_PAGE_BOOT   1u   /* bit 0–1: E41 E42, resten 0 */

/*
 * Fejlstatus som én byte pr. side til `$C:vv;` (PRD §6). Hver bit er kildens eget flag, før
 * undertrykkelse, udelukkelse og kvittering: siden kan vise E13 sammen med E11, E41 sammen med
 * E42 og en kvitteret E31, som skærmen ikke viser. De blokerende bits står til Init.
 * page > 1 eller out == NULL → ERR_PARAM, og *out røres ikke.
 * Kalder: app_uartcmd's `$C` (#11).
 */
AppHealth_Status_t AppHealth_GetFaultByte(uint8_t page, uint8_t *out);
