/*
 * gui_bridge.c — GUI-bro (se gui_bridge.h).
 *
 * Ejer widget-sikkerhedsreglerne ét sted (§10, NFR-020): kun current screen røres, og aldrig midt
 * i et skærmskift. Legato-kaldene (legato_getCurrentScreen, legato_showScreen,
 * legato_isChangingScreens, leRedrawAll) er isoleret bag fire helpers, så broen kan host-testes
 * uden legato.h (UNIT_TEST-seam). Mekanismen er [D333] gui_bridge.c @ fe1787d.
 */
#include "gui_bridge.h"

#include <stddef.h>

typedef struct
{
    uint32_t              screenId;
    GuiBridge_RefreshFn_t refresh;
} GuiBridge_Entry_t;

typedef struct
{
    GuiBridge_DirtyGetFn_t   get;
    GuiBridge_DirtyClearFn_t clear;
} GuiBridge_DirtySource_t;

static GuiBridge_Entry_t       s_screens[GUIBRIDGE_MAX_SCREENS];
static uint8_t                 s_screenCount;
static GuiBridge_DirtySource_t s_sources[GUIBRIDGE_MAX_DIRTY_SOURCES];
static uint8_t                 s_sourceCount;

/* ---- Legato-seam: kun her røres det genererede skærm-API ---- */
#ifdef UNIT_TEST
static uint32_t s_testCurrent;
static bool     s_testChanging;
static uint32_t s_testLastShown;
static uint32_t s_testShowCount;
static uint32_t s_testRedrawAll;   /* nulstilles ikke af Init: testen måler delta */

static bool     BridgeIsChanging(void)    { return s_testChanging; }
static uint32_t BridgeCurrentScreen(void) { return s_testCurrent; }
static void     BridgeShow(uint32_t id)   { s_testLastShown = id; ++s_testShowCount; }
static void     BridgeRedrawAll(void)     { ++s_testRedrawAll; }

void     GuiBridge_TestSetCurrentScreen(uint32_t screenId) { s_testCurrent = screenId; }
void     GuiBridge_TestSetChanging(bool changing)          { s_testChanging = changing; }
uint32_t GuiBridge_TestGetLastShown(void)                  { return s_testLastShown; }
uint32_t GuiBridge_TestGetShowCount(void)                  { return s_testShowCount; }
uint32_t GuiBridge_TestGetRedrawAllCount(void)             { return s_testRedrawAll; }
#else
#include "gfx/legato/generated/le_gen_init.h"

static bool     BridgeIsChanging(void)    { return legato_isChangingScreens() != LE_FALSE; }
static uint32_t BridgeCurrentScreen(void) { return legato_getCurrentScreen(); }
static void     BridgeShow(uint32_t id)   { legato_showScreen(id); }
static void     BridgeRedrawAll(void)     { leRedrawAll(); }
#endif

/* Slå skærmens refresh-callback op (NULL, hvis ingen er registreret). */
static GuiBridge_RefreshFn_t FindRefresh(uint32_t screenId)
{
    for (uint8_t i = 0u; i < s_screenCount; ++i)
    {
        if (s_screens[i].screenId == screenId)
        {
            return s_screens[i].refresh;
        }
    }
    return NULL;
}

void GuiBridge_Init(void)
{
    s_screenCount = 0u;
    s_sourceCount = 0u;
#ifdef UNIT_TEST
    s_testCurrent   = 0u;
    s_testChanging  = false;
    s_testLastShown = 0u;
    s_testShowCount = 0u;
#endif
}

GuiBridge_Status_t GuiBridge_RegisterScreen(uint32_t screenId, GuiBridge_RefreshFn_t onRefresh)
{
    if (onRefresh == NULL)
    {
        return GUIBRIDGE_ERR_PARAM;
    }
    /* En ny registrering af samme ID opdaterer posten (idempotent Init af et skærm-modul). */
    for (uint8_t i = 0u; i < s_screenCount; ++i)
    {
        if (s_screens[i].screenId == screenId)
        {
            s_screens[i].refresh = onRefresh;
            return GUIBRIDGE_OK;
        }
    }
    if (s_screenCount >= GUIBRIDGE_MAX_SCREENS)
    {
        return GUIBRIDGE_ERR_FULL;
    }
    s_screens[s_screenCount].screenId = screenId;
    s_screens[s_screenCount].refresh  = onRefresh;
    ++s_screenCount;
    return GUIBRIDGE_OK;
}

GuiBridge_Status_t GuiBridge_RegisterDirtySource(GuiBridge_DirtyGetFn_t get,
                                                 GuiBridge_DirtyClearFn_t clear)
{
    if ((get == NULL) || (clear == NULL))
    {
        return GUIBRIDGE_ERR_PARAM;
    }
    for (uint8_t i = 0u; i < s_sourceCount; ++i)
    {
        if (s_sources[i].get == get)
        {
            s_sources[i].clear = clear;
            return GUIBRIDGE_OK;
        }
    }
    if (s_sourceCount >= GUIBRIDGE_MAX_DIRTY_SOURCES)
    {
        return GUIBRIDGE_ERR_FULL;
    }
    s_sources[s_sourceCount].get   = get;
    s_sources[s_sourceCount].clear = clear;
    ++s_sourceCount;
    return GUIBRIDGE_OK;
}

bool GuiBridge_IsScreenActive(uint32_t screenId)
{
    return !BridgeIsChanging() && (BridgeCurrentScreen() == screenId);
}

GuiBridge_Status_t GuiBridge_ShowScreen(uint32_t screenId)
{
    if (BridgeIsChanging())
    {
        return GUIBRIDGE_BUSY;   /* lad det igangværende skift afslutte først (§10) */
    }
    BridgeShow(screenId);
    return GUIBRIDGE_OK;
}

GuiBridge_Status_t GuiBridge_ShowScreenThen(uint32_t screenId, GuiBridge_PolicyFn_t onShown)
{
    if (onShown == NULL)
    {
        return GUIBRIDGE_ERR_PARAM;
    }
    GuiBridge_Status_t st = GuiBridge_ShowScreen(screenId);
    if (st == GUIBRIDGE_OK)
    {
        onShown();   /* kun når skiftet er udstedt; ved BUSY er intet ændret ([D333] #233) */
    }
    return st;
}

void GuiBridge_Tick(void)
{
    /* §10: rør aldrig widgets midt i et skærmskift. Vent, til det er sat. */
    if (BridgeIsChanging())
    {
        return;
    }
    /* Pull-baseret: kun arbejde, når noget synligt har ændret sig. Alle kilder læses, før der
       ryddes, så én kilde ikke skygger for en anden. */
    bool dirty = false;
    for (uint8_t i = 0u; i < s_sourceCount; ++i)
    {
        if (s_sources[i].get())
        {
            dirty = true;
        }
    }
    if (!dirty)
    {
        return;
    }

    GuiBridge_RefreshFn_t fn = FindRefresh(BridgeCurrentScreen());
    if (fn != NULL)
    {
        fn();   /* skærmen er current, og intet skift er i gang, så widget-adgang er sikker */
    }
    /* Ryd uanset: navigerer man senere til skærmen, synkroniserer dens OnShow alt, så et tick
       uden registreret skærm er harmløst ([D333]). */
    for (uint8_t i = 0u; i < s_sourceCount; ++i)
    {
        s_sources[i].clear();
    }
}

void GuiBridge_RedrawAll(void)
{
    BridgeRedrawAll();
}
