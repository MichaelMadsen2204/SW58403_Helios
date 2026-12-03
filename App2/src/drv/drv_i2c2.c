/*
 * drv_i2c2.c — I2C2-kontrolbussen på target (se drv_i2c2.h).
 *
 * Target-only: bygges kun i MPLAB-projektet. Host-tests linker tests/mocks/mock_drv_i2c2.c.
 * Det eneste håndskrevne modul, der kalder plib_i2c2. Porteret fra [D333]
 * `SW_U3_REBUILD/firmware/src/drv/drv_i2c2.c` @ fe1787d. Afvigelser: DrvI2C2_Init (MCC-004), og
 * bus-tællerne og registerdumpet er ikke med endnu (#19).
 *
 * Starter en transfer og poller I2C2_IsBusy() med en SYS_TIME-baseret timeout. MCC sætter
 * PBCLK2 = 75 MHz og I2C2BRG = 369, dvs. ca. 100 kHz.
 */
#include "drv_i2c2.h"

#include "definitions.h"   /* Harmony: I2C2_*, SYS_TIME_*, CORETIMER_DelayUs, PORTA/TRISA/LATA */

/* SCL2/SDA2 er faste pins på PIC32MZ DA (ingen PPS): RA2 = SCL2, RA3 = SDA2. Open drain emuleres
   med TRIS: LAT holdes 0, TRIS = 0 trækker linjen lav, TRIS = 1 slipper den til pull-up. Med
   I2C2CON.ON = 0 styres pinnene af PORT. */
#define DRV_I2C2_SCL_TRIS_MASK            _TRISA_TRISA2_MASK
#define DRV_I2C2_SDA_TRIS_MASK            _TRISA_TRISA3_MASK
#define DRV_I2C2_SCL_PORT_MASK            _PORTA_RA2_MASK
#define DRV_I2C2_SDA_PORT_MASK            _PORTA_RA3_MASK
#define DRV_I2C2_SCL_LAT_MASK             _LATA_LATA2_MASK
#define DRV_I2C2_SDA_LAT_MASK             _LATA_LATA3_MASK

/* Sekvensbittene i I2C2CON (D333 #359, I2C-001). Efter et SCL-glitch kan ét af dem stå sat med
   bussen fri, og ON = 0 → 1 rydder dem ikke. I2C2_IsBusy() tester dem, så modulet melder busy
   til næste POR, medmindre de ryddes eksplicit efter ON = 1. */
#define DRV_I2C2_CON_SEQ_MASK  (_I2C2CON_SEN_MASK | _I2C2CON_RSEN_MASK | _I2C2CON_PEN_MASK | \
                                _I2C2CON_RCEN_MASK | _I2C2CON_ACKEN_MASK)

#define DRV_I2C2_BUSCLEAR_HALF_PERIOD_US     5u   /* ca. 100 kHz, som modulets I2C2BRG */
#define DRV_I2C2_BUSCLEAR_SAMPLE_US         10u   /* samplingsinterval i hold-vinduet og SCL-venten */
#define DRV_I2C2_BUSCLEAR_HOLD_WINDOW_US  1000u   /* SDA lav og SCL høj uafbrudt så længe = hardware-
                                                     hold. En lovlig transaktion holder aldrig SCL høj
                                                     i mere end ca. 5 µs med SDA lav */
#define DRV_I2C2_BUSCLEAR_HOLD_BUDGET_US 10000u   /* samlet vent på et stabilt vindue, så STUCK_SCL */
#define DRV_I2C2_BUSCLEAR_STRETCH_MAX_US   200u   /* clock-stretch pr. puls, før STUCK_SCL */

static inline bool DrvI2C2_SclHigh(void)    { return (PORTA & DRV_I2C2_SCL_PORT_MASK) != 0u; }
static inline bool DrvI2C2_SdaHigh(void)    { return (PORTA & DRV_I2C2_SDA_PORT_MASK) != 0u; }
static inline void DrvI2C2_SclLow(void)     { TRISACLR = DRV_I2C2_SCL_TRIS_MASK; }
static inline void DrvI2C2_SclRelease(void) { TRISASET = DRV_I2C2_SCL_TRIS_MASK; }
static inline void DrvI2C2_SdaLow(void)     { TRISACLR = DRV_I2C2_SDA_TRIS_MASK; }
static inline void DrvI2C2_SdaRelease(void) { TRISASET = DRV_I2C2_SDA_TRIS_MASK; }

