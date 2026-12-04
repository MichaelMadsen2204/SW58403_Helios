/*
 * drv_i2c3.c — I2C3-volumenbussen på target (se drv_i2c3.h).
 *
 * Target-only: bygges kun i MPLAB-projektet. Host-tests linker tests/mocks/mock_drv_i2c3.c.
 * Det eneste håndskrevne modul, der kalder plib_i2c3. Porteret fra [D333]
 * `SW_U3_REBUILD/firmware/src/drv/drv_i2c3.c` @ fe1787d. Afvigelser: DrvI2C3_Init (MCC-004) og
 * rydningen af sekvensbits efter re-init (I2C-001).
 *
 * Starter en transfer og poller I2C3_IsBusy() med en SYS_TIME-baseret timeout.
 */
#include "drv_i2c3.h"

#include "definitions.h"   /* Harmony: I2C3_*, SYS_TIME_* */

/* Sekvensbittene i I2C3CON (D333 #359, I2C-001). Efter et SCL-glitch kan ét af dem stå sat med
   bussen fri, og ON = 0 → 1 rydder dem ikke. I2C3_IsBusy() tester dem, så modulet melder busy
   til næste POR, medmindre de ryddes eksplicit efter ON = 1. */
#define DRV_I2C3_CON_SEQ_MASK  (_I2C3CON_SEN_MASK | _I2C3CON_RSEN_MASK | _I2C3CON_PEN_MASK | \
                                _I2C3CON_RCEN_MASK | _I2C3CON_ACKEN_MASK)

static DrvI2C3_BusGuardFn_t s_busGuard = NULL;

void DrvI2C3_SetBusGuard(DrvI2C3_BusGuardFn_t guard)
{
    s_busGuard = guard;
}

static void DrvI2C3_GuardEnter(void) { if (s_busGuard != NULL) { s_busGuard(true);  } }
static void DrvI2C3_GuardLeave(void) { if (s_busGuard != NULL) { s_busGuard(false); } }

/* MCC-004: en tom callback i PLIB'ens slot, så DRV_I2C's handler aldrig kaldes. Transfers
   afsluttes ved poll af I2C3_IsBusy(), ikke ved callback. */
static void DrvI2C3_PlibCallback(uintptr_t context)
{
    (void)context;
}

void DrvI2C3_Init(void)
{
    I2C3_CallbackRegister(DrvI2C3_PlibCallback, (uintptr_t)0);
}

/* Afbryd og re-initialisér modulet. I2C3_Initialize rører ikke callbacken. Sekvensbits og IWCOL
   ryddes efter ON = 1, for en clear, mens ON = 0, virker ikke (D333 #359). */
static void DrvI2C3_Reinit(void)
{
    I2C3_TransferAbort();
    I2C3_Initialize();
    I2C3CONCLR  = DRV_I2C3_CON_SEQ_MASK;
    I2C3STATCLR = _I2C3STAT_IWCOL_MASK;
}

static DrvI2C3_Status_t DrvI2C3_WaitDone(uint32_t timeoutMs)
{
    /* CONVENTIONS §1: rå SYS_TIME-poll til en lokal timeout. Differencen er wrap-sikker (MCC-006
       rammer kun absolutte værdier). */
    uint32_t t0 = SYS_TIME_CounterGet();

    while (I2C3_IsBusy())
    {
        if (SYS_TIME_CountToMS(SYS_TIME_CounterGet() - t0) >= timeoutMs)
        {
            /* D333 #190: ryd wedgen straks. En expander, der holder SCL, efterlader ellers
               I2C3_IsBusy() på true, og alle senere volumenskrivninger får BUSY. */
            DrvI2C3_Reinit();
            return DRVI2C3_ERR_TIMEOUT;
        }
    }

    switch (I2C3_ErrorGet())
    {
        case I2C_ERROR_NONE:           return DRVI2C3_OK;
        case I2C_ERROR_NACK:           return DRVI2C3_ERR_NACK;
        case I2C_ERROR_BUS_COLLISION:
        default:                       return DRVI2C3_ERR_BUS;
    }
}

/* Står bussen busy fra en tidligere wedget transfer, så ryd den før en ny starter. */
static void DrvI2C3_RecoverIfBusy(void)
{
    if (I2C3_IsBusy())
    {
        /* best-effort: en mislykket recovery fanges af I2C3_IsBusy()-tjekket lige efter
           kaldsstedet, som giver DRVI2C3_ERR_BUSY til kalderen. */
        (void)DrvI2C3_BusRecover();
    }
}

DrvI2C3_Status_t DrvI2C3_Write(uint16_t address, const uint8_t *data, size_t len,
                               uint32_t timeoutMs)
{
    if ((data == NULL) || (len == 0u))
    {
        return DRVI2C3_ERR_PARAM;
    }
    DrvI2C3_GuardEnter();
    DrvI2C3_RecoverIfBusy();
    DrvI2C3_Status_t s;
    if (I2C3_IsBusy())
    {
        s = DRVI2C3_ERR_BUSY;
    }
    /* PLIB-API'et er ikke const-korrekt; data ændres ikke under en write. */
    else if (!I2C3_Write(address, (uint8_t *)data, len))
    {
        s = DRVI2C3_ERR_BUSY;
    }
    else
    {
        s = DrvI2C3_WaitDone(timeoutMs);
    }
    DrvI2C3_GuardLeave();
    return s;
}

DrvI2C3_Status_t DrvI2C3_Read(uint16_t address, uint8_t *data, size_t len, uint32_t timeoutMs)
{
    if ((data == NULL) || (len == 0u))
    {
        return DRVI2C3_ERR_PARAM;
    }
    DrvI2C3_GuardEnter();
    DrvI2C3_RecoverIfBusy();
    DrvI2C3_Status_t s;
    if (I2C3_IsBusy())
    {
        s = DRVI2C3_ERR_BUSY;
    }
    else if (!I2C3_Read(address, data, len))
    {
        s = DRVI2C3_ERR_BUSY;
    }
    else
    {
        s = DrvI2C3_WaitDone(timeoutMs);
    }
    DrvI2C3_GuardLeave();
    return s;
}

DrvI2C3_Status_t DrvI2C3_WriteRead(uint16_t address, const uint8_t *txData, size_t txLen,
                                   uint8_t *rxData, size_t rxLen, uint32_t timeoutMs)
{
    if ((txData == NULL) || (txLen == 0u) || (rxData == NULL) || (rxLen == 0u))
    {
        return DRVI2C3_ERR_PARAM;
    }
    DrvI2C3_GuardEnter();
    DrvI2C3_RecoverIfBusy();
    DrvI2C3_Status_t s;
    if (I2C3_IsBusy())
    {
        s = DRVI2C3_ERR_BUSY;
    }
    else if (!I2C3_WriteRead(address, (uint8_t *)txData, txLen, rxData, rxLen))
    {
        s = DRVI2C3_ERR_BUSY;
    }
    else
    {
        s = DrvI2C3_WaitDone(timeoutMs);
    }
    DrvI2C3_GuardLeave();
    return s;
}

DrvI2C3_Status_t DrvI2C3_BusRecover(void)
{
    /* Recovery rører hardwaren som en transfer og guardes. Fra RecoverIfBusy nestes den inde i en
       transfers guard, og hooken tæller dybde. */
    DrvI2C3_GuardEnter();
    DrvI2C3_Reinit();
    DrvI2C3_Status_t s = I2C3_IsBusy() ? DRVI2C3_ERR_BUSY : DRVI2C3_OK;
    DrvI2C3_GuardLeave();
    return s;
}
