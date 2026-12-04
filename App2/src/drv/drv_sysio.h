/*
 * drv_sysio.h — system-GPIO'er til power-sekvensen (PRD §3.1 "drv_sysio", §4.1, #7, #13).
 *
 * Rene udgangs-setters for de power-relaterede GPIO'er (PRD §3.1, "GPIO ud (power)"):
 *   DPS_RELAY_ON_OFF (RG8), SOFT_START_ON_OFF (RG7), DRV_TOUCH_PIN_RESET, GLCD_DISP_ON_STBY
 *   (RH10), ONSTBY_LED, GAD_LOGO og SP_RELAY (RB2, AC-spændingsvalg, FR-108).
 * Indgange og systemhandlinger til boot-beslutning, 12V-link, AC-kontrol og bootloader (#13):
 *   AC_RESULT, AC_RESET, LINK_12V, ON_OFF_BUTTON, ACTIVATE_BOOTLOADER (RA5), vækkekilden efter
 *   deep sleep, software-reset og bootloader-triggeren (PRD §4.13).
 *
 * Seam: Headeren må ikke inkludere Harmony. På target leveres funktionerne af drv_sysio.c
 * (PLIB-GPIO, separat HITL-issue). På host linkes tests/mocks/mock_drv_sysio.c i stedet.
 *
 * En GPIO-skrivning eller -læsning kan ikke fejle, så funktionerne er void/bool (CONVENTIONS §6).
 * Indgangene returnerer det LOGISKE niveau; polariteten (aktiv lav o.l.) ejes af driveren.
 * Reset-årsagen (PRD §3.1, §4.12): RCON læses og ryddes én gang ved opstart. Tolkningen ligger i
 * svc_system, så den kan testes på host.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* --- Udgange --- */
void DrvSysio_SetDpsRelay(bool on);          /* DPS_RELAY_ON_OFF: true = relæ til */
void DrvSysio_SetSoftStart(bool on);         /* SOFT_START_ON_OFF: true = soft start til */
void DrvSysio_SetTouchReset(bool asserted);  /* DRV_TOUCH_PIN_RESET: true = touch holdes i reset */
void DrvSysio_SetDispOnStby(bool on);        /* GLCD_DISP_ON_STBY: true = display til */
void DrvSysio_SetOnStbyLed(bool on);         /* ONSTBY_LED: true = tændt */
void DrvSysio_SetGadLogo(bool on);           /* GAD_LOGO: true = logo tændt */
void DrvSysio_SetSpRelay(bool on);           /* SP_RELAY: true = LOW-net (ac_check.c set_relay_for) */
void DrvSysio_SetIrSource(bool front);       /* IR_SOURCE (RH11): true = frontpanelets modtager */

/* --- Indgange (logisk niveau) --- */
bool DrvSysio_GetAcResult(void);             /* AC_RESULT: true ⇒ LOW-net (ac_check.h:43-49) */
bool DrvSysio_GetAcReset(void);              /* AC_RESET: true = venstre forsyning til stede */
bool DrvSysio_GetLink12V(void);              /* LINK_12V: true = linket aktivt (pinnen er aktiv lav) */
bool DrvSysio_GetOnOffButton(void);          /* ON_OFF_BUTTON: true = trykket */
bool DrvSysio_GetActivateBootloader(void);   /* ACTIVATE_BOOTLOADER (RA5): true = aktiv (pin lav) */
bool DrvSysio_GetIoExpInt(void);             /* IO_EXP_INT: true = aktiv (pinnen er lav; U26 har en hændelse, FR-403) */

/*
 * Blokerende ventetid mellem to AC-samples (§9.4, som D333 svc_system's CORETIMER_DelayUs).
 * Kun til AC-majoriteten ved AC-checket og gentjekket på fejlskærmen: 8 × 100 µs pr. måling.
 */
void DrvSysio_AcSampleDelayUs(uint32_t us);

/* --- Reset-årsag (PRD §4.12, WDT-005) ---
 * RCON-bits på PIC32MZ DA (DFP 1.5.231, p32mz2064dar176.h). Headeren må ikke inkludere Harmony, så
 * de står her som tal. drv_sysio.c tjekker dem mod _RCON_*_MASK med _Static_assert.
 * Bit 29 hedder både HVDCORE og HVD1V8R i DFP'en. */
