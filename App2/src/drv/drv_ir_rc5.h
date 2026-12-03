/*
 * drv_ir_rc5.h — RC5/RC5X IR-dekoder, Hardware Layer (PRD §4.9, FR-700, §9.20).
 *
 * Mekanismen er D333's drv_ir_rc5 (SW_U3_REBUILD @ fe1787d, bænkbevist i D333 #56, #162,
 * #280 del B): CN-ISR'en på IR_RC5 (RH3) sampler framen på den faldende flanke midt i S1, og
 * den rene kerne nedenfor oversætter halvbittene til kommando og toggle. Helios-forskelle:
 *   - RC5X: S2 = 0 giver kommando 64–127, og de sendes videre (123/124, FR-706). D333's kerne
 *     afkoder dem allerede; det var D333's app_ir, der kasserede dem.
 *   - Tiderne er Helios 1.0's (TIM-23): første sample 1333 µs efter flanken, derefter hver
 *     889 µs. D333 bruger 448 / 910 µs, afstemt efter D333's modtager.
 *
 * API'et nedenfor er D333's. Init, GetCommand og SuspendDecode (ISR-sampling og bus-guarden,
 * §9.12) er target-only (#18) og bevises på Helios' modtager (BNK-11, #25). App-tests bruger
 * tests/mocks/mock_drv_ir_rc5.
 * Headeren må ikke inkludere Harmony.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DRV_IR_RC5_SYSTEM_ADDR   0x10u   /* eneste accepterede system, 16 (FR-700) */
#define DRV_IR_RC5_BITS          14u     /* S1, S2, toggle, 5 bit system, 6 bit kommando */
#define DRV_IR_RC5_HALFBITS      28u     /* Manchester: 2 halvbit pr. bit */

/*
 * Halvbit 0 og 1 er S1, som altid er logisk 1 = (1,0): hvile og så den faldende flanke, ISR'en
 * kaldes på. De samples ikke, men ISR'en SKAL lægge dem i bufferen før kaldet til
 * DecodeHalfBits: halfBits[0] = DRV_IR_RC5_IDLE_LEVEL, halfBits[1] = !DRV_IR_RC5_IDLE_LEVEL
 * (som D333). Kernen kræver gyldig Manchester i alle 14 par, også S1, men tjekker ikke S1's
 * værdi: (0,0) og (1,1) afvises, (0,1) afkodes. Uinitialiserede pladser 0–1 giver derfor
 * tilfældigt tabte frames.
 */
#define DRV_IR_RC5_IDLE_LEVEL             1u   /* modtagerens udgang i hvile (TSOP: aktiv lav) */
#define DRV_IR_RC5_FIRST_SAMPLED_HALFBIT  2u

/* Sample-skemaet (TIM-23, Helios 1.0 IR_control.c:444-467): fra den faldende flanke midt i S1
 * til midten af halvbit 2 (889 + 444 µs), derefter én halvbit pr. sample. */
#define DRV_IR_RC5_T_OFFSET_US   1333u
#define DRV_IR_RC5_T_HALFBIT_US  889u

/* Init: registrér CN-interrupt-callback på IR_RC5 og nulstil afkoder-tilstanden. Afkodningen er
 * aktiv fra Init; gating (FR-703) sker i app_ir. */
void DrvIrRc5_Init(void);

/* Hent seneste afkodede frame. Returnerer true og udfylder cmd (0–127) og toggle, hvis en ny
 * gyldig frame (system 16) er klar siden sidste kald; ellers false. */
bool DrvIrRc5_GetCommand(uint8_t* cmd, bool* toggle);

/* Sand, når en afkodet frame venter (uden at hente den). Vækkekilde i IDLE (FR-120). */
bool DrvIrRc5_HasCommand(void);

/* CN på IR_RC5 til eller fra (FR-120, 1.0 On_Off_Control.c:1140, :1165): fra før deep sleep, så et
 * ventende CN-flag ikke forhindrer den, og til i IDLE og vågen tilstand. Init slår den til. */
void DrvIrRc5_SetReceiverEnabled(bool enabled);

/* Suspendér eller genoptag sample-afkodningen i CN-ISR'en under I²C (bus-guard, §9.12). Tæller
 * dybde, så balancerede, nestede kald er sikre. En frame under suspension tabes; fjernbetjeningen
 * gentager. */
void DrvIrRc5_SuspendDecode(bool suspend);

/* ===== Host-testet kerne — ingen produktionskaldere uden for modulet ===== */

/*
 * Oversæt halvbit-niveauer (modtagerens udgang, 0/1) til kommando og toggle.
 * halfBits skal have mindst DRV_IR_RC5_HALFBITS elementer, også halvbit 0–1 (S1, se
 * DRV_IR_RC5_FIRST_SAMPLED_HALFBIT). (1,0) → bit 1, (0,1) → bit 0, andet er en Manchester-fejl.
 * Returnerer true og udfylder cmd (0–127) og toggle, når framen er gyldig og systemet er 16;
 * ellers false, og udparametrene røres ikke.
 */
bool DrvIrRc5_DecodeHalfBits(const uint8_t* halfBits, uint8_t halfCount,
                             uint8_t* cmd, bool* toggle);

/*
 * Sample-tidspunkt i µs efter den faldende flanke for halvbit `halfBit`
 * (DRV_IR_RC5_FIRST_SAMPLED_HALFBIT..DRV_IR_RC5_HALFBITS-1). Andre værdier giver 0.
 */
uint32_t DrvIrRc5_SampleTimeUs(uint8_t halfBit);
