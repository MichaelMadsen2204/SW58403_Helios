/*
 * app_health.c — systemfejl til SYSTEM ERROR-skærmen (se app_health.h).
 *
 * [D333]'s app_health (SW_U3_REBUILD @ fe1787d) med Helios' kodetabel (FR-830). Egen tilstand er
 * kildernes seneste tilstand, latchen af de blokerende koder, kvitteringerne og den sidst viste
 * mængde (til dirty-flaget).
 * En kvitteret E31 skal vises igen ved en NY eskalering ([D333] #244): kvitteringen gælder den
 * eskalering, der var aktiv ved OK (dacEscalationCount), og slippes, når tælleren har flyttet sig.
 * Flaget alene rækker ikke, for en eskalering inde i selve anmodningen rydder og sætter det i samme
 * kald, så det aldrig ses nede ([D333] #392).
 */
#include <stdint.h>

#include "app_health.h"
#include "cfg/cfg_health.h"

/* Én bit pr. kode. Rækkefølgen er §6's `$C`: side 0 er bit 0–7, side 1 er bit 8–9. */
#define APPHEALTH_BIT_E11  (1u << 0)
#define APPHEALTH_BIT_E12  (1u << 1)
#define APPHEALTH_BIT_E13  (1u << 2)
#define APPHEALTH_BIT_E21  (1u << 3)
#define APPHEALTH_BIT_E22  (1u << 4)
#define APPHEALTH_BIT_E23  (1u << 5)
#define APPHEALTH_BIT_E24  (1u << 6)
#define APPHEALTH_BIT_E31  (1u << 7)
#define APPHEALTH_BIT_E41  (1u << 8)
#define APPHEALTH_BIT_E42  (1u << 9)
#define APPHEALTH_FAULT_PAGE_BITS  8u   /* bits pr. `$C`-side */

#define APPHEALTH_I2C2_BITS      (APPHEALTH_BIT_E11 | APPHEALTH_BIT_E12)
#define APPHEALTH_I2C3_BITS      (APPHEALTH_BIT_E23 | APPHEALTH_BIT_E24)
#define APPHEALTH_EXPANDER_BITS  (APPHEALTH_BIT_E21 | APPHEALTH_BIT_E22)
#define APPHEALTH_BLOCKING_BITS  (APPHEALTH_I2C2_BITS | APPHEALTH_BIT_E13 | APPHEALTH_EXPANDER_BITS \
                                  | APPHEALTH_I2C3_BITS)
#define APPHEALTH_BOOT_BITS      (APPHEALTH_BIT_E41 | APPHEALTH_BIT_E42)

/* Mængderne holdes i uint16_t: en kode nr. 17 skal bryde bygget, ikke forsvinde stille. */
_Static_assert(APPHEALTH_BIT_E42 <= (uint16_t)UINT16_MAX, "app_health: bitmængden er vokset ud af uint16_t");

/* Undertrykkelsen viser årsagen, ikke følgen. Det holder kun, hvis en låst bus latcher FØR
   følgefejlen: T_bus < T_E13 for I2C2 ([D333]) og T_bus < expander-budgettet for I2C3 (FR-830). */
_Static_assert(CFG_HEALTH_T_BUS_MS < CFG_HEALTH_T_E13_MS,
               "app_health: E11/E12 skal latche før E13 (T_bus < T_E13)");
_Static_assert(CFG_HEALTH_T_BUS_MS < CFG_HEALTH_EXPANDER_BUDGET_MS,
               "app_health: E23/E24 skal latche før E21/E22 (T_bus < expander-budgettet)");

/* Tegn i én kode: 'E' + to cifre. */
#define APPHEALTH_CODE_CHARS     3u
#define APPHEALTH_CODE_PREFIX    'E'
#define APPHEALTH_DECIMAL_BASE   10u

/* Visningsorden = stigende kode. */
static const struct
{
    uint16_t bit;
    uint8_t  code;
} k_codeTable[] = {
    { APPHEALTH_BIT_E11, APPHEALTH_CODE_I2C2_SDA_STUCK       },
    { APPHEALTH_BIT_E12, APPHEALTH_CODE_I2C2_SCL_STUCK       },
    { APPHEALTH_BIT_E13, APPHEALTH_CODE_U26_UNRESPONSIVE     },
    { APPHEALTH_BIT_E21, APPHEALTH_CODE_EXPANDER_L_DEAD      },
    { APPHEALTH_BIT_E22, APPHEALTH_CODE_EXPANDER_R_DEAD      },
    { APPHEALTH_BIT_E23, APPHEALTH_CODE_I2C3_SDA_STUCK       },
    { APPHEALTH_BIT_E24, APPHEALTH_CODE_I2C3_SCL_STUCK       },
    { APPHEALTH_BIT_E31, APPHEALTH_CODE_DAC_SELECT_ESCALATED },
    { APPHEALTH_BIT_E41, APPHEALTH_CODE_REBOOT_LOOP          },
    { APPHEALTH_BIT_E42, APPHEALTH_CODE_WATCHDOG_REBOOT      },
};

