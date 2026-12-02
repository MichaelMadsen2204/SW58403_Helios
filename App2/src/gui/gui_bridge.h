/*
 * gui_bridge.h — GUI Layer: bro mellem Legato-skærmene og Application Layer (PRD §4.10, §3.3).
 *
 * Holder de ufravigelige widget-sikkerhedsregler ét sted (NFR-020, CONVENTIONS §10): intet widget
 * tilgås, medmindre dets skærm er current screen, og aldrig midt i et skærmskift. Broen validerer
 * skærmskift og kører en dirty-drevet opdatering af den aktive skærm.
 *
 * Mekanismen er [D333] gui_bridge @ fe1787d (PRD §1). Opdateringsmodellen er pull-baseret: hver
 * gui_<skærm>.c synkroniserer sine widgets i OnShow og registrerer en refresh-callback hos broen.
 * GuiBridge_Tick poller App-lagets dirty-flag og kalder kun den aktive skærms callback, når noget
 * synligt har ændret sig.
 *
 * Forskel fra [D333]: D333's Tick læser app_audio_ctrl's og app_fan's dirty-flag direkte. Helios
 * har ingen blæser, men har app_health's flag til SYSTEM ERROR. Derfor registreres dirty-kilderne
 * (GuiBridge_RegisterDirtySource), typisk fra gui-modulernes Init, fx AppAudioCtrl_GetDirtyFlag og
 * AppAudioCtrl_ClearDirtyFlag. Læs og ryd sker i samme rækkefølge som i D333. Broen bygges og
 * testes derfor uden App-modulerne. D333's GuiBridge_GetAudioState er udeladt: Skærmene kalder
 * AppAudioCtrl_GetState direkte (GUI→App, CONVENTIONS §1).
 *
 * Host-testbar: Legato-kaldene er isoleret bag en UNIT_TEST-seam i gui_bridge.c.
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    GUIBRIDGE_OK = 0,
    GUIBRIDGE_BUSY,      /* afvist: skærmskift i gang (rør ikke widgets, §10) */
    GUIBRIDGE_ERR_PARAM, /* ugyldigt argument (NULL-callback m.m.) */
    GUIBRIDGE_ERR_FULL,  /* registreringstabellen er fuld */
} GuiBridge_Status_t;

/* Kaldes af broen, når den aktive skærms synlige tilstand skal genopfriskes.
   Kaldes kun, mens skærmen er current screen og intet skift er i gang (§10). */
typedef void (*GuiBridge_RefreshFn_t)(void);

/* En dirty-kilde i Application Layer: get læser flaget, clear rydder det (fx
   AppHealth_GetDirtyFlag og AppHealth_ClearDirtyFlag). */
typedef bool (*GuiBridge_DirtyGetFn_t)(void);
typedef void (*GuiBridge_DirtyClearFn_t)(void);

/* Kapaciteter. Skærmtabellen skal rumme Legatos genererede skærmtal (FR-800: 1.0's 23 skærme
   minus SN_SET plus autoStandby og autoStandbyWarning = 24) med luft. Dirty-kilderne er få. */
#define GUIBRIDGE_MAX_SCREENS        26u
#define GUIBRIDGE_MAX_DIRTY_SOURCES  8u

/* Nulstil registreringer og intern tilstand. Kaldes én gang fra APP_Initialize() FØR alle
 * gui-modulernes Init, for Init sletter de registreringer, der allerede er lavet. Dirty-kilder, som
 * #21 skal registrere: AppAudioCtrl_GetDirtyFlag/ClearDirtyFlag (volumen, input og mute på
 * action og simple view) og AppHealth_GetDirtyFlag/ClearDirtyFlag (SYSTEM ERROR). */
void GuiBridge_Init(void);

/* Poll dirty-kilderne og opdatér den aktive skærm. Kaldes hvert APP_Tasks-gennemløb (main-loop,
   aldrig ISR). No-op under skærmskift (§10), og flagene bevares så til skiftet er sat. */
void GuiBridge_Tick(void);

/* Registrér en skærms refresh-callback på dens Legato-screenID (fra le_gen_init.h). En ny
   registrering af samme ID erstatter den gamle. ERR_PARAM ved NULL-callback, ERR_FULL ved fuld
   tabel. */
GuiBridge_Status_t GuiBridge_RegisterScreen(uint32_t screenId, GuiBridge_RefreshFn_t onRefresh);

/* Registrér en dirty-kilde. Samme get-funktion to gange fylder ikke tabellen. ERR_PARAM ved
   NULL, ERR_FULL ved fuld tabel. */
GuiBridge_Status_t GuiBridge_RegisterDirtySource(GuiBridge_DirtyGetFn_t get,
                                                 GuiBridge_DirtyClearFn_t clear);

/* true netop, når screenId er current screen, og intet skift er i gang. Skærm-moduler SKAL gate
   al widget-adgang uden for OnShow gennem denne (§10, NFR-020). */
bool GuiBridge_IsScreenActive(uint32_t screenId);

/* INVARIANT "SHOWSCREEN-KUN-I-GUI" ([D333] #179): GuiBridge_ShowScreen kaldes udelukkende fra
   gui/. Hverken Application Layer, Service Layer eller en ISR må kalde den. Det er invarianten,
   der gør et ShowScreen bag en GuiBridge_IsScreenActive()-gate BUSY-frit.
   Valideret skærmskift: afvises med BUSY, hvis et skift allerede er i gang. */
GuiBridge_Status_t GuiBridge_ShowScreen(uint32_t screenId);

/* Politik efter lykkedes skift ([D333] #233). En App-politik, der hører til et skærmskift (fx
   menu-entry og menu-exit, FR-882), udføres kun, når skiftet er accepteret. Ved BUSY sker intet,
   så et nyt tryk gentager begge dele. ERR_PARAM ved NULL-politik, og så udstedes intet skift. */
typedef void (*GuiBridge_PolicyFn_t)(void);
GuiBridge_Status_t GuiBridge_ShowScreenThen(uint32_t screenId, GuiBridge_PolicyFn_t onShown);

/* Tegn hele skærmen om (leRedrawAll). Skærm-agnostisk ([D333] #261): leRedrawAll invaliderer
   lagets layer->root, som ejes af laget fra leAddLayer til leRemoveLayer. Skærmens root0 er kun et
   barn af den, og screenHide_* fjerner netop root0. Kaldet er derfor sikkert, også mens et skift
   er i gang. Main-loop only. */
void GuiBridge_RedrawAll(void);

#ifdef UNIT_TEST
/* Host-test-seam: simulér Legatos skærmkontrol uden legato.h. */
void     GuiBridge_TestSetCurrentScreen(uint32_t screenId);
void     GuiBridge_TestSetChanging(bool changing);
uint32_t GuiBridge_TestGetRedrawAllCount(void);
uint32_t GuiBridge_TestGetLastShown(void);
uint32_t GuiBridge_TestGetShowCount(void);
#endif

#ifdef __cplusplus
}
#endif
