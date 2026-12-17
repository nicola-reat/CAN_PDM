#include "boot_flash.h"     //Our functions (file 3)
#include "main.h"           //HAL: HAL_FLASH_..., FLASH_..., __HAL_FLASH_...
#include <string.h>         //memcpy

/*
 * ============================================================================
 * CRC32
 * ============================================================================
 *
 * Standard CRC-32 (polynomial 0xEDB88320, start 0xFFFFFFFF, final inversion),
 * the same one used by BusWrench. Without a table it needs 8 steps for every
 * byte; with a 256-entry table only one. A 60 KB firmware is checked in a few
 * milliseconds.
 */

static uint32_t crcTable[256];      //Filled once by Crc32_Init()

//Builds the table: entry i = CRC of the single byte i
void Crc32_Init(void)
{
    for(uint32_t i = 0; i < 256; i++)
    {
        uint32_t c = i;
        for(uint32_t k = 0; k < 8; k++)     //One step for every bit of the byte
        {
            c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        }
        crcTable[i] = c;
    }
}

//Adds 'len' bytes to the CRC state and returns the new state
uint32_t Crc32_Update(uint32_t state, const uint8_t *data, uint32_t len)
{
    for(uint32_t i = 0; i < len; i++)
    {
        //One table lookup per byte instead of 8 bit steps
        state = crcTable[(state ^ data[i]) & 0xFFu] ^ (state >> 8);
    }
    return state;
}

//Last step: invert all the bits
uint32_t Crc32_Final(uint32_t state)
{
    return ~state;
}

//CRC of a whole buffer in one call
uint32_t Crc32(const uint8_t *data, uint32_t len)
{
    return Crc32_Final(Crc32_Update(CRC32_START, data, len));
}


/*
 * ============================================================================
 * SLOT CHECKS
 * ============================================================================
 */

//Trailer of a slot: the last 32 bytes (slot address + 128 KB - 32)
static const SlotTrailer_t *Slot_Trailer(uint32_t slotAddr)
{
    return (const SlotTrailer_t *)(slotAddr + SLOT_MAX_IMAGE);
}

//First two words of every STM32 firmware (start of the vector table):
//  word 0 = initial stack pointer (an address in RAM)
//  word 1 = address of Reset_Handler (the first function that runs)
//Every image is linked for APP_ADDR, so Reset_Handler must be in the APP slot.
bool Slot_VectorsOk(uint32_t slotAddr)
{
    uint32_t sp = ((const uint32_t *)slotAddr)[0];  //Word 0
    uint32_t pc = ((const uint32_t *)slotAddr)[1];  //Word 1

    //Stack pointer inside the RAM (0x20000000 ... 0x20020000), multiple of 4
    if(sp <= 0x20000000u || sp > 0x20020000u || (sp & 3u) != 0)
    {
        return false;
    }

    //Cortex-M code is "Thumb": the address of a function always has bit 0 = 1
    if((pc & 1u) == 0)
    {
        return false;
    }
    pc &= ~1u;      //Remove the Thumb bit to get the real address

    //Reset_Handler inside the APP slot
    if(pc < (APP_ADDR + 8u) || pc >= (APP_ADDR + SLOT_MAX_IMAGE))
    {
        return false;
    }

    return true;
}

//State of a slot: EMPTY, INVALID, VALID or UNVERIFIED
SlotStatus_t Slot_Check(uint32_t slotAddr)
{
    const SlotTrailer_t *t = Slot_Trailer(slotAddr);

    //Case 1: the trailer is there -> size, CRC and vectors must all be right
    if(t->magic == SLOT_TRAILER_MAGIC)
    {
        if(t->size < 8u || t->size > SLOT_MAX_IMAGE)
        {
            return SLOT_INVALID;    //Impossible size
        }
        if(Crc32((const uint8_t *)slotAddr, t->size) != t->crc)
        {
            return SLOT_INVALID;    //At least one byte is wrong
        }
        if(!Slot_VectorsOk(slotAddr))
        {
            return SLOT_INVALID;    //Not linked for APP_ADDR, or first bytes missing
        }
        return SLOT_VALID;
    }

    //Case 2: no trailer (erased) -> written with ST-Link, or nothing at all
    if(t->magic == 0xFFFFFFFFu)
    {
        if(Slot_VectorsOk(slotAddr))
        {
            return SLOT_UNVERIFIED; //Firmware loaded from CubeIDE
        }
        if(((const uint32_t *)slotAddr)[0] == 0xFFFFFFFFu &&
           ((const uint32_t *)slotAddr)[1] == 0xFFFFFFFFu)
        {
            return SLOT_EMPTY;      //Nothing inside
        }
    }

    //Case 3: anything else is garbage
    return SLOT_INVALID;
}

