/*
 * app_ir.c — IR-frames → accepterede kommandoer (se app_ir.h).
 *
 * Toggle- og hold-reglerne er D333's app_ir (Accept/AppIr_Tick) 1:1: nyt tryk accepteres altid;
 * hold kun for volumen, i to faser — én forsinkelse målt fra sidste accept, derefter hver frame,
 * indtil togglebitten skifter (legacy volCmdDelayed, nu ikke-blokerende, §9.25). Togglebit og
 * kommando huskes for enhver frame, der passerer gating, også en afvist (som D333).
 *
 * Helios-tilføjelser: power-undtagelserne fra toggle-kravet (FR-702) og wake-guarden (FR-707,
 * legacy IR_control.c:734-788).
 */
#include "app_ir.h"
#include "drv/drv_ir_rc5.h"
#include "drv/drv_i2c2.h"
#include "drv/drv_i2c3.h"
#include "drv/drv_time.h"
#include "svc/svc_power.h"

#include <stddef.h>

static bool     s_haveLast;      /* mindst én frame har passeret gating siden Init */
static bool     s_lastToggle;
static uint8_t  s_lastCmd;
static bool     s_haveAccepted;  /* mindst én accept siden Init; 0 er et gyldigt tidsstempel */
static uint32_t s_lastAcceptMs;
static bool     s_repeatRunning; /* volumen-hold: forsinkelsen er passeret, hver frame tæller */
/* Wake-guard (FR-707): sat, når en frame kun har tændt et slukket display. Ryddes af Init og af
   et nyt tryk. Mens den er sat, sluges frames med samme toggle (også volumen-hold). */
static bool     s_wakeGuard;

void AppIr_Init(void)
{
    s_haveLast      = false;
    s_lastToggle    = false;
    s_lastCmd       = 0u;
    s_haveAccepted  = false;
    s_lastAcceptMs  = 0u;
    s_repeatRunning = false;
    s_wakeGuard     = false;

    // CONVENTION-EXCEPTION: eksklusiv driver-ejerskab i App-laget (§1, 0.27, som D333 #264).
    // app_ir er drv_ir_rc5's eneste forbruger (krav 1, håndhævet af check_layering), IR-pinnen
    // deles ikke med en anden driver (krav 2), og driveren leverer færdigt afkodede RC-5-frames
    // (krav 3). Toggle, hold og gating er applikationslogik, så et svc_ir ville kun sende videre
    // (krav 4). Dækket af test_app_ir.c mod mock_drv_ir_rc5 (krav 5).
    DrvIrRc5_Init();

    /* Rækkefølge (0.26 krav 3, D333 #280): DrvIrRc5_Init tænder IR-ISR'en, før guarden er wiret.
       Det er kun sikkert, fordi AppIr_Init kaldes fra APP_Initialize, hvor interrupts er slukket,
       så ingen I²C-transfer kan være i gang. Der må ikke startes en transfer mellem kaldene. */

    /* D333 #97: en I²C2-transfer suspenderer IR-afkodningen, så ISR'ens blokerende sampling ikke
       fryser en interruptdrevet transfer midt i en byte. drv_i2c2 kender ikke IR. */
    // CONVENTION-EXCEPTION: peer-driver-wiring via App-laget (§1, 0.26, som D333 #264). drv_i2c2
    // og drv_ir_rc5 kender ikke hinanden; App overdrager kun en funktionspeger og fortolker intet.
    // Dækket af test_app_ir.c:test_Init_WiresI2c2BusGuardToIrSuspend.
    DrvI2C2_SetBusGuard(DrvIrRc5_SuspendDecode);

    /* D333 #201: samme rodårsag på volumenbussen. Guarden tæller dybde, så de to busser kan dele
       den. */
    // CONVENTION-EXCEPTION: peer-driver-wiring via App-laget (§1, 0.26, som D333 #264). drv_i2c3
    // og drv_ir_rc5 kender ikke hinanden; App overdrager kun en funktionspeger og fortolker intet.
    // Dækket af test_app_ir.c:test_Init_WiresI2c3BusGuardToIrSuspend.
    DrvI2C3_SetBusGuard(DrvIrRc5_SuspendDecode);
}

AppIrcmd_Action_t AppIr_Tick(const AppIrcmd_Context_t* ctx)
{
    AppIrcmd_Action_t none = { APPIRCMD_ACT_NONE, 0u, false, false };
    uint8_t cmd    = 0u;
    bool    toggle = false;

    // CONVENTION-EXCEPTION: eksklusiv driver-ejerskab i App-laget (§1, 0.27). Se begrundelsen
    // ved DrvIrRc5_Init i AppIr_Init.
    if (!DrvIrRc5_GetCommand(&cmd, &toggle))
    {
        return none;   /* ingen ny frame */
    }
    return AppIr_HandleFrame(cmd, toggle, ctx);
}

