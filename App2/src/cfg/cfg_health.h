/*
 * cfg_health.h — Configuration Layer: tidskriterierne bag SYSTEM ERROR-koderne (PRD FR-830, #14).
 *
 * Kun data. Kilderne (I2C2- og I2C3-tællerne, U26-hjerteslaget og volumen-expandernes budget)
 * latcher efter disse tider, og app_health bygger sin undertrykkelse på deres rækkefølge
 * (_Static_assert i app_health.c, som [D333] app_health.c @ fe1787d). Tallene står ét sted, så
 * kilderne og app_health ikke kan glide fra hinanden.
 */
#pragma once

/* T_bus: så længe må I2C2 eller I2C3 fejle uden en bus-OK, før E11/E12 (I2C2) eller E23/E24 (I2C3)
   latcher (FR-830, [D333] SVCSYSTEM_BUS_FAULT_T_MS). */
#define CFG_HEALTH_T_BUS_MS                 2000u

/* T_E13: så længe uden en OK-læsning af U26's hjerteslag (TIM-80, 1000 ms), før E13 latcher
   (FR-830, [D333] SVCAMP_U21_UNRESPONSIVE_MS). */
#define CFG_HEALTH_T_E13_MS                 5000u

/* Budgettet pr. volumen-expander (U16, U20) før E21/E22 (FR-830, [D333] #235:
   SVCVOLUME_EXPANDER_INIT_ATTEMPTS og SVCVOLUME_EXPANDER_INIT_RETRY_MS). Første forsøg sker ved
   t = 0, og expanderen er død ved forsøg nr. ATTEMPTS ([D333] svc_volume.c:99-105), dvs. efter
   (ATTEMPTS − 1) × RETRY_MS. I Helios er forsøgene svc_volume's genforsøg af failsafe, og en
   fejl tæller højst én gang pr. RETRY_MS, så BUDGET_MS er den korteste tid til E21/E22 (#14). */
#define CFG_HEALTH_EXPANDER_ATTEMPTS        10u
#define CFG_HEALTH_EXPANDER_RETRY_MS        500u
#define CFG_HEALTH_EXPANDER_BUDGET_MS       ((CFG_HEALTH_EXPANDER_ATTEMPTS - 1u) * CFG_HEALTH_EXPANDER_RETRY_MS)
