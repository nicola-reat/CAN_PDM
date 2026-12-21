#include "fram.h"
#include "i2c.h"
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdbool.h>

//I2C lock, created in freertos.c (shared with the temperature sensor and the LED expander)
extern osMutexId i2cMutexHandle;

#define FRAM_CHUNK          32u         //Bytes per I2C transfer (about 3.5 ms at 100 kHz)
#define FRAM_TIMEOUT_MS     20u         //Per transfer

typedef enum
{
    FRAM_OP_READ,
    FRAM_OP_WRITE

} FramOp_t;


/*
 * ============================================================================
 * FRAM_Transfer
 * ============================================================================
 *
 * Reads or writes any range of the FRAM. The range is cut so that:
 *   - one piece never crosses a 256-byte block (the block is part of the
 *     I2C device address)
 *   - one piece is at most FRAM_CHUNK bytes (the I2C lock is held briefly)
 *
 * Before the scheduler starts (parameters loaded in main) no lock is taken.
 */
static HAL_StatusTypeDef FRAM_Transfer(FramOp_t op, uint16_t address, uint8_t *data, uint16_t length)
{
    HAL_StatusTypeDef status = HAL_OK;
    bool rtosRunning = (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING);

    if(length == 0u)
    {
        return HAL_OK;
    }

    if((uint32_t)address + length > FRAM_SIZE)
    {
        return HAL_ERROR;
    }

    while(length > 0u && status == HAL_OK)
    {
        uint16_t block = address >> 8;
        uint16_t word = address & 0xFFu;
        uint16_t piece = (uint16_t)(256u - word);      //Bytes left in this block

        if(piece > FRAM_CHUNK)
        {
            piece = FRAM_CHUNK;
        }
        if(piece > length)
        {
            piece = length;
        }

        uint16_t device = (uint16_t)((FRAM_I2C_BASE | block) << 1);   //HAL wants the 8-bit address

        if(rtosRunning)
        {
            osMutexWait(i2cMutexHandle, osWaitForever);
        }

        if(op == FRAM_OP_READ)
        {
            status = HAL_I2C_Mem_Read(&hi2c1, device, word, I2C_MEMADD_SIZE_8BIT,
                                      data, piece, FRAM_TIMEOUT_MS);
        }
        else
        {
            status = HAL_I2C_Mem_Write(&hi2c1, device, word, I2C_MEMADD_SIZE_8BIT,
                                       data, piece, FRAM_TIMEOUT_MS);
        }

        if(rtosRunning)
        {
            osMutexRelease(i2cMutexHandle);
        }

        address += piece;
        data += piece;
        length -= piece;
    }

    return status;
}


HAL_StatusTypeDef FRAM_Read(uint16_t address, uint8_t *data, uint16_t length)
{
    return FRAM_Transfer(FRAM_OP_READ, address, data, length);
}

HAL_StatusTypeDef FRAM_Write(uint16_t address, const uint8_t *data, uint16_t length)
{
    //HAL_I2C_Mem_Write takes a non-const pointer but only reads from it
    return FRAM_Transfer(FRAM_OP_WRITE, address, (uint8_t *)data, length);
}
