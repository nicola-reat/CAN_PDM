#ifndef PARAMS_STORE_H
#define PARAMS_STORE_H

#include <stdint.h>
#include <stdbool.h>
#include "pdm_params.h"

/*
 * ============================================================================
 * PARAMETER STORAGE IN THE FRAM
 * ============================================================================
 *
 * Two copies of the parameters, A and B, each with its own header:
 *
 *   0x000  copy A   header (16 bytes) + PdmParams_t
 *   0x400  copy B   header (16 bytes) + PdmParams_t
 *
 * Header: magic, layout version, data length, sequence number, CRC32.
 *
 * Every save goes into the OLDER copy, with sequence + 1. At start-up the
 * valid copy with the higher sequence is used. If the power goes during a
 * save, the copy being written has a wrong CRC and the other one, untouched,
 * is used: the settings are never lost, at worst the last change is.
 */

#define STORE_COPY_A_ADDR       0x000u
#define STORE_COPY_B_ADDR       0x400u
#define STORE_COPY_SIZE         0x400u      //1 KB per copy

//Where the parameters in use came from (shown by BusWrench)
typedef enum
{
    STORE_SRC_COPY_A = 0,       //FRAM, copy A
    STORE_SRC_COPY_B,           //FRAM, copy B
    STORE_SRC_FACTORY_EMPTY,    //FRAM empty (new board): factory values
    STORE_SRC_FACTORY_ERROR     //FRAM not readable or both copies damaged: factory values

} StoreSource_t;

StoreSource_t Store_Load(PdmParams_t *p);          //At start-up, before the scheduler
bool Store_Save(const PdmParams_t *p);             //From a task: writes the older copy and reads it back
StoreSource_t Store_GetSource(void);               //Result of the last load / save
uint32_t Store_GetSequence(void);                  //Sequence number of the copy in use (0 = none)

//State of one copy, for the Details page of BusWrench
typedef enum
{
    COPY_EMPTY = 0,             //Never written, or erased
    COPY_VALID,                 //Magic and CRC correct
    COPY_DAMAGED                //Something there, but not usable (CRC, version, values)

} CopyState_t;

void Store_GetCopyInfo(uint8_t copy, CopyState_t *state, uint32_t *sequence);   //copy 0 = A, 1 = B
uint8_t Store_GetCopyInUse(void);                  //0 = A, 1 = B, 0xFF = none (factory values)
bool Store_Erase(void);                            //Both copies erased: factory values at the next start

#endif
