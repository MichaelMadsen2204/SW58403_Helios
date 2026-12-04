/*
 * mock_drv_volctl.c — host-implementation af DrvVolctl_WriteRaw() (se mock_drv_volctl.h).
 */
#include "mock_drv_volctl.h"
#include "drv/drv_time.h"

static MockDrvVolctl_Write_t s_log[MOCK_DRV_VOLCTL_LOG_SIZE];
static uint32_t              s_writeCount = 0u;
static DrvVolctl_Status_t    s_returnValue = DRVVOLCTL_OK;
static uint32_t              s_failOnWrite = 0u;
static DrvVolctl_Status_t    s_failStatus = DRVVOLCTL_OK;
static DrvVolctl_Status_t    s_channelReturn[DRVVOLCTL_CH_COUNT];
static uint32_t              s_channelFailEvery[DRVVOLCTL_CH_COUNT];
static uint32_t              s_channelWrites[DRVVOLCTL_CH_COUNT];
static MockDrvVolctl_Write_t s_initLog[MOCK_DRV_VOLCTL_LOG_SIZE];
static uint32_t              s_initCount = 0u;
static DrvVolctl_Status_t    s_channelInitReturn[DRVVOLCTL_CH_COUNT];

void MockDrvVolctl_Reset(void)
{
    for (uint32_t c = 0u; c < (uint32_t)DRVVOLCTL_CH_COUNT; c++)
    {
        s_channelReturn[c] = DRVVOLCTL_OK;
        s_channelFailEvery[c] = 0u;
        s_channelWrites[c] = 0u;
        s_channelInitReturn[c] = DRVVOLCTL_OK;
    }
    s_initCount = 0u;
    for (uint32_t i = 0u; i < MOCK_DRV_VOLCTL_LOG_SIZE; i++)
    {
        s_log[i].ch = DRVVOLCTL_CH_LEFT;
        s_log[i].b[0] = 0u;
        s_log[i].b[1] = 0u;
        s_log[i].b[2] = 0u;
        s_log[i].atMs = 0u;
    }
    s_writeCount = 0u;
    s_returnValue = DRVVOLCTL_OK;
    s_failOnWrite = 0u;
    s_failStatus = DRVVOLCTL_OK;
}

void MockDrvVolctl_SetReturnValue(DrvVolctl_Status_t value) { s_returnValue = value; }

void MockDrvVolctl_SetChannelReturnValue(DrvVolctl_Channel_t ch, DrvVolctl_Status_t value)
{
    if (ch < DRVVOLCTL_CH_COUNT)
    {
        s_channelReturn[ch] = value;
    }
}

void MockDrvVolctl_SetChannelFailEvery(DrvVolctl_Channel_t ch, uint32_t n)
{
    if (ch < DRVVOLCTL_CH_COUNT)
    {
        s_channelFailEvery[ch] = n;
        s_channelWrites[ch] = 0u;   /* mønstret tælles fra dette kald */
    }
}

void MockDrvVolctl_FailOnNthWrite(uint32_t n, DrvVolctl_Status_t status)
{
    s_failOnWrite = n;
    s_failStatus = status;
}

uint32_t MockDrvVolctl_GetWriteCount(void) { return s_writeCount; }

MockDrvVolctl_Write_t MockDrvVolctl_GetWrite(uint32_t i)
{
    MockDrvVolctl_Write_t empty = { DRVVOLCTL_CH_LEFT, { 0u, 0u, 0u }, 0u };
    return (i < MOCK_DRV_VOLCTL_LOG_SIZE) ? s_log[i] : empty;
}

void MockDrvVolctl_SetChannelInitReturnValue(DrvVolctl_Channel_t ch, DrvVolctl_Status_t value)
{
    if (ch < DRVVOLCTL_CH_COUNT)
    {
        s_channelInitReturn[ch] = value;
    }
}

uint32_t MockDrvVolctl_GetInitCount(void) { return s_initCount; }

MockDrvVolctl_Write_t MockDrvVolctl_GetInit(uint32_t i)
{
    MockDrvVolctl_Write_t empty = { DRVVOLCTL_CH_LEFT, { 0u, 0u, 0u }, 0u };
    return (i < MOCK_DRV_VOLCTL_LOG_SIZE) ? s_initLog[i] : empty;
}

DrvVolctl_Status_t DrvVolctl_Init(DrvVolctl_Channel_t ch, uint8_t b1, uint8_t b2, uint8_t b3)
{
    if (s_initCount < MOCK_DRV_VOLCTL_LOG_SIZE)
    {
        s_initLog[s_initCount].ch = ch;
        s_initLog[s_initCount].b[0] = b1;
        s_initLog[s_initCount].b[1] = b2;
        s_initLog[s_initCount].b[2] = b3;
        s_initLog[s_initCount].atMs = DrvTime_NowMs();
    }
    s_initCount++;
    return (ch < DRVVOLCTL_CH_COUNT) ? s_channelInitReturn[ch] : DRVVOLCTL_ERR_PARAM;
}

DrvVolctl_Status_t DrvVolctl_WriteRaw(DrvVolctl_Channel_t ch, uint8_t b1, uint8_t b2, uint8_t b3)
{
    /* Optages før et evt. fejl-retur: en fejlet I²C-skrivning kan have nået hardwaren. */
    if (s_writeCount < MOCK_DRV_VOLCTL_LOG_SIZE)
    {
        s_log[s_writeCount].ch = ch;
        s_log[s_writeCount].b[0] = b1;
        s_log[s_writeCount].b[1] = b2;
        s_log[s_writeCount].b[2] = b3;
        s_log[s_writeCount].atMs = DrvTime_NowMs();
    }
    s_writeCount++;
    if (ch < DRVVOLCTL_CH_COUNT)
    {
        s_channelWrites[ch]++;
    }

    if ((s_failOnWrite != 0u) && (s_writeCount == s_failOnWrite))
    {
        return s_failStatus;
    }
    if ((ch < DRVVOLCTL_CH_COUNT) && (s_channelReturn[ch] != DRVVOLCTL_OK))
    {
        return s_channelReturn[ch];
    }
    if ((ch < DRVVOLCTL_CH_COUNT) && (s_channelFailEvery[ch] != 0u)
        && ((s_channelWrites[ch] % s_channelFailEvery[ch]) == 0u))
    {
        return DRVVOLCTL_ERR_I2C;
    }
    return s_returnValue;
}
