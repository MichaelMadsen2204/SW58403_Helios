/*
 * app_uartcmd.c — UART-testinterfacets kommandoer (se app_uartcmd.h).
 *
 * Kommandoerne og teksterne er Helios 1.0's (`uart_control.c:313-485`) med 2.0's afvigelser
 * (§9.44–9.50), og testkommandoerne er [D333]'s (`app_uartcmd.c` @ fe1787d). Handlingerne går
 * gennem afhængighedstabellen, så modulet ikke kender svc-lagets headere. Kvitteringer sendes med
 * AppTestcmd_SendStatus og går dermed uden om fritekst-kontakten (§9.44).
 *
 * Testkommandoerne $I, $M, $N og $W kvitterer FØR handlingen: kvitteringen er bænkens "kommandoen
 * nåede frem" og t0, og hæng-kommandoerne vender ikke tilbage ([D333] §9.33–9.37). $E kvitterer
 * EFTER sletningen som [D333], og resultatlinjen bagefter skiller fejl fra succes (PRD §9.50).
 *
 * Tilstand: kun SN-cifrene, der venter på `$S` (ingen state machine).
 */
#include "app_uartcmd.h"
#include "app_testcmd.h"
#include "app_uartfmt.h"
#include "drv/drv_dbglog.h"   /* `$D`-kontakten — tværgående primitiv, jf. CONVENTIONS §1 */

#include <stddef.h>
#include <string.h>

/* Kommandotegn (FR-1200, 1.0's `uart_control.c:14-25` og [D333]). */
#define APPUARTCMD_CMD_VOLUME       '1'
#define APPUARTCMD_CMD_INPUT        '2'
#define APPUARTCMD_CMD_MUTE         '3'
#define APPUARTCMD_CMD_IR_SOURCE    '5'
#define APPUARTCMD_CMD_FACTORY      '6'
#define APPUARTCMD_CMD_FW_INFO      '8'
#define APPUARTCMD_CMD_SERIAL       '9'
#define APPUARTCMD_CMD_SN_THOUSANDS 'T'
#define APPUARTCMD_CMD_SN_HUNDREDS  'H'
#define APPUARTCMD_CMD_SN_TENS      't'
#define APPUARTCMD_CMD_SN_SINGLES   'S'
#define APPUARTCMD_CMD_AC_RESULT    'B'
#define APPUARTCMD_CMD_ERROR        'C'
#define APPUARTCMD_CMD_DBGLOG       'D'
#define APPUARTCMD_CMD_ERASE        'E'
#define APPUARTCMD_CMD_I2C2         'I'
#define APPUARTCMD_CMD_DDR          'M'
#define APPUARTCMD_CMD_NACK         'N'
#define APPUARTCMD_CMD_WDT          'W'

/* Værdier. */
#define APPUARTCMD_VAL_ON           1u   /* $3, $D */
#define APPUARTCMD_VAL_OFF          0u
#define APPUARTCMD_INFO_VAL         0u   /* $6, $8, $9, $E: handling kun ved 00 */
#define APPUARTCMD_INP_MIN          1u   /* $2: 0 behandles som over maxInp (§9.47) */
#define APPUARTCMD_IR_LINE_FRONT    0u   /* $5 på linjen: 00 = front, 01 = bag (1.0, §9.48) */
#define APPUARTCMD_IR_LINE_REAR     1u
#define APPUARTCMD_IR_MAX_VAL       APPUARTCMD_IR_LINE_REAR
#define APPUARTCMD_DIGIT_MAX_VAL    9u   /* $T $H $t $S $B: over 9 er tavs (§10.5) */
#define APPUARTCMD_DBGLOG_MAX_VAL   1u   /* $D: 00 eller 01 */
#define APPUARTCMD_ERR_PAGE_0       0u   /* $C:00; */
#define APPUARTCMD_ERR_PAGE_1       1u   /* $C:01; */
#define APPUARTCMD_ERR_PAGE_BITS    8u
#define APPUARTCMD_I2C2_CLEAR_VAL   1u
#define APPUARTCMD_I2C2_DIAG_VAL    2u
#define APPUARTCMD_WDT_LOG_VAL      0u
#define APPUARTCMD_WDT_IRQON_VAL    1u
#define APPUARTCMD_WDT_IRQOFF_VAL   2u
#define APPUARTCMD_WDT_EMPTY_VAL    3u
#define APPUARTCMD_WDT_BOOT_VAL     4u