//Can this slot be started?
bool Slot_IsRunnable(uint32_t slotAddr)
{
    SlotStatus_t st = Slot_Check(slotAddr);
    return (st == SLOT_VALID) || (st == SLOT_UNVERIFIED);
}

//Identity card of the firmware at slot + 0x200, NULL if its magic is missing
const AppDesc_t *Slot_GetDesc(uint32_t slotAddr)
{
    const AppDesc_t *d = (const AppDesc_t *)(slotAddr + APP_DESC_OFFSET);
    return (d->magic == APP_DESC_MAGIC) ? d : NULL;
}

//Size of the image in a slot: from the trailer, or (no trailer, ST-Link)
//from the end of the slot back to the last word that is not erased
static uint32_t Slot_ImageSize(uint32_t slotAddr)
{
    const SlotTrailer_t *t = Slot_Trailer(slotAddr);

    if(t->magic == SLOT_TRAILER_MAGIC)
    {
        return t->size;
    }

    const uint32_t *w = (const uint32_t *)slotAddr;
    uint32_t words = SLOT_MAX_IMAGE / 4u;           //Number of 32-bit words in the slot
    while(words > 0 && w[words - 1u] == 0xFFFFFFFFu)
    {
        words--;                                    //Skip the erased words at the end
    }
    return words * 4u;                              //Words -> bytes
}


/*
 * ============================================================================
 * LOW LEVEL FLASH
 * ============================================================================
 *
 * While the flash is erased or written the CPU waits (the program runs from
 * the same flash): erasing a 128 KB sector takes 1..2 s. Nothing is lost on
 * the CAN side: the PC always waits for our answer before sending more.
 */

//An error flag left by a previous operation would block the next one
static void Flash_ClearErrors(void)
{
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                           FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);
}

//The F4 keeps a small copy (cache) of the flash for speed:
//after an erase or a write it could still hold the old content
static void Flash_FlushCaches(void)
{
    __HAL_FLASH_DATA_CACHE_DISABLE();
    __HAL_FLASH_DATA_CACHE_RESET();
    __HAL_FLASH_DATA_CACHE_ENABLE();
    __HAL_FLASH_INSTRUCTION_CACHE_DISABLE();
    __HAL_FLASH_INSTRUCTION_CACHE_RESET();
    __HAL_FLASH_INSTRUCTION_CACHE_ENABLE();
}

//Erases one whole sector: all its bytes become 0xFF
bool Flash_EraseSector(uint32_t sector)
{
    FLASH_EraseInitTypeDef erase = {0};
    uint32_t sectorError = 0;
    HAL_StatusTypeDef status;

    //Protection: the bootloader (sectors 0-3) and sector 4 are never erased
    if(sector < APP_SECTOR)
    {
        return false;
    }

    erase.TypeErase = FLASH_TYPEERASE_SECTORS;      //Erase sectors (not the whole chip)
    erase.Sector = sector;                          //First sector to erase
    erase.NbSectors = 1;                            //Only this one
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;     //Board at 3.3 V: 32-bit access

    HAL_FLASH_Unlock();                             //The flash is write-protected: unlock
    Flash_ClearErrors();
    status = HAL_FLASHEx_Erase(&erase, &sectorError);
    HAL_FLASH_Lock();                               //Lock again at once
    Flash_FlushCaches();

    //sectorError = 0xFFFFFFFF means "no sector failed"
    return (status == HAL_OK) && (sectorError == 0xFFFFFFFFu);
}

//Writes 'len' bytes at 'addr' (erased flash), 4 bytes at a time, then reads them back
bool Flash_Write(uint32_t addr, const uint8_t *data, uint32_t len)
{
    bool ok = true;

    //Protection: only inside APP, DOWNLOAD and BACKUP, and on a 4-byte boundary
    if(addr < APP_ADDR || (addr + len) > (BACKUP_ADDR + SLOT_SIZE) || (addr & 3u) != 0)
    {
        return false;
    }

    HAL_FLASH_Unlock();
    Flash_ClearErrors();

    for(uint32_t i = 0; i < len; i += 4u)
    {
        //Build one 32-bit word; if fewer than 4 bytes are left, the rest stays 0xFF
        uint32_t word = 0xFFFFFFFFu;
        uint32_t n = ((len - i) < 4u) ? (len - i) : 4u;
        memcpy(&word, &data[i], n);

        //An erased word is already 0xFFFFFFFF: nothing to write (faster)
        if(word == 0xFFFFFFFFu)
        {
            continue;
        }

        if(HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + i, word) != HAL_OK)
        {
            ok = false;
            break;
        }
    }

    HAL_FLASH_Lock();
    Flash_FlushCaches();

    //Read back and compare: the flash must hold exactly what we wanted
    if(ok)
    {
        for(uint32_t i = 0; i < len; i += 4u)
        {
            uint32_t word = 0xFFFFFFFFu;
            uint32_t n = ((len - i) < 4u) ? (len - i) : 4u;
            memcpy(&word, &data[i], n);
            if(*(volatile const uint32_t *)(addr + i) != word)
            {
                ok = false;
                break;
            }
        }
    }

    return ok;
}

