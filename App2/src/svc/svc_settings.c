/*
 * svc_settings.c — EEPROM-persistens (se svc_settings.h).
 *
 * Page0 er Helios 1.0's basisblok (eeProm_Functions.c:394-415), så 2.0 læser en EEPROM skrevet af
 * 1.0 (FR-1000). Afvigelser fra [D333] svc_settings @ fe1787d:
 *  - Auto Standby ligger i Page0 (0x0E), ikke på et eget felt, så den har persist-guard og
 *    nulstilles med Page0 ved fabriksreset. 0x0D er reserveret, fordi en firmware fra før 1.0
 *    kan have skrevet spændingen dér (beslutning på #10).
 *  - Hver byte valideres ved load (§9.41). [D333] validerer kun pickup.
 *  - Level match har sin egen side (0x10) og sin egen save, som i 1.0.
 *  - Fabriksreset bevarer pickup (§10.4), og første boot giver MM (§9.37).
 *  - Fabriksreset kræver loaded (FR-1002). Kun Load's tom-EEPROM-vej skriver defaults uden.
 *  - Boot-tælleren er 16 bit på 0x84 som i 1.0 ([D333]: 32 bit på 0x070), §9.40.
 */
#include "svc_settings.h"
#include "cfg/cfg_settings.h"
#include "cfg/cfg_name_keyboard.h"
#include "drv/drv_eeprom.h"
#include <stdbool.h>
#include <string.h>

/* --- Page0-offsets (FR-1000) --- */
#define SVCSETTINGS_P0_CURINP        0u
#define SVCSETTINGS_P0_STARTLVL      1u
#define SVCSETTINGS_P0_MAXLVL        2u
#define SVCSETTINGS_P0_BALANCE       3u
#define SVCSETTINGS_P0_DISPPACKED    4u
#define SVCSETTINGS_P0_IRSOURCE      5u
#define SVCSETTINGS_P0_AVINP         6u
#define SVCSETTINGS_P0_PCMFILTER     7u
#define SVCSETTINGS_P0_RSV_DSDFILTER 8u    /* reserveret, dsdFilter i 1.0 (§9.17) */
#define SVCSETTINGS_P0_DSDLPFILTER   9u
#define SVCSETTINGS_P0_DIGIGAIN      10u
#define SVCSETTINGS_P0_PICKUPSEL     11u
#define SVCSETTINGS_P0_GREENBIAS     12u
#define SVCSETTINGS_P0_RSV_D         13u   /* reserveret, 1.0's defaults skriver 0 (#10) */
#define SVCSETTINGS_P0_AUTOSTBY      (DRV_EEPROM_ADDR_AUTOSTBY - DRV_EEPROM_ADDR_PAGE0)
#define SVCSETTINGS_P0_RSV_F         15u

/* 1.0's defaults for de reserverede bytes (write_default_block0). Skrives kun med defaults, så en
   nedgradering til 1.0 ser de samme værdier, som 1.0 selv ville have skrevet. */
#define SVCSETTINGS_RSV_DSDFILTER_DEFAULT  3u
#define SVCSETTINGS_RSV_ZERO_DEFAULT       0u

#define SVCSETTINGS_NAMES_LEN  (DRV_EEPROM_NAMES_COUNT * DRV_EEPROM_NAME_LEN)

_Static_assert(SVCSETTINGS_P0_AUTOSTBY == 14u, "Auto Standby er byte 0x0E i Page0 (FR-1000, #10)");
_Static_assert(CFG_SETTINGS_INPUT_COUNT == DRV_EEPROM_NAMES_COUNT, "11 navne i model og EEPROM");
_Static_assert(CFG_SETTINGS_NAME_LEN == DRV_EEPROM_NAME_LEN, "8 B pr. navn i model og EEPROM");
_Static_assert(CFG_SETTINGS_LVLMATCH_COUNT == DRV_EEPROM_LVLMATCH_LEN,
               "level match for 6 input i model og EEPROM");
