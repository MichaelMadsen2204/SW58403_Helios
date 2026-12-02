/*
 * app_uartcmd.h — UART-testinterfacets kommandoer (Application Layer, PRD FR-1200, §9.44–9.50).
 *
 * Oversætter de validerede rammer fra app_testcmd til handlinger og sender kvitteringerne
 * `#<c>:<vv>;\r\n`. Kommandosættet og teksterne er Helios 1.0's (`uart_control.c`) med 2.0's
 * afvigelser og [D333]'s testkommandoer (PRD §4.12-tabellen):
 *
 *   $1 volumen       $2 input        $3 mute        $5 IR-kilde      $6 fabriksreset
 *   $8 livsprøve     $9 SN           $T $H $t $S SN-cifre            $B AC-resultat
 *   $C fejlstatus    $D fritekst     $E slet EEPROM $I I²C2          $M DDR2
 *   $N NACK          $W watchdog     andet -> "uart unknown command '<c>'" (§10.5)
 *
 * Afhængigheder: Handlingerne ligger i moduler, som app_uartcmd ikke inkluderer (svc_volume,
 * svc_power, svc_settings, svc_system ...). Kompositionsroden giver dem som en
 * afhængighedstabel (AppUartcmd_Deps_t) ved Init. Tabellen er smal: én funktion pr. handling eller
 * aflæsning, ingen registersemantik. Fritekst-kontakten (`$D`) er en tværgående primitiv og kaldes
 * direkte (CONVENTIONS §1).
 *
 * app_health (`$C`) går også via tabellen, så testen kan give fejlbyten direkte uden at bygge
 * app_health's kilder op. Kun typen og sidekonstanterne hentes fra app_health.h, og
 * kompositionsroden sætter GetFaultByte = AppHealth_GetFaultByte, så app_health forbliver eneste
 * kilde til koderne og bitplaceringen (#14).
 *
 * Fejlkanal: setterne i tabellen er void. Kvitteringerne for $1, $2 og $5 læser den FAKTISKE værdi
 * tilbage bagefter, og det er fangsten (FR-1200: `#1:<curLvl>;`, `#2:<curInp>;`, `#5:<faktisk>;`,
 * hvor `#5` er oversat til linjens kodning).
 * $3 kvitterer den ønskede tilstand som 1.0. Fejl i $6 ejes af implementeringen (kvitteringen
 * sendes før handlingen, FR-1200). $9, $S, $E og $C melder fejl med en tekstlinje.
 *
 * Alle kald er main-loop only (handleren kaldes fra AppTestcmd_Tick).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "app_uartfmt.h"        /* APPUARTFMT_SN_DIGITS */
#include "cfg/cfg_settings.h"   /* CFG_SETTINGS_IR_FRONT, CFG_SETTINGS_IR_REAR */
#include "app_health.h"         /* AppHealth_Status_t, APPHEALTH_FAULT_PAGE_* ($C, FR-830) */

typedef enum
{
    APPUARTCMD_OK = 0,
    APPUARTCMD_ERR_PARAM,   /* NULL-tabel, en NULL-funktion i tabellen, eller min > max for $M */
} AppUartcmd_Status_t;

/* Afhængighedstabellen. Alle funktioner SKAL være sat. Tabellen skal leve, så længe interfacet kører
 * (app_uartcmd gemmer pegeren, ikke en kopi). */
