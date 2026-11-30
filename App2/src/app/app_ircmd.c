/*
 * app_ircmd.c — IR-kommando → handling (se app_ircmd.h).
 *
 * Rækkefølgen i AppIrcmd_Map: gating (FR-703) → slukket display (FR-707) → kommandotabellen
 * (FR-701) med overlay-reglerne (FR-704) → dæmpet display tændes. Kilder: Helios 1.0
 * IR_control.c:115-426 (tabellen), :292-426 (overlays), :559-604 og :734-788 (display) samt
 * PRD §4.9's krav og §9.21–9.24, §9.26.
 */
#include "app_ircmd.h"

#include <stddef.h>

static bool IsOverlay(AppIrcmd_Screen_t screen)
{
    return (screen == APPIRCMD_SCREEN_OVERLAY_FILTER) ||
           (screen == APPIRCMD_SCREEN_OVERLAY_DSD_LP) ||
           (screen == APPIRCMD_SCREEN_OVERLAY_GAIN)   ||
           (screen == APPIRCMD_SCREEN_OVERLAY_DISPLAY);
}

/* Simple view og overlays oven på den (FR-707 "simple-lignende skærm"). */
static bool IsSimpleLike(AppIrcmd_Screen_t screen)
{
    return (screen == APPIRCMD_SCREEN_SIMPLE) || IsOverlay(screen);
}

static bool IsOverlayCommand(uint8_t cmd)
{
    return (cmd == APPIRCMD_CMD_FILTER) || (cmd == APPIRCMD_CMD_DSD_LP) ||
           (cmd == APPIRCMD_CMD_GAIN);
}

/* Overlay-skærmen, som en overlay-kommando hører til. */
static AppIrcmd_Screen_t OverlayFor(uint8_t cmd)
{
    if (cmd == APPIRCMD_CMD_FILTER) { return APPIRCMD_SCREEN_OVERLAY_FILTER; }
    if (cmd == APPIRCMD_CMD_DSD_LP) { return APPIRCMD_SCREEN_OVERLAY_DSD_LP; }
    return APPIRCMD_SCREEN_OVERLAY_GAIN;
}

/* Kommandoer, der ignoreres, mens et IR-overlay vises (FR-703; legacy remoteViewDelayFlg). */
static bool IsBlockedByOverlay(uint8_t cmd)
{
    return (cmd <= APPIRCMD_CMD_SELECT_MAX) ||
           (cmd == APPIRCMD_CMD_MUTE)       ||
           (cmd == APPIRCMD_CMD_VOL_UP)     || (cmd == APPIRCMD_CMD_VOL_DOWN) ||
           (cmd == APPIRCMD_CMD_INPUT_UP)   || (cmd == APPIRCMD_CMD_INPUT_DOWN);
}

static bool IsPowerOffCommand(uint8_t cmd)
{
    return (cmd == APPIRCMD_CMD_ON_OFF) || (cmd == APPIRCMD_CMD_POWER_OFF);
}

bool AppIrcmd_IsAllowed(uint8_t cmd, const AppIrcmd_Context_t* ctx)
{
    if (ctx == NULL)
    {
        return false;
    }

    switch (ctx->power)
    {
        case APPIRCMD_POWER_STANDBY:
            /* §9.21: kun de to tænd-årsager. */
            return (cmd == APPIRCMD_CMD_ON_OFF) || (cmd == APPIRCMD_CMD_POWER_ON);

        case APPIRCMD_POWER_STARTING_LATE:
            /* §9.22: fra ON4 kan IR kun slukke, som on/off-knappen (FR-106). */
            return IsPowerOffCommand(cmd);

        case APPIRCMD_POWER_ON:
            break;

        case APPIRCMD_POWER_STARTING_EARLY:
        case APPIRCMD_POWER_STOPPING:
        default:
            return false;
    }

    if (ctx->screen == APPIRCMD_SCREEN_MENU)
    {
        return IsPowerOffCommand(cmd);
    }

    if (IsOverlay(ctx->screen))
    {
        if (IsBlockedByOverlay(cmd))
        {
            return false;
        }
        /* Eksklusivt overlay: et Filter-, DSD-LP- eller Gain-overlay tillader kun sin egen
           overlay-kommando. */
        if ((ctx->screen != APPIRCMD_SCREEN_OVERLAY_DISPLAY) && IsOverlayCommand(cmd) &&
            (OverlayFor(cmd) != ctx->screen))
        {
            return false;
        }
    }
    return true;
}

