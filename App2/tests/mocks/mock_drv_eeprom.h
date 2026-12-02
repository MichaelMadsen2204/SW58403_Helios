/*
 * mock_drv_eeprom.h — host-mock af 24LC04B-driveren (drv/drv_eeprom.h).
 *
 * Et RAM-array på 512 B (slettet = 0xFF) står for chippen, så svc_settings kan testes med
 * realistiske rundture og med en EEPROM skrevet af 1.0 (Seed). Update har update-semantik og
 * tæller kun de bytes, der faktisk ændres (slid, FR-1001). Fejl kan injiceres globalt, pr.
 * adresse og pr. n'te kald mod en adresse, også som "data skrevet, men ACK-poll fejlede"
 * ([D333] #411). Mønster: [D333] tests/mocks/mock_drv_eeprom @ fe1787d.
 */
#pragma once

#include "drv/drv_eeprom.h"
#include <stdint.h>
#include <stddef.h>

/* Store = 0xFF, ikke initialiseret, tællere og fejl ryddet. */
void MockDrvEeprom_Reset(void);

/* != DRVEEPROM_OK: alle operationer (også Init) returnerer denne værdi uden at røre store. */
void MockDrvEeprom_SetReturnValue(DrvEeprom_Status_t value);

/* Fyld eller læs store direkte (uden om driverens API og tællere). */
void MockDrvEeprom_Seed(uint16_t addr, const void* src, size_t len);
void MockDrvEeprom_Peek(uint16_t addr, void* dst, size_t len);

/* Read mod præcis denne start-adresse fejler med DRVEEPROM_ERR_NACK. */
void MockDrvEeprom_FailReadsAtAddr(uint16_t addr);

/* Slå læsefejlen fra igen, men behold indholdet (EEPROM'en svarer igen, #13.4). */
void MockDrvEeprom_ClearReadFail(void);

/* Det n'te (1-baserede) Write- eller Update-kald mod præcis denne start-adresse fejler med
   DRVEEPROM_ERR_NACK uden at skrive. Op til MOCK_DRV_EEPROM_MAX_FAILS armeringer. */
#define MOCK_DRV_EEPROM_MAX_FAILS  4u
void MockDrvEeprom_FailWriteAtAddrHit(uint16_t addr, uint32_t hit);

/* Som ovenfor, men dataene skrives, før kaldet melder DRVEEPROM_ERR_TIMEOUT (ACK-poll svigtede
   efter datafasen). Deler armeringspladserne med FailWriteAtAddrHit. */
void MockDrvEeprom_FailWriteAfterDataAtAddrHit(uint16_t addr, uint32_t hit);

/* Write- og Update-kald mod præcis denne start-adresse melder DRVEEPROM_OK uden at skrive (en celle,
   der tavst ikke tager imod data; #16, SVC-004: kvitteringen viser den tilbagelæste værdi). */
void MockDrvEeprom_IgnoreWritesAtAddr(uint16_t addr);

/* Fjern alle skrive-armeringer, men behold indholdet (simulerer næste boot). */
void MockDrvEeprom_ClearWriteFails(void);

/* Efter det n'te (1-baserede) vellykkede Read mod præcis addr sættes store[addr] = value, så næste
   læsning ser en anden værdi (#13: AC-checket læser en tom setting to gange før seeding). */
void MockDrvEeprom_SetByteAfterReadHit(uint16_t addr, uint32_t hit, uint8_t value);
uint32_t MockDrvEeprom_GetReadCallCount(void);    /* DrvEeprom_Read-kald (også fejlede) */

uint32_t MockDrvEeprom_GetWriteCallCount(void);   /* DrvEeprom_Write-kald (også fejlede) */
uint32_t MockDrvEeprom_GetUpdateCallCount(void);  /* DrvEeprom_Update-kald (også fejlede) */
uint32_t MockDrvEeprom_GetBytesProgrammed(void);  /* bytes ændret i store via Write/Update */
