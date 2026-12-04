/*
 * app.c — kompositionsroden for Helios 2.0 (PRD §3, CONVENTIONS §1).
 *
 * Wirer modulerne sammen og driver deres tick. Logikken bor i modulerne. Her står kun
 * rækkefølgen og overførslen af tilstand mellem dem. Mønstret er [D333]'s app.c (SW_U3_REBUILD
 * @ fe1787d). Trinene og tiderne er Helios 1.0's (PRD §4.1).
 *
 * #18 (denne udgave): tænd og sluk med knap, IR og 12V-link, AC-check, boot-tæller, [BOOT] med
 * reset-årsag (§4.12) og statuslinjerne #0:01; (ON7) og #0:00; (OFF3) på UART1 (FR-1201, FR-1202).
 * Standby efter FR-120 (#18 5c): deep sleep eller IDLE via AppBoot_EnterStandby, når
 * boot-beslutningen er SLEEP, og når svc_power er gået fra STOPPING til STANDBY.
 * Udeladt og markeret gæld:
 *   - audio, volumen, input, DAC, GUI, USB, green bias og app-delene af ON-trinene (#19–#23).
 *   - UART-kommandoerne `$x:vv;` (app_uartcmd) kommer med #19, hvor deps-tabellen kan udfyldes
 *     med rigtige funktioner. Vinduet i app_testcmd er lukket indtil da.
 *
 * Alle funktioner er main-loop only.
 */
#include "app.h"

#include "cfg/cfg_product.h"
#include "cfg/cfg_settings.h"
#include "cfg/cfg_version.h"
/* Genereret af pre-steppet (SW58403.X/prebuild.cmd -> tools/prebuild_app.py) og ikke i git.
 * Mangler filen, har pre-steppet ikke kørt: byg projektet i MPLAB X eller med make. */
#include "cfg/cfg_build_gen.h"
#include "drv/drv_dbglog.h"
#include "drv/drv_time.h"
#include "svc/svc_debounce.h"
#include "svc/svc_power.h"
#include "svc/svc_settings.h"
#include "svc/svc_system.h"
#include "app/app_boot.h"
#include "app/app_core.h"
#include "app/app_ir.h"
#include "app/app_ircmd.h"
#include "app/app_link12v.h"
#include "app/app_testcmd.h"
#include "app/app_uartfmt.h"

/* Længste versionstekst i [BOOT]-linjen, fx "2.0 (test 0.431 0123abc+)" i et testbyg (FR-1202).
 * Samme tal som MAX_TEXT_LEN i tools/prebuild_app.py (vagtet af postbuild_app_selftest). */
#define APP_BOOT_VERSION_TEXT_MAX 40u
/* Plads til "[BOOT] Helios <versionstekst>  build Dec  3 2026 12:00:00\r\n": 44 tegn og NUL uden
 * versionsteksten, plus den længste versionstekst. */
#define APP_BOOT_LINE_CAP     96u

_Static_assert(sizeof(CFG_BUILD_VERSION_TEXT) - 1u <= APP_BOOT_VERSION_TEXT_MAX,
               "CFG_BUILD_VERSION_TEXT er for lang til [BOOT]-linjen");
/* Plads til "#0:01;\r\n" og et tal i en logtekst. */
#define APP_SHORT_LINE_CAP    16u

static SvcDebounce_t    s_offButton;     /* sluk med knappen, debounced af kalderen (TIM-55) */
static bool             s_firstTick;     /* EEPROM og boot-beslutning venter til interrupts er tændt */
static bool             s_bootHandled;   /* boot-beslutningen ON er udført (AC-check og tænd) */
static SvcPower_State_t s_prevState;
static uint8_t          s_prevStep;

/* FR-1202: [BOOT]-linjen gennem fritekst-kontakten. Versionsteksten er firmwareVersion i en
 * release og har testmærke, testnummer og commit i et testbyg (FR-1101). */
static void LogBootLine(void)
{
    char line[APP_BOOT_LINE_CAP];

    if (AppUartfmt_FormatBootLine(line, sizeof line, CFG_BUILD_VERSION_TEXT, __DATE__, __TIME__) != 0u)
    {
        DrvDbglog_Puts(line);
    }
}

/* §4.1, §4.12: reset-årsagen lige efter [BOOT]-linjen, og [WDT]-linjen efter en watchdog-reset
 * (FR-1202). RCON er læst og ryddet først i APP_Initialize. */