/* MCC-004: en tom callback i PLIB'ens slot, så DRV_I2C's handler aldrig kaldes. Transfers
   afsluttes ved poll af I2C2_IsBusy(), ikke ved callback. */
static void DrvI2C2_PlibCallback(uintptr_t context)
{
    (void)context;
}

void DrvI2C2_Init(void)
{
    I2C2_CallbackRegister(DrvI2C2_PlibCallback, (uintptr_t)0);
}

/* Vent på, at SCL faktisk er høj efter release (clock-stretch). false = holdt lav for længe. */
static bool DrvI2C2_WaitSclHigh(void)
{
    for (uint32_t t = 0u; t < DRV_I2C2_BUSCLEAR_STRETCH_MAX_US; t += DRV_I2C2_BUSCLEAR_SAMPLE_US)
    {
        if (DrvI2C2_SclHigh())
        {
            return true;
        }
        CORETIMER_DelayUs(DRV_I2C2_BUSCLEAR_SAMPLE_US);
    }
    return DrvI2C2_SclHigh();
}

/*
 * Er SDA stabilt holdt lav? true = SDA lav og SCL høj uafbrudt i HOLD_WINDOW: klok. false = SDA
 * blev høj, eller vinduet kunne ikke etableres inden budgettet, fordi SCL igen og igen var lav
 * (*sclStuck = true, der klokkes ikke). Bundet af HOLD_BUDGET_US.
 */
static bool DrvI2C2_HoldConfirmed(bool *sclStuck)
{
    uint32_t elapsedUs = 0u;
    uint32_t stableUs  = 0u;

    *sclStuck = false;
    while (elapsedUs < DRV_I2C2_BUSCLEAR_HOLD_BUDGET_US)
    {
        if (DrvI2C2_SdaHigh())
        {
            return false;
        }
        if (DrvI2C2_SclHigh())
        {
            stableUs += DRV_I2C2_BUSCLEAR_SAMPLE_US;
            if (stableUs >= DRV_I2C2_BUSCLEAR_HOLD_WINDOW_US)
            {
                return true;
            }
        }
        else
        {
            stableUs = 0u;   /* SCL lav: vinduet starter forfra */
        }
        CORETIMER_DelayUs(DRV_I2C2_BUSCLEAR_SAMPLE_US);
        elapsedUs += DRV_I2C2_BUSCLEAR_SAMPLE_US;
    }
    *sclStuck = true;
    return false;
}

/* Én SCL-puls (lav, så sluppet) med clock-stretch. false = SCL kom ikke høj (STUCK_SCL). */
static bool DrvI2C2_SclPulse(void)
{
    DrvI2C2_SclLow();
    CORETIMER_DelayUs(DRV_I2C2_BUSCLEAR_HALF_PERIOD_US);
    DrvI2C2_SclRelease();
    if (!DrvI2C2_WaitSclHigh())
    {
        return false;
    }
    CORETIMER_DelayUs(DRV_I2C2_BUSCLEAR_HALF_PERIOD_US);
    return true;
}

/* STOP: SDA lav, mens SCL er lav, SCL op, SDA op. Kun efter en klokket-fri slave. */
static void DrvI2C2_Stop(void)
{
    DrvI2C2_SclLow();
    CORETIMER_DelayUs(DRV_I2C2_BUSCLEAR_HALF_PERIOD_US);
    DrvI2C2_SdaLow();
    CORETIMER_DelayUs(DRV_I2C2_BUSCLEAR_HALF_PERIOD_US);
    DrvI2C2_SclRelease();
    CORETIMER_DelayUs(DRV_I2C2_BUSCLEAR_HALF_PERIOD_US);
    DrvI2C2_SdaRelease();
    CORETIMER_DelayUs(DRV_I2C2_BUSCLEAR_HALF_PERIOD_US);
}

static DrvI2C2_BusGuardFn_t s_busGuard = NULL;

void DrvI2C2_SetBusGuard(DrvI2C2_BusGuardFn_t guard)
{
    s_busGuard = guard;
}

static void DrvI2C2_GuardEnter(void) { if (s_busGuard != NULL) { s_busGuard(true);  } }
static void DrvI2C2_GuardLeave(void) { if (s_busGuard != NULL) { s_busGuard(false); } }