/* SN-cifrenes pladser (1.0: snThousands, snHundreds, snTens, snSingles). */
#define APPUARTCMD_SN_THOUSANDS     0u
#define APPUARTCMD_SN_HUNDREDS      1u
#define APPUARTCMD_SN_TENS          2u
#define APPUARTCMD_SN_SINGLES       3u

/* $E's resultatlinjer ([D333] `app_uartcmd.c`, PRD §4.12 og §9.50). */
#define APPUARTCMD_TEXT_ERASE_OK    "EEPROM erased to 0xFF - power-cycle now\r\n"
#define APPUARTCMD_TEXT_ERASE_FAIL  "EEPROM erase FAILED\r\n"

/* $9 og $S, når EEPROM'en ikke kan læses eller skrives. 1.0 havde ingen fejlvej her; teksten er
 * ny i 2.0 og følger 1.0's "uart ..."-form (PRD §4.12 og §9.64). */
#define APPUARTCMD_TEXT_SN_ERROR    "uart eeprom error\r\n"

/* $C: fejlkoden på hver bit, side 0 og 1 (PRD §6). APPUARTCMD_ERR_COUNT markerer en tom bit. */
#define APPUARTCMD_ERR_PAGE_COUNT   2u
static const AppUartcmd_Error_t k_ErrorPage[APPUARTCMD_ERR_PAGE_COUNT][APPUARTCMD_ERR_PAGE_BITS] =
{
    {
        APPUARTCMD_ERR_E11, APPUARTCMD_ERR_E12, APPUARTCMD_ERR_E13, APPUARTCMD_ERR_E21,
        APPUARTCMD_ERR_E22, APPUARTCMD_ERR_E23, APPUARTCMD_ERR_E24, APPUARTCMD_ERR_E31,
    },
    {
        APPUARTCMD_ERR_E41, APPUARTCMD_ERR_E42, APPUARTCMD_ERR_COUNT, APPUARTCMD_ERR_COUNT,
        APPUARTCMD_ERR_COUNT, APPUARTCMD_ERR_COUNT, APPUARTCMD_ERR_COUNT, APPUARTCMD_ERR_COUNT,
    },
};

static const AppUartcmd_Deps_t* s_deps;
static uint8_t s_snPending[APPUARTFMT_SN_DIGITS];   /* cifre fra $T/$H/$t/$S, der venter på $S */
static bool    s_snIsPending[APPUARTFMT_SN_DIGITS];

/* ===== Kvitteringer ========================================================= */

static void Send(const char* s)
{
    AppTestcmd_SendStatus(s);
}

static void Ack(char cmd, uint8_t value)
{
    char line[APPUARTFMT_LINE_CAP];
    if (AppUartfmt_FormatAck(line, sizeof(line), cmd, value) != 0u)
    {
        Send(line);
    }
}

static void AckBool(char cmd, bool on)
{
    Ack(cmd, on ? APPUARTCMD_VAL_ON : APPUARTCMD_VAL_OFF);
}

/* ===== Kommandoer =========================================================== */

static void CmdVolume(uint8_t value)
{
    if (value <= s_deps->GetMaxVolume())
    {
        s_deps->SetVolume(value);
    }
    Ack(APPUARTCMD_CMD_VOLUME, s_deps->GetVolume());   /* fangsten: det faktiske niveau */
}

static void CmdInput(uint8_t value)
{
    if ((value >= APPUARTCMD_INP_MIN) && (value <= s_deps->GetMaxInput())
        && (value != s_deps->GetInput()))   /* §9.47: uændret input giver intet skift */
    {
        s_deps->SelectInput(value);
    }
    Ack(APPUARTCMD_CMD_INPUT, s_deps->GetInput());
}

static void CmdMute(uint8_t value)
{
    bool on = (value == APPUARTCMD_VAL_ON);   /* 1.0: `01` er til, alt andet fra */
    s_deps->SetMute(on);
    AckBool(APPUARTCMD_CMD_MUTE, on);
}

