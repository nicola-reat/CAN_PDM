#include "can_manager.h"
#include "can.h"
#include "profet.h"
#include "pdm_config.h"
#include "keypad_manager.h"
#include "gpio.h"
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"
#include "can_node.h"
#include "pdm_params.h"
#include "boot_layout.h"
#include "usb_slcan.h"     //Frames copied to the USB port when a PC has it open
#include "pdm_params.h"
//Only one task at a time may use the CAN transmitter
static osMutexId canTxMutexHandle;
//For pdm heartbeat
static uint8_t aliveCounter = 0;
//Led tx / rx
volatile bool canTxActivity = false;
volatile bool canRxActivity = false;
/*
 * ============================================================================
 * CAN RX VARIABLES
 * ============================================================================
 */

CAN_RxHeaderTypeDef canRxHeader;
uint8_t canRxData[8];


/*
 * ============================================================================
 * CAN_Manager_Init
 * ============================================================================
 */

static uint8_t activeCanCode = BOOT_CAN_CODE_DEFAULT;    //Speed in use since this start

uint8_t CAN_Manager_GetCanCode(void)
{
    return activeCanCode;
}

void CAN_Manager_Init(void)
{
    CAN_FilterTypeDef canFilter;

    //Create the transmit lock (allowed before the scheduler starts)
    osMutexDef(canTxMutex);
    canTxMutexHandle = osMutexCreate(osMutex(canTxMutex));

    /*
     * =========================================================================
     * BUS SPEED (parameter, used from this start)
     * =========================================================================
     * CubeMX sets 250 kbit/s; the timing is changed here before the start.
     * The speed is also written in the shared RAM: after ENTER_BOOT the
     * bootloader listens at the same speed.
     */
    activeCanCode = Params_CanCode(&pdmParams);

    /*
     * Mailboxes sent in the order they were filled (TransmitFifoPriority),
     * not by lowest ID: frames forwarded from USB, such as an update block
     * followed by BLOCK_END, must reach the bus in the order they were sent.
     */
    if(hcan1.Init.Prescaler != BOOT_CAN_PRESCALER(activeCanCode) ||
       hcan1.Init.TransmitFifoPriority != ENABLE)
    {
        hcan1.Init.Prescaler = BOOT_CAN_PRESCALER(activeCanCode);
        hcan1.Init.TransmitFifoPriority = ENABLE;
        HAL_CAN_Init(&hcan1);
    }
    BOOT_SHARED->canBitrate = activeCanCode;

    /*
     * =========================================================================
     * FILTER CONFIGURATION
     * =========================================================================
     */
    canFilter.FilterBank = 0; //Use filter bank 0
    canFilter.FilterFIFOAssignment = CAN_FILTER_FIFO0; //Assign filter to FIFO0
    canFilter.FilterScale = CAN_FILTERSCALE_32BIT; //32-bit filter mode
    canFilter.FilterMode = CAN_FILTERMODE_IDMASK; // ID MASK MODE
    canFilter.FilterIdHigh = 0;
    canFilter.FilterIdLow = 0;
    canFilter.FilterMaskIdHigh = 0;
    canFilter.FilterMaskIdLow = 0;
    canFilter.FilterActivation = ENABLE; //Enable filter
    HAL_CAN_ConfigFilter(&hcan1, &canFilter); //Configure CAN filter hardware

    HAL_CAN_Start(&hcan1); //Start CAN
    HAL_CAN_ActivateNotification(&hcan1,CAN_IT_RX_FIFO0_MSG_PENDING); //Enable RX FIFO0 interrupt - Interrupt triggers when new CAN message arrives
}


/*
 * ============================================================================
 * CAN_Transmit
 * ============================================================================
 *
 * Sends one frame. Waits for a free TX mailbox at most CAN_TX_TIMEOUT_MS:
 * if the bus does not accept frames (no other node, cable unplugged) the
 * pending frames are aborted, so the caller never blocks and the next frame
 * carries fresh data.
 *
 * Before the scheduler starts (Keypad_Init in main) no lock is taken and the
 * wait is a plain busy loop.
 */