void AppIr_SetReceiverEnabled(bool enabled)
{
    // CONVENTION-EXCEPTION: eksklusiv driver-ejerskab i App-laget (§1, 0.27). Se begrundelsen
    // ved DrvIrRc5_Init i AppIr_Init.
    DrvIrRc5_SetReceiverEnabled(enabled);
}

bool AppIr_HasPendingFrame(void)
{
    // CONVENTION-EXCEPTION: eksklusiv driver-ejerskab i App-laget (§1, 0.27). Se begrundelsen
    // ved DrvIrRc5_Init i AppIr_Init.
    return DrvIrRc5_HasCommand();
}

uint32_t AppIr_GetLastAcceptMs(void)
{
    return s_lastAcceptMs;
}

bool AppIr_HasAccepted(void)
{
    return s_haveAccepted;
}

AppIrcmd_Power_t AppIr_PowerFromSvc(void)
{
    /* Brugerkontrol er svc_power's begreb (ON8 → OFF-start); RUNNING alene er ikke nok (§9.22). */
    if (SvcPower_IsUserControlAllowed())
    {
        return APPIRCMD_POWER_ON;
    }
    switch (SvcPower_GetState())
    {
        case SVCPOWER_STARTING:
            return (SvcPower_GetStep() >= SVCPOWER_STEP_POWER_ON) ? APPIRCMD_POWER_STARTING_LATE
                                                                  : APPIRCMD_POWER_STARTING_EARLY;
        case SVCPOWER_RUNNING:
            return APPIRCMD_POWER_STARTING_LATE;   /* ON7: kun 12 og 124 */
        case SVCPOWER_STOPPING:
            return APPIRCMD_POWER_STOPPING;
        case SVCPOWER_STANDBY:
        default:
            return APPIRCMD_POWER_STANDBY;
    }
}

static bool IsVolume(uint8_t cmd)
{
    return (cmd == APPIRCMD_CMD_VOL_UP) || (cmd == APPIRCMD_CMD_VOL_DOWN);
}

/* FR-702, Helios-undtagelse (som 1.0): i standby 12 og 123, i ON 124 uanset toggle. 124 gælder
 * også fra ON4 under opstarten, hvor den er tilladt (§9.22). */
static bool IgnoresToggle(uint8_t cmd, AppIrcmd_Power_t power)
{
    if (power == APPIRCMD_POWER_STANDBY)
    {
        return (cmd == APPIRCMD_CMD_ON_OFF) || (cmd == APPIRCMD_CMD_POWER_ON);
    }
    if ((power == APPIRCMD_POWER_ON) || (power == APPIRCMD_POWER_STARTING_LATE))
    {
        return cmd == APPIRCMD_CMD_POWER_OFF;
    }
    return false;
}

AppIrcmd_Action_t AppIr_HandleFrame(uint8_t cmd, bool toggle, const AppIrcmd_Context_t* ctx)
{
    AppIrcmd_Action_t none = { APPIRCMD_ACT_NONE, 0u, false, false };

    /* FR-703: en blokeret frame kasseres uden sideeffekter (§9.21) og rører ikke togglen. */
    if ((ctx == NULL) || !AppIrcmd_IsAllowed(cmd, ctx))
    {
        return none;
    }

    uint32_t now         = DrvTime_NowMs();
    bool     newPress    = (!s_haveLast) || (toggle != s_lastToggle);
    bool     sameVolHold = (!newPress) && (cmd == s_lastCmd) && IsVolume(cmd);
    bool     accepted;

    if (newPress)
    {
        accepted        = true;
        s_repeatRunning = false;   /* nyt hold → forsinkelsen gælder igen */
        s_wakeGuard     = false;
    }
    else if (IgnoresToggle(cmd, ctx->power))
    {
        /* Før wake-guarden: 124 slukker også, når en anden kode lige har vækket displayet med
           samme toggle (§9.66). Legacy tjekkede guarden først. */
        accepted = true;
    }
    else if (s_wakeGuard)
    {
        accepted = false;          /* FR-707: samme tryk, som kun tændte displayet */
    }
    else if (sameVolHold)
    {
        /* Wrap-sikker; målt fra sidste accept, så tætte frames ikke skubber vinduet. */
        accepted = s_repeatRunning ||
                   ((uint32_t)(now - s_lastAcceptMs) >= APPIR_REPEAT_DELAY_MS);
    }
    else
    {
        accepted = false;
    }

    s_haveLast   = true;
    s_lastToggle = toggle;
    s_lastCmd    = cmd;

    if (!accepted)
    {
        return none;
    }

    if (sameVolHold)
    {
        s_repeatRunning = true;   /* første accepterede gentagelse → herefter hver frame */
    }
    s_lastAcceptMs = now;
    s_haveAccepted = true;

    AppIrcmd_Action_t action = AppIrcmd_Map(cmd, ctx);
    if (action.kind == APPIRCMD_ACT_WAKE_DISPLAY)
    {
        s_wakeGuard = true;
    }
    return action;
}