static void CmdIrSource(uint8_t value)
{
    /* Linjens kodning er 1.0's og modellens er EEPROM'ens; kun her oversættes (beslutning
     * 2026-12-01 på #11). */
    if (value <= APPUARTCMD_IR_MAX_VAL)
    {
        s_deps->SetIrSource((value == APPUARTCMD_IR_LINE_REAR) ? CFG_SETTINGS_IR_REAR
                                                                : CFG_SETTINGS_IR_FRONT);
    }
    /* §9.48: kvitteringen viser den faktiske kilde. */
    bool rear = (s_deps->GetIrSource() == CFG_SETTINGS_IR_REAR);
    Ack(APPUARTCMD_CMD_IR_SOURCE, rear ? APPUARTCMD_IR_LINE_REAR : APPUARTCMD_IR_LINE_FRONT);
}

static void CmdFactoryReset(uint8_t value)
{
    Ack(APPUARTCMD_CMD_FACTORY, value);   /* før handlingen, som 1.0 */
    if (value == APPUARTCMD_INFO_VAL)
    {
        s_deps->FactoryReset();
    }
}

static void CmdFwInfo(uint8_t value)
{
    Ack(APPUARTCMD_CMD_FW_INFO, value);
    if (value == APPUARTCMD_INFO_VAL)
    {
        char line[APPUARTFMT_LINE_CAP * 2u];
        if (AppUartfmt_FormatFwLine(line, sizeof(line), s_deps->GetFwVersion(),
                                    s_deps->IsVoltageHigh()) != 0u)
        {
            Send(line);
        }
    }
}

static void SendSerialLine(const uint8_t digits[APPUARTFMT_SN_DIGITS])
{
    char line[APPUARTFMT_LINE_CAP];
    if (AppUartfmt_FormatSerialLine(line, sizeof(line), digits) != 0u)
    {
        Send(line);
    }
    else
    {
        Send(APPUARTCMD_TEXT_SN_ERROR);   /* et lagret ciffer over 9 er ikke et SN */
    }
}

static void ClearPendingSerial(void)
{
    memset(s_snPending, 0, sizeof(s_snPending));
    memset(s_snIsPending, 0, sizeof(s_snIsPending));
}

static void CmdSerial(uint8_t value)
{
    Ack(APPUARTCMD_CMD_SERIAL, value);
    if (value != APPUARTCMD_INFO_VAL)
    {
        return;
    }
    /* 1.0's getSNFromEEProm overskrev også de cifre, der ventede på $S. */
    ClearPendingSerial();

    uint8_t digits[APPUARTFMT_SN_DIGITS] = { 0u };
    if (!s_deps->LoadSerialDigits(digits))
    {
        Send(APPUARTCMD_TEXT_SN_ERROR);
        return;
    }
    SendSerialLine(digits);
}

static void CmdSerialDigit(char cmd, size_t pos, uint8_t value)
{
    if (value > APPUARTCMD_DIGIT_MAX_VAL)
    {
        return;   /* over 9: hverken kvittering eller fejl (§10.5) */
    }
    s_snPending[pos]   = value;
    s_snIsPending[pos] = true;
    Ack(cmd, value);

    if (pos != APPUARTCMD_SN_SINGLES)
    {
        return;
    }

    /* $S: dan SN'et af de ventende cifre og de lagrede for resten, skriv det og gem (1.0). */
    uint8_t digits[APPUARTFMT_SN_DIGITS] = { 0u };
    bool    allPending = true;
    for (size_t i = 0u; i < APPUARTFMT_SN_DIGITS; ++i)
    {
        allPending = allPending && s_snIsPending[i];
    }
    if (!allPending && !s_deps->LoadSerialDigits(digits))
    {
        Send(APPUARTCMD_TEXT_SN_ERROR);   /* intet gemt; de ventende cifre bevares til et nyt $S */
        return;
    }
    for (size_t i = 0u; i < APPUARTFMT_SN_DIGITS; ++i)
    {
        if (s_snIsPending[i])
        {
            digits[i] = s_snPending[i];
        }
    }

    SendSerialLine(digits);
    if (!s_deps->SaveSerialDigits(digits))
    {
        Send(APPUARTCMD_TEXT_SN_ERROR);   /* de ventende cifre bevares til et nyt $S */
        return;
    }
    ClearPendingSerial();
}

