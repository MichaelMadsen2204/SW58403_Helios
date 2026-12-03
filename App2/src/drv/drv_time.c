/*
 * drv_time.c — monoton ms-tidskilde på target (se drv_time.h).
 *
 * Target-only: bygges kun i MPLAB-projektet. Host-tests linker tests/mocks/mock_drv_time.c.
 * Porteret fra [D333] `SW_U3_REBUILD/firmware/src/drv/drv_time.c` @ fe1787d.
 *
 * MCC-006: SYS_TIME_CounterGet() giver kun de lave 32 bit af tælleren, så ms wrapper efter ca.
 * 57 s (core timeren kører med 75 MHz = SYS_TIME_CPU_CLOCK_FREQUENCY 150 MHz / 2). Derfor læses den fulde 64-bit-tæller, og ms wrapper først ved 2^32 ms
 * (ca. 49,7 døgn).
 */
#include "drv_time.h"

#include "definitions.h"   /* Harmony: SYS_TIME_Counter64Get, SYS_TIME_FrequencyGet */

#define DRVTIME_MS_PER_S   1000ULL

uint32_t DrvTime_NowMs(void)
{
    uint32_t freqHz = SYS_TIME_FrequencyGet();
    if (freqHz == 0u)
    {
        return 0u;   /* defensivt: før SYS_TIME_Initialize; division med nul kan ellers ikke ske */
    }
    /* counts * 1000 holder i uint64 i ca. 7,8 år ved 75 MHz, langt forbi ms-wrappet. */
    return (uint32_t)((SYS_TIME_Counter64Get() * DRVTIME_MS_PER_S) / (uint64_t)freqHz);
}
