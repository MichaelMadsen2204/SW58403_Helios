/*
 * mock_drv_mbexp.h — host-mock af mainboardets expander (drv/drv_mbexp.h, U26 på 0x23).
 *
 * Holder en shadow af output-byte 0 og 2 med samme semantik som kontrakten i drv_mbexp.h: bit
 * opdateres før "skrivningen" og rulles ikke tilbage ved en injiceret fejl. Hver Set-kald optages i
 * en log (hvilken funktion, argumentet og tidspunktet fra DrvTime_NowMs()), så testene kan se
 * rækkefølgen mellem relæer, −6 dB og output-mute. Mønster fra mock_drv_volctl og D333
 * `tests/mocks/mock_drv_u21` @ fe1787d.
 */
#pragma once

#include "drv/drv_mbexp.h"
#include <stdint.h>

#define MOCK_DRVMBEXP_LOG_SIZE 256u

typedef enum
{
    MOCKDRVMBEXP_OP_INPUT_RELAY = 0,
    MOCKDRVMBEXP_OP_MINUS6DB,
    MOCKDRVMBEXP_OP_OUTPUT_MUTE,
    MOCKDRVMBEXP_OP_MODULE_LEDS,   /* value: bit 0 = phono tændt, bit 1 = DAC tændt */
    MOCKDRVMBEXP_OP_GREEN_BIAS,    /* value: mønstret GB2..GB0 */
    MOCKDRVMBEXP_OP_COUNT
} MockDrvMbexp_Op_t;

typedef struct
{
    MockDrvMbexp_Op_t op;
    uint8_t           value;   /* maske for INPUT_RELAY, 0/1 for de to andre */
    uint32_t          atMs;
} MockDrvMbexp_Call_t;

/* Nulstil: byte 0 = 0x80 (relæer åbne, ikke output-mutet), byte 2 = 0, tom log, ingen fejl,
   input-byte 1 = 0. */
void MockDrvMbexp_Reset(void);

/* Vedvarende returværdi for alle Set-kald. */
void MockDrvMbexp_SetReturnValue(DrvMbexp_Status_t value);

/* Fejl på ét bestemt kald (1-baseret, samme tæller som GetCallCount). n = 0 slår det fra. */
void MockDrvMbexp_FailOnNthCall(uint32_t n, DrvMbexp_Status_t status);

/* Vedvarende returværdi for én slags kald (fx kun −6 dB). Har forrang for SetReturnValue. */
void MockDrvMbexp_SetOpReturn(MockDrvMbexp_Op_t op, DrvMbexp_Status_t status);

uint32_t            MockDrvMbexp_GetCallCount(void);
MockDrvMbexp_Call_t MockDrvMbexp_GetCall(uint32_t i);   /* 0-baseret */

/* Shadow-bytes (det, hardwaren ender på efter næste vellykkede flush). */
uint8_t MockDrvMbexp_GetByte0(void);
uint8_t MockDrvMbexp_GetByte2(void);

/* Læsningen af input-byte 1 (#15). Logges ikke i Set-loggen, men tælles. Default: 0x00 og OK. */
void     MockDrvMbexp_SetInputs(uint8_t byte1);
void     MockDrvMbexp_SetReadReturn(DrvMbexp_Status_t status);
uint32_t MockDrvMbexp_GetReadCount(void);