typedef struct
{
    /* $1: volumen. Værdier over GetMaxVolume() ignoreres. */
    uint8_t (*GetVolume)(void);
    uint8_t (*GetMaxVolume)(void);
    void    (*SetVolume)(uint8_t level);

    /* $2: input 1–GetMaxInput(). GetInput() skal returnere det valgte input, også mens skiftet
     * stadig kører gennem mute-tilstandsmaskinen (§9.49). */
    uint8_t (*GetInput)(void);
    uint8_t (*GetMaxInput)(void);
    void    (*SelectInput)(uint8_t input);

    /* $3: brugerens mute til eller fra. */
    void    (*SetMute)(bool on);

    /* $5: IR-kilde i den interne model, CFG_SETTINGS_IR_FRONT eller CFG_SETTINGS_IR_REAR
     * (EEPROM 0x05 og pinnen IR_SOURCE, FR-705). Setteren sætter RAM, pin og EEPROM og gemmer
     * straks. Linjen har 1.0's modsatte kodning, 00 = front og 01 = bag (§9.48). Kun app_uartcmd
     * oversætter mellem de to (beslutning 2026-12-01 på #11). */
    uint8_t (*GetIrSource)(void);
    void    (*SetIrSource)(uint8_t source);

    /* $6:00;: fabriksreset (§9.42). */
    void    (*FactoryReset)(void);

    /* $8:00;: firmwareVersion-teksten og spændingssettingen. */
    const char* (*GetFwVersion)(void);
    bool    (*IsVoltageHigh)(void);

    /* $9, $T, $H, $t, $S: SN-cifrene i EEPROM, rækkefølge tusinder, hundreder, tiere, enere.
     * LoadSerialDigits giver de rå bytes og validerer IKKE 0–9. Det gør app_uartcmd: Et ciffer
     * over 9 (fx 0xFF efter $E) giver `uart eeprom error`, og $S gemmer så intet (§9.64). */
    bool    (*LoadSerialDigits)(uint8_t digits[APPUARTFMT_SN_DIGITS]);
    bool    (*SaveSerialDigits)(const uint8_t digits[APPUARTFMT_SN_DIGITS]);

    /* $B: AC-resultatets pin. */
    bool    (*GetAcResult)(void);

    /* $C: fejlbyten for side APPHEALTH_FAULT_PAGE_CODES eller _BOOT (PRD §6). app_health ejer
     * koderne og bitplaceringen (#14), og kompositionsroden giver AppHealth_GetFaultByte. */
    AppHealth_Status_t (*GetFaultByte)(uint8_t page, uint8_t* out);

    /* $E:00;: slet hele EEPROM'en til 0xFF. true = lykkedes. */
    bool    (*EraseEeprom)(void);

    /* $I:01; og $I:02;: I²C2 bus-clear og registerdump. Skriver selv [I2C2]-linjen (§9.50). */
    void    (*I2c2BusClear)(void);
    void    (*I2c2Diag)(void);

    /* $M:vv;: DDR2-memtest af 1 MB-vindue vv for ddrWindowMin <= vv <= ddrWindowMax. Skriver selv
     * resultatlinjen ([D333]-format). */
    uint8_t ddrWindowMin;
    uint8_t ddrWindowMax;
    void    (*DdrMemtest)(uint8_t window);

    /* $N:vv;: NACK-simulering for vv <= nackMaxValue; 00 genopretter. Hvilke enheder 01.. er,
     * fastlægges ud fra Helios' I²C-enheder (PRD §9.50, §4.6). */
    uint8_t nackMaxValue;
    void    (*SimulateNack)(uint8_t device);

    /* $W:vv;: watchdog-diagnostik (§9.50). 00 dump, 01/02 hæng med/uden interrupts, 03 tom løkke,
     * 04 armér hæng i boot-stien (efterfulgt af WdtHangEmptyLoop). Hæng-funktionerne vender kun
     * tilbage på host eller i en fejlsti. */
    void    (*WdtLogDiag)(void);
    void    (*WdtHang)(bool irqOff);
    void    (*WdtHangEmptyLoop)(void);
    void    (*WdtArmBootHang)(void);
} AppUartcmd_Deps_t;

/* Gem tabellen, nulstil SN-cifrene, der venter, og registrér handleren hos app_testcmd.
 * Forudsætning: AppTestcmd_Init() er kaldt. Ved ERR_PARAM registreres intet. */
AppUartcmd_Status_t AppUartcmd_Init(const AppUartcmd_Deps_t* deps);
