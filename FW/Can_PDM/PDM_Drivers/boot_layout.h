#ifndef BOOT_LAYOUT_H
#define BOOT_LAYOUT_H

#include <stdint.h>     //uint8_t, uint32_t, ...

/*
 * ============================================================================
 * BOOT LAYOUT - shared by the bootloader and the PDM firmware
 * ============================================================================
 *
 * This file contains only definitions: no code. The bootloader and the PDM
 * firmware are two separate programs, and both include this same file so they
 * agree on where everything is.
 *
 * Flash of the STM32F446RE (512 KB):
 *
 *   0x08000000  sectors 0-3  64 KB   bootloader (written once with ST-Link)
 *   0x08010000  sector  4    64 KB   free (reserved)
 *   0x08020000  sector  5   128 KB   APP:      the PDM firmware that runs
 *   0x08040000  sector  6   128 KB   DOWNLOAD: new firmware received via CAN
 *   0x08060000  sector  7   128 KB   BACKUP:   previous firmware (rollback)
 *
 * Every firmware image is linked for APP_ADDR, also when it is stored in
 * DOWNLOAD or BACKUP: the bootloader copies it into APP before running it.
 *
 * Each slot ends with a 32-byte trailer (size and CRC32 of the image). The
 * trailer is written after the image data, and the first 8 bytes of the image
 * (stack pointer and reset vector) are written last of all: an image that was
 * not copied completely never looks valid.
 */


/* ============================================================================
 * FLASH MAP
 * ============================================================================ */

//Start address of each area
#define BOOT_ADDR               0x08000000u     //Bootloader (sectors 0-3)
#define APP_ADDR                0x08020000u     //Firmware that runs (sector 5)
#define DOWNLOAD_ADDR           0x08040000u     //New firmware while it arrives (sector 6)
#define BACKUP_ADDR             0x08060000u     //Previous firmware (sector 7)

//Sector numbers: the flash can only be erased one whole sector at a time,
//and HAL_FLASHEx_Erase() wants the sector number, not the address
#define APP_SECTOR              5u
#define DOWNLOAD_SECTOR         6u
#define BACKUP_SECTOR           7u

//Size of one area (slot): 0x20000 = 131072 bytes = 128 KB
#define SLOT_SIZE               0x20000u

//The last 32 bytes of each slot hold the trailer (see below)
#define SLOT_TRAILER_SIZE       32u

//Biggest firmware file that fits in a slot: 128 KB - 32 bytes
#define SLOT_MAX_IMAGE          (SLOT_SIZE - SLOT_TRAILER_SIZE)


/* ============================================================================
 * SLOT TRAILER - last 32 bytes of a slot
 * ============================================================================
 *
 * Written AFTER the firmware data: if it is there, the copy was completed.
 * The magic number is a fixed value that tells "this trailer is real": an
 * erased flash reads 0xFFFFFFFF, garbage reads anything else.
 * In memory (little endian) it reads as the characters "IMG!".
 */
#define SLOT_TRAILER_MAGIC      0x21474D49u     //"IMG!"

typedef struct
{
    uint32_t magic;             //SLOT_TRAILER_MAGIC when the trailer is valid
    uint32_t size;              //Size of the firmware in bytes
    uint32_t crc;               //CRC32 of the firmware (same algorithm as BusWrench)
    uint32_t reserved[5];       //Not used, left erased (0xFFFFFFFF): 32 bytes in total
} SlotTrailer_t;


/* ============================================================================
 * APPLICATION DESCRIPTOR - identity card inside the firmware
 * ============================================================================
 *
 * A constant structure that the PDM firmware places at APP_ADDR + 0x200, right
 * after the interrupt vector table (0x1C4 bytes on the F446). It is written by
 * the compiler, so it is already inside the .bin file sent by BusWrench.
 * The bootloader reads the version and the node ID from it, and refuses a file
 * without it (not a PDM firmware) or made for the other PDM.
 */
#define APP_DESC_OFFSET         0x200u          //Distance from the start of the firmware
#define APP_DESC_MAGIC          0xABCD5432u     //"This descriptor is real" (same value as ESP-IDF)
#define APP_PROJECT_NAME        "CAN_PDM"       //Only files with this name are accepted

