/*
 * app_display.c — baglys-politik (se app_display.h).
 *
 * Procenten pr. mode kommer fra cfg_product (1.0's setDisplayIntensity- og autoDispTimeOut-
 * værdier). 0–3 er faste. AUTO OFF og AUTO DIM lyser 100 %, mens de er aktive, og går til
 * tabelværdien (0 % og 15 %), når T_DIM udløber. Alle varigheder måles som (uint32_t)(nu − start),
 * så de er wrap-sikre.
 */
#include "app_display.h"
#include "cfg/cfg_settings.h"
#include "cfg/cfg_product.h"

_Static_assert(CFG_SETTINGS_DISPMODE_DIM == CFG_PRODUCT_DISPMODE_AUTO_DIM,
               "cfg_settings' default-mode og cfg_product's AUTO DIM er samme 1.0-kode (5)");
_Static_assert(CFG_SETTINGS_DISPMODE_MAX == (CFG_PRODUCT_DISPMODE_COUNT - 1u),
               "load-grænsen for dispMode skal dække netop tabellens modes");

static const uint8_t k_BacklightPct[CFG_PRODUCT_DISPMODE_COUNT] =
{
    CFG_PRODUCT_BACKLIGHT_PCT_100,
    CFG_PRODUCT_BACKLIGHT_PCT_75,
    CFG_PRODUCT_BACKLIGHT_PCT_50,
    CFG_PRODUCT_BACKLIGHT_PCT_25,
    CFG_PRODUCT_BACKLIGHT_PCT_AUTO_OFF,
    CFG_PRODUCT_BACKLIGHT_PCT_AUTO_DIM,
};

typedef enum
{
    APPDISPLAY_FADE_NONE = 0,
    APPDISPLAY_FADE_IN,
    APPDISPLAY_FADE_OUT,
} AppDisplay_Fade_t;

static uint32_t          s_lastActivityMs;  /* seneste mode-anvendelse eller aktivitet */
static bool              s_armed;           /* T_DIM armeret (kun på en dæmpbar mode) */
static bool              s_dimmed;          /* auto-dæmpet eller auto-slukket */
static uint8_t           s_pct;             /* mål-procent */
static bool              s_dirty;           /* mål-procent ændret siden TakeDirty */
static bool              s_modePending;     /* mode ændret uden for skærm, anvendes i Tick */
static bool              s_held;            /* menu- eller overlay-hold */
static bool              s_swapPending;     /* FR-880: venter på T_SCREENSWAP */
static uint32_t          s_swapStartMs;
static AppDisplay_Fade_t s_fade;            /* FR-881 */
static uint32_t          s_fadeStartMs;

static uint8_t CurMode(void)
{
    uint8_t m = (uint8_t)(CfgSettings_GetAll()->dispMode & CFG_SETTINGS_DISP_MODE_MASK);
    if (m >= CFG_PRODUCT_DISPMODE_COUNT)
    {
        m = CFG_PRODUCT_DISPMODE_100;
    }
    return m;
}

static bool IsDimmable(uint8_t mode)
{
    return (mode == CFG_PRODUCT_DISPMODE_AUTO_OFF) || (mode == CFG_PRODUCT_DISPMODE_AUTO_DIM);
}

static void SetPct(uint8_t pct)
{
    if (pct != s_pct)
    {
        s_pct   = pct;
        s_dirty = true;
    }
}

/* Mål-procenten ud fra hold, mode og dæmpning. */
static void Recompute(void)
{
    if (s_held)
    {
        SetPct(CFG_PRODUCT_BACKLIGHT_PCT_FULL);
        return;
    }
    uint8_t mode     = CurMode();
    uint8_t tablePct = k_BacklightPct[mode];
    if (IsDimmable(mode))
    {
        SetPct(s_dimmed ? tablePct : CFG_PRODUCT_BACKLIGHT_PCT_FULL);
    }
    else
    {
        SetPct(tablePct);
    }
}

void AppDisplay_Init(void)
{
    s_lastActivityMs = 0u;
    s_armed          = false;
    s_dimmed         = false;
    s_pct            = 0u;
    s_dirty          = false;
    s_modePending    = false;
    s_held           = false;
    s_swapPending    = false;
    s_swapStartMs    = 0u;
    s_fade           = APPDISPLAY_FADE_NONE;
    s_fadeStartMs    = 0u;
}

void AppDisplay_ApplyMode(uint32_t nowMs)
{
    /* Tilbage på en driftsskærm: holdet udløses, og et ventende skift eller en fade er forbi. */
    s_held           = false;
    s_swapPending    = false;
    s_fade           = APPDISPLAY_FADE_NONE;
    s_lastActivityMs = nowMs;
    s_dimmed         = false;
    s_armed          = IsDimmable(CurMode());
    Recompute();
}

