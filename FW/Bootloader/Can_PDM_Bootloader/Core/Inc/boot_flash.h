#ifndef BOOT_FLASH_H
#define BOOT_FLASH_H

#include <stdint.h>         //uint8_t, uint32_t
#include <stdbool.h>        //bool, true, false
#include "boot_layout.h"    //Flash map, trailer, descriptor (file 1)

/*
 * ============================================================================
 * BOOT FLASH - CRC32, slot checks, erase, write, install, rollback
 * ============================================================================
 *
 * Everything the bootloader does with the flash memory:
 *   - CRC32:      checksum of a firmware, to know if every byte is right
 *   - Slot_...:   is there a good firmware in a slot (APP, DOWNLOAD, BACKUP)?
 *   - Flash_...:  erase one sector, write bytes (low level, HAL)
 *   - Boot_...:   install a new firmware, roll back, repair a broken APP
 */


/* ============================================================================
 * CRC32 - same result as BusWrench (and as esp_crc32_le on the ESP32)
 * ============================================================================
 *
 * The CRC can be computed in pieces, block by block while the file arrives:
 *   state = CRC32_START;
 *   state = Crc32_Update(state, block1, len1);
 *   state = Crc32_Update(state, block2, len2);
 *   crc   = Crc32_Final(state);
 */
#define CRC32_START     0xFFFFFFFFu     //Starting value of the state

void     Crc32_Init(void);                                                  //Builds the table: call once at start-up
uint32_t Crc32_Update(uint32_t state, const uint8_t *data, uint32_t len);   //Adds bytes to the state
uint32_t Crc32_Final(uint32_t state);                                       //State -> final CRC to compare
uint32_t Crc32(const uint8_t *data, uint32_t len);                          //Whole buffer in one call


/* ============================================================================
 * SLOTS - what is inside APP, DOWNLOAD or BACKUP
 * ============================================================================ */
typedef enum
{
    SLOT_EMPTY = 0,     //Erased (all 0xFF): nothing inside
    SLOT_INVALID,       //Something inside, but not a complete image (copy cut, wrong CRC)
    SLOT_VALID,         //Trailer present and CRC correct: complete and intact
    SLOT_UNVERIFIED     //No trailer, but the first words are right: written with ST-Link
} SlotStatus_t;

SlotStatus_t     Slot_Check(uint32_t slotAddr);         //State of a slot (computes the CRC)
bool             Slot_IsRunnable(uint32_t slotAddr);    //true if VALID or UNVERIFIED: can be started
const AppDesc_t *Slot_GetDesc(uint32_t slotAddr);       //Identity card of the firmware, NULL if none
bool             Slot_VectorsOk(uint32_t slotAddr);     //Stack pointer and reset vector look right


/* ============================================================================
 * LOW LEVEL FLASH (HAL)
 * ============================================================================ */
bool Flash_EraseSector(uint32_t sector);                                //Erases one sector (5, 6 or 7 only)
bool Flash_Write(uint32_t addr, const uint8_t *data, uint32_t len);     //Writes bytes, addr multiple of 4
bool Slot_WriteTrailer(uint32_t slotAddr, uint32_t size, uint32_t crc); //Writes the trailer of a slot


/* ============================================================================
 * HIGH LEVEL OPERATIONS
 * ============================================================================ */
bool Boot_Install(void);        //DOWNLOAD -> APP (the firmware in APP is saved in BACKUP first)
bool Boot_Rollback(void);       //BACKUP <-> APP (DOWNLOAD is used as temporary copy)
bool Boot_Repair(void);         //APP broken: copy DOWNLOAD (or else BACKUP) into APP

#endif
