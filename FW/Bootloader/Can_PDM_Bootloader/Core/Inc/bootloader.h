#ifndef BOOTLOADER_H
#define BOOTLOADER_H

/*
 * ============================================================================
 * BOOTLOADER - CAN_PDM
 * ============================================================================
 *
 * Called once in main.c, after the CubeMX initializations (clock, CAN).
 * It never returns: it either starts the PDM firmware, or stays in the
 * bootloader and talks with BusWrench on the CAN bus until the next reset.
 */

//Version of the bootloader itself (not of the PDM firmware)
#define BOOTLOADER_VERSION_MAJOR    1
#define BOOTLOADER_VERSION_MINOR    0
#define BOOTLOADER_VERSION_PATCH    0

void Bootloader_Run(void);

#endif