static HAL_StatusTypeDef CAN_TransmitFrame(CAN_TxHeaderTypeDef *txHeader, uint8_t *txData, bool copyToUsb);

HAL_StatusTypeDef CAN_Transmit(CAN_TxHeaderTypeDef *txHeader, uint8_t *txData)
{
    return CAN_TransmitFrame(txHeader, txData, true);      //Frames of the PDM: the PC sees them too
}

HAL_StatusTypeDef CAN_TransmitFromUsb(CAN_TxHeaderTypeDef *txHeader, uint8_t *txData)
{
    return CAN_TransmitFrame(txHeader, txData, false);     //The PC knows what it sent
}

static HAL_StatusTypeDef CAN_TransmitFrame(CAN_TxHeaderTypeDef *txHeader, uint8_t *txData, bool copyToUsb)
{
    HAL_StatusTypeDef status = HAL_TIMEOUT;

    /*
     * The PC on USB gets every frame of the PDM, whatever happens on the bus:
     * with no other node on the bus (PDM alone on the bench, cable unplugged)
     * nobody acknowledges the frames, the mailboxes stay full and many frames
     * never reach the bus, but the answers to BusWrench must still arrive.
     */
    if(copyToUsb)
    {
        Slcan_OnCanTx(txHeader, txData);
    }
    uint32_t txMailbox;
    bool rtosRunning = (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING);

    if(rtosRunning)
    {
        osMutexWait(canTxMutexHandle, osWaitForever);
    }

    uint32_t start = HAL_GetTick();
    bool mailboxFree = false;

    while(!mailboxFree)
    {
        mailboxFree = (HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) > 0);

        if(!mailboxFree)
        {
            if((HAL_GetTick() - start) >= CAN_TX_TIMEOUT_MS)
            {
                break;
            }
            if(rtosRunning)
            {
                osDelay(1); //Let the other tasks run while waiting
            }
        }
    }

    if(mailboxFree)
    {
        status = HAL_CAN_AddTxMessage(&hcan1, txHeader, txData, &txMailbox);
        if(status == HAL_OK)
        {
            canTxActivity = true; //TX LED
        }
    }
    else
    {
        //Nobody is taking our frames: drop the old ones
        HAL_CAN_AbortTxRequest(&hcan1, CAN_TX_MAILBOX0 | CAN_TX_MAILBOX1 | CAN_TX_MAILBOX2);
    }

    if(rtosRunning)
    {
        osMutexRelease(canTxMutexHandle);
    }

    return status;
}


/*
 * ============================================================================
 * CAN RX CALLBACK
 * ============================================================================
 */

void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
	//Rx led
	canRxActivity = true;
	//Read received CAN message
    HAL_CAN_GetRxMessage(hcan,CAN_RX_FIFO0,&canRxHeader,canRxData);
    Slcan_OnCanFrame(&canRxHeader, canRxData);   //Copy for the PC on USB (only when its port is open)
    CAN_ProcessMessage(&canRxHeader, canRxData); //Process CAN message
}


/*
 * ============================================================================
 * CAN_ProcessMessage
 * ============================================================================
 */

void CAN_ProcessMessage(CAN_RxHeaderTypeDef *rxHeader,
                        uint8_t *rxData)
{
    /*
     * ============================================================
     * EXTENDED CAN FRAMES
     * ============================================================
     */

    if(rxHeader->IDE == CAN_ID_EXT)
    {
        //Key contact message from the keypad: 04 1B 01 <key> <state> ...
        uint32_t keypadId = CAN_J1939_PROP_A | (CAN_J1939_GLOBAL << 8) | pdmParams.keypadAddress;

        if(rxHeader->ExtId == keypadId &&
           rxHeader->DLC == 8 &&
           rxData[0] == 0x04 && rxData[1] == 0x1B && rxData[2] == 0x01)
        {
            uint8_t keyNumber = rxData[3];
            bool pressed = rxData[4];

            Keypad_ProcessMessage(keyNumber, pressed);
        }

        return;
    }

    /*
     * ============================================================
     * STANDARD CAN FRAMES
     * ============================================================
     */

    //BusWrench protocol (0x600 ... 0x7FF): only copied here, handled by can_node in a task
    if(rxHeader->StdId >= 0x600 && rxHeader->StdId <= 0x7FF)
    {
        CanNode_OnFrame(rxHeader->StdId, rxData, (uint8_t)rxHeader->DLC);
        return;
    }

    //Any other standard frame is not for the PDM: outputs are driven by the keypad
}

