/*
 * mock_dac_log.c — fælles hændelseslog for DAC-driver-mocks (se mock_dac_log.h).
 */
#include "mock_dac_log.h"
#include "drv/drv_time.h"
#include <string.h>

static MockDac_Event_t s_log[MOCK_DAC_LOG_SIZE];
static uint32_t        s_count;
static uint32_t        s_countOf[3][256];   /* tæller også ud over loggens kapacitet */

void MockDacLog_Reset(void)
{
    memset(s_log, 0, sizeof s_log);
    memset(s_countOf, 0, sizeof s_countOf);
    s_count = 0u;
}

void MockDacLog_Add(MockDac_Chip_t chip, uint8_t reg, uint8_t value)
{
    if (s_count < MOCK_DAC_LOG_SIZE)
    {
        s_log[s_count].chip  = chip;
        s_log[s_count].reg   = reg;
        s_log[s_count].value = value;
        s_log[s_count].atMs  = DrvTime_NowMs();
    }
    s_countOf[chip][reg]++;
    s_count++;
}

uint32_t MockDacLog_GetCount(void) { return s_count; }

MockDac_Event_t MockDacLog_Get(uint32_t i)
{
    MockDac_Event_t empty;
    memset(&empty, 0, sizeof empty);
    return (i < MOCK_DAC_LOG_SIZE) ? s_log[i] : empty;
}

uint32_t MockDacLog_CountOf(MockDac_Chip_t chip, uint8_t reg)
{
    return s_countOf[chip][reg];
}

int32_t MockDacLog_LastIndexOf(MockDac_Chip_t chip, uint8_t reg)
{
    const uint32_t end = (s_count < MOCK_DAC_LOG_SIZE) ? s_count : MOCK_DAC_LOG_SIZE;
    for (uint32_t i = end; i > 0u; i--)
    {
        if ((s_log[i - 1u].chip == chip) && (s_log[i - 1u].reg == reg))
        {
            return (int32_t)(i - 1u);
        }
    }
    return -1;
}
