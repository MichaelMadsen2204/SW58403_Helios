/*
 * mock_drv_eeprom.c — host-implementation af drv/drv_eeprom.h (se mock_drv_eeprom.h).
 */
#include "mock_drv_eeprom.h"
#include <stdbool.h>
#include <string.h>

typedef struct
{
    bool     armed;
    bool     writeData;   /* true: skriv dataene, før fejlen meldes */
    uint16_t addr;
    uint32_t hit;         /* 1-baseret kald mod addr, der skal fejle */
    uint32_t seen;        /* kald set mod addr */
} MockDrvEeprom_Fail_t;

static uint8_t              s_store[DRV_EEPROM_SIZE];
static bool                 s_ready;
static DrvEeprom_Status_t   s_returnValue;
static bool                 s_readFailArmed;
static uint16_t             s_readFailAddr;
static MockDrvEeprom_Fail_t s_fails[MOCK_DRV_EEPROM_MAX_FAILS];
static uint32_t             s_writeCalls;
static uint32_t             s_updateCalls;
static uint32_t             s_bytesProgrammed;
static uint32_t             s_readCalls;
/* Ændr én byte efter det n'te læsekald mod en adresse (en celle, der skifter mellem to læsninger). */
static bool                 s_changeArmed;
static uint16_t             s_changeAddr;
static uint32_t             s_changeHit;
static uint32_t             s_changeSeen;
static uint8_t              s_changeValue;

void MockDrvEeprom_SetByteAfterReadHit(uint16_t addr, uint32_t hit, uint8_t value)
{
    s_changeArmed = true;
    s_changeAddr  = addr;
    s_changeHit   = hit;
    s_changeSeen  = 0u;
    s_changeValue = value;
}

uint32_t MockDrvEeprom_GetReadCallCount(void) { return s_readCalls; }

/* Skrivninger mod denne start-adresse melder OK uden at skrive (#16). */
static bool                 s_ignoreArmed;
static uint16_t             s_ignoreAddr;

void MockDrvEeprom_IgnoreWritesAtAddr(uint16_t addr)
{
    s_ignoreArmed = true;
    s_ignoreAddr  = addr;
}

void MockDrvEeprom_Reset(void)
{
    s_ignoreArmed     = false;
    s_ignoreAddr      = 0u;
    s_readCalls       = 0u;
    s_changeArmed     = false;
    s_changeAddr      = 0u;
    s_changeHit       = 0u;
    s_changeSeen      = 0u;
    s_changeValue     = 0u;
    memset(s_store, DRV_EEPROM_ERASED_BYTE, sizeof(s_store));
    s_ready           = false;
    s_returnValue     = DRVEEPROM_OK;
    s_readFailArmed   = false;
    s_readFailAddr    = 0u;
    memset(s_fails, 0, sizeof(s_fails));
    s_writeCalls      = 0u;
    s_updateCalls     = 0u;
    s_bytesProgrammed = 0u;
}

void MockDrvEeprom_SetReturnValue(DrvEeprom_Status_t value) { s_returnValue = value; }

static bool InRange(uint16_t addr, size_t len)
{
    return ((size_t)addr + len) <= DRV_EEPROM_SIZE;
}

void MockDrvEeprom_Seed(uint16_t addr, const void* src, size_t len)
{
    if (InRange(addr, len) && (src != NULL))
    {
        memcpy(&s_store[addr], src, len);
    }
}

void MockDrvEeprom_Peek(uint16_t addr, void* dst, size_t len)
{
    if (InRange(addr, len) && (dst != NULL))
    {
        memcpy(dst, &s_store[addr], len);
    }
}

void MockDrvEeprom_FailReadsAtAddr(uint16_t addr)
{
    s_readFailArmed = true;
    s_readFailAddr  = addr;
}

void MockDrvEeprom_ClearReadFail(void)
{
    s_readFailArmed = false;
}

static void Arm(uint16_t addr, uint32_t hit, bool writeData)
{
    for (uint32_t i = 0u; i < MOCK_DRV_EEPROM_MAX_FAILS; ++i)
    {
        if (!s_fails[i].armed)
        {
            s_fails[i].armed     = true;
            s_fails[i].writeData = writeData;
            s_fails[i].addr      = addr;
            s_fails[i].hit       = hit;
            s_fails[i].seen      = 0u;
            return;
        }
    }
}