//Send PDM status
//Byte 0	Alive heartbeat
//Byte 1	PDM state
//Byte 2	Total current LSB
//Byte 3	Total current MSB
//Byte 4	Battery voltage LSB
//Byte 5	Battery voltage MSB
//Byte 6	Temperature LSB
//Byte 7	Temperature MSB

void CAN_SendPDMStatus(){
	CAN_TxHeaderTypeDef txHeader;
	uint8_t txData[8];
	txHeader.StdId = pdmParams.telemetryBaseId + CAN_TLM_STATUS; //Standard 11-bit ID
	txHeader.IDE = CAN_ID_STD; //Standard frame (not extended)
	txHeader.RTR = CAN_RTR_DATA; //Data frame
	txHeader.DLC = 8; //N of bytes


	//Alive Heartbeat
	txData[0] = aliveCounter++;
	//Pdm Status
	txData[1] = pdmState;
	//Total current
	float totalCurrent_mA =Profet_GetTotalCurrent_mA();
	uint16_t totalCurrent =(uint16_t)((totalCurrent_mA / 1000.0f) * 10.0f);
	txData[2] = totalCurrent & 0xFF;
	txData[3] = (totalCurrent >> 8) & 0xFF;
	//Battery Voltage
	uint16_t batteryVoltage =(uint16_t)(Batt_Sense * 100.0f); //Battery voltage x100
    txData[4] = batteryVoltage & 0xFF;
    txData[5] = (batteryVoltage >> 8) & 0xFF;

    //Temperature, signed (the car can be below 0 deg C)
    int16_t PdmTemperature = (int16_t)(Pdm_Temp * 100.0f); //Temperature x100
    txData[6] = PdmTemperature & 0xFF;
    txData[7] = (PdmTemperature >> 8) & 0xFF;
    CAN_Transmit(&txHeader, txData);

}

//Send via can high output status (current, status fault)
void CAN_SendHighOutputsStatus(void)
{
    CAN_TxHeaderTypeDef txHeader;
    uint8_t txData[8];
    txHeader.StdId = pdmParams.telemetryBaseId + CAN_TLM_H_OUTPUTS;
    txHeader.IDE = CAN_ID_STD;
    txHeader.RTR = CAN_RTR_DATA;
    txHeader.DLC = 8;

    /*
     * =========================================================================
     * Status Byte
     * =========================================================================
     *
     * Bit0 = H1 enabled
     * Bit1 = H2 enabled
     * Bit2 = H3 enabled
     *
     * Bit3 = H1 fault
     * Bit4 = H2 fault
     * Bit5 = H3 fault
     *
     */

    uint8_t statusByte = 0;

    //Enabled bits
    if(profet_H1.enabled)
        statusByte |= (1 << 0);

    if(profet_H2.enabled)
        statusByte |= (1 << 1);

    if(profet_H3.enabled)
        statusByte |= (1 << 2);

    //Fault bits
    if(CHANNEL_FAULTED(&profet_H1))
        statusByte |= (1 << 3);

    if(CHANNEL_FAULTED(&profet_H2))
        statusByte |= (1 << 4);

    if(CHANNEL_FAULTED(&profet_H3))
        statusByte |= (1 << 5);

    txData[0] = statusByte;

    /*
     * =========================================================================
     * Currents
     * =========================================================================
     *
     * Current format:
     * A x10
     *
     */

    uint16_t h1Current =
        (uint16_t)((profet_H1.current_mA / 1000.0f) * 10.0f);
    uint16_t h2Current =
        (uint16_t)((profet_H2.current_mA / 1000.0f) * 10.0f);
    uint16_t h3Current =
        (uint16_t)((profet_H3.current_mA / 1000.0f) * 10.0f);
    //H1 current
    txData[1] = h1Current & 0xFF;
    txData[2] = (h1Current >> 8) & 0xFF;
    //H2 current
    txData[3] = h2Current & 0xFF;
    txData[4] = (h2Current >> 8) & 0xFF;
    //H3 current
    txData[5] = h3Current & 0xFF;
    txData[6] = (h3Current >> 8) & 0xFF;
    //Reserved
    txData[7] = 0;
    CAN_Transmit(&txHeader, txData);
}