static uint16_t s_latched;       /* blokerende koder, latchet til Init (før undertrykkelse) */
static uint16_t s_rawLive;       /* ikke-blokerende kildeflag fra seneste Update ($C, §6) */
static uint16_t s_live;          /* s_rawLive efter E41's udelukkelse af E42 (visning) */
static uint32_t s_dacCount;      /* dacEscalationCount fra seneste Update */
static bool     s_dacAcked;      /* E31 kvitteret — gælder kun eskaleringen i s_dacAckedCount */
static uint32_t s_dacAckedCount;
static bool     s_bootAcked;     /* E41/E42 kvitteret — hører til denne boot */
static uint16_t s_lastShown;     /* viste mængde ved seneste ændring (dirty-flaget) */
static bool     s_dirty;

/* En bus' fejl som kodebit. Slagsen fastfryses ved første latch ([D333] svc_system). */
static uint16_t LatchBus(AppHealth_BusFault_t fault, uint16_t sdaBit, uint16_t sclBit)
{
    if ((s_latched & (uint16_t)(sdaBit | sclBit)) != 0u)
    {
        return 0u;
    }
    if (fault == APPHEALTH_BUS_STUCK_SDA)
    {
        return sdaBit;
    }
    if (fault == APPHEALTH_BUS_STUCK_SCL)
    {
        return sclBit;
    }
    return 0u;
}

/* De aktive koder efter undertrykkelse: en låst bus fejler også følgekilderne (FR-830). */
static uint16_t ActiveBits(void)
{
    uint16_t bits = (uint16_t)(s_latched | s_live);
    if ((bits & APPHEALTH_I2C2_BITS) != 0u)
    {
        bits &= (uint16_t)~APPHEALTH_BIT_E13;
    }
    if ((bits & APPHEALTH_I2C3_BITS) != 0u)
    {
        bits &= (uint16_t)~APPHEALTH_EXPANDER_BITS;
    }
    return bits;
}

/* Den viste mængde: aktive koder minus de kvitterede ikke-blokerende. */
static uint16_t ShownBits(void)
{
    uint16_t shown = ActiveBits();
    if (s_dacAcked)
    {
        shown &= (uint16_t)~APPHEALTH_BIT_E31;
    }
    if (s_bootAcked)
    {
        shown &= (uint16_t)~APPHEALTH_BOOT_BITS;
    }
    return shown;
}

/* Sæt dirty-flaget, hvis den viste mængde har ændret sig. Kaldes efter hver tilstandsændring. */
static void RefreshDirty(void)
{
    uint16_t shown = ShownBits();
    if (shown != s_lastShown)
    {
        s_lastShown = shown;
        s_dirty     = true;
    }
}

void AppHealth_Init(void)
{
    s_latched       = 0u;
    s_rawLive       = 0u;
    s_live          = 0u;
    s_dacCount      = 0u;
    s_dacAcked      = false;
    s_dacAckedCount = 0u;
    s_bootAcked     = false;
    s_lastShown     = 0u;
    s_dirty         = false;
}