_Static_assert(CFG_VOLUME_START_LEVEL_MAX <= CFG_VOLUME_MAX_LEVEL_MAX,
               "max ≥ start kan altid opfyldes inden for max-loftet");
_Static_assert(sizeof(((CfgSettings_t*)0)->inputNames) == SVCSETTINGS_NAMES_LEN,
               "navnene læses som ét span");

/* Sidst læste eller skrevne Page0. Kun de reserverede bytes bruges herfra: de skrives tilbage
   uændret, så 2.0 aldrig ændrer dem (§9.17). */
static uint8_t s_page0Raw[DRV_EEPROM_PAGE0_LEN];

static SvcSettings_Status_t MapEepromStatus(DrvEeprom_Status_t st)
{
    return (st == DRVEEPROM_OK) ? SVCSETTINGS_OK : SVCSETTINGS_ERR_EEPROM;
}

static uint8_t ValidOr(uint8_t v, uint8_t lo, uint8_t hi, uint8_t fallback)
{
    return ((v >= lo) && (v <= hi)) ? v : fallback;
}

/* Pak modellens Page0-felter oven på reserved (de reserverede bytes kopieres uændret). */
static void PackPage0(const CfgSettings_t* s, const uint8_t reserved[DRV_EEPROM_PAGE0_LEN],
                      uint8_t buf[DRV_EEPROM_PAGE0_LEN])
{
    memcpy(buf, reserved, DRV_EEPROM_PAGE0_LEN);
    buf[SVCSETTINGS_P0_CURINP]      = s->curInp;
    buf[SVCSETTINGS_P0_STARTLVL]    = s->startLvl;
    buf[SVCSETTINGS_P0_MAXLVL]      = s->maxLvl;
    buf[SVCSETTINGS_P0_BALANCE]     = s->balance;
    buf[SVCSETTINGS_P0_DISPPACKED]  = (uint8_t)((s->dispMode & CFG_SETTINGS_DISP_MODE_MASK)
                                      | (s->simpleView ? CFG_SETTINGS_DISP_SIMPLEVIEW_BIT : 0u));
    buf[SVCSETTINGS_P0_IRSOURCE]    = s->irSource;
    buf[SVCSETTINGS_P0_AVINP]       = s->avInp;
    buf[SVCSETTINGS_P0_PCMFILTER]   = s->pcmFilter;
    buf[SVCSETTINGS_P0_DSDLPFILTER] = s->dsdLpFilter;
    buf[SVCSETTINGS_P0_DIGIGAIN]    = s->digiGain;
    buf[SVCSETTINGS_P0_PICKUPSEL]   = s->pickupSel;
    buf[SVCSETTINGS_P0_GREENBIAS]   = s->greenBias;
    buf[SVCSETTINGS_P0_AUTOSTBY]    = s->autoStandbyHours;
}