static void CmdAcResult(uint8_t value)
{
    if (value <= APPUARTCMD_DIGIT_MAX_VAL)
    {
        AckBool(APPUARTCMD_CMD_AC_RESULT, s_deps->GetAcResult());
    }
}

static void CmdErrorStatus(uint8_t value)
{
    if ((value != APPUARTCMD_ERR_PAGE_0) && (value != APPUARTCMD_ERR_PAGE_1))
    {
        Ack(APPUARTCMD_CMD_ERROR, value);   /* $C:02; .. $C:99; kvitteres kun (§6) */
        return;
    }

    uint8_t mask = 0u;
    for (uint32_t bit = 0u; bit < APPUARTCMD_ERR_PAGE_BITS; ++bit)
    {
        AppUartcmd_Error_t code = k_ErrorPage[value][bit];
        if ((code != APPUARTCMD_ERR_COUNT) && s_deps->IsErrorLatched(code))
        {
            mask = (uint8_t)(mask | (1u << bit));
        }
    }

    char line[APPUARTFMT_LINE_CAP];
    if (AppUartfmt_FormatAckHex(line, sizeof(line), APPUARTCMD_CMD_ERROR, mask) != 0u)
    {
        Send(line);
    }
}

static void CmdDbglog(uint8_t value)
{
    /* PRD §4.12 definerer kun $D:00; og $D:01;. Andre værdier er tavse som i [D333]. */
    if (value <= APPUARTCMD_DBGLOG_MAX_VAL)
    {
        DrvDbglog_SetEnabled(value == APPUARTCMD_VAL_ON);
        AckBool(APPUARTCMD_CMD_DBGLOG, DrvDbglog_IsEnabled());   /* den faktiske tilstand */
    }
}

static void CmdErase(uint8_t value)
{
    /* PRD §4.12 definerer kun $E:00;. Andre værdier er tavse som i [D333]. Kvitteringen sendes
     * efter sletningen, og resultatlinjen bærer udfaldet (§9.50). */
    if (value == APPUARTCMD_INFO_VAL)
    {
        bool ok = s_deps->EraseEeprom();
        Ack(APPUARTCMD_CMD_ERASE, value);
        Send(ok ? APPUARTCMD_TEXT_ERASE_OK : APPUARTCMD_TEXT_ERASE_FAIL);
    }
}

static void CmdI2c2(uint8_t value)
{
    if (value == APPUARTCMD_I2C2_CLEAR_VAL)
    {
        Ack(APPUARTCMD_CMD_I2C2, value);
        s_deps->I2c2BusClear();
    }
    else if (value == APPUARTCMD_I2C2_DIAG_VAL)
    {
        Ack(APPUARTCMD_CMD_I2C2, value);
        s_deps->I2c2Diag();
    }
    else
    {
        /* andre værdier er tavse, som i [D333] */
    }
}

static void CmdDdr(uint8_t value)
{
    if ((value >= s_deps->ddrWindowMin) && (value <= s_deps->ddrWindowMax))
    {
        Ack(APPUARTCMD_CMD_DDR, value);
        s_deps->DdrMemtest(value);
    }
}

static void CmdNack(uint8_t value)
{
    if (value <= s_deps->nackMaxValue)
    {
        Ack(APPUARTCMD_CMD_NACK, value);
        s_deps->SimulateNack(value);
    }
}

static void CmdWdt(uint8_t value)
{
    switch (value)
    {
        case APPUARTCMD_WDT_LOG_VAL:
            Ack(APPUARTCMD_CMD_WDT, value);
            s_deps->WdtLogDiag();
            break;
        case APPUARTCMD_WDT_IRQON_VAL:
        case APPUARTCMD_WDT_IRQOFF_VAL:
            Ack(APPUARTCMD_CMD_WDT, value);
            s_deps->WdtHang(value == APPUARTCMD_WDT_IRQOFF_VAL);
            break;
        case APPUARTCMD_WDT_EMPTY_VAL:
            Ack(APPUARTCMD_CMD_WDT, value);
            s_deps->WdtHangEmptyLoop();
            break;
        case APPUARTCMD_WDT_BOOT_VAL:
            Ack(APPUARTCMD_CMD_WDT, value);
            s_deps->WdtArmBootHang();
            s_deps->WdtHangEmptyLoop();
            break;
        default:
            break;   /* andre værdier er tavse, som i [D333] */
    }
}

