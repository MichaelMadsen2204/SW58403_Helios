/*
 * drv_usbmsd.h — USB-host + MSD + SYS_FS-wrapper, Hardware Layer. Interface (PRD §4.14, #16).
 *
 * Seam: Produktionskoden kender kun denne header. På target leveres funktionerne af drv_usbmsd.c,
 * som ejer Harmony-USB-host og -filsystem-API'et, så ingen anden fil kalder USB_HOST_* / SYS_FS_*
 * direkte. Den kommer med target-arbejdet (#23) og er [D333]'s drv_usbmsd.c @ fe1787d (bænkbevist
 * 2026-10-23 og 2026-11-03). På host linkes tests/mocks/mock_drv_usbmsd.c i stedet. Headeren må
 * derfor ikke inkludere Harmony.
 *
 * API'et og statuskoderne er [D333]'s uændret (drv_usbmsd.h @ fe1787d). [D333]'s UNIT_TEST-seam til
 * selve driverens logik hører til .c-filen og kommer med den (#23).
 *
 * Kontekst ([D333], gælder også Helios): SYS_FS-handleren kaldes fra SYS_FS_Tasks (main-loop).
 * USB-host-handleren kan køre i USB-ISR-kontekst, så handlerne sætter kun volatile flag, og al
 * logning og tilstandsændring sker i DrvUsbmsd_Tick fra main-loopet (CONVENTIONS §4).
 *
 * VBUS (Helios): altid tændt efter PTC'en og kan ikke slukkes af firmwaren (PRD §4.14, FR-1300).
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum
{
    DRVUSBMSD_OK = 0,
    DRVUSBMSD_ERR_HOST,          /* USB_HOST_* afviste kaldet (resultat != SUCCESS) */
    DRVUSBMSD_ERR_NOT_MOUNTED,   /* filoperation uden mount */
    DRVUSBMSD_ERR_NO_FILE,       /* filen findes ikke */
    DRVUSBMSD_ERR_IO,            /* SYS_FS-fejl under læs/skriv (åbn lykkedes, resten ikke) */
    DRVUSBMSD_ERR_TOO_LARGE,     /* fil/tekst er større end DRVUSBMSD_TEXTFILE_MAX, eller end dst */
    DRVUSBMSD_ERR_PARAM,         /* ugyldigt argument (programmeringsfejl på kaldstedet) */
} DrvUsbmsd_Status_t;

/* Bundet gen-forsøg af bus-enable fra Tick: én USB_HOST_BusEnable pr. tick, maks. dette antal. */
#define DRVUSBMSD_ENABLE_RETRY_MAX  10u

/* SYS_FS-mountpunktet. Samme navn som 1.0 (app_usb_cmd.c:40-41, "/mnt/myDrive1/584_CMD.TXT") og
 * [D333]. Ét sted, så kaldere kan sætte en sti sammen på compile-time. Bindingen til MCC's
 * SYS_FS_MEDIA_IDX0_MOUNT_NAME_VOLUME_IDX0 tjekkes med target-arbejdet (#23). */
#define DRVUSBMSD_MOUNT_PATH        "/mnt/myDrive1"

/* Maks. filstørrelse, DrvUsbmsd_ReadTextFile tager imod (FR-1300: højst 1 KB). En større fil afvises
 * med ERR_TOO_LARGE frem for at blive læst delvist: en halv kommandofil er farligere end ingen. */
#define DRVUSBMSD_TEXTFILE_MAX      1024u

/* Init: registrér SYS_FS- og USB-host-handlers, nulstil tilstand og mount-generationen. Returnerer
 * ERR_HOST, hvis USB-host-laget afviser handler-registreringen. */
DrvUsbmsd_Status_t DrvUsbmsd_Init(void);

/* Bed Tick om at enable bussen (idempotent). Budgettet (DRVUSBMSD_ENABLE_RETRY_MAX) gælder pr. boot
 * og genfyldes kun af DrvUsbmsd_Init (CONVENTIONS §6 krav 3). */
void DrvUsbmsd_RequestBusEnable(void);

/* Main-loop only: udfør ventende bus-enable, omsæt handlernes flag til [USB]-loglinjer og før
 * mount-tilstanden og mount-generationen frem. Tilstanden ændres kun her, så en kalder, der tick'er
 * først og læser bagefter, altid ser et mount fra dette tick. */
void DrvUsbmsd_Tick(void);

/* Antal mounts siden Init (kun SYS_FS_EVENT_MOUNT med filsystem). 0 = endnu ingen mount. Kalderen
 * gemmer den værdi, den sidst behandlede; er den steget, sidder der en ny stick. */
uint32_t DrvUsbmsd_MountGeneration(void);

/* Læs en hel tekstfil ind i dst og nul-terminér den. Blokerende: main-loop only og kun små filer.
 * dstLen er dst's fulde størrelse inklusive nul-terminatoren; *outLen får antal bytes læst uden den.
 * Filen kan selv rumme NUL-bytes; *outLen er den sande længde. Filen lukkes på enhver udgang.
 *
 *   OK               hele filen ligger i dst (en tom fil giver OK og *outLen == 0)
 *   ERR_NOT_MOUNTED  ingen stick mountet; der blev ikke åbnet noget
 *   ERR_NO_FILE      mountet, men filen findes ikke
 *   ERR_IO           åbnet, men størrelse eller læsning fejlede (eller gav færre bytes end lovet).
 *                    En læsefejl er aldrig data (PRD §9.57)
 *   ERR_TOO_LARGE    filen er over DRVUSBMSD_TEXTFILE_MAX, eller kan ikke være i dst
 *   ERR_PARAM        NULL-pointer eller dstLen == 0
 *
 * Ved alt andet end OK er dst urørt. */
DrvUsbmsd_Status_t DrvUsbmsd_ReadTextFile(const char* path, char* dst, size_t dstLen, size_t* outLen);

/* Skriv text (nul-termineret) som hele indholdet af filen path: fjern, opret, skriv og luk (PRD
 * §9.57). Blokerende, main-loop only. Ingen NUL skrives.
 *
 *   OK               filen er skrevet og lukket (FAT flushet)
 *   ERR_NOT_MOUNTED  ingen stick mountet; intet er rørt
 *   ERR_TOO_LARGE    strlen(text) > DRVUSBMSD_TEXTFILE_MAX; afvist, før sticken røres
 *   ERR_IO           oprettelse, skrivning (også kort skrivning) eller luk fejlede. En luk-fejl er
 *                    en fejl (FR-1302)
 *   ERR_PARAM        NULL-pointer */
DrvUsbmsd_Status_t DrvUsbmsd_WriteTextFile(const char* path, const char* text);

/* Fjern filen path. Blokerende, main-loop only.
 *
 *   OK               filen er fjernet
 *   ERR_NOT_MOUNTED  ingen stick mountet; intet er rørt
 *   ERR_NO_FILE      der var ingen fil at fjerne
 *   ERR_IO           enhver anden fejl (skrivebeskyttet medie, FAT-fejl …); filen kan ligge der endnu
 *   ERR_PARAM        NULL-pointer */
DrvUsbmsd_Status_t DrvUsbmsd_RemoveFile(const char* path);

/* USB_HOST_BusIsEnabled == USB_HOST_RESULT_TRUE. */
bool DrvUsbmsd_IsBusEnabled(void);

/* true, når bus-enable-budgettet er opbrugt uden succes (diagnostik). */
bool DrvUsbmsd_IsBusEnableExhausted(void);