void AppDisplay_NoteActivity(uint32_t nowMs)
{
    if (s_held || s_swapPending || (s_fade != APPDISPLAY_FADE_NONE))
    {
        return;   /* holdet, skiftet eller fade'en ejer procenten; ApplyMode armerer bagefter */
    }
    s_lastActivityMs = nowMs;
    s_armed          = IsDimmable(CurMode());
    if (s_dimmed)
    {
        s_dimmed = false;
        Recompute();
    }
}

void AppDisplay_NoteModeChanged(void)
{
    s_modePending = true;
}

void AppDisplay_BeginMenuHold(void)
{
    s_held        = true;
    s_swapPending = false;   /* et ventende skift må ikke udløse holdet bagefter */
    s_armed       = false;   /* T_DIM står stille i menuen (FR-882) */
    s_dimmed      = false;
    Recompute();
}

void AppDisplay_BeginOverlayHold(void)
{
    AppDisplay_BeginMenuHold();   /* FR-816: "som i menuen" */
}

void AppDisplay_EndMenuHold(uint32_t nowMs)
{
    AppDisplay_ApplyMode(nowMs);
}

bool AppDisplay_IsMenuHeld(void)
{
    return s_held;
}

void AppDisplay_BeginScreenSwap(uint32_t nowMs)
{
    s_swapPending = true;
    s_swapStartMs = nowMs;
    s_armed       = false;   /* T_DIM armeres først, når modens intensitet er sat */
}

void AppDisplay_BlankForSwap(void)
{
    s_swapPending = false;   /* det nye skifts OnShow starter T_SCREENSWAP forfra */
    s_armed       = false;
    SetPct(0u);
}

bool AppDisplay_IsSwapPending(void)
{
    return s_swapPending;
}

static void StartFade(AppDisplay_Fade_t dir, uint32_t nowMs)
{
    s_fade        = dir;
    s_fadeStartMs = nowMs;
    s_swapPending = false;
    s_armed       = false;
    s_dimmed      = false;
    SetPct((dir == APPDISPLAY_FADE_IN) ? 0u : (uint8_t)APPDISPLAY_FADE_STEPS);
}

void AppDisplay_StartFadeIn(uint32_t nowMs)
{
    StartFade(APPDISPLAY_FADE_IN, nowMs);
}

void AppDisplay_StartFadeOut(uint32_t nowMs)
{
    StartFade(APPDISPLAY_FADE_OUT, nowMs);
}

bool AppDisplay_IsFading(void)
{
    return s_fade != APPDISPLAY_FADE_NONE;
}

/* Ét fade-skridt. Trin k (0–39) gælder fra start + k × 50 ms. Efter 40 trin er fade'en slut: ind
 * bliver stående på 39 %, og ud slutter på 0 % (1.0 sætter 0 lige efter løkken). */
static void TickFade(uint32_t nowMs)
{
    uint32_t k = (uint32_t)(nowMs - s_fadeStartMs) / APPDISPLAY_FADE_STEP_MS;
    if (k >= APPDISPLAY_FADE_STEPS)
    {
        if (s_fade == APPDISPLAY_FADE_OUT)
        {
            SetPct(0u);
        }
        else
        {
            SetPct((uint8_t)(APPDISPLAY_FADE_STEPS - 1u));
        }
        s_fade = APPDISPLAY_FADE_NONE;
        return;
    }
    SetPct((s_fade == APPDISPLAY_FADE_IN) ? (uint8_t)k : (uint8_t)(APPDISPLAY_FADE_STEPS - k));
}

void AppDisplay_Tick(uint32_t nowMs)
{
    if (s_fade != APPDISPLAY_FADE_NONE)
    {
        TickFade(nowMs);
        return;
    }
    if (s_swapPending)
    {
        if ((uint32_t)(nowMs - s_swapStartMs) < APPDISPLAY_T_SCREENSWAP_MS)
        {
            return;   /* FR-880: baglyset står uændret */
        }
        AppDisplay_ApplyMode(nowMs);   /* udløser også et menu- eller overlay-hold */
        s_modePending = false;
        return;
    }
    if (s_held)
    {
        /* 100 % og T_DIM står stille. En mode-ændring under holdet anvendes, når driftsskærmen
           vises igen (ApplyMode). */
        return;
    }
    if (s_modePending)
    {
        s_modePending = false;
        AppDisplay_ApplyMode(nowMs);
    }
    if (!s_armed || s_dimmed)
    {
        return;
    }
    if (!IsDimmable(CurMode()))
    {
        s_armed = false;
        return;
    }
    if ((uint32_t)(nowMs - s_lastActivityMs) >= APPDISPLAY_T_DIM_MS)
    {
        s_dimmed = true;
        Recompute();
    }
}

uint8_t AppDisplay_GetPercent(void)
{
    return s_pct;
}

bool AppDisplay_TakeDirty(void)
{
    bool d  = s_dirty;
    s_dirty = false;
    return d;
}

bool AppDisplay_IsDimmed(void)
{
    return s_dimmed;
}

bool AppDisplay_IsOff(void)
{
    return s_dimmed && (CurMode() == CFG_PRODUCT_DISPMODE_AUTO_OFF);
}
