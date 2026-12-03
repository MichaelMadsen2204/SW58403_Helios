/*
 * mock_drv_i2c2.h — host-mock af drv/drv_i2c2.h.
 *
 * Optager hver transfer i en log (adresse, de skrevne bytes og antal læste bytes), så driver-
 * testene kan påstå hele registersekvensen byte for byte. Læsedata og returværdier styres af
 * testen. Mønster fra D333 `tests/mocks/mock_drv_i2c2` @ fe1787d, udvidet med loggen.
 */
#pragma once

#include "drv/drv_i2c2.h"
#include <stddef.h>
#include <stdint.h>

#define MOCK_DRVI2C2_LOG_SIZE   64u
#define MOCK_DRVI2C2_DATA_MAX   16u

typedef struct
{
    uint8_t address;
    uint8_t len;                              /* antal skrevne bytes */
    uint8_t data[MOCK_DRVI2C2_DATA_MAX];      /* de skrevne bytes (register først) */
    uint8_t rxLen;                            /* 0 for Write, ellers antal læste bytes */
} MockDrvI2C2_Transfer_t;

/* Nulstil: tom log, ingen læsedata, alle kald OK. */
void MockDrvI2C2_Reset(void);

/* Vedvarende returværdi for alle transfers. */
void MockDrvI2C2_SetReturnValue(DrvI2C2_Status_t value);

/* Fejl på ét bestemt kald (1-baseret, samme tæller som GetCount). n = 0 slår det fra. */
void MockDrvI2C2_FailOnNthCall(uint32_t n, DrvI2C2_Status_t status);

/* Bytes som WriteRead leverer (også ved fejl, så testen kan se, at de ikke bruges). */
void MockDrvI2C2_SetReadData(const uint8_t *data, size_t len);

uint32_t               MockDrvI2C2_GetInitCount(void);   /* antal DrvI2C2_Init siden Reset */
DrvI2C2_BusGuardFn_t   MockDrvI2C2_GetBusGuard(void);    /* seneste DrvI2C2_SetBusGuard; NULL efter Reset */
uint32_t               MockDrvI2C2_GetCount(void);
MockDrvI2C2_Transfer_t MockDrvI2C2_Get(uint32_t i);   /* 0-baseret */
