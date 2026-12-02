/*
 * app_dacview.c — Fs-visningen (se app_dacview.h).
 */
#include "app_dacview.h"
#include "svc/svc_dac.h"
#include "drv/drv_time.h"
#include <stddef.h>

#define APPDACVIEW_USB_FS_COUNT    13u   /* kode 0–12 har en tekst (1.0 usbFsTabel) */
#define APPDACVIEW_DIR_FS_COUNT    16u   /* kode 0–15 fra DIR'en */

static const char k_textBlank[]      = "";
static const char k_textNoSignal[]   = "NO SIGNAL";
static const char k_textUnplugged[]  = "USB UNPLUGGED";
static const char k_textNa[]         = "NA";

/* 1.0 usbFsTabel (ui_globals.c:78-93). */
static const char *const k_usbFs[APPDACVIEW_USB_FS_COUNT] =
{
    "FS: 32kHz", "FS: 44.1kHz", "FS: 48kHz", "FS: 88.2kHz", "FS: 96kHz", "FS: 176.4kHz",
    "FS: 192kHz", "FS: 352.8kHz", "FS: 384kHz", "DSD 64", "DSD 128", "DSD 256", "DSD 512"
};

/* 1.0 dacFsTabel (ui_globals.c:61-76), med "NA" for de koder, der ingen tekst har (§9.16). */
static const char *const k_dirFs[APPDACVIEW_DIR_FS_COUNT] =
{
    "FS: 44.1kHz", "NO SIGNAL", "FS: 48kHz", "FS: 32kHz", "FS: 22.05kHz", "FS: 11.025kHz",
    "FS: 24kHz", "FS: 16kHz", "FS: 88.2kHz", "FS: 8kHz", "FS: 96kHz", "FS: 64kHz",
    "FS: 176.4kHz", "NA", "FS: 192kHz", "NA"
};

static const char *s_text;
static bool        s_dirty;

/* USB-holdet (1.0 screen_Action.c:1023-1056). */
static bool     s_usbSeen;
static bool     s_lastDsd;
static bool     s_lastUsbOk;
static uint8_t  s_lastUsbFs;
static bool     s_holding;
static uint32_t s_holdStartMs;

static bool IsSpdif(uint8_t inp)
{
    return (inp >= SVCDAC_INPUT_SPDIF_FIRST) && (inp <= SVCDAC_INPUT_SPDIF_LAST);
}

static void Show(const char *text)
{
    if (text != s_text)
    {
        s_text  = text;
        s_dirty = true;
    }
}

void AppDacView_Init(void)
{
    s_text     = k_textBlank;
    s_dirty    = false;
    s_usbSeen  = false;
    s_holding  = false;
}

static const char *UsbText(const SvcDac_Status_t *st, bool usbOk)
{
    if (usbOk)
    {
        return (st->usbFsCode < APPDACVIEW_USB_FS_COUNT) ? k_usbFs[st->usbFsCode] : k_textNa;
    }
    return st->usbPlugged ? k_textBlank : k_textUnplugged;
}

static void TickUsb(const SvcDac_Status_t *st)
{
    const bool usbOk = st->signalLock && st->usbPlugged && !st->dacMute;
    const uint32_t now = DrvTime_NowMs();

    /* Holdet startes eller forlænges ved enhver ændring (1.0: "trigger hold on ANY instability"). */
    if (!s_usbSeen || (st->dsdOn != s_lastDsd) || (usbOk != s_lastUsbOk)
        || (st->usbFsCode != s_lastUsbFs))
    {
        if (s_usbSeen)
        {
            s_holding     = true;
            s_holdStartMs = now;
        }
        s_usbSeen   = true;
        s_lastDsd   = st->dsdOn;
        s_lastUsbOk = usbOk;
        s_lastUsbFs = st->usbFsCode;
    }
    if (s_holding)
    {
        if ((uint32_t)(now - s_holdStartMs) < APPDACVIEW_T_HOLD_MS)
        {
            return;
        }
        s_holding = false;
    }
    Show(UsbText(st, usbOk));
}

void AppDacView_Tick(uint8_t curInp)
{
    const bool usb = (curInp == SVCDAC_INPUT_USB);
    if (!usb)
    {
        s_usbSeen = false;   /* intet hold uden for USB */
        s_holding = false;
    }
    if (!usb && !IsSpdif(curInp))
    {
        Show(k_textBlank);
        return;
    }
    if (SvcDac_IsSelectPending() || SvcDac_IsSelectEscalated())
    {
        s_usbSeen = false;
        s_holding = false;
        Show(k_textNoSignal);   /* §9.19 */
        return;
    }

    const SvcDac_Status_t *st = SvcDac_GetStatus();
    if (usb)
    {
        TickUsb(st);
        return;
    }
    if (!st->signalLock)
    {
        Show(k_textNoSignal);
        return;
    }
    const uint8_t code = SvcDac_GetSpdifFsCode();
    Show((code < APPDACVIEW_DIR_FS_COUNT) ? k_dirFs[code] : k_textNa);
}

const char *AppDacView_GetFsText(void) { return s_text; }
bool AppDacView_GetDirtyFlag(void)     { return s_dirty; }
void AppDacView_ClearDirtyFlag(void)   { s_dirty = false; }