typedef struct
{
    uint32_t magic;             //APP_DESC_MAGIC
    uint8_t  fwMajor;           //Firmware version: major.minor.patch, e.g. 1.2.0
    uint8_t  fwMinor;
    uint8_t  fwPatch;
    uint8_t  nodeId;            //Node ID of the BusWrench protocol (PDM_1 0x30, PDM_2 0x31), 0 = any
    char     project[16];       //APP_PROJECT_NAME
    char     buildDate[12];     //__DATE__, e.g. "Dec 17 2026"
    char     buildTime[12];     //__TIME__, e.g. "15:08:00"
} AppDesc_t;                    //48 bytes in total


/* ============================================================================
 * SHARED RAM - a note left between firmware and bootloader
 * ============================================================================
 *
 * The RAM keeps its content across a reset (it is lost only when the power
 * goes). The last 16 bytes of the RAM are left out of both programs (linker
 * script: RAM LENGTH = 128K - 16), so no variable is ever placed there.
 *
 * The firmware writes a request here before a reset ("update", "rollback"),
 * the bootloader reads it after the reset. The bootloader also counts here the
 * watchdog resets in a row.
 *
 * The firmware also writes its node ID (a parameter in the FRAM): the
 * bootloader, which cannot read the FRAM, answers BusWrench with the same
 * node after a reset. nodeIdCheck = ~nodeId tells a real value from random
 * RAM. After a power loss the node is unknown until the firmware starts.
 *
 * The CAN speed is passed the same way: after ENTER_BOOT the bootloader
 * listens at the speed of the firmware. At power on, or when the value is
 * not valid, it uses BOOT_CAN_CODE_DEFAULT (250 kbit/s).
 */
#define BOOT_SHARED_ADDR        0x2001FFF0u     //Last 16 bytes of the 128 KB RAM
#define BOOT_SHARED_MAGIC       0x52414853u     //"SHAR": the content is valid (not random RAM at power on)

typedef struct
{
    uint32_t magic;             //BOOT_SHARED_MAGIC when the content is valid
    uint32_t request;           //BOOT_REQ_... written by the firmware before a reset
    uint8_t  crashCount;        //Watchdog resets in a row (cleared by a healthy firmware)
    uint8_t  nodeId;            //Node ID of the running firmware, 0 = unknown
    uint8_t  nodeIdCheck;       //~nodeId when nodeId is valid
    uint8_t  canBitrate;        //CAN speed of the running firmware, BOOT_CAN_CODE_..., 0 = unknown
    uint32_t resetReason;       //CANUPD_RST_... of the last reset, for the firmware
} BootShared_t;                 //16 bytes, same size as before

/*
 * CAN speed code: kbit/s divided by 125 -> 1 = 125, 2 = 250, 4 = 500, 8 = 1000.
 * APB1 = 42 MHz, 14 time quanta per bit (1 + 11 + 2, sample point 85.7 %):
 * prescaler = 42 MHz / (14 x speed) = 24 / code.
 */
#define BOOT_CAN_CODE_DEFAULT   2u                                  //250 kbit/s
#define BOOT_CAN_CODE_VALID(c)  ((c) == 1u || (c) == 2u || (c) == 4u || (c) == 8u)
#define BOOT_CAN_PRESCALER(c)   (24u / (uint32_t)(c))

//Access to the shared RAM: BOOT_SHARED->request, BOOT_SHARED->crashCount, ...
//volatile: always read the real memory (another program writes it too)
#define BOOT_SHARED             ((volatile BootShared_t *)BOOT_SHARED_ADDR)

//Requests from the firmware: unusual numbers, so random RAM never matches them
#define BOOT_REQ_NONE           0u
#define BOOT_REQ_UPDATE         0x54445055u     //"UPDT": stay in the bootloader for an update
#define BOOT_REQ_ROLLBACK       0x4B4C4F52u     //"ROLK": go back to the firmware in BACKUP


/* ============================================================================
 * OTHER SETTINGS
 * ============================================================================ */

//After this many watchdog resets in a row the firmware is not started again:
//the board stays in the bootloader, so it can still be updated via CAN
#define BOOT_CRASH_LIMIT        3u

//Node ID used when no firmware tells which board this is (new or empty board)
#define BOOT_RESCUE_NODE        0x7Fu

//Second byte of the heartbeat frame (CANUPD_MSG_HEARTBEAT): what the board is doing
#define BOOT_STATE_RUNNING      0u      //PDM firmware running
#define BOOT_STATE_UPDATING     1u      //Update in progress
#define BOOT_STATE_WAITING      2u      //Bootloader, ready for an update
#define BOOT_STATE_CRASHED      3u      //Bootloader: the firmware kept crashing, not started
#define BOOT_STATE_NO_FIRMWARE  4u      //Bootloader: no valid firmware in flash

#endif