/* Udpak Page0 med validering pr. byte (§9.41). curInp over 11 håndteres af Load før dette kald. */
static void UnpackPage0(const uint8_t buf[DRV_EEPROM_PAGE0_LEN], CfgSettings_t* s)
{
    const uint8_t disp = buf[SVCSETTINGS_P0_DISPPACKED];

    s->curInp = (buf[SVCSETTINGS_P0_CURINP] == 0u) ? CFG_SETTINGS_DEFAULT_CURINP
                                                   : buf[SVCSETTINGS_P0_CURINP];

    /* Volumen: clamp som legacy normalizeVolLevels (eeProm_Functions.c:48-53), plus max ≥ 20
       (FR-303, beslutning på #9). Grænserne er cfg_volume's. Rækkefølgen sikrer max ≥ start:
       start ≤ 66 < 84, så det sidste trin kan aldrig løfte max over loftet. */
    s->startLvl = buf[SVCSETTINGS_P0_STARTLVL];
    if (s->startLvl > CFG_VOLUME_START_LEVEL_MAX)
    {
        s->startLvl = CFG_VOLUME_START_LEVEL_MAX;
    }
    s->maxLvl = buf[SVCSETTINGS_P0_MAXLVL];
    if (s->maxLvl > CFG_VOLUME_MAX_LEVEL_MAX)
    {
        s->maxLvl = CFG_VOLUME_MAX_LEVEL_MAX;
    }
    if (s->maxLvl < CFG_VOLUME_MAX_LEVEL_MIN)
    {
        s->maxLvl = CFG_VOLUME_MAX_LEVEL_MIN;
    }
    if (s->maxLvl < s->startLvl)
    {
        s->maxLvl = s->startLvl;
    }

    s->balance     = ValidOr(buf[SVCSETTINGS_P0_BALANCE], 0u, CFG_SETTINGS_BALANCE_MAX,
                             CFG_SETTINGS_DEFAULT_BALANCE);
    s->dispMode    = ValidOr((uint8_t)(disp & CFG_SETTINGS_DISP_MODE_MASK), 0u,
                             CFG_SETTINGS_DISPMODE_MAX, CFG_SETTINGS_DEFAULT_DISPMODE);
    s->simpleView  = (disp & CFG_SETTINGS_DISP_SIMPLEVIEW_BIT) != 0u;
    s->irSource    = ValidOr(buf[SVCSETTINGS_P0_IRSOURCE], CFG_SETTINGS_IR_REAR,
                             CFG_SETTINGS_IR_FRONT, CFG_SETTINGS_DEFAULT_IRSOURCE);
    s->avInp       = ((buf[SVCSETTINGS_P0_AVINP] & (uint8_t)~CFG_SETTINGS_AV_MASK) == 0u)
                     ? buf[SVCSETTINGS_P0_AVINP] : CFG_SETTINGS_DEFAULT_AVINP;
    s->pcmFilter   = ValidOr(buf[SVCSETTINGS_P0_PCMFILTER], CFG_SETTINGS_PCMFILTER_MIN,
                             CFG_SETTINGS_PCMFILTER_MAX, CFG_SETTINGS_DEFAULT_PCMFILTER);
    s->dsdLpFilter = ValidOr(buf[SVCSETTINGS_P0_DSDLPFILTER], 0u, 1u,
                             CFG_SETTINGS_DEFAULT_DSDLPFILTER);
    s->digiGain    = ValidOr(buf[SVCSETTINGS_P0_DIGIGAIN], 0u, 1u, CFG_SETTINGS_DEFAULT_DIGIGAIN);
    s->pickupSel   = ValidOr(buf[SVCSETTINGS_P0_PICKUPSEL], CFG_SETTINGS_PICKUP_MC,
                             CFG_SETTINGS_PICKUP_MM, CFG_SETTINGS_DEFAULT_PICKUPSEL);
    s->greenBias   = ValidOr(buf[SVCSETTINGS_P0_GREENBIAS], 0u, 1u, CFG_SETTINGS_DEFAULT_GREENBIAS);
    /* 0xFF (aldrig skrevet) og over 10 giver fra (FR-1000, FR-815). */
    s->autoStandbyHours = ValidOr(buf[SVCSETTINGS_P0_AUTOSTBY], CFG_SETTINGS_AUTOSTBY_OFF,
                                  CFG_SETTINGS_AUTOSTBY_MAX_H, CFG_SETTINGS_DEFAULT_AUTOSTBY);
}

/* Et tegn, tastaturet kan lave (#10, beslutning 2026-12-02): cellerne i cfg's tastaturtabel, men
   ikke backspace og tomme celler. */
