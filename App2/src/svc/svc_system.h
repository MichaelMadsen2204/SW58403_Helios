/*
 * svc_system.h — Service Layer: system-indgange, AC-måling og systemhandlinger (#13).
 *
 * Tynd semantisk service over drv_sysio, så Application Layer (app_core, app_boot, app_link12v)
 * kan træffe boot-, link-, AC- og bootloader-beslutninger uden at kende pins (CONVENTIONS §1).
 * Skabelonen er D333's svc_system (SW_U3_REBUILD @ fe1787d, svc_system.c:68-113, PRD §8): kun de
 * dele, #13 bruger, er taget med. Watchdog og diagnostik kommer i egne issues. Reset-årsagen er
 * med (§4.1, §4.12), fordi BNK-02 skal kunne skelne deep sleep fra POR og DMT-reset.
 *
 * AC-målingen (FR-108, §9.4) er D333's SvcSystem_MeasureAcVariant: 9 samples med 100 µs imellem,
 * og majoriteten afgør. Helios bruger samme majoritet på AC_RESET (venstre forsyning). Målingen
 * blokerer i 8 × 100 µs; den kører kun ved AC-checket og i gentjekket på fejlskærmen (som D333).
 *
 * ONSTBY_LED skrives både af svc_power (ON/OFF) og her (blink på AC-fejlskærmen). De to skriver
 * aldrig samtidig: på fejlskærmen står svc_power i STANDBY og rører ikke LED'en (som D333).
 *
 * Alle funktioner er main-loop only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* §9.4 (D333 svc_system.c:58-59): ulige antal, så majoriteten altid afgør. Bænktestes (BNK-03). */
#define SVCSYSTEM_AC_SAMPLE_COUNT       9u
#define SVCSYSTEM_AC_SAMPLE_SPACING_US  100u

/* AC_RESULT ved majoritet: CFG_PRODUCT_VOLTAGE_LOW eller _HIGH. Ingen sideeffekt på relæet. */
uint8_t SvcSystem_MeasureAcVariant(void);

/* AC_RESET ved majoritet: true = venstre forsyning er til stede (FR-108, §9.4). */
bool SvcSystem_MeasureLeftSupplyPresent(void);

/* Sæt SP_RELAY efter spændingsvarianten (CFG_PRODUCT_VOLTAGE_LOW giver relæ til). */
void SvcSystem_ApplyVoltageRelay(uint8_t variant);

/* ON/STBY-LED'en (blink på AC-fejlskærmen, FR-108). */
void SvcSystem_SetStatusLed(bool on);

/* Rå indgange (én læsning, uden debounce; debounce ejes af app-laget via svc_debounce). */
bool SvcSystem_IsLink12VActive(void);
bool SvcSystem_IsOnOffButtonPressed(void);
bool SvcSystem_IsBootloaderRequested(void);   /* RA5 aktiv */

/* IR-modtageren: true = frontpanelet, false = bagpanelet (FR-705, IR_SOURCE). Kompositionsroden
 * sætter den ved opstart ud fra irSource (beslutningen på #8). */
void SvcSystem_SetIrSource(bool front);

/* Kontrolbussen I²C2 (EEPROM, DAC-modulet): registrér driverens PLIB-callback (MCC-004, #18 5a).
 * Kaldes én gang i APP_Initialize, før første I²C2-transfer. */
void SvcSystem_InitControlBus(void);

/* Volumenbussen I²C3 (U16, U20): registrér driverens PLIB-callback (MCC-004, #19).
 * Kaldes én gang i APP_Initialize, før første I²C3-transfer. */
void SvcSystem_InitVolumeBus(void);

/* --- Standby (FR-120). Valget mellem deep sleep og IDLE og løkken ligger i app_boot. ---
 * UART1 drænes før sleep, så den sidste linje (fx "#0:00;") er ude (PRD §4.1). */

/* Deep sleep, vækkes af INT0. Opvågning er et reset. Vender kun tilbage, hvis MCU'en ikke kom i
 * deep sleep. */
void SvcSystem_EnterDeepSleep(void);

/* IDLE i trin: Arm (dræn UART1, INT0 på link-slip, CN på knappen), Wait (én IDLE), Woken (INT0 eller
 * knappen har fyret siden Arm), Disarm. */
void SvcSystem_IdleArm(void);
void SvcSystem_IdleWait(void);
bool SvcSystem_IdleWoken(void);
void SvcSystem_IdleDisarm(void);

/* --- Reset-årsag (§4.1, §4.12, WDT-005) ---
 * Tolkningen er en antagelse, indtil BNK-04 har målt en baseline af den rå RCON på MZ DA. Derfor
 * viser boot-linjen altid den rå værdi ved siden af. */
typedef enum
{
    SVCSYSTEM_RESET_UNKNOWN = 0,   /* ingen af de kendte årsagsbits */
    SVCSYSTEM_RESET_WATCHDOG,      /* DMTO eller WDTO. Vinder over alt andet */
    SVCSYSTEM_RESET_DEEP_SLEEP,    /* DPSLP: opvågning fra deep sleep (FR-120) */
    SVCSYSTEM_RESET_POWER_ON,      /* POR eller BOR */
    SVCSYSTEM_RESET_MCLR,          /* EXTR */
    SVCSYSTEM_RESET_SOFTWARE,      /* SWR (FR-108, bootloader-triggeren) */
    SVCSYSTEM_RESET_COUNT
} SvcSystem_ResetCause_t;

/* Læs og ryd RCON én gang (drv_sysio). Kaldes først i APP_Initialize, før noget tolkes. */
void SvcSystem_CaptureResetCause(void);
/* Den gemte RCON uden bit 30-31, som ingen information bærer (WDT-004, WDT-005). */
uint32_t SvcSystem_GetResetRcon(void);
/* Årsagen til den gemte RCON. */
SvcSystem_ResetCause_t SvcSystem_GetResetCause(void);
/* Ren tolkning med fast prioritet: watchdog > deep sleep > POR/BOR > MCLR > software > ukendt. */
SvcSystem_ResetCause_t SvcSystem_ClassifyReset(uint32_t rcon);

/* Software-reset (FR-108: match på fejlskærmen). Returnerer ikke på target. */
void SvcSystem_SoftwareReset(void);

/* Skriv bootloader-triggeren og lav software-reset (FR-1100). Returnerer ikke på target. */
void SvcSystem_ResetToBootloader(void);
