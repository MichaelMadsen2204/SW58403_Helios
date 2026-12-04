/*
 * drv_eeprom.h — 24LC04B EEPROM-driver (I²C2, 0x50/0x51), Hardware Layer. Interface og layout.
 *
 * Seam (PRD §9.43, [D333] drv_eeprom @ fe1787d): Produktionskoden kender kun denne header. På
 * target leveres funktionerne af drv_eeprom.c (side- og bloksplit, ACK-poll, retries og
 * statuskoder efter FR-1001, NFR-011/012). På host linkes tests/mocks/mock_drv_eeprom.c i stedet.
 * Headeren må derfor ikke inkludere Harmony.
 *
 * Chip (PRD §4.11, bekræftet af Michael 2026-11-27): 24LC04B, 512 B, 16 B sider, 1-byte
 * word-adresse og to 256 B blokke valgt via device-adressen (0x50 = 0x000–0x0FF, 0x51 =
 * 0x100–0x1FF). Helios bruger kun blok 0. 0x51:0x00 var fejlstatus i 1.0 og er reserveret.
 *
 * Layoutet er Helios 1.0's (App/src/eeProm_Functions.c, FR-1000), så 2.0 læser en EEPROM skrevet
 * af 1.0 korrekt. Auto Standby er den eneste nye byte. Bindingerne står som _Static_assert nederst.
 */
#pragma once

#include <stdint.h>
#include <stddef.h>

/* --- Hardware-parametre (24LC04B) --- */
#define DRV_EEPROM_BASE_ADDR7      0x50u   /* blok = base + ((addr >> 8) & 1) */
#define DRV_EEPROM_PAGE_SIZE       16u
#define DRV_EEPROM_BLOCK_SIZE      0x100u

/* Forsøg pr. chunk i DrvEeprom_Read. En enkelt fejlet læsning må ikke få følger, når et nyt
   forsøg løser den: indstillingerne læses én gang ved boot. NACK prøves også igen, for EEPROM'en
   NACK'er under sin interne skrivecyklus. */
#define DRV_EEPROM_READ_ATTEMPTS   3u
#define DRV_EEPROM_SIZE            0x200u  /* 512 B */

/* En slettet eller uprogrammeret celle læser 0xFF (hardware-sandhed). */
#define DRV_EEPROM_ERASED_BYTE     0xFFu

/* --- Logisk layout (PRD §4.11 FR-1000, alle i blok 0 = device 0x50) ---
 *
 *  Adresse      Indhold                                        Bredde
 *  0x00–0x0F    Page0 (basisblok, offsets i svc_settings.c)    16 B
 *    0x0E       Auto Standby (ny i 2.0, i Page0's reserverede bytes). Ikke 0x0D: 1.0's
 *               kommentar eeProm_Functions.c:503 siger, at spændingen har ligget dér (#10)
 *  0x10–0x15    level match for input 1–6                       6 B (side 0x10–0x1F)
 *  0x20–0x77    11 inputnavne à 8 B, 0x20 + 8 × (n − 1)         88 B
 *  0x78–0x7F    ledig, aldrig skrevet af 1.0
 *  0x80–0x83    serienummer, ét ciffer pr. byte                 4 B
 *  0x84–0x85    boot-tæller, 16 bit LE (§9.40)                  2 B
 *  0x86         spændingssetting (FR-111)                       1 B
 *  0x87–0xFF    ledig, aldrig skrevet af 1.0
 */
#define DRV_EEPROM_ADDR_PAGE0          0x000u
#define DRV_EEPROM_PAGE0_LEN           16u
#define DRV_EEPROM_ADDR_AUTOSTBY       0x00Eu  /* FR-815: 0 = fra, 1–10 = timer, 0xFF/over 10 = fra */
#define DRV_EEPROM_ADDR_LVLMATCH       0x010u
#define DRV_EEPROM_LVLMATCH_LEN        6u      /* input 1–6 */
#define DRV_EEPROM_LVLMATCH_PAGE_LEN   16u     /* 0x16–0x1F reserveret, 1.0's defaults skriver 0 */
#define DRV_EEPROM_ADDR_NAMES          0x020u
#define DRV_EEPROM_NAME_LEN            8u
#define DRV_EEPROM_NAMES_COUNT         11u
#define DRV_EEPROM_ADDR_FREE_LOW       0x078u  /* første ledige byte efter navnene */
#define DRV_EEPROM_ADDR_SN             0x080u
#define DRV_EEPROM_SN_LEN              4u
#define DRV_EEPROM_ADDR_BOOTCOUNT      0x084u
#define DRV_EEPROM_BOOTCOUNT_LEN       2u
#define DRV_EEPROM_ADDR_VOLTAGE        0x086u

