#include "boot_can.h"   //Our functions (file 5)
#include "main.h"       //HAL
#include "can.h"        //hcan1, created by CubeMX
#include "boot_layout.h" //Shared RAM: CAN speed of the firmware
#include <string.h>     //memcpy

#define RX_QUEUE_SIZE       64u     //Frames the queue can hold
#define TX_TIMEOUT_MS       10u     //Max wait for a free TX mailbox

/*
 * ============================================================================
 * RECEIVE QUEUE (circular buffer)
 * ============================================================================
 *
 * 64 places in a ring. The interrupt writes at rxHead, the main loop reads at
 * rxTail; both go back to 0 after the last place.
 *   rxHead == rxTail       -> queue empty
 *   rxHead + 1 == rxTail   -> queue full
 * Only the interrupt changes rxHead and only the main loop changes rxTail,
 * so the two never disturb each other.
 */
static volatile BootCanFrame_t rxQueue[RX_QUEUE_SIZE];
static volatile uint32_t rxHead = 0;    //Next free place (written by the interrupt)
static volatile uint32_t rxTail = 0;    //Next frame to read (written by the main loop)

volatile bool bootCanTxActivity = false;
volatile bool bootCanRxActivity = false;


/*
 * ============================================================================
 * START / STOP
 * ============================================================================
 */

bool BootCan_Start(void)
{
    CAN_FilterTypeDef filter = {0};

    //Same speed as the firmware that sent us here (ENTER_BOOT, crash). At power
    //on the shared RAM is cleared and the default speed (250 kbit/s) is used.
    uint8_t code = BOOT_CAN_CODE_DEFAULT;
    if(BOOT_SHARED->magic == BOOT_SHARED_MAGIC && BOOT_CAN_CODE_VALID(BOOT_SHARED->canBitrate))
    {
        code = BOOT_SHARED->canBitrate;
    }
    if(hcan1.Init.Prescaler != BOOT_CAN_PRESCALER(code))
    {
        hcan1.Init.Prescaler = BOOT_CAN_PRESCALER(code);
        if(HAL_CAN_Init(&hcan1) != HAL_OK)      //Not started yet: only the timing changes
        {
            return false;
        }
    }

    /*
     * Accept only standard frames with ID 0x600 ... 0x7FF.
     *
     * Mask mode: the MASK says which bits are checked, the ID says which value
     * they must have. 0x600 = 110 0000 0000 in binary: only the two highest
     * bits of the ID are checked, and they must be 1 -> 0x600 ... 0x7FF pass.
     *
     * In the 32-bit filter register the standard ID sits in bits 31..21, so it
     * is shifted left by 5 in the "High" half (bits 31..16). In the "Low" half,
     * bit 2 is IDE (extended frame): the mask CAN_ID_EXT checks it, and the ID
     * wants it 0 -> extended frames (keypad, J1939) are dropped.
     */
    filter.FilterBank = 0;                          //First of the 28 filter banks
    filter.FilterFIFOAssignment = CAN_FILTER_FIFO0; //Accepted frames go to FIFO 0
    filter.FilterScale = CAN_FILTERSCALE_32BIT;     //One 32-bit ID + mask
    filter.FilterMode = CAN_FILTERMODE_IDMASK;      //ID + mask (not a list of IDs)
    filter.FilterIdHigh = (uint16_t)(0x600u << 5);
    filter.FilterIdLow = 0;                         //IDE = 0: standard frame
    filter.FilterMaskIdHigh = (uint16_t)(0x600u << 5);
    filter.FilterMaskIdLow = CAN_ID_EXT;            //Check the IDE bit
    filter.FilterActivation = ENABLE;
    filter.SlaveStartFilterBank = 14;               //Banks 0..13 for CAN1 (default split)

    if(HAL_CAN_ConfigFilter(&hcan1, &filter) != HAL_OK)
    {
        return false;
    }
    if(HAL_CAN_Start(&hcan1) != HAL_OK)             //Join the bus
    {
        return false;
    }
    //Interrupt "a frame is waiting in FIFO 0" -> HAL_CAN_RxFifo0MsgPendingCallback()
    return HAL_CAN_ActivateNotification(&hcan1, CAN_IT_RX_FIFO0_MSG_PENDING) == HAL_OK;
}

