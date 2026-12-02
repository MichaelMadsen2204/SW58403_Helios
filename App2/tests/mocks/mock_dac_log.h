/*
 * mock_dac_log.h — fælles hændelseslog for DAC-modulets tre driver-mocks (mock_drv_es9039,
 * mock_drv_ak4118, mock_drv_dacexp).
 *
 * svc_dac's sekvenser går på tværs af chippene, så rækkefølgen og tidspunktet (DrvTime_NowMs())
 * logges ét sted. reg er registret (ES9039, AK4118) eller en af MOCKDAC_EXP_* (expanderen).
 * value er den semantiske værdi, svc_dac gav driveren.
 */
#pragma once

#include <stdint.h>

#define MOCK_DAC_LOG_SIZE  128u

typedef enum
{
    MOCKDAC_CHIP_ES9039 = 0,
    MOCKDAC_CHIP_AK4118,
    MOCKDAC_CHIP_DACEXP,
} MockDac_Chip_t;

/* Pseudo-registre for kald uden ét register. */
#define MOCKDAC_REG_INIT      0xF0u   /* RunInitSequence (value = filter), Init */
#define MOCKDAC_EXP_MUX_USB   0x10u   /* SetI2sMux (value = 1 for USB) */
#define MOCKDAC_EXP_ASYNC     0x11u
#define MOCKDAC_EXP_DSD_LP    0x12u
#define MOCKDAC_AK_RESET      0x00u   /* register 0 */
#define MOCKDAC_AK_FORMAT     0x01u   /* register 1 (Init) */
#define MOCKDAC_AK_RX         0x03u
#define MOCKDAC_AK_GETFS      0x07u

typedef struct
{
    MockDac_Chip_t chip;
    uint8_t        reg;
    uint8_t        value;
    uint32_t       atMs;
} MockDac_Event_t;

void            MockDacLog_Reset(void);
void            MockDacLog_Add(MockDac_Chip_t chip, uint8_t reg, uint8_t value);
uint32_t        MockDacLog_GetCount(void);
MockDac_Event_t MockDacLog_Get(uint32_t i);
/* Antal hændelser med chip og reg siden Reset, også ud over loggens kapacitet. */
uint32_t        MockDacLog_CountOf(MockDac_Chip_t chip, uint8_t reg);
/* Indeks på seneste hændelse med chip og reg, eller -1. */
int32_t         MockDacLog_LastIndexOf(MockDac_Chip_t chip, uint8_t reg);