static void CmdUnknown(char cmd)
{
    char line[APPUARTFMT_LINE_CAP];
    if (AppUartfmt_FormatUnknownCmd(line, sizeof(line), cmd) != 0u)
    {
        Send(line);
    }
}

static void OnUartCommand(char cmd, uint8_t value)
{
    switch (cmd)
    {
        case APPUARTCMD_CMD_VOLUME:       CmdVolume(value);                                       break;
        case APPUARTCMD_CMD_INPUT:        CmdInput(value);                                        break;
        case APPUARTCMD_CMD_MUTE:         CmdMute(value);                                         break;
        case APPUARTCMD_CMD_IR_SOURCE:    CmdIrSource(value);                                     break;
        case APPUARTCMD_CMD_FACTORY:      CmdFactoryReset(value);                                 break;
        case APPUARTCMD_CMD_FW_INFO:      CmdFwInfo(value);                                       break;
        case APPUARTCMD_CMD_SERIAL:       CmdSerial(value);                                       break;
        case APPUARTCMD_CMD_SN_THOUSANDS: CmdSerialDigit(cmd, APPUARTCMD_SN_THOUSANDS, value);    break;
        case APPUARTCMD_CMD_SN_HUNDREDS:  CmdSerialDigit(cmd, APPUARTCMD_SN_HUNDREDS, value);     break;
        case APPUARTCMD_CMD_SN_TENS:      CmdSerialDigit(cmd, APPUARTCMD_SN_TENS, value);         break;
        case APPUARTCMD_CMD_SN_SINGLES:   CmdSerialDigit(cmd, APPUARTCMD_SN_SINGLES, value);      break;
        case APPUARTCMD_CMD_AC_RESULT:    CmdAcResult(value);                                     break;
        case APPUARTCMD_CMD_ERROR:        CmdErrorStatus(value);                                  break;
        case APPUARTCMD_CMD_DBGLOG:       CmdDbglog(value);                                       break;
        case APPUARTCMD_CMD_ERASE:        CmdErase(value);                                        break;
        case APPUARTCMD_CMD_I2C2:         CmdI2c2(value);                                         break;
        case APPUARTCMD_CMD_DDR:          CmdDdr(value);                                          break;
        case APPUARTCMD_CMD_NACK:         CmdNack(value);                                         break;
        case APPUARTCMD_CMD_WDT:          CmdWdt(value);                                          break;
        default:                          CmdUnknown(cmd);                                        break;
    }
}

/* ===== Init ================================================================= */

static bool DepsComplete(const AppUartcmd_Deps_t* d)
{
    return (d->GetVolume != NULL) && (d->GetMaxVolume != NULL) && (d->SetVolume != NULL)
        && (d->GetInput != NULL) && (d->GetMaxInput != NULL) && (d->SelectInput != NULL)
        && (d->SetMute != NULL)
        && (d->GetIrSource != NULL) && (d->SetIrSource != NULL)
        && (d->FactoryReset != NULL)
        && (d->GetFwVersion != NULL) && (d->IsVoltageHigh != NULL)
        && (d->LoadSerialDigits != NULL) && (d->SaveSerialDigits != NULL)
        && (d->GetAcResult != NULL)
        && (d->IsErrorLatched != NULL)
        && (d->EraseEeprom != NULL)
        && (d->I2c2BusClear != NULL) && (d->I2c2Diag != NULL)
        && (d->DdrMemtest != NULL) && (d->ddrWindowMin <= d->ddrWindowMax)
        && (d->SimulateNack != NULL)
        && (d->WdtLogDiag != NULL) && (d->WdtHang != NULL)
        && (d->WdtHangEmptyLoop != NULL) && (d->WdtArmBootHang != NULL);
}

AppUartcmd_Status_t AppUartcmd_Init(const AppUartcmd_Deps_t* deps)
{
    if ((deps == NULL) || !DepsComplete(deps))
    {
        return APPUARTCMD_ERR_PARAM;
    }
    s_deps = deps;
    ClearPendingSerial();

    /* ingen-fejlsti: RegisterHandler afviser kun NULL, og OnUartCommand er aldrig NULL. */
    (void)AppTestcmd_RegisterHandler(OnUartCommand);
    return APPUARTCMD_OK;
}
