/*
 * drv_volctl.h — volumen-expanderne på I2C3, Hardware Layer (PRD §4.3, FR-300).
 *
 * To PCAL6524-expandere driver volumen-relæerne: U16 på 0x22 (venstre kanal) og U20 på 0x23
 * (højre kanal). Hver kanal har tre output-bytes, som skrives til register 0x84 (output-port 0
 * med autoincrement). Driveren kender ikke volumentabellen eller make-before-break; begge ejes
 * af svc_volume og cfg_volume (CONVENTIONS §1, §7).
 *
 * Seam: svc_volume kender kun denne header. På host linkes tests/mocks/mock_drv_volctl.c.
 * Target-implementationen (drv_volctl.c oven på I2C3) er ikke skrevet endnu (#9 er kun logik).
 * Headeren må ikke inkludere Harmony.
 */
#pragma once

#include <stdint.h>

#define DRV_VOLCTL_ADDR_LEFT   0x22u   /* U16 */
#define DRV_VOLCTL_ADDR_RIGHT  0x23u   /* U20 */
#define DRV_VOLCTL_REG_OUTPUT  0x84u   /* output-port 0 med autoincrement */

typedef enum
{
    DRVVOLCTL_CH_LEFT = 0,   /* U16 */
    DRVVOLCTL_CH_RIGHT,      /* U20 */
    DRVVOLCTL_CH_COUNT
} DrvVolctl_Channel_t;

typedef enum
{
    DRVVOLCTL_OK = 0,
    DRVVOLCTL_ERR_I2C,       /* skrivningen fejlede (NACK eller timeout); udfaldet er ukendt */
} DrvVolctl_Status_t;

/*
 * Skriv de tre relæ-bytes for én kanal i én I²C-transaktion. Synkron og bundet i tid; må kun
 * kaldes fra main-loopet (NFR-003). Ventetiden mellem make-before-break-faserne er ikke
 * driverens: den ligger i svc_volume som tidsstempler (FR-301, TIM-09).
 */
DrvVolctl_Status_t DrvVolctl_WriteRaw(DrvVolctl_Channel_t ch, uint8_t b1, uint8_t b2, uint8_t b3);