static bool IsKeyboardChar(char c)
{
    if ((c == '\0') || (c == CFG_NAME_KEYBOARD_BACKSPACE))
    {
        return false;
    }
    for (uint8_t row = 0u; row < CFG_NAME_KEYBOARD_ROWS; ++row)
    {
        for (uint8_t col = 0u; col < CFG_NAME_KEYBOARD_COLS; ++col)
        {
            if (k_CfgNameKeyboard_Layout[row][col] == c)
            {
                return true;
            }
        }
    }
    return false;
}

/* Et navn er gyldigt, når hvert tegn før første NUL er et tastaturtegn (§9.41 for navne). Alt
   andet, fx en slettet byte 0xFF eller en afbrudt skrivning, er korrupt EEPROM. Legato stopper ved
   første NUL, så fyldbytes efter et kort navn er ligegyldige. */
static bool IsNameValid(const char name[CFG_SETTINGS_NAME_LEN])
{
    for (uint8_t i = 0u; i < CFG_SETTINGS_NAME_LEN; ++i)
    {
        if (name[i] == '\0')
        {
            break;
        }
        if (!IsKeyboardChar(name[i]))
        {
            return false;
        }
    }
    return true;
}

static SvcSettings_Status_t WritePage0(const CfgSettings_t* s, const uint8_t reserved[DRV_EEPROM_PAGE0_LEN])
{
    uint8_t page0[DRV_EEPROM_PAGE0_LEN];
    PackPage0(s, reserved, page0);
    const SvcSettings_Status_t st =
        MapEepromStatus(DrvEeprom_Update(DRV_EEPROM_ADDR_PAGE0, page0, sizeof(page0)));
    if (st == SVCSETTINGS_OK)
    {
        memcpy(s_page0Raw, page0, sizeof(page0));
    }
    return st;
}

static SvcSettings_Status_t WriteLevelMatch(const CfgSettings_t* s)
{
    return MapEepromStatus(DrvEeprom_Update(DRV_EEPROM_ADDR_LVLMATCH, s->inpLvlMatch,
                                            DRV_EEPROM_LVLMATCH_LEN));
}

static SvcSettings_Status_t WriteAllNames(const CfgSettings_t* s)
{
    return MapEepromStatus(DrvEeprom_Update(DRV_EEPROM_ADDR_NAMES, s->inputNames,
                                            SVCSETTINGS_NAMES_LEN));
}

/* Rul en fejlet defaults-sekvens tilbage ([D333] #403). Kaldes også, når Page0 selv fejlede,
   for en fejl betyder ikke "intet skrevet" ([D333] #411). Update-semantikken gør, at uændrede
   felter ikke koster en skrivning.
   - cfg indlæst (fabriksreset): cfg-RAM holder stadig brugerens model, så Page0, level match og
     navne skrives tilbage derfra. Level match-siden skrives hele (0x10–0x1F), fordi defaults
     skrev hele siden: de reserverede 0x16–0x1F tages fra den side, der blev læst før defaults.
   - cfg ikke indlæst (tom-EEPROM-vejen fra Load): der er ingen gammel model. curInp sættes tilbage
     til slettet byte, så næste opstart igen rammer defaults-vejen (FR-1010).
   Hver skrivning forsøges uanset forrige udfald (genskab mest muligt), og ingen kasseres:
   SVCSETTINGS_OK betyder rullet rent tilbage, SVCSETTINGS_ERR_ROLLBACK at mindst én skrivning
   fejlede, så EEPROM'en delvis kan stå på fabriksværdier. Kalderen melder det sidste i stedet for
   den oprindelige fejl. Page0 skrives sidst, som i WriteDefaults. */