#define DRVSYSIO_RCON_POR        (1u << 0)
#define DRVSYSIO_RCON_BOR        (1u << 1)
#define DRVSYSIO_RCON_IDLE       (1u << 2)
#define DRVSYSIO_RCON_SLEEP      (1u << 3)
#define DRVSYSIO_RCON_WDTO       (1u << 4)
#define DRVSYSIO_RCON_DMTO       (1u << 5)
#define DRVSYSIO_RCON_SWR        (1u << 6)
#define DRVSYSIO_RCON_EXTR       (1u << 7)
#define DRVSYSIO_RCON_CMR        (1u << 9)
#define DRVSYSIO_RCON_DPSLP      (1u << 10)
#define DRVSYSIO_RCON_VBAT       (1u << 16)
#define DRVSYSIO_RCON_VBPOR      (1u << 17)
#define DRVSYSIO_RCON_BCFGFAIL   (1u << 26)
#define DRVSYSIO_RCON_BCFGERR    (1u << 27)
#define DRVSYSIO_RCON_HVDCORE    (1u << 29)

/* Alle årsagsbits, som ryddes efter læsningen (§4.12). Bit 30-31 er ikke med. */
#define DRVSYSIO_RCON_CAUSE_MASK (DRVSYSIO_RCON_POR | DRVSYSIO_RCON_BOR | DRVSYSIO_RCON_IDLE        \
                                  | DRVSYSIO_RCON_SLEEP | DRVSYSIO_RCON_WDTO | DRVSYSIO_RCON_DMTO  \
                                  | DRVSYSIO_RCON_SWR | DRVSYSIO_RCON_EXTR | DRVSYSIO_RCON_CMR     \
                                  | DRVSYSIO_RCON_DPSLP | DRVSYSIO_RCON_VBAT | DRVSYSIO_RCON_VBPOR \
                                  | DRVSYSIO_RCON_BCFGFAIL | DRVSYSIO_RCON_BCFGERR                 \
                                  | DRVSYSIO_RCON_HVDCORE)

/* Læs hele RCON, gem den rå værdi, og ryd DRVSYSIO_RCON_CAUSE_MASK. Kun den første kald læser.
 * Senere kald gør intet, for efter rydningen er årsagen væk. Kaldes først i APP_Initialize. */
void     DrvSysio_CaptureResetCause(void);
/* Den gemte, rå RCON (også bit 30-31). 0 før CaptureResetCause. */
uint32_t DrvSysio_GetResetCauseRaw(void);

/* --- Systemhandlinger (returnerer ikke på target) --- */
void DrvSysio_SoftwareReset(void);           /* software-reset (FR-108: ved match på fejlskærmen) */

/* --- Standby (FR-120, PRD §4.1). ISR'erne sætter kun et flag (NFR-010). ---
 * INT0 er udgangen af en AND-gate af knap, IR og 12V-link (§2). Faldende flanke = en af dem blev
 * aktiv. Stigende flanke = alle er inaktive igen, dvs. linket er sluppet, mens enheden lå i IDLE
 * (antagelse om gatens niveauer, bekræftes på bænken, BNK-02). */

/* Deep sleep med INT0 på faldende flanke. Opvågning er et reset (§4.1). Vender kun tilbage, hvis
 * MCU'en ikke kom i deep sleep. */
void DrvSysio_EnterDeepSleep(void);

/* Armér IDLE: vækkeflaget ryddes, INT0 sættes på stigende flanke (linket slippes), og CN på
 * knappen slås til. IR-modtagerens CN styres af drv_ir_rc5. */
void DrvSysio_IdleArm(void);
/* Én IDLE. Vender tilbage ved ethvert interrupt, også systemets egne timere og IdleArm's
 * periodiske gentjek (højst 10 ms, #51 fund 3). */
void DrvSysio_IdleWait(void);
/* Sand, når INT0 eller knappens CN har fyret siden IdleArm. */
bool DrvSysio_IdleWoken(void);
/* Afslut IDLE: CN på knappen fra, INT0 fra og tilbage på faldende flanke. */
void DrvSysio_IdleDisarm(void);
/* Skriv BTL-triggeren 0x5048434D ×4 på KVA1(0x80000000) og lav software-reset (§4.13, FR-1100). */
void DrvSysio_ResetToBootloader(void);
