/*
 * mock_drv_volctl.h — host-mock af volumen-expanderne (drv/drv_volctl.h, U16 og U20).
 *
 * Optager hver DrvVolctl_WriteRaw()-skrivning i en log med kanal, de tre bytes og tidspunktet
 * fra DrvTime_NowMs(). Så kan testen se make-before-break-fasernes rækkefølge, relæmønstre og
 * ventetiden mellem skrivningerne (FR-301, TIM-09). Mønster fra D333 `tests/mocks/
 * mock_drv_volctl` @ fe1787d, udvidet med kanal og tidsstempel.
 */
#pragma once

#include "drv/drv_volctl.h"
#include <stdint.h>

#define MOCK_DRV_VOLCTL_LOG_SIZE 64u

typedef struct
{
    DrvVolctl_Channel_t ch;
    uint8_t             b[3];
    uint32_t            atMs;
} MockDrvVolctl_Write_t;

void MockDrvVolctl_Reset(void);

/* Vedvarende returværdi for alle skrivninger. */
void MockDrvVolctl_SetReturnValue(DrvVolctl_Status_t value);

/* Vedvarende returværdi for én kanal (budgettet pr. expander, #14). DRVVOLCTL_OK slår det fra,
   så kanalen bruger SetReturnValue igen. FailOnNthWrite har forrang. */
void MockDrvVolctl_SetChannelReturnValue(DrvVolctl_Channel_t ch, DrvVolctl_Status_t value);

/* Fejl på hver n-te skrivning til kanalen (tælles pr. kanal fra dette kald, 1-baseret). n = 2 giver
   OK, fejl, OK, fejl … (en expander, der ACK'er første skrivning i en sekvens og NAK'er den
   næste). n = 0 slår det fra. SetChannelReturnValue og FailOnNthWrite har forrang. */
void MockDrvVolctl_SetChannelFailEvery(DrvVolctl_Channel_t ch, uint32_t n);

/* Fejl på ét bestemt kald (1-baseret, samme tæller som GetWriteCount). n = 0 slår det fra. */
void MockDrvVolctl_FailOnNthWrite(uint32_t n, DrvVolctl_Status_t status);

/* Antal WriteRaw-kald siden Reset (også dem ud over loggens størrelse). */
uint32_t MockDrvVolctl_GetWriteCount(void);

/* Skrivning nr. i (0-baseret). Bytes optages, før en evt. fejl returneres. */
MockDrvVolctl_Write_t MockDrvVolctl_GetWrite(uint32_t i);

/* DrvVolctl_Init har sin egen log, så den ikke forskyder WriteRaw-tællingen. */
void                  MockDrvVolctl_SetChannelInitReturnValue(DrvVolctl_Channel_t ch,
                                                              DrvVolctl_Status_t value);
uint32_t              MockDrvVolctl_GetInitCount(void);
MockDrvVolctl_Write_t MockDrvVolctl_GetInit(uint32_t i);   /* 0-baseret */