////Send via can high output fault status (type of fault)
void CAN_SendHighOutputsFaults(void)
{
    CAN_TxHeaderTypeDef txHeader;
    uint8_t txData[8] = {0};

    txHeader.StdId = pdmParams.telemetryBaseId + CAN_TLM_H_FAULTS;
    txHeader.IDE = CAN_ID_STD;
    txHeader.RTR = CAN_RTR_DATA;
    txHeader.DLC = 8;

    //Fault types
    txData[0] = profet_H1.faultType;
    txData[1] = profet_H2.faultType;
    txData[2] = profet_H3.faultType;

    CAN_Transmit(&txHeader, txData);
}

//Send via can medium output status (current, status fault)
void CAN_SendMediumOutputsStatus(void)
{
    CAN_TxHeaderTypeDef txHeader;
    uint8_t txData[8];
    txHeader.StdId = pdmParams.telemetryBaseId + CAN_TLM_M_OUTPUTS;
    txHeader.IDE = CAN_ID_STD;
    txHeader.RTR = CAN_RTR_DATA;
    txHeader.DLC = 8;

    /*
     * Status Byte
     *
     * Bit0 = M1 enabled
     * Bit1 = M2 enabled
     *
     * Bit2 = M1 fault
     * Bit3 = M2 fault
     */

    uint8_t statusByte = 0;

    //Enabled bits
    if(profet_M1.enabled)
        statusByte |= (1 << 0);

    if(profet_M2.enabled)
        statusByte |= (1 << 1);

    //Fault bits
    if(CHANNEL_FAULTED(&profet_M1))
        statusByte |= (1 << 2);

    if(CHANNEL_FAULTED(&profet_M2))
        statusByte |= (1 << 3);

    txData[0] = statusByte;

    /*
     * Currents
     * Format = A x10
     */

    uint16_t m1Current =
        (uint16_t)((profet_M1.current_mA / 1000.0f) * 10.0f);

    uint16_t m2Current =
        (uint16_t)((profet_M2.current_mA / 1000.0f) * 10.0f);

    //M1 current
    txData[1] = m1Current & 0xFF;
    txData[2] = (m1Current >> 8) & 0xFF;
    //M2 current
    txData[3] = m2Current & 0xFF;
    txData[4] = (m2Current >> 8) & 0xFF;
    //Reserved
    txData[5] = 0;
    txData[6] = 0;
    txData[7] = 0;
    CAN_Transmit(&txHeader, txData);
}

////Send via can medium output fault status (type of fault)
void CAN_SendMediumOutputsFaults(void)
{
    CAN_TxHeaderTypeDef txHeader;
    uint8_t txData[8] = {0};

    txHeader.StdId = pdmParams.telemetryBaseId + CAN_TLM_M_FAULTS;
    txHeader.IDE = CAN_ID_STD;
    txHeader.RTR = CAN_RTR_DATA;
    txHeader.DLC = 8;

    //Fault types
    txData[0] = profet_M1.faultType;
    txData[1] = profet_M2.faultType;

    CAN_Transmit(&txHeader, txData);
}

