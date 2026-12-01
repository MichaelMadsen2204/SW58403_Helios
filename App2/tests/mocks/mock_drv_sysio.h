/*
 * mock_drv_sysio.h — host-mock af system-GPIO'erne (drv/drv_sysio.h, #7).
 *
 * Opsamler hver skrivning i en hændelseslog (ben + niveau, i kaldsrækkefølge), så tests kan
 * påstå både slutniveauet og rækkefølgen af relæer og forsyninger (FR-100, FR-105).
 * Kontrolfunktioner efter CONVENTIONS §11 "Mock-krav"; nulstilles i testens setUp().
 */
#pragma once

#include "drv/drv_sysio.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    MOCKDRVSYSIO_PIN_DPS_RELAY = 0,
    MOCKDRVSYSIO_PIN_SOFT_START,
    MOCKDRVSYSIO_PIN_TOUCH_RESET,
    MOCKDRVSYSIO_PIN_DISP_ON_STBY,
    MOCKDRVSYSIO_PIN_ONSTBY_LED,
    MOCKDRVSYSIO_PIN_GAD_LOGO,
    MOCKDRVSYSIO_PIN_COUNT
} MockDrvSysio_Pin_t;

typedef struct
{
    MockDrvSysio_Pin_t pin;
    bool               level;
} MockDrvSysio_Event_t;

/* Logkapacitet. Ved overløb tælles videre, men hændelserne gemmes ikke (se GetEventCount). */
#define MOCKDRVSYSIO_LOG_SIZE 128u

void     MockDrvSysio_Reset(void);                       /* alle niveauer false, log og tællere 0 */
bool     MockDrvSysio_GetLevel(MockDrvSysio_Pin_t pin);  /* seneste skrevne niveau */
uint32_t MockDrvSysio_GetWriteCount(MockDrvSysio_Pin_t pin);
uint32_t MockDrvSysio_GetEventCount(void);               /* antal skrivninger i alt siden Reset */
MockDrvSysio_Event_t MockDrvSysio_GetEvent(uint32_t index); /* index < min(count, LOG_SIZE) */