void BootCan_Stop(void)
{
    HAL_CAN_DeactivateNotification(&hcan1, CAN_IT_RX_FIFO0_MSG_PENDING);   //No more interrupts
    HAL_CAN_Stop(&hcan1);                                                   //Leave the bus
    HAL_CAN_DeInit(&hcan1);     //Clock, pins and interrupt off (HAL_CAN_MspDeInit in can.c)
}


/*
 * ============================================================================
 * RECEIVE
 * ============================================================================
 */

//Called by the HAL (from CAN1_RX0_IRQHandler) when a frame is in FIFO 0.
//Keep it short: copy the frames into the queue and leave.
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    CAN_RxHeaderTypeDef header;
    uint8_t data[8];

    //Empty the hardware FIFO (up to 3 frames) into the queue
    while(HAL_CAN_GetRxFifoFillLevel(hcan, CAN_RX_FIFO0) > 0)
    {
        if(HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, &header, data) != HAL_OK)
        {
            break;
        }

        //Only standard data frames (no extended, no remote request)
        if(header.IDE != CAN_ID_STD || header.RTR != CAN_RTR_DATA)
        {
            continue;
        }

        uint32_t next = (rxHead + 1u) % RX_QUEUE_SIZE;     //After 63 comes 0
        if(next == rxTail)
        {
            continue;   //Queue full: frame dropped (the PC will resend the block)
        }

        rxQueue[rxHead].id = header.StdId;
        rxQueue[rxHead].len = (uint8_t)((header.DLC > 8u) ? 8u : header.DLC);
        for(uint32_t i = 0; i < 8u; i++)
        {
            rxQueue[rxHead].data[i] = data[i];
        }
        rxHead = next;  //Moved last: the frame is visible only when it is complete
    }

    bootCanRxActivity = true;
}

//Next frame of the queue, false if the queue is empty
bool BootCan_Receive(BootCanFrame_t *frame)
{
    if(rxTail == rxHead)
    {
        return false;   //Nothing waiting
    }

    frame->id = rxQueue[rxTail].id;
    frame->len = rxQueue[rxTail].len;
    for(uint32_t i = 0; i < 8u; i++)
    {
        frame->data[i] = rxQueue[rxTail].data[i];
    }
    rxTail = (rxTail + 1u) % RX_QUEUE_SIZE;     //Place free again for the interrupt
    return true;
}


/*
 * ============================================================================
 * TRANSMIT
 * ============================================================================
 */

//Sends one standard frame. Same idea as CAN_Transmit() in the PDM firmware:
//never wait forever for a free mailbox.
bool BootCan_Send(uint32_t id, const uint8_t *data, uint8_t len)
{
    CAN_TxHeaderTypeDef header = {0};
    uint8_t buffer[8] = {0};
    uint32_t mailbox;
    uint32_t start = HAL_GetTick();

    if(len > 8u)
    {
        len = 8u;       //A classic CAN frame has at most 8 data bytes
    }
    memcpy(buffer, data, len);

    header.StdId = id;                      //11-bit ID
    header.IDE = CAN_ID_STD;                //Standard frame
    header.RTR = CAN_RTR_DATA;              //Data frame
    header.DLC = len;                       //Number of bytes
    header.TransmitGlobalTime = DISABLE;

    //Wait for one of the 3 TX mailboxes, at most TX_TIMEOUT_MS
    while(HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) == 0)
    {
        if((HAL_GetTick() - start) >= TX_TIMEOUT_MS)
        {
            //Nobody takes our frames (no PC on the bus): drop the old ones
            HAL_CAN_AbortTxRequest(&hcan1, CAN_TX_MAILBOX0 | CAN_TX_MAILBOX1 | CAN_TX_MAILBOX2);
            return false;
        }
    }

    if(HAL_CAN_AddTxMessage(&hcan1, &header, buffer, &mailbox) != HAL_OK)
    {
        return false;
    }

    bootCanTxActivity = true;
    return true;
}

//Waits until all 3 mailboxes are free (every frame sent), at most timeoutMs.
//Used before a reset, so the last answer really reaches BusWrench.
void BootCan_WaitTxDone(uint32_t timeoutMs)
{
    uint32_t start = HAL_GetTick();

    while(HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) < 3u)
    {
        if((HAL_GetTick() - start) >= timeoutMs)
        {
            break;
        }
    }
}