//Send via can low1 output status (current, status fault)
void CAN_SendLowOutputs1Status(void)
{
    CAN_TxHeaderTypeDef txHeader;
    uint8_t txData[8];
    txHeader.StdId = pdmParams.telemetryBaseId + CAN_TLM_L_OUTPUTS1;
    txHeader.IDE = CAN_ID_STD;
    txHeader.RTR = CAN_RTR_DATA;
    txHeader.DLC = 8;

    /*
     * Status Byte
     *
     * Bit0 = L1 enabled
     * Bit1 = L2 enabled
     *
     * Bit2 = L1 fault
     * Bit3 = L2 fault
     */

    uint8_t statusByte = 0;

    //Enabled bits
    if(profet_L1.enabled)
        statusByte |= (1 << 0);

    if(profet_L2.enabled)
        statusByte |= (1 << 1);

    //Fault bits
    if(CHANNEL_FAULTED(&profet_L1))
        statusByte |= (1 << 2);

    if(CHANNEL_FAULTED(&profet_L2))
        statusByte |= (1 << 3);

    txData[0] = statusByte;

    /*
     * Currents
     * Format = A x10
     */

    uint16_t l1Current =
        (uint16_t)((profet_L1.current_mA / 1000.0f) * 10.0f);

    uint16_t l2Current =
        (uint16_t)((profet_L2.current_mA / 1000.0f) * 10.0f);

    //L1 current
    txData[1] = l1Current & 0xFF;
    txData[2] = (l1Current >> 8) & 0xFF;
    //L2 current
    txData[3] = l2Current & 0xFF;
    txData[4] = (l2Current >> 8) & 0xFF;
    //Reserved
    txData[5] = 0;
    txData[6] = 0;
    txData[7] = 0;
    CAN_Transmit(&txHeader, txData);
}

////Send via can low1 output fault status (type of fault)
void CAN_SendLow1OutputsFaults(void)
{
    CAN_TxHeaderTypeDef txHeader;
    uint8_t txData[8] = {0};

    txHeader.StdId = pdmParams.telemetryBaseId + CAN_TLM_L1_FAULTS;
    txHeader.IDE = CAN_ID_STD;
    txHeader.RTR = CAN_RTR_DATA;
    txHeader.DLC = 8;

    //Fault types
    txData[0] = profet_L1.faultType;
    txData[1] = profet_L2.faultType;

    CAN_Transmit(&txHeader, txData);
}

//Send via can low2 output status (current, status fault)
void CAN_SendLowOutputs2Status(void)
{
    CAN_TxHeaderTypeDef txHeader;
    uint8_t txData[8];
    txHeader.StdId = pdmParams.telemetryBaseId + CAN_TLM_L_OUTPUTS2;
    txHeader.IDE = CAN_ID_STD;
    txHeader.RTR = CAN_RTR_DATA;
    txHeader.DLC = 8;

    /*
     * Status Byte
     *
     * Bit0 = L3 enabled
     * Bit1 = L4 enabled
     *
     * Bit2 = L3 fault
     * Bit3 = L4 fault
     */

    uint8_t statusByte = 0;

    //Enabled bits
    if(profet_L3.enabled)
        statusByte |= (1 << 0);

    if(profet_L4.enabled)
        statusByte |= (1 << 1);

    //Fault bits
    if(CHANNEL_FAULTED(&profet_L3))
        statusByte |= (1 << 2);

    if(CHANNEL_FAULTED(&profet_L4))
        statusByte |= (1 << 3);

    txData[0] = statusByte;

    /*
     * Currents
     * Format = A x10
     */

    uint16_t l3Current =
        (uint16_t)((profet_L3.current_mA / 1000.0f) * 10.0f);

    uint16_t l4Current =
        (uint16_t)((profet_L4.current_mA / 1000.0f) * 10.0f);

    //L3 current
    txData[1] = l3Current & 0xFF;
    txData[2] = (l3Current >> 8) & 0xFF;

    //L4 current
    txData[3] = l4Current & 0xFF;
    txData[4] = (l4Current >> 8) & 0xFF;

    //Reserved
    txData[5] = 0;
    txData[6] = 0;
    txData[7] = 0;
    CAN_Transmit(&txHeader, txData);
}

////Send via can low2 output fault status (type of fault)
void CAN_SendLow2OutputsFaults(void)
{
    CAN_TxHeaderTypeDef txHeader;
    uint8_t txData[8] = {0};

    txHeader.StdId = pdmParams.telemetryBaseId + CAN_TLM_L2_FAULTS;
    txHeader.IDE = CAN_ID_STD;
    txHeader.RTR = CAN_RTR_DATA;
    txHeader.DLC = 8;

    //Fault types
    txData[0] = profet_L3.faultType;
    txData[1] = profet_L4.faultType;

    CAN_Transmit(&txHeader, txData);
}