/*
 * Poll, til transferen er færdig eller timeout. Ved timeout afbrydes transferen, en holdende
 * slave klokkes fri, og PLIB'en re-initialiseres, så næste transfer starter på en fri bus.
 */
static DrvI2C2_Status_t DrvI2C2_WaitDone(uint32_t timeoutMs)
{
    /* CONVENTIONS §1: rå SYS_TIME-poll til en lokal timeout. Differencen er wrap-sikker (MCC-006
       rammer kun absolutte værdier). */
    uint32_t t0 = SYS_TIME_CounterGet();

    while (I2C2_IsBusy())
    {
        if (SYS_TIME_CountToMS(SYS_TIME_CounterGet() - t0) >= timeoutMs)
        {
            /* best-effort: udfaldet af klokningen meldes ikke her. Kalderen får TIMEOUT, og en
               stadig holdt bus viser sig som BUSY i næste transfers RecoverIfBusy. */
            I2C2_TransferAbort();
            (void)DrvI2C2_BusClear(NULL);
            return DRVI2C2_ERR_TIMEOUT;
        }
    }

    switch (I2C2_ErrorGet())
    {
        case I2C_ERROR_NONE:           return DRVI2C2_OK;
        case I2C_ERROR_NACK:           return DRVI2C2_ERR_NACK;
        case I2C_ERROR_BUS_COLLISION:
        default:
            /* best-effort: en låst SDA giver buskollision i PLIB'ens ISR, ikke timeout (D333 #391).
               Samme vej som timeout. BusClear klokker kun ved et bekræftet hold, så en lovlig tabt
               arbitrering skader ikke. Kalderen får ERR_BUS. */
            (void)DrvI2C2_BusClear(NULL);
            return DRVI2C2_ERR_BUS;
    }
}

/* Står bussen busy fra en tidligere wedget transfer, så ryd den før en ny starter. */
static void DrvI2C2_RecoverIfBusy(void)
{
    if (I2C2_IsBusy())
    {
        /* best-effort: en mislykket recovery fanges af I2C2_IsBusy()-tjekket lige efter
           kaldsstedet, som giver DRVI2C2_ERR_BUSY til kalderen. */
        (void)DrvI2C2_BusRecover();
    }
}

DrvI2C2_Status_t DrvI2C2_Write(uint16_t address, const uint8_t *data, size_t len,
                               uint32_t timeoutMs)
{
    if ((data == NULL) || (len == 0u))
    {
        return DRVI2C2_ERR_PARAM;
    }
    DrvI2C2_GuardEnter();
    DrvI2C2_RecoverIfBusy();
    DrvI2C2_Status_t s;
    if (I2C2_IsBusy())
    {
        s = DRVI2C2_ERR_BUSY;
    }
    /* PLIB-API'et er ikke const-korrekt; data ændres ikke under en write. */
    else if (!I2C2_Write(address, (uint8_t *)data, len))
    {
        s = DRVI2C2_ERR_BUSY;
    }
    else
    {
        s = DrvI2C2_WaitDone(timeoutMs);
    }
    DrvI2C2_GuardLeave();
    return s;
}

DrvI2C2_Status_t DrvI2C2_Read(uint16_t address, uint8_t *data, size_t len, uint32_t timeoutMs)
{
    if ((data == NULL) || (len == 0u))
    {
        return DRVI2C2_ERR_PARAM;
    }
    DrvI2C2_GuardEnter();
    DrvI2C2_RecoverIfBusy();
    DrvI2C2_Status_t s;
    if (I2C2_IsBusy())
    {
        s = DRVI2C2_ERR_BUSY;
    }
    else if (!I2C2_Read(address, data, len))
    {
        s = DRVI2C2_ERR_BUSY;
    }
    else
    {
        s = DrvI2C2_WaitDone(timeoutMs);
    }
    DrvI2C2_GuardLeave();
    return s;
}

