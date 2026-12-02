/*
 * mock_drv_usbmsd.c — host-implementation af drv_usbmsd-API'et (se mock_drv_usbmsd.h).
 * [D333] tests/mocks/mock_drv_usbmsd.c @ fe1787d. Eneste ændring: WriteTextFile afviser tekst over
 * DRVUSBMSD_TEXTFILE_MAX med ERR_TOO_LARGE som den rigtige driver (review af PR #41).
 */
#include "mock_drv_usbmsd.h"

#include <stdio.h>
#include <string.h>

static bool               s_busEnabled;
static bool               s_busEnableExhausted;
static DrvUsbmsd_Status_t s_initStatus;
static uint32_t           s_requestCount;
static uint32_t           s_tickCount;
static uint32_t           s_mountGeneration;
static const char*        s_fileContent;
static size_t             s_fileLen;
static DrvUsbmsd_Status_t s_fileStatus;
static uint32_t           s_readCount;
static char               s_lastReadPath[64];
static DrvUsbmsd_Status_t s_writeStatus;
static uint32_t           s_writeCount;
static char               s_lastWritePath[64];
static char               s_lastWritten[DRVUSBMSD_TEXTFILE_MAX + 1u];
static DrvUsbmsd_Status_t s_removeStatus;
static uint32_t           s_removeCount;
static char               s_lastRemovePath[64];
static uint32_t           s_readCountAtRemove;

void MockDrvUsbmsd_Reset(void)
{
    s_busEnabled = false;
    s_busEnableExhausted = false;
    s_initStatus = DRVUSBMSD_OK;
    s_requestCount = 0u;
    s_tickCount = 0u;
    s_mountGeneration = 0u;
    s_fileContent = NULL;
    s_fileLen = 0u;
    s_fileStatus = DRVUSBMSD_ERR_NO_FILE;
    s_readCount = 0u;
    s_lastReadPath[0] = '\0';
    s_writeStatus = DRVUSBMSD_OK;
    s_writeCount = 0u;
    s_lastWritePath[0] = '\0';
    s_lastWritten[0] = '\0';
    s_removeStatus = DRVUSBMSD_OK;
    s_removeCount = 0u;
    s_lastRemovePath[0] = '\0';
    s_readCountAtRemove = 0u;
}

void MockDrvUsbmsd_SetRemoveStatus(DrvUsbmsd_Status_t status) { s_removeStatus = status; }
uint32_t MockDrvUsbmsd_GetRemoveCount(void)                   { return s_removeCount; }
const char* MockDrvUsbmsd_GetLastRemovePath(void)             { return s_lastRemovePath; }
uint32_t MockDrvUsbmsd_GetReadCountAtLastRemove(void)         { return s_readCountAtRemove; }

DrvUsbmsd_Status_t DrvUsbmsd_RemoveFile(const char* path)
{
    ++s_removeCount;
    s_readCountAtRemove = s_readCount;
    (void)snprintf(s_lastRemovePath, sizeof s_lastRemovePath, "%s", (path != NULL) ? path : "");
    return s_removeStatus;
}

void MockDrvUsbmsd_SetWriteStatus(DrvUsbmsd_Status_t status) { s_writeStatus = status; }
uint32_t MockDrvUsbmsd_GetWriteCount(void)                  { return s_writeCount; }
const char* MockDrvUsbmsd_GetLastWritePath(void)            { return s_lastWritePath; }
const char* MockDrvUsbmsd_GetLastWrittenText(void)          { return s_lastWritten; }

DrvUsbmsd_Status_t DrvUsbmsd_WriteTextFile(const char* path, const char* text)
{
    ++s_writeCount;
    (void)snprintf(s_lastWritePath, sizeof s_lastWritePath, "%s", (path != NULL) ? path : "");
    if ((text != NULL) && (strlen(text) > DRVUSBMSD_TEXTFILE_MAX))
    {
        /* Som den rigtige driver: afvist, før sticken røres. Ingen tavs trunkering (review af #41). */
        return DRVUSBMSD_ERR_TOO_LARGE;
    }
    (void)snprintf(s_lastWritten, sizeof s_lastWritten, "%s", (text != NULL) ? text : "");
    return s_writeStatus;
}

void MockDrvUsbmsd_SetBusEnabled(bool enabled)              { s_busEnabled = enabled; }
void MockDrvUsbmsd_SetBusEnableExhausted(bool exhausted)    { s_busEnableExhausted = exhausted; }
void MockDrvUsbmsd_SetInitStatus(DrvUsbmsd_Status_t st)     { s_initStatus = st; }
uint32_t MockDrvUsbmsd_GetRequestBusEnableCount(void)       { return s_requestCount; }
uint32_t MockDrvUsbmsd_GetTickCount(void)                   { return s_tickCount; }
void     MockDrvUsbmsd_SimulateMount(void)                  { ++s_mountGeneration; }
uint32_t MockDrvUsbmsd_GetReadCount(void)                   { return s_readCount; }
const char* MockDrvUsbmsd_GetLastReadPath(void)             { return s_lastReadPath; }

void MockDrvUsbmsd_SetFile(const char* content, DrvUsbmsd_Status_t status)
{
    MockDrvUsbmsd_SetFileBytes(content, (content != NULL) ? strlen(content) : 0u, status);
}

void MockDrvUsbmsd_SetFileBytes(const char* content, size_t len, DrvUsbmsd_Status_t status)
{
    s_fileContent = content;
    s_fileLen = (content != NULL) ? len : 0u;
    s_fileStatus = status;
}

DrvUsbmsd_Status_t DrvUsbmsd_Init(void)         { return s_initStatus; }
void     DrvUsbmsd_RequestBusEnable(void)       { ++s_requestCount; }
void     DrvUsbmsd_Tick(void)                   { ++s_tickCount; }
bool     DrvUsbmsd_IsBusEnabled(void)           { return s_busEnabled; }
bool     DrvUsbmsd_IsBusEnableExhausted(void)   { return s_busEnableExhausted; }
uint32_t DrvUsbmsd_MountGeneration(void)        { return s_mountGeneration; }

DrvUsbmsd_Status_t DrvUsbmsd_ReadTextFile(const char* path, char* dst, size_t dstLen, size_t* outLen)
{
    ++s_readCount;
    (void)snprintf(s_lastReadPath, sizeof s_lastReadPath, "%s", (path != NULL) ? path : "");

    if (s_fileStatus != DRVUSBMSD_OK)
    {
        return s_fileStatus;   /* dst urørt — samme kontrakt som den ægte driver */
    }

    const char* const text = (s_fileContent != NULL) ? s_fileContent : "";
    const size_t len = s_fileLen;
    if (len >= dstLen)
    {
        return DRVUSBMSD_ERR_TOO_LARGE;
    }
    memcpy(dst, text, len);
    dst[len] = '\0';
    *outLen = len;
    return DRVUSBMSD_OK;
}