static SvcSettings_Status_t RollbackFailedDefaults(const uint8_t oldReserved[DRV_EEPROM_PAGE0_LEN],
                                                   const uint8_t oldLvlPage[DRV_EEPROM_LVLMATCH_PAGE_LEN])
{
    if (!CfgSettings_IsLoaded())
    {
        const uint8_t erased = DRV_EEPROM_ERASED_BYTE;
        const DrvEeprom_Status_t st =
            DrvEeprom_Update(DRV_EEPROM_ADDR_PAGE0 + SVCSETTINGS_P0_CURINP, &erased, 1u);
        return (st == DRVEEPROM_OK) ? SVCSETTINGS_OK : SVCSETTINGS_ERR_ROLLBACK;
    }
    const CfgSettings_t* s = CfgSettings_GetAll();
    uint8_t lvlPage[DRV_EEPROM_LVLMATCH_PAGE_LEN];
    memcpy(lvlPage, oldLvlPage, sizeof(lvlPage));
    memcpy(lvlPage, s->inpLvlMatch, DRV_EEPROM_LVLMATCH_LEN);

    const bool lvlOk   = DrvEeprom_Update(DRV_EEPROM_ADDR_LVLMATCH, lvlPage, sizeof(lvlPage))
                         == DRVEEPROM_OK;
    const bool namesOk = WriteAllNames(s) == SVCSETTINGS_OK;
    const bool page0Ok = WritePage0(s, oldReserved) == SVCSETTINGS_OK;
    return (lvlOk && namesOk && page0Ok) ? SVCSETTINGS_OK : SVCSETTINGS_ERR_ROLLBACK;
}

/* Fælles defaults-vej for første boot (FR-1010) og fabriksreset (FR-1011): byg lokalt, skriv
   EEPROM, og indlæs i cfg-RAM først, når alt er skrevet ([D333] #232).
   Forskel fra [D333]: Page0 skrives sidst. curInp på 0x00 er markøren for "initialiseret", så en
   tom chip står med curInp = 0xFF, indtil level match og navne er skrevet. Går strømmen, eller
   fejler både en skrivning og rollbacken, rammer næste boot igen defaults-vejen i stedet for at
   indlæse slettede navne (review af PR #36). */
static SvcSettings_Status_t WriteDefaults(uint8_t pickupSel)
{
    CfgSettings_t defaults;
    CfgSettings_BuildDefaults(&defaults);
    defaults.pickupSel = pickupSel;

    uint8_t oldReserved[DRV_EEPROM_PAGE0_LEN];
    memcpy(oldReserved, s_page0Raw, sizeof(oldReserved));

    /* Læs den gamle level match-side, før noget skrives, så rollback kan gendanne hele siden.
       Fejler læsningen, er intet skrevet, og fejlen returneres. */
    uint8_t oldLvlPage[DRV_EEPROM_LVLMATCH_PAGE_LEN];
    if (DrvEeprom_Read(DRV_EEPROM_ADDR_LVLMATCH, oldLvlPage, sizeof(oldLvlPage)) != DRVEEPROM_OK)
    {
        return SVCSETTINGS_ERR_EEPROM;
    }

    uint8_t reserved[DRV_EEPROM_PAGE0_LEN];
    memset(reserved, SVCSETTINGS_RSV_ZERO_DEFAULT, sizeof(reserved));
    reserved[SVCSETTINGS_P0_RSV_DSDFILTER] = SVCSETTINGS_RSV_DSDFILTER_DEFAULT;

    /* 1.0 skriver hele level match-siden med 0 (write_default_inpLvl). */
    uint8_t lvlPage[DRV_EEPROM_LVLMATCH_PAGE_LEN];
    memset(lvlPage, CFG_SETTINGS_DEFAULT_LVLMATCH, sizeof(lvlPage));

    SvcSettings_Status_t st =
        MapEepromStatus(DrvEeprom_Update(DRV_EEPROM_ADDR_LVLMATCH, lvlPage, sizeof(lvlPage)));
    if (st == SVCSETTINGS_OK)
    {
        st = WriteAllNames(&defaults);
    }
    if (st == SVCSETTINGS_OK)
    {
        st = WritePage0(&defaults, reserved);
    }
    if (st != SVCSETTINGS_OK)
    {
        const SvcSettings_Status_t rb = RollbackFailedDefaults(oldReserved, oldLvlPage);
        /* WritePage0 opdaterer kun cachen ved succes. Fejlede rollbackens Page0, ville defaults'
           reserverede bytes ellers blive hængende og blive skrevet ved næste gemning (§9.17). */
        memcpy(s_page0Raw, oldReserved, sizeof(s_page0Raw));
        return (rb == SVCSETTINGS_OK) ? st : rb;
    }

    CfgSettings_LoadModel(&defaults);
    CfgSettings_SetLoaded(true);
    return SVCSETTINGS_OK;
}

