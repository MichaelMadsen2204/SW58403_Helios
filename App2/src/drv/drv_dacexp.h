/*
 * drv_dacexp.h — DAC-modulets I/O-expander, Hardware Layer (PRD §4.6, FR-400, FR-402, FR-403,
 * §9.62).
 *
 * PCAL6524 på 0x20 på I2C2 (`drv_u26` i D333; komponentnummeret er forskelligt på tværs af
 * produkterne, CONVENTIONS §0). Driveren er D333's `drv/drv_u26` (@ fe1787d): init, det 16-bit
 * statusord fra input-port 0–1 og tre udgange på output-port 2 i en shadow-byte.
 *
 * Forskel fra D333 (§9.62): Alle multi-byte-adgange sætter AI-bitten (bit 7 i kommandobytten),
 * så pointeren tæller op. Det gælder læsningen af statusordet (0x80) og interrupt-maskerne
 * (0xD4). Enkelt-byte-adgange er uændrede. 1.0 og D333 udelader bitten.
 *
 * Statuskoderne bevarer skellet transient/permanent (D333 #245, #312).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define DRV_DACEXP_ADDR              0x20u

/* Output-port 2 (register 0x06). */
#define DRV_DACEXP_OUT_I2S_DIR_BIT   0x01u   /* 1 = I2S fra DIR'en, 0 = USB */
#define DRV_DACEXP_OUT_ASYNC_BIT     0x02u   /* 1 = async clock (FR-400) */
#define DRV_DACEXP_OUT_DSD_LP_BIT    0x04u   /* 1 = DSD-lavpas til (FR-402) */

/* Statusordet (input-port 0 i bit 0–7, port 1 i bit 8–15; 1.0 `Dac_Control.c:9-29`). */
#define DRV_DACEXP_STAT_USB_FS_MASK  0x000Fu
#define DRV_DACEXP_STAT_SIGNAL_LOCK  0x0100u
#define DRV_DACEXP_STAT_DIR_INT      0x0400u
#define DRV_DACEXP_STAT_USB_CHARGING 0x0800u
#define DRV_DACEXP_STAT_DSD_ON       0x1000u
#define DRV_DACEXP_STAT_USB_PLUGGED  0x2000u
#define DRV_DACEXP_STAT_DAC_MUTE     0x4000u

/* Kommandobyttens AI-bit på PCAL6524 (§9.62). */
#define DRV_DACEXP_CMD_AI            0x80u

typedef enum
{
    DRVDACEXP_OK = 0,
    DRVDACEXP_ERR_PARAM,
    DRVDACEXP_ERR_I2C_TRANSIENT,
    DRVDACEXP_ERR_I2C_PERMANENT,   /* NACK */
} DrvDacexp_Status_t;

/* Udgange 0, port 2 som udgange, interrupt-maskerne. Shadow-byten nulstilles. */
DrvDacexp_Status_t DrvDacexp_Init(void);

/* Læs statusordet (2 bytes fra register 0x00 med AI). */
DrvDacexp_Status_t DrvDacexp_ReadStatus(uint16_t *status);

/* I2S-kilden: true = USB, false = DIR (S/PDIF). */
DrvDacexp_Status_t DrvDacexp_SetI2sMux(bool usb);

/* Clock: true = async (FR-400, 1.0 asyncOn). */
DrvDacexp_Status_t DrvDacexp_SetAsyncMode(bool async);

/* DSD-lavpas til eller fra (FR-402). */
DrvDacexp_Status_t DrvDacexp_SetDsdLpFilter(bool on);