void MockDrvEeprom_FailWriteAtAddrHit(uint16_t addr, uint32_t hit)         { Arm(addr, hit, false); }
void MockDrvEeprom_FailWriteAfterDataAtAddrHit(uint16_t addr, uint32_t hit) { Arm(addr, hit, true); }
void MockDrvEeprom_ClearWriteFails(void)                                     { memset(s_fails, 0, sizeof(s_fails)); }

uint32_t MockDrvEeprom_GetWriteCallCount(void)  { return s_writeCalls; }
uint32_t MockDrvEeprom_GetUpdateCallCount(void) { return s_updateCalls; }
uint32_t MockDrvEeprom_GetBytesProgrammed(void) { return s_bytesProgrammed; }

/* Tæl kaldet mod alle armeringer på addr. Returnerer den armering, der rammes nu, ellers NULL. */
static const MockDrvEeprom_Fail_t* CheckFail(uint16_t addr)
{
    const MockDrvEeprom_Fail_t* hitNow = NULL;
    for (uint32_t i = 0u; i < MOCK_DRV_EEPROM_MAX_FAILS; ++i)
    {
        MockDrvEeprom_Fail_t* f = &s_fails[i];
        if (f->armed && (f->addr == addr))
        {
            f->seen++;
            if ((f->seen == f->hit) && (hitNow == NULL))
            {
                hitNow = f;
            }
        }
    }
    return hitNow;
}

/* Skriv til store og tæl de bytes, der ændres. */
static void Program(uint16_t addr, const uint8_t* src, size_t len)
{
    for (size_t i = 0u; i < len; ++i)
    {
        if (s_store[addr + i] != src[i])
        {
            s_store[addr + i] = src[i];
            s_bytesProgrammed++;
        }
    }
}

DrvEeprom_Status_t DrvEeprom_Init(void)
{
    if (s_returnValue != DRVEEPROM_OK)
    {
        return s_returnValue;
    }
    s_ready = true;
    return DRVEEPROM_OK;
}

DrvEeprom_Status_t DrvEeprom_Read(uint16_t addr, void* dst, size_t len)
{
    s_readCalls++;
    if (s_returnValue != DRVEEPROM_OK)
    {
        return s_returnValue;
    }
    if ((dst == NULL) || !InRange(addr, len))
    {
        return DRVEEPROM_ERR_PARAM;
    }
    if (s_readFailArmed && (addr == s_readFailAddr))
    {
        return DRVEEPROM_ERR_NACK;
    }
    memcpy(dst, &s_store[addr], len);
    if (s_changeArmed && (addr == s_changeAddr))
    {
        s_changeSeen++;
        if (s_changeSeen == s_changeHit)
        {
            s_store[addr] = s_changeValue;
        }
    }
    return DRVEEPROM_OK;
}

static DrvEeprom_Status_t WriteCommon(uint16_t addr, const void* src, size_t len)
{
    if (s_returnValue != DRVEEPROM_OK)
    {
        return s_returnValue;
    }
    if ((src == NULL) || !InRange(addr, len))
    {
        return DRVEEPROM_ERR_PARAM;
    }
    if (!s_ready)
    {
        return DRVEEPROM_ERR_NOT_READY;
    }
    const MockDrvEeprom_Fail_t* f = CheckFail(addr);
    if (f != NULL)
    {
        if (f->writeData)
        {
            Program(addr, (const uint8_t*)src, len);
            return DRVEEPROM_ERR_TIMEOUT;
        }
        return DRVEEPROM_ERR_NACK;
    }
    if (s_ignoreArmed && (addr == s_ignoreAddr))
    {
        return DRVEEPROM_OK;   /* tavst ignoreret */
    }
    Program(addr, (const uint8_t*)src, len);
    return DRVEEPROM_OK;
}

DrvEeprom_Status_t DrvEeprom_Write(uint16_t addr, const void* src, size_t len)
{
    s_writeCalls++;
    return WriteCommon(addr, src, len);
}

DrvEeprom_Status_t DrvEeprom_Update(uint16_t addr, const void* src, size_t len)
{
    s_updateCalls++;
    return WriteCommon(addr, src, len);
}