AppHealth_Status_t AppHealth_Update(const AppHealth_Sources_t *src)
{
    if (src == NULL)
    {
        return APPHEALTH_ERR_PARAM;
    }

    uint16_t latch = 0u;
    latch |= LatchBus(src->i2c2, APPHEALTH_BIT_E11, APPHEALTH_BIT_E12);
    latch |= LatchBus(src->i2c3, APPHEALTH_BIT_E23, APPHEALTH_BIT_E24);
    if (src->u26Unresponsive)
    {
        latch |= APPHEALTH_BIT_E13;
    }
    if (src->expanderDeadL)
    {
        latch |= APPHEALTH_BIT_E21;
    }
    if (src->expanderDeadR)
    {
        latch |= APPHEALTH_BIT_E22;
    }
    s_latched |= latch;

    uint16_t live = 0u;
    if (src->dacSelectEscalated)
    {
        live |= APPHEALTH_BIT_E31;
    }
    if (src->rebootLoop)
    {
        live |= APPHEALTH_BIT_E41;
    }
    if (src->watchdogReboot)
    {
        live |= APPHEALTH_BIT_E42;
    }
    s_rawLive = live;
    /* E41 og E42 udelukker hinanden på skærmen: en løkke ved loftet er også en watchdog-reset,
       men det er løkken, teknikeren skal se ([D333]). */
    if ((live & APPHEALTH_BIT_E41) != 0u)
    {
        live &= (uint16_t)~APPHEALTH_BIT_E42;
    }
    s_live     = live;
    s_dacCount = src->dacEscalationCount;

    if (s_dacAcked && (s_dacCount != s_dacAckedCount))
    {
        s_dacAcked = false;   /* ny eskalering: brugeren har ikke kvitteret for den */
    }
    RefreshDirty();
    return APPHEALTH_OK;
}

bool AppHealth_ShouldShow(void)
{
    return ShownBits() != 0u;
}

bool AppHealth_IsBlocking(void)
{
    return (ShownBits() & APPHEALTH_BLOCKING_BITS) != 0u;
}

AppHealth_Status_t AppHealth_FormatCodes(char *buf, size_t len)
{
    if ((buf == NULL) || (len == 0u))
    {
        return APPHEALTH_ERR_PARAM;
    }

    uint16_t shown = ShownBits();
    size_t   pos   = 0u;
    buf[0] = '\0';

    for (size_t i = 0u; i < (sizeof k_codeTable / sizeof k_codeTable[0]); ++i)
    {
        if ((shown & k_codeTable[i].bit) == 0u)
        {
            continue;
        }
        size_t sep = (pos > 0u) ? 1u : 0u;
        if ((pos + sep + APPHEALTH_CODE_CHARS + 1u) > len)   /* + NUL */
        {
            return APPHEALTH_ERR_BUFFER;                       /* buf rummer de hele koder, der nåede med */
        }
        if (sep != 0u)
        {
            buf[pos++] = ' ';
        }
        buf[pos++] = APPHEALTH_CODE_PREFIX;
        buf[pos++] = (char)('0' + (k_codeTable[i].code / APPHEALTH_DECIMAL_BASE));
        buf[pos++] = (char)('0' + (k_codeTable[i].code % APPHEALTH_DECIMAL_BASE));
        buf[pos]   = '\0';
    }
    return APPHEALTH_OK;
}

void AppHealth_AcknowledgeNonBlocking(void)
{
    if ((s_live & APPHEALTH_BIT_E31) != 0u)
    {
        s_dacAcked      = true;
        s_dacAckedCount = s_dacCount;
    }
    if ((s_live & APPHEALTH_BOOT_BITS) != 0u)
    {
        s_bootAcked = true;
    }
    RefreshDirty();   /* dirty-flaget skal se, at mængden skrumpede */
}

AppHealth_Nav_t AppHealth_DecideNav(bool running, bool screenActive, bool overlayActive)
{
    /* Uden for normal drift ejer opstart, standby og AC-fejlskærmene skærmen (FR-830, FR-108). */
    if (!running)
    {
        return APPHEALTH_NAV_NONE;
    }
    bool show = (ShownBits() != 0u);
    if (screenActive)
    {
        return show ? APPHEALTH_NAV_NONE : APPHEALTH_NAV_LEAVE;
    }
    /* Overlayet har forrang; det går selv videre, og så tager fejlskærmen over næste tick. */
    if (show && !overlayActive)
    {
        return APPHEALTH_NAV_SHOW;
    }
    return APPHEALTH_NAV_NONE;
}

bool AppHealth_GetDirtyFlag(void)
{
    return s_dirty;
}

void AppHealth_ClearDirtyFlag(void)
{
    s_dirty = false;
}

AppHealth_Status_t AppHealth_GetFaultByte(uint8_t page, uint8_t *out)
{
    if ((out == NULL) || (page > APPHEALTH_FAULT_PAGE_BOOT))
    {
        return APPHEALTH_ERR_PARAM;
    }
    /* Bitrækkefølgen er §6's, så siden er bare den rå mængde forskudt. */
    uint16_t raw = (uint16_t)(s_latched | s_rawLive);
    *out = (uint8_t)(raw >> (page * APPHEALTH_FAULT_PAGE_BITS));
    return APPHEALTH_OK;
}
