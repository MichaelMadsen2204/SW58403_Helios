/*
 * mock_drv_usbmsd.h — host-mock af USB-host/MSD-wrapperen (drv/drv_usbmsd.h, #16).
 *
 * [D333] tests/mocks/mock_drv_usbmsd @ fe1787d (issue-numrene nedenfor er [D333]'s). WriteTextFile
 * afviser som den rigtige driver tekst over DRVUSBMSD_TEXTFILE_MAX med ERR_TOO_LARGE.
 * Samme API som drv_usbmsd plus kontrol: testen bestemmer, om bussen er enabled, og kan tælle
 * RequestBusEnable- og Tick-kald. Med mount-generationen og ReadTextFile kan svc_usb's "én
 * behandling pr. mount" påstås, og med WriteTextFile og RemoveFile kvitteringsfilen.
 */
#pragma once

#include "drv/drv_usbmsd.h"
#include <stdint.h>

void     MockDrvUsbmsd_Reset(void);                   /* alt nulstillet: bus disabled, tællere 0 */
void     MockDrvUsbmsd_SetBusEnabled(bool enabled);   /* svar fra IsBusEnabled */
void     MockDrvUsbmsd_SetBusEnableExhausted(bool exhausted);  /* svar fra IsBusEnableExhausted */
void     MockDrvUsbmsd_SetInitStatus(DrvUsbmsd_Status_t st);   /* hvad Init returnerer */
uint32_t MockDrvUsbmsd_GetRequestBusEnableCount(void);
uint32_t MockDrvUsbmsd_GetTickCount(void);

/* --- Fase 2 (#225) -------------------------------------------------------------------------- */

/* Tæl mount-generationen op, som driverens Tick gør ved et SYS_FS_EVENT_MOUNT. Kald den mellem to
 * SvcUsb_Tick for at simulere "stick sat i". */
void     MockDrvUsbmsd_SimulateMount(void);

/* Hvad ReadTextFile svarer. status == DRVUSBMSD_OK: content kopieres til dst (NULL = tom fil).
 * Alt andet: statuskoden returneres, og dst røres ikke — som den ægte driver. */
void     MockDrvUsbmsd_SetFile(const char* content, DrvUsbmsd_Status_t status);
/* Som SetFile, men med eksplicit længde, så indholdet kan rumme NUL-bytes (som den ægte driver
 * tillader: *outLen er den sande længde, #227-review). content skal leve til læsningen er sket. */
void     MockDrvUsbmsd_SetFileBytes(const char* content, size_t len, DrvUsbmsd_Status_t status);
uint32_t MockDrvUsbmsd_GetReadCount(void);         /* antal ReadTextFile-kald siden Reset */
const char* MockDrvUsbmsd_GetLastReadPath(void);   /* stien det seneste kald fik ("" før første) */

/* --- Fase 3 (#226) -------------------------------------------------------------------------- */

/* Hvad WriteTextFile svarer (default OK). Teksten opsamles uanset svaret. */
void     MockDrvUsbmsd_SetWriteStatus(DrvUsbmsd_Status_t status);
uint32_t MockDrvUsbmsd_GetWriteCount(void);           /* antal WriteTextFile-kald siden Reset */
const char* MockDrvUsbmsd_GetLastWritePath(void);     /* "" før første */
const char* MockDrvUsbmsd_GetLastWrittenText(void);   /* "" før første */

/* --- #417 ----------------------------------------------------------------------------------- */

/* Hvad RemoveFile svarer (default OK). */
void     MockDrvUsbmsd_SetRemoveStatus(DrvUsbmsd_Status_t status);
uint32_t MockDrvUsbmsd_GetRemoveCount(void);          /* antal RemoveFile-kald siden Reset */
const char* MockDrvUsbmsd_GetLastRemovePath(void);    /* "" før første */
/* ReadTextFile-tælleren som den stod ved seneste RemoveFile — så "fjernet FØR læsning" kan påstås. */
uint32_t MockDrvUsbmsd_GetReadCountAtLastRemove(void);