static void LogResetCause(void)
{
    char                   line[APPUARTFMT_RESET_LINE_CAP];
    SvcSystem_ResetCause_t cause = SvcSystem_GetResetCause();

    if (AppUartfmt_FormatResetLine(line, sizeof line, SvcSystem_GetResetRcon(), cause) != 0u)
    {
        DrvDbglog_Puts(line);
    }
    if (cause == SVCSYSTEM_RESET_WATCHDOG)
    {
        DrvDbglog_Puts(APPUARTFMT_TEXT_WDT_REBOOT);
    }
}

/* "[BOOT] <tekst> <n>\r\n" gennem fritekst-kontakten. */
static void LogBootNumber(const char* text, uint32_t n)
{
    char num[APP_SHORT_LINE_CAP];

    DrvDbglog_Puts("[BOOT] ");
    DrvDbglog_Puts(text);
    if (DrvDbglog_FormatU32(num, sizeof num, n) != 0u)
    {
        DrvDbglog_Puts(" ");
        DrvDbglog_Puts(num);
    }
    DrvDbglog_Puts("\r\n");
}

/* FR-1201: statuslinjen uden om fritekst-kontakten. */
static void SendPowerStatus(bool on)
{
    char status[APP_SHORT_LINE_CAP];

    if (AppUartfmt_FormatPowerStatus(status, sizeof status, on) != 0u)
    {
        AppTestcmd_SendStatus(status);
    }
}

/* FR-705 (beslutning på #8): IR_SOURCE efter irSource. Ved læsefejl beholdes front fra Init, som
 * 1.0's initAmp (On_Off_Control.c:558, :625). */
static void ApplySettingsAtBoot(void)
{
    if (SvcSettings_Load() == SVCSETTINGS_OK)
    {
        SvcSystem_SetIrSource(CfgSettings_GetAll()->irSource == CFG_SETTINGS_IR_FRONT);
    }
    else
    {
        DrvDbglog_Puts("[BOOT] indstillinger ikke laest (EEPROM), IR-kilde = front\r\n");   /* gæld: #19 */
    }
}

/* IR's øjebliksbillede. Kun power er rigtig i #18. Resten er neutrale værdier, så kun 12, 123 og
 * 124 giver en handling, der udføres her. gæld: #19 (skærm, display, input, volumen, mute, DSD). */
static AppIrcmd_Context_t IrContext(void)
{
    AppIrcmd_Context_t ctx;

    ctx.power        = AppIr_PowerFromSvc();
    ctx.screen       = APPIRCMD_SCREEN_ACTION;
    ctx.display      = APPIRCMD_DISPLAY_ON;
    ctx.curInp       = APPIRCMD_INPUT_MIN;
    ctx.maxInp       = APPIRCMD_INPUT_MIN;
    ctx.phonoPresent = false;
    ctx.curLvl       = 0u;
    ctx.avInput      = false;
    ctx.inputMuted   = false;
    ctx.dsdActive    = false;
    return ctx;
}

/* Boot-beslutningen ON (app_boot.h): AC-checket, og ved MATCH eller SEED boot-tælleren og tænd.
 * Ved en AC-fejl tændes der ikke. app_core blinker og gentjekker, og fejlskærmen kommer med #21. */
static void StartIfAcOk(void)
{
    AppCore_AcResult_t ac = AppCore_AcCheck();

    if (ac.verdict == APPCORE_AC_SEED)
    {
        if (!ac.seedSaved)
        {
            DrvDbglog_Puts("[BOOT] spaendingssetting ikke gemt (EEPROM)\r\n");   /* gæld: #19 */
        }
    }
    else if (ac.verdict != APPCORE_AC_MATCH)
    {
        LogBootNumber("AC-fejl, ingen taending, udfald", (uint32_t)ac.verdict);
        return;
    }

    /* Kontrakt fra #16 (app_core.h): én gang pr. godkendt tænding, lige før RequestOn. */
    if (AppCore_IncrementBootCount() != APPCORE_OK)
    {
        DrvDbglog_Puts("[BOOT] boot-taeller ikke opdateret (EEPROM)\r\n");   /* gæld: #19 */
    }
    SvcPower_RequestOn();
}

/* FR-120: deep sleep eller IDLE. Linjen fortæller bænken, hvilken. Efter IDLE (eller en deep sleep,
 * der ikke blev indtaget) er søgningen startet, og en ny beslutning kan udføres. */
static void EnterStandby(void)
{
    AppBoot_Standby_t mode = AppBoot_StandbyMode();

    if (mode == APPBOOT_STANDBY_IDLE)
    {
        DrvDbglog_Puts("[STBY] idle (link blokeret)\r\n");
    }
    else if (mode == APPBOOT_STANDBY_AWAKE)
    {
        DrvDbglog_Puts("[STBY] ingen sleep (link aktivt)\r\n");
    }
    else
    {
        DrvDbglog_Puts("[STBY] deep sleep\r\n");
    }
    AppBoot_EnterStandby();
    DrvDbglog_Puts("[STBY] vaagen\r\n");
    s_bootHandled = false;
}