bool AppIrcmd_IsDirectInputAllowed(uint8_t inp, uint8_t maxInp, bool phonoPresent)
{
    if ((inp < APPIRCMD_INPUT_MIN) || (inp > maxInp))
    {
        return false;
    }
    return (inp != APPIRCMD_INPUT_PHONO) || phonoPresent;
}

uint8_t AppIrcmd_NextInput(uint8_t cur, uint8_t maxInp, bool phonoPresent, bool up)
{
    int step = up ? 1 : -1;
    int n    = (int)cur + step;

    if (!phonoPresent && (n == (int)APPIRCMD_INPUT_PHONO))
    {
        n += step;
    }
    if ((n < (int)APPIRCMD_INPUT_MIN) || (n > (int)maxInp))
    {
        return cur;   /* ingen wrap */
    }
    return (uint8_t)n;
}

uint8_t AppIrcmd_NextPcmFilter(uint8_t cur)
{
    return (cur >= APPIRCMD_PCM_FILTER_MAX) ? APPIRCMD_PCM_FILTER_MIN : (uint8_t)(cur + 1u);
}

/* Gælder overlay-kommandoen for det aktuelle input? (kommandotabellen, IR_control.c:356-426) */
static bool IsOverlayCommandApplicable(uint8_t cmd, const AppIrcmd_Context_t* ctx)
{
    bool usb = (ctx->curInp == APPIRCMD_INPUT_DSD_CAPABLE);
    switch (cmd)
    {
        case APPIRCMD_CMD_GAIN:
            return ctx->curInp >= APPIRCMD_INPUT_FIRST_DIGITAL;
        case APPIRCMD_CMD_DSD_LP:
            return usb && ctx->dsdActive;
        case APPIRCMD_CMD_FILTER:
            return (usb && !ctx->dsdActive) || (ctx->curInp > APPIRCMD_INPUT_DSD_CAPABLE);
        default:
            return false;
    }
}

static AppIrcmd_ActionKind_t OverlayCommandAction(uint8_t cmd)
{
    if (cmd == APPIRCMD_CMD_FILTER) { return APPIRCMD_ACT_FILTER_CYCLE; }
    if (cmd == APPIRCMD_CMD_DSD_LP) { return APPIRCMD_ACT_DSD_LP_TOGGLE; }
    return APPIRCMD_ACT_GAIN_TOGGLE;
}

/* FR-704: simple view viser overlayet; overlayet selv udfører og genstarter timeren (§9.24);
 * andre skærme (action, displaySimpleView) udfører direkte. */
static void MapOverlayCommand(uint8_t cmd, const AppIrcmd_Context_t* ctx, AppIrcmd_Action_t* a)
{
    if (!IsOverlayCommandApplicable(cmd, ctx))
    {
        return;
    }
    if (ctx->screen == APPIRCMD_SCREEN_SIMPLE)
    {
        a->kind  = APPIRCMD_ACT_SHOW_OVERLAY;
        a->param = (uint8_t)OverlayFor(cmd);
        return;
    }
    a->kind             = OverlayCommandAction(cmd);
    a->restartViewTimer = (ctx->screen == OverlayFor(cmd));
}

static void MapSelect(uint8_t inp, const AppIrcmd_Context_t* ctx, AppIrcmd_Action_t* a)
{
    /* §9.23: et input, der ikke findes, eller et genvalg gør intet. */
    if (AppIrcmd_IsDirectInputAllowed(inp, ctx->maxInp, ctx->phonoPresent) && (inp != ctx->curInp))
    {
        a->kind  = APPIRCMD_ACT_SELECT_INPUT;
        a->param = inp;
    }
}