//Writes the trailer (magic, size, CRC) at the end of a slot
bool Slot_WriteTrailer(uint32_t slotAddr, uint32_t size, uint32_t crc)
{
    uint32_t t[3] = { SLOT_TRAILER_MAGIC, size, crc };   //The 5 reserved words stay erased
    return Flash_Write(slotAddr + SLOT_MAX_IMAGE, (const uint8_t *)t, sizeof(t));
}


/*
 * ============================================================================
 * COPY A WHOLE IMAGE FROM ONE SLOT TO ANOTHER
 * ============================================================================
 *
 * Order: data (from byte 8), then trailer, then the first 8 bytes. If the power
 * goes in the middle, the destination has no valid vectors and is never run.
 */
static bool Slot_Copy(uint32_t srcSlot, uint32_t dstSlot, uint32_t dstSector)
{
    SlotStatus_t st = Slot_Check(srcSlot);
    uint32_t size;
    uint32_t crc;

    //The source must hold a usable firmware
    if(st != SLOT_VALID && st != SLOT_UNVERIFIED)
    {
        return false;
    }

    size = Slot_ImageSize(srcSlot);
    if(size < 8u || size > SLOT_MAX_IMAGE)
    {
        return false;
    }
    crc = Crc32((const uint8_t *)srcSlot, size);    //CRC for the new trailer

    const uint8_t *src = (const uint8_t *)srcSlot;

    if(!Flash_EraseSector(dstSector))                       return false;   //1. erase
    if(!Flash_Write(dstSlot + 8u, src + 8u, size - 8u))     return false;   //2. data from byte 8
    if(!Slot_WriteTrailer(dstSlot, size, crc))              return false;   //3. trailer
    if(!Flash_Write(dstSlot, src, 8u))                      return false;   //4. first 8 bytes, last

    return Slot_Check(dstSlot) == SLOT_VALID;                               //5. check the result
}


/*
 * ============================================================================
 * INSTALL, ROLLBACK, REPAIR
 * ============================================================================
 */

//After an update: DOWNLOAD -> APP, the firmware in APP is saved in BACKUP first
bool Boot_Install(void)
{
    if(Slot_Check(DOWNLOAD_ADDR) != SLOT_VALID)
    {
        return false;       //Nothing complete to install
    }

    //Keep the firmware that is running now, for a rollback
    if(Slot_IsRunnable(APP_ADDR))
    {
        if(!Slot_Copy(APP_ADDR, BACKUP_ADDR, BACKUP_SECTOR))
        {
            return false;
        }
    }

    return Slot_Copy(DOWNLOAD_ADDR, APP_ADDR, APP_SECTOR);
}

//Swap APP and BACKUP. A swap needs a third place: DOWNLOAD is the temporary copy.
bool Boot_Rollback(void)
{
    if(Slot_Check(BACKUP_ADDR) != SLOT_VALID)
    {
        return false;       //No previous firmware
    }

    //1. previous firmware -> DOWNLOAD (temporary copy)
    if(!Slot_Copy(BACKUP_ADDR, DOWNLOAD_ADDR, DOWNLOAD_SECTOR))
    {
        return false;
    }

    //2. current firmware -> BACKUP (so a second rollback comes back to it)
    if(Slot_IsRunnable(APP_ADDR))
    {
        if(!Slot_Copy(APP_ADDR, BACKUP_ADDR, BACKUP_SECTOR))
        {
            return false;
        }
    }

    //3. previous firmware -> APP
    return Slot_Copy(DOWNLOAD_ADDR, APP_ADDR, APP_SECTOR);
}

//APP is broken (a copy was cut by a power loss): write it again
bool Boot_Repair(void)
{
    //The newest complete image is in DOWNLOAD (an install or a rollback was cut)
    if(Slot_Check(DOWNLOAD_ADDR) == SLOT_VALID)
    {
        return Slot_Copy(DOWNLOAD_ADDR, APP_ADDR, APP_SECTOR);
    }

    //Otherwise the previous firmware
    if(Slot_Check(BACKUP_ADDR) == SLOT_VALID)
    {
        return Slot_Copy(BACKUP_ADDR, APP_ADDR, APP_SECTOR);
    }

    return false;           //Nothing usable anywhere
}