/* Overgange i svc_power: statuslinjerne og standby efter sluk. */
static void TrackPowerSteps(void)
{
    SvcPower_State_t state     = SvcPower_GetState();
    uint8_t          step      = SvcPower_GetStep();
    SvcPower_State_t prevState = s_prevState;

    if ((state == s_prevState) && (step == s_prevStep))
    {
        return;
    }

    if ((state == SVCPOWER_RUNNING) && (step == SVCPOWER_STEP_RUN_FIRST))
    {
        SendPowerStatus(true);    /* ON7 */
    }
    else if ((state == SVCPOWER_STOPPING) && (step == SVCPOWER_STEP_OFF_STATUS))
    {
        SendPowerStatus(false);   /* OFF3 */
    }

    s_prevState = state;
    s_prevStep  = step;

    if ((state == SVCPOWER_STANDBY) && (prevState == SVCPOWER_STOPPING))
    {
        EnterStandby();   /* efter OFF4 (FR-120) */
    }
}

void APP_Initialize(void)
{
    /* §4.12: RCON læses og ryddes, før noget andet kan nå at tolke eller ændre den. */
    SvcSystem_CaptureResetCause();

    /* --- Tværgående diagnostik (§9.44): kontakten er tændt ved boot, ellers ses [BOOT] aldrig. */
    DrvDbglog_Init(CFG_PRODUCT_DBGLOG_DEFAULT);
    LogBootLine();
    LogResetCause();

    /* --- Service Layer --- */
    SvcSystem_InitControlBus();      /* MCC-004: før første I²C2-transfer */
    SvcSystem_InitVolumeBus();       /* MCC-004: før første I²C3-transfer */
    if (SvcSettings_Init() != SVCSETTINGS_OK)
    {
        DrvDbglog_Puts("[BOOT] EEPROM-driver ikke klar\r\n");   /* gæld: #19 */
    }
    SvcSystem_SetIrSource(true);     /* front, til indstillingerne er læst (1.0 initAmp) */
    SvcPower_Init();

    /* --- Application Layer --- */
    AppCore_Init();
    AppLink12v_Init();
    AppBoot_Init();
    AppIr_Init();                    /* starter IR-ISR'en og wirer bus-guarden (interrupts er slukket) */
    AppTestcmd_Init();

    SvcDebounce_Init(&s_offButton, SVCDEBOUNCE_T_BUTTON_MS, 0u, SVCDEBOUNCE_EDGE_RISING, false,
                     DrvTime_NowMs());
    s_firstTick   = true;
    s_bootHandled = false;
    s_prevState   = SvcPower_GetState();
    s_prevStep    = SvcPower_GetStep();
}

void APP_Tasks(void)
{
    /* Første tick: interrupts er tændt, så I²C2-EEPROM'en kan læses (som [D333] app.c:450). */
    if (s_firstTick)
    {
        s_firstTick = false;
        ApplySettingsAtBoot();
        AppBoot_BeginAfterReset();
    }

    AppLink12v_Tick();               /* før app_boot (app_boot.h). Faldende flanke slukker (LINK) */

    AppIrcmd_Context_t ctx = IrContext();
    AppIrcmd_Action_t  ir  = AppIr_Tick(&ctx);
    if (ir.kind == APPIRCMD_ACT_POWER_OFF)
    {
        SvcPower_RequestOff(SVCPOWER_OFF_IR);
    }
    /* Øvrige IR-handlinger udføres ikke endnu. gæld: #19 */

    AppBoot_Tick(ir.kind == APPIRCMD_ACT_POWER_ON);
    if (!s_bootHandled)
    {
        AppBoot_Decision_t decision = AppBoot_GetDecision();
        if (decision == APPBOOT_DECISION_ON)
        {
            s_bootHandled = true;
            StartIfAcOk();
        }
        else if (decision == APPBOOT_DECISION_SLEEP)
        {
            EnterStandby();
        }
        else
        {
            /* PENDING: beslutningen er i gang. */
        }
    }

    /* Sluk med knappen. svc_power afviser den uden for ON4 og frem (FR-106, §9.22). */
    if (SvcDebounce_Update(&s_offButton, SvcSystem_IsOnOffButtonPressed(), DrvTime_NowMs())
        == SVCDEBOUNCE_RISING)
    {
        SvcPower_RequestOff(SVCPOWER_OFF_BUTTON);
    }

    SvcPower_Tick();
    TrackPowerSteps();
    AppCore_Tick();
    AppTestcmd_Tick();
}