typedef enum
{
    DRVEEPROM_OK = 0,
    DRVEEPROM_ERR_PARAM,
    DRVEEPROM_ERR_NACK,
    DRVEEPROM_ERR_TIMEOUT,
    DRVEEPROM_ERR_NOT_READY,   /* skrivning før DrvEeprom_Init() */
} DrvEeprom_Status_t;

/* Init: aktivér driveren (persist-guard mod skrivning før init). */
DrvEeprom_Status_t DrvEeprom_Init(void);

/* Læs et vilkårligt span (opdeles over blokgrænsen 0x100). */
DrvEeprom_Status_t DrvEeprom_Read(uint16_t addr, void* dst, size_t len);

/* Skriv et vilkårligt span (opdeles på side- og blokgrænser, ACK-poll pr. side). En fejl betyder
 * ikke "intet skrevet": ACK-pollen kan svigte efter en gennemført datafase ([D333] #411). */
DrvEeprom_Status_t DrvEeprom_Write(uint16_t addr, const void* src, size_t len);

/* Update: læs, sammenlign og skriv kun de sider, der er ændret (FR-1001). Samme fejlregel som
 * DrvEeprom_Write. */
DrvEeprom_Status_t DrvEeprom_Update(uint16_t addr, const void* src, size_t len);

/* --- Bindinger af layoutet (FR-1000). Et brud her betyder, at 2.0 ikke længere læser 1.0's
 *     EEPROM korrekt, eller at to felter overlapper. --- */
_Static_assert(DRV_EEPROM_ADDR_PAGE0 % DRV_EEPROM_PAGE_SIZE == 0u,
               "Page0 skal starte på en sidegrænse");
_Static_assert(DRV_EEPROM_PAGE0_LEN == DRV_EEPROM_PAGE_SIZE, "Page0 er præcis én side");
_Static_assert((DRV_EEPROM_ADDR_AUTOSTBY >= DRV_EEPROM_ADDR_PAGE0)
               && (DRV_EEPROM_ADDR_AUTOSTBY < DRV_EEPROM_ADDR_PAGE0 + DRV_EEPROM_PAGE0_LEN),
               "Auto Standby ligger i Page0 (FR-1000) og gemmes med den");
_Static_assert(DRV_EEPROM_ADDR_LVLMATCH == DRV_EEPROM_ADDR_PAGE0 + DRV_EEPROM_PAGE0_LEN,
               "level match ligger på siden efter Page0 (1.0)");
_Static_assert(DRV_EEPROM_ADDR_LVLMATCH % DRV_EEPROM_PAGE_SIZE == 0u,
               "level match skal starte på en sidegrænse");
_Static_assert(DRV_EEPROM_LVLMATCH_LEN <= DRV_EEPROM_LVLMATCH_PAGE_LEN,
               "level match skal ligge inden for sin side");
_Static_assert(DRV_EEPROM_ADDR_NAMES == DRV_EEPROM_ADDR_LVLMATCH + DRV_EEPROM_LVLMATCH_PAGE_LEN,
               "navnene starter på 0x20 (1.0)");
_Static_assert(DRV_EEPROM_ADDR_NAMES + (DRV_EEPROM_NAMES_COUNT * DRV_EEPROM_NAME_LEN)
               == DRV_EEPROM_ADDR_FREE_LOW, "11 navne à 8 B slutter på 0x77 (1.0)");
_Static_assert(DRV_EEPROM_ADDR_FREE_LOW <= DRV_EEPROM_ADDR_SN, "navnene overlapper SN");
_Static_assert(DRV_EEPROM_ADDR_SN + DRV_EEPROM_SN_LEN == DRV_EEPROM_ADDR_BOOTCOUNT,
               "boot-tælleren ligger lige efter SN (1.0)");
_Static_assert(DRV_EEPROM_ADDR_BOOTCOUNT + DRV_EEPROM_BOOTCOUNT_LEN == DRV_EEPROM_ADDR_VOLTAGE,
               "spændingssettingen ligger lige efter boot-tælleren (1.0)");
_Static_assert((DRV_EEPROM_ADDR_AUTOSTBY < DRV_EEPROM_ADDR_BOOTCOUNT)
               || (DRV_EEPROM_ADDR_AUTOSTBY >= DRV_EEPROM_ADDR_BOOTCOUNT + DRV_EEPROM_BOOTCOUNT_LEN),
               "Auto Standby må ikke ligge på boot-tælleren (0x84–0x85)");
_Static_assert(DRV_EEPROM_ADDR_AUTOSTBY != DRV_EEPROM_ADDR_VOLTAGE,
               "Auto Standby må ikke ligge på spændingssettingen");
_Static_assert(DRV_EEPROM_ADDR_VOLTAGE < DRV_EEPROM_BLOCK_SIZE, "alle felter ligger i blok 0");
_Static_assert(DRV_EEPROM_BLOCK_SIZE * 2u == DRV_EEPROM_SIZE, "24LC04B har to blokke");