/* Kommandotabellen (FR-701) for en tilladt kommando. */
static void MapCommand(uint8_t cmd, const AppIrcmd_Context_t* ctx, AppIrcmd_Action_t* a)
{
    bool standby = (ctx->power == APPIRCMD_POWER_STANDBY);

    if (cmd == APPIRCMD_CMD_INPUT10)
    {
        MapSelect(APPIRCMD_INPUT_DIRECT10, ctx, a);
        return;
    }
    if (cmd <= APPIRCMD_CMD_SELECT_MAX)
    {
        MapSelect(cmd, ctx, a);
        return;
    }
    if (IsOverlayCommand(cmd))
    {
        MapOverlayCommand(cmd, ctx, a);
        return;
    }

    switch (cmd)
    {
        case APPIRCMD_CMD_ON_OFF:
            a->kind = standby ? APPIRCMD_ACT_POWER_ON : APPIRCMD_ACT_POWER_OFF;
            break;

        case APPIRCMD_CMD_POWER_ON:
            if (standby) { a->kind = APPIRCMD_ACT_POWER_ON; }
            break;

        case APPIRCMD_CMD_POWER_OFF:
            if (!standby) { a->kind = APPIRCMD_ACT_POWER_OFF; }
            break;

        case APPIRCMD_CMD_MUTE:
            if ((ctx->curLvl > 0u) || ctx->avInput) { a->kind = APPIRCMD_ACT_MUTE_TOGGLE; }
            break;

        case APPIRCMD_CMD_VOL_UP:
        case APPIRCMD_CMD_VOL_DOWN:
            if (!ctx->inputMuted && !ctx->avInput)
            {
                a->kind = (cmd == APPIRCMD_CMD_VOL_UP) ? APPIRCMD_ACT_VOL_UP : APPIRCMD_ACT_VOL_DOWN;
            }
            break;

        case APPIRCMD_CMD_INPUT_UP:
        case APPIRCMD_CMD_INPUT_DOWN:
            MapSelect(AppIrcmd_NextInput(ctx->curInp, ctx->maxInp, ctx->phonoPresent,
                                         cmd == APPIRCMD_CMD_INPUT_UP),
                      ctx, a);
            break;

        case APPIRCMD_CMD_DISP:
            if ((ctx->screen == APPIRCMD_SCREEN_ACTION) || (ctx->screen == APPIRCMD_SCREEN_SIMPLE))
            {
                a->kind = APPIRCMD_ACT_SHOW_DISPLAY_VIEW;
            }
            else if (ctx->screen == APPIRCMD_SCREEN_OVERLAY_DISPLAY)
            {
                a->kind             = APPIRCMD_ACT_DISPLAY_MODE_CYCLE;
                a->restartViewTimer = true;
            }
            else
            {
                /* TODO (#17, PRD §4.9 FR-704): 15 på Filter-, DSD-LP- eller Gain-overlayet er ikke
                   beskrevet i PRD'en. Indtil afklaring gør den intet. */
            }
            break;

        case APPIRCMD_CMD_MONITOR:   /* §9.26: Helios har ingen monitor-funktion */
        default:                     /* FR-701: ukendte koder ignoreres */
            break;
    }
}

AppIrcmd_Action_t AppIrcmd_Map(uint8_t cmd, const AppIrcmd_Context_t* ctx)
{
    AppIrcmd_Action_t a = { APPIRCMD_ACT_NONE, 0u, false, false };

    if (!AppIrcmd_IsAllowed(cmd, ctx))
    {
        return a;
    }

    /* FR-707 gælder kun i ON; i standby og under opstart styrer power-sekvensen baglyset. */
    bool on = (ctx->power == APPIRCMD_POWER_ON);

    if (on && (ctx->display == APPIRCMD_DISPLAY_OFF) && !IsPowerOffCommand(cmd))
    {
        bool overlayOnSimple = IsOverlayCommand(cmd) && IsSimpleLike(ctx->screen);
        if (!overlayOnSimple)
        {
            bool known = (cmd <= APPIRCMD_CMD_MUTE) || (cmd == APPIRCMD_CMD_DISP) ||
                         (cmd == APPIRCMD_CMD_VOL_UP) || (cmd == APPIRCMD_CMD_VOL_DOWN) ||
                         (cmd == APPIRCMD_CMD_INPUT_UP) || (cmd == APPIRCMD_CMD_INPUT_DOWN) ||
                         IsOverlayCommand(cmd);
            if (known)
            {
                a.kind = APPIRCMD_ACT_WAKE_DISPLAY;   /* kun tænd; wake-guarden i app_ir sluger hold */
            }
            return a;
        }
        MapCommand(cmd, ctx, &a);
        a.wakeDisplay = (a.kind != APPIRCMD_ACT_NONE);   /* tændes ved skærmskiftet */
        return a;
    }

    MapCommand(cmd, ctx, &a);
    if (on && (ctx->display == APPIRCMD_DISPLAY_DIM) && (a.kind != APPIRCMD_ACT_NONE))
    {
        a.wakeDisplay = true;
    }
    return a;
}