SvcSettings_Status_t SvcSettings_Init(void)
{
    memset(s_page0Raw, DRV_EEPROM_ERASED_BYTE, sizeof(s_page0Raw));
    return MapEepromStatus(DrvEeprom_Init());
}

SvcSettings_Status_t SvcSettings_Load(void)
{
    uint8_t page0[DRV_EEPROM_PAGE0_LEN];
    if (DrvEeprom_Read(DRV_EEPROM_ADDR_PAGE0, page0, sizeof(page0)) != DRVEEPROM_OK)
    {
        return SVCSETTINGS_ERR_EEPROM;
    }
    memcpy(s_page0Raw, page0, sizeof(page0));

    /* Tom EEPROM eller curInp over 11 → defaults, som legacy (FR-1010). */
    if (page0[SVCSETTINGS_P0_CURINP] > CFG_SETTINGS_INPUT_COUNT)
    {
        return WriteDefaults(CFG_SETTINGS_DEFAULT_PICKUPSEL);
    }

    CfgSettings_t model;
    memset(&model, 0, sizeof(model));
    UnpackPage0(page0, &model);

    if (DrvEeprom_Read(DRV_EEPROM_ADDR_LVLMATCH, model.inpLvlMatch, DRV_EEPROM_LVLMATCH_LEN)
        != DRVEEPROM_OK)
    {
        return SVCSETTINGS_ERR_EEPROM;
    }
    for (uint8_t i = 0u; i < CFG_SETTINGS_LVLMATCH_COUNT; ++i)
    {
        model.inpLvlMatch[i] = ValidOr(model.inpLvlMatch[i], 0u, CFG_SETTINGS_LVLMATCH_MAX,
                                       CFG_SETTINGS_DEFAULT_LVLMATCH);
    }

    if (DrvEeprom_Read(DRV_EEPROM_ADDR_NAMES, model.inputNames, SVCSETTINGS_NAMES_LEN)
        != DRVEEPROM_OK)
    {
        return SVCSETTINGS_ERR_EEPROM;
    }
    /* Et navn, der ikke kan vises, bliver til default-navnet i RAM. EEPROM rettes først, når navnet
       gemmes igen, som de øvrige bytes (§9.41). */
    CfgSettings_t defaults;
    CfgSettings_BuildDefaults(&defaults);
    for (uint8_t i = 0u; i < CFG_SETTINGS_INPUT_COUNT; ++i)
    {
        if (!IsNameValid(model.inputNames[i]))
        {
            memcpy(model.inputNames[i], defaults.inputNames[i], CFG_SETTINGS_NAME_LEN);
        }
    }

    CfgSettings_LoadModel(&model);
    CfgSettings_SetLoaded(true);
    return SVCSETTINGS_OK;
}

SvcSettings_Status_t SvcSettings_SavePage0(void)
{
    if (!CfgSettings_IsLoaded())
    {
        return SVCSETTINGS_ERR_NOT_LOADED;
    }
    return WritePage0(CfgSettings_GetAll(), s_page0Raw);
}

SvcSettings_Status_t SvcSettings_SaveLevelMatch(void)
{
    if (!CfgSettings_IsLoaded())
    {
        return SVCSETTINGS_ERR_NOT_LOADED;
    }
    return WriteLevelMatch(CfgSettings_GetAll());
}

