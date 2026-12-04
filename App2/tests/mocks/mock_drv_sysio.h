/*
 * mock_drv_sysio.h — host-mock af system-GPIO'erne (drv/drv_sysio.h, #7, #13).
 *
 * Opsamler hver skrivning i en hændelseslog (ben + niveau, i kaldsrækkefølge), så tests kan
 * påstå både slutniveauet og rækkefølgen af relæer og forsyninger (FR-100, FR-105).
 * Indgangene styres af testen: et fast niveau pr. indgang og for AC_RESULT/AC_RESET desuden en kø
 * af samples, der læses først (til majoriteten, §9.4). Systemhandlingerne tælles.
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
    MOCKDRVSYSIO_PIN_SP_RELAY,
    MOCKDRVSYSIO_PIN_IR_SOURCE,   /* true = front */
    MOCKDRVSYSIO_PIN_COUNT
} MockDrvSysio_Pin_t;

typedef struct
{
    MockDrvSysio_Pin_t pin;
    bool               level;
} MockDrvSysio_Event_t;

/* Logkapacitet. Ved overløb tælles videre, men hændelserne gemmes ikke (se GetEventCount). */
#define MOCKDRVSYSIO_LOG_SIZE 128u

/* Kapacitet for hver AC-samplekø. */
#define MOCKDRVSYSIO_SAMPLE_QUEUE_SIZE 32u

/*
 * Nulstil: alle udgange false, log og tællere 0, køerne tomme. Indgangene sættes til hvile:
 * AC_RESULT false (HIGH-net), AC_RESET true (venstre forsyning til stede), link, knap og
 * bootloader-pin inaktive, vækkekilde DSINT0.
 */
void     MockDrvSysio_Reset(void);
bool     MockDrvSysio_GetLevel(MockDrvSysio_Pin_t pin);  /* seneste skrevne niveau */
uint32_t MockDrvSysio_GetWriteCount(MockDrvSysio_Pin_t pin);
uint32_t MockDrvSysio_GetEventCount(void);               /* antal skrivninger i alt siden Reset */
MockDrvSysio_Event_t MockDrvSysio_GetEvent(uint32_t index); /* index < min(count, LOG_SIZE) */

/* Indgange: fast niveau, når køen er tom. */
void MockDrvSysio_SetAcResult(bool level);
void MockDrvSysio_SetAcReset(bool level);
void MockDrvSysio_SetLink12V(bool active);
void MockDrvSysio_SetOnOffButton(bool pressed);
void MockDrvSysio_SetActivateBootloader(bool active);
void MockDrvSysio_SetIoExpInt(bool active);   /* #15: IO_EXP_INT, default inaktiv */

/* Køer: de næste læsninger returnerer disse samples i rækkefølge, derefter det faste niveau. */
void MockDrvSysio_QueueAcResult(const bool* samples, uint32_t count);
void MockDrvSysio_QueueAcReset(const bool* samples, uint32_t count);

uint32_t MockDrvSysio_GetAcResultReadCount(void);
uint32_t MockDrvSysio_GetAcResetReadCount(void);
uint32_t MockDrvSysio_GetAcSampleDelayCount(void);       /* antal DrvSysio_AcSampleDelayUs-kald */
uint32_t MockDrvSysio_GetAcSampleDelayLastUs(void);      /* argumentet i seneste kald */
uint32_t MockDrvSysio_GetSoftwareResetCount(void);
uint32_t MockDrvSysio_GetBootloaderResetCount(void);

/* Standby (FR-120). Opvågning fra IDLE simuleres: efter n IdleWait-kald bliver IdleWoken sand
 * (n = 0: aldrig, så løkken styres af andre kilder). IdleArm rydder vækket som på target. */
void     MockDrvSysio_SetIdleWakeAfterWaits(uint32_t n);
uint32_t MockDrvSysio_GetDeepSleepCount(void);
uint32_t MockDrvSysio_GetIdleArmCount(void);
uint32_t MockDrvSysio_GetIdleWaitCount(void);
uint32_t MockDrvSysio_GetIdleDisarmCount(void);
bool     MockDrvSysio_IsIdleArmed(void);

/* Reset-årsag (§4.12). Værdien er det, DrvSysio_GetResetCauseRaw giver (0 efter Reset). */
void     MockDrvSysio_SetResetCauseRaw(uint32_t rcon);
uint32_t MockDrvSysio_GetResetCaptureCount(void);   /* antal DrvSysio_CaptureResetCause-kald */
