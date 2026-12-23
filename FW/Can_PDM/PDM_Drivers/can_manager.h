#ifndef CAN_MANAGER_H
#define CAN_MANAGER_H

#include "main.h"
#include <stdbool.h>
#include "pdm_config.h"

//Can rx tx led activity
extern volatile bool canTxActivity;
extern volatile bool canRxActivity;

/*
 * ============================================================================
 * TELEMETRY FRAMES
 * ============================================================================
 *
 * ID = pdmParams.telemetryBaseId + offset below.
 * Factory base 0x300 (PDM_1); PDM_2 uses 0x400, set from BusWrench.
 */

#define CAN_TLM_STATUS              0x00    //Alive, state, total current, battery, temperature
#define CAN_TLM_H_FAULTS            0x01
#define CAN_TLM_M_FAULTS            0x02
#define CAN_TLM_L1_FAULTS           0x03
#define CAN_TLM_L2_FAULTS           0x04
#define CAN_TLM_H_OUTPUTS           0x10
#define CAN_TLM_M_OUTPUTS           0x11
#define CAN_TLM_L_OUTPUTS1          0x12
#define CAN_TLM_L_OUTPUTS2          0x13    //Highest offset: base + 0x13 must stay below 0x600

/*
 * Keypad (J1939 PGN 0xEF00, proprietary A):
 *   keypad -> everybody : 0x18EFFF00 | keypad address
 *   PDM    -> keypad    : 0x18EF0000 | keypad address << 8 | PDM address
 */
#define CAN_J1939_PROP_A            0x18EF0000u
#define CAN_J1939_GLOBAL            0xFFu

/*
 * ============================================================================
 * PUBLIC FUNCTIONS
 * ============================================================================
 */

//CAN manager initialization
void CAN_Manager_Init(void);
uint8_t CAN_Manager_GetCanCode(void);      //CAN speed in use: kbit/s / 125 (1, 2, 4, 8)

// Process received CAN message
void CAN_ProcessMessage(CAN_RxHeaderTypeDef *rxHeader,uint8_t *rxData);

//Send global status pdm
void CAN_SendPDMStatus(void);

//Send output status
void CAN_SendHighOutputsStatus(void);
void CAN_SendHighOutputsFaults(void);
void CAN_SendMediumOutputsStatus(void);
void CAN_SendMediumOutputsFaults(void);
void CAN_SendLowOutputs1Status(void);
void CAN_SendLow1OutputsFaults(void);
void CAN_SendLowOutputs2Status(void);
void CAN_SendLow2OutputsFaults(void);

//Transmit one frame: waits at most CAN_TX_TIMEOUT_MS for a free mailbox
#define CAN_TX_TIMEOUT_MS   5
HAL_StatusTypeDef CAN_Transmit(CAN_TxHeaderTypeDef *txHeader, uint8_t *txData);
//Same, for a frame that comes from the PC on USB: not copied back to the PC
HAL_StatusTypeDef CAN_TransmitFromUsb(CAN_TxHeaderTypeDef *txHeader, uint8_t *txData);


#endif
