#ifndef PARAMS_ACCESS_H
#define PARAMS_ACCESS_H

#include <stdint.h>

/*
 * ============================================================================
 * PARAMETER ACCESS BY NUMBER (BusWrench PARAM_READ / PARAM_WRITE)
 * ============================================================================
 *
 * Translates "parameter number + index" (pdm_param_ids.h) into a field of
 * pdmParams. The result codes are the CANUPD_ST_... of can_update_proto.h:
 *   CANUPD_ST_OK        done
 *   CANUPD_ST_INVALID   value refused: pdmParams is not changed
 *   CANUPD_ST_UNKNOWN   no such parameter, or index out of range
 *   CANUPD_ST_FLASH     the FRAM could not be written
 */

uint8_t Params_Read(uint8_t param, uint8_t index, uint32_t *value);
uint8_t Params_Write(uint8_t param, uint8_t index, uint32_t value);

uint8_t Params_SaveAll(void);           //PARAM_SAVE: check and write into the FRAM
uint8_t Params_FactoryReset(void);      //PARAM_RESET: factory values, identity kept, saved

uint8_t Params_GetActiveNode(void);     //Node used by the BusWrench protocol until the next boot

//Sends the settings that live in other chips: MCP9808 ALERT, keypad brightness
void Params_ApplyHardware(void);

#endif
