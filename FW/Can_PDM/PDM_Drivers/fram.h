#ifndef FRAM_H
#define FRAM_H

#include "main.h"
#include <stdint.h>

/*
 * ============================================================================
 * FRAM FM24CL16B - 2 KB non-volatile memory on I2C1
 * ============================================================================
 *
 * FRAM is written like RAM: no erase, no page write delay, no wear in
 * practice (10^14 writes). Data stays without power.
 *
 * Addressing: 2048 bytes = 8 blocks of 256 bytes. The block number (address
 * bits 10..8) goes into the I2C device address, the low 8 bits are the word
 * address sent after it:
 *
 *   I2C address (7 bit) = 0x50 | block      0x50 ... 0x57
 *   word address        = address & 0xFF
 *
 * The I2C bus is shared with the MCP9808 (0x18) and the PCAL6524 (0x22):
 * while the scheduler runs, every transfer takes i2cMutexHandle. Long reads
 * and writes are split in short pieces, so the other tasks never wait long.
 */

#define FRAM_SIZE           2048u       //Bytes
#define FRAM_I2C_BASE       0x50u       //7-bit address of block 0

HAL_StatusTypeDef FRAM_Read(uint16_t address, uint8_t *data, uint16_t length);
HAL_StatusTypeDef FRAM_Write(uint16_t address, const uint8_t *data, uint16_t length);

#endif