SvcSettings_Status_t SvcSettings_SaveInputName(uint8_t idx)
{
    if (idx >= CFG_SETTINGS_INPUT_COUNT)
    {
        return SVCSETTINGS_ERR_PARAM;
    }
    if (!CfgSettings_IsLoaded())
    {
        return SVCSETTINGS_ERR_NOT_LOADED;
    }
    const uint16_t addr = (uint16_t)(DRV_EEPROM_ADDR_NAMES + ((uint16_t)idx * DRV_EEPROM_NAME_LEN));
    return MapEepromStatus(DrvEeprom_Update(addr, CfgSettings_GetAll()->inputNames[idx],
                                            DRV_EEPROM_NAME_LEN));
}

SvcSettings_Status_t SvcSettings_FactoryReset(void)
{
    if (!CfgSettings_IsLoaded())
    {
        return SVCSETTINGS_ERR_NOT_LOADED;
    }
    return WriteDefaults(CfgSettings_GetAll()->pickupSel);   /* restore bevarer pickup (§10.4) */
}

/* Boot-tæller (§9.40): [D333] svc_settings.c:191-229 med Helios' bredde og adresse. */
SvcSettings_Status_t SvcSettings_SaveBootCount(uint16_t count)
{
    if (count > SVCSETTINGS_BOOTCOUNT_MAX)
    {
        return SVCSETTINGS_ERR_PARAM;   /* SVCSETTINGS_BOOTCOUNT_EMPTY ville blive læst som 0 */
    }
    /* Ingen persist-guard (se svc_settings.h). Pakkes eksplicit LSB-først som 1.0: layoutet er en
       kontrakt mod enheder i marken og må ikke afhænge af CPU'ens endianness. */
    uint8_t raw[DRV_EEPROM_BOOTCOUNT_LEN];
    raw[0] = (uint8_t)(count & 0xFFu);
    raw[1] = (uint8_t)((count >> 8) & 0xFFu);
    return MapEepromStatus(DrvEeprom_Update(DRV_EEPROM_ADDR_BOOTCOUNT, raw, sizeof raw));
}

SvcSettings_Status_t SvcSettings_LoadBootCount(uint16_t* count)
{
    if (count == NULL)
    {
        return SVCSETTINGS_ERR_PARAM;
    }
    uint8_t raw[DRV_EEPROM_BOOTCOUNT_LEN];
    const SvcSettings_Status_t st =
        MapEepromStatus(DrvEeprom_Read(DRV_EEPROM_ADDR_BOOTCOUNT, raw, sizeof raw));
    if (st != SVCSETTINGS_OK)
    {
        return st;   /* *count urørt ved fejl */
    }
    const uint16_t v = (uint16_t)((uint16_t)raw[0] | ((uint16_t)raw[1] << 8));
    /* To slettede bytes = aldrig skrevet = nul tændinger. Grænsen SVCSETTINGS_BOOTCOUNT_MAX ligger
       netop én under, så en mættet tæller ikke kan forveksles med en tom. */
    *count = (v == SVCSETTINGS_BOOTCOUNT_EMPTY) ? 0u : v;
    return SVCSETTINGS_OK;
}

SvcSettings_Status_t SvcSettings_LoadVoltageSetting(uint8_t* voltage)
{
    if (voltage == NULL)
    {
        return SVCSETTINGS_ERR_PARAM;
    }
    return MapEepromStatus(DrvEeprom_Read(DRV_EEPROM_ADDR_VOLTAGE, voltage, 1u));
}

SvcSettings_Status_t SvcSettings_SaveVoltageSetting(uint8_t voltage)
{
    /* Ingen persist-guard (se svc_settings.h): en HW-målt værdi i et selvstændigt felt. */
    return MapEepromStatus(DrvEeprom_Update(DRV_EEPROM_ADDR_VOLTAGE, &voltage, 1u));
}