DrvI2C2_Status_t DrvI2C2_WriteRead(uint16_t address, const uint8_t *txData, size_t txLen,
                                   uint8_t *rxData, size_t rxLen, uint32_t timeoutMs)
{
    if ((txData == NULL) || (txLen == 0u) || (rxData == NULL) || (rxLen == 0u))
    {
        return DRVI2C2_ERR_PARAM;
    }
    DrvI2C2_GuardEnter();
    DrvI2C2_RecoverIfBusy();
    DrvI2C2_Status_t s;
    if (I2C2_IsBusy())
    {
        s = DRVI2C2_ERR_BUSY;
    }
    else if (!I2C2_WriteRead(address, (uint8_t *)txData, txLen, rxData, rxLen))
    {
        s = DRVI2C2_ERR_BUSY;
    }
    else
    {
        s = DrvI2C2_WaitDone(timeoutMs);
    }
    DrvI2C2_GuardLeave();
    return s;
}

DrvI2C2_BusClear_t DrvI2C2_BusClear(uint8_t *pulses)
{
    uint8_t            n = 0u;
    DrvI2C2_BusClear_t r;

    /* Bit-bang rører I²C2-pinnene som en transfer og guardes derfor. Nesting fra BusRecover er OK. */
    DrvI2C2_GuardEnter();

    I2C2_TransferAbort();                                            /* PLIB idle, I²C2-interrupts fra */
    I2C2CONCLR = _I2C2CON_ON_MASK;                                   /* modul fra: RA2/RA3 styres af PORT */
    LATACLR    = DRV_I2C2_SCL_LAT_MASK | DRV_I2C2_SDA_LAT_MASK;      /* open drain: LAT = 0, TRIS styrer */
    DrvI2C2_SclRelease();
    DrvI2C2_SdaRelease();
    CORETIMER_DelayUs(DRV_I2C2_BUSCLEAR_HALF_PERIOD_US);             /* lad pull-ups sætte sig */

    if (DrvI2C2_SdaHigh())
    {
        /* SDA fri, men IDLE kræver også en sluppet SCL (D333 bænk 2026-10-23). */
        r = DrvI2C2_WaitSclHigh() ? DRVI2C2_BUSCLEAR_IDLE : DRVI2C2_BUSCLEAR_STUCK_SCL;
    }
    else
    {
        bool sclStuck;
        if (!DrvI2C2_HoldConfirmed(&sclStuck))
        {
            r = sclStuck ? DRVI2C2_BUSCLEAR_STUCK_SCL : DRVI2C2_BUSCLEAR_IDLE;
        }
        else
        {
            r = DRVI2C2_BUSCLEAR_STUCK_SDA;
            while (n < DRVI2C2_BUSCLEAR_PULSES_MAX)
            {
                if (!DrvI2C2_SclPulse())
                {
                    r = DRVI2C2_BUSCLEAR_STUCK_SCL;
                    break;
                }
                n++;
                if (DrvI2C2_SdaHigh())
                {
                    r = DRVI2C2_BUSCLEAR_RECOVERED;
                    break;
                }
            }
            if (r == DRVI2C2_BUSCLEAR_RECOVERED)
            {
                DrvI2C2_Stop();   /* afslut slavens afbrudte transaktion, så den er adresserbar igen */
            }
        }
    }

    I2C2_Initialize();   /* ON igen (pinnene tilbage til modulet), BRG, state idle. Rører ikke callbacken */

    /* Ryd hængende sekvensbits og IWCOL efter ON = 1. En clear, mens ON = 0, virker ikke (D333 #359). */
    I2C2CONCLR  = DRV_I2C2_CON_SEQ_MASK;
    I2C2STATCLR = _I2C2STAT_IWCOL_MASK;
    DrvI2C2_GuardLeave();

    if (pulses != NULL)
    {
        *pulses = n;
    }
    return r;
}

DrvI2C2_Status_t DrvI2C2_BusRecover(void)
{
    /* Recovery rører hardwaren som en transfer og guardes. Fra RecoverIfBusy nestes den inde i en
       transfers guard, og hooken tæller dybde. */
    DrvI2C2_GuardEnter();
    DrvI2C2_BusClear_t bc = DrvI2C2_BusClear(NULL);
    bool freed = (bc == DRVI2C2_BUSCLEAR_IDLE) || (bc == DRVI2C2_BUSCLEAR_RECOVERED);
    DrvI2C2_Status_t s = (!freed || I2C2_IsBusy()) ? DRVI2C2_ERR_BUSY : DRVI2C2_OK;
    DrvI2C2_GuardLeave();
    return s;
}
