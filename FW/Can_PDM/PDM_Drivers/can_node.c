#include "can_node.h"
#include "main.h"
#include "can.h"                //hcan1 (CAN error counters)
#include "can_manager.h"        //CAN_Transmit
#include "can_update_proto.h"   //BusWrench protocol codes
#include "boot_layout.h"        //Shared RAM, slots, AppDesc_t
#include "app_desc.h"           //appDesc, version
#include "profet.h"             //profetChannels, Profet_SetState
#include "pdm_config.h"         //Pdm_Temp
#include "pdm_params.h"         //pdmParams
#include "params_access.h"      //PARAM_READ / WRITE / SAVE / RESET
#include "params_store.h"       //FRAM copies for DETAILS
#include "FreeRTOS.h"
#include "task.h"               //vTaskSuspendAll
#include <string.h>

/* ---------- Settings ---------- */
#define RX_QUEUE_SIZE           16u     //BusWrench sends one command at a time
#define HEARTBEAT_PERIOD_MS     1000u
#define IDENTIFY_TIME_MS        4000u
#define HEALTHY_TIME_MS         10000u  //Running this long = the firmware is fine
#define HW_REV                  'A'     //Hardware revision letter (INFO_A)

/* ============================================================================
 * RECEIVE QUEUE (same circular buffer as in the bootloader)
 * ============================================================================
 * Written by the CAN interrupt, read by CanNode_Process() in a task.
 */
typedef struct
{
    uint32_t id;
    uint8_t  len;
    uint8_t  data[8];
} NodeFrame_t;

static volatile NodeFrame_t rxQueue[RX_QUEUE_SIZE];
static volatile uint32_t rxHead = 0;    //Written by the interrupt
static volatile uint32_t rxTail = 0;    //Written by the task

static uint32_t lastHeartbeat = 0;
static uint32_t identifyStart = 0;
static volatile bool identifying = false;
static bool healthyReported = false;


/* ============================================================================
 * SMALL HELPERS
 * ============================================================================ */

//Sends one answer on 0x680 + node
static void Reply(const uint8_t *data, uint8_t len)
{
    CAN_TxHeaderTypeDef header = {0};
    uint8_t buffer[8] = {0};

    memcpy(buffer, data, len);
    header.StdId = CANUPD_ID_REPLY(Params_GetActiveNode());
    header.IDE = CAN_ID_STD;
    header.RTR = CAN_RTR_DATA;
    header.DLC = len;
    CAN_Transmit(&header, buffer);
}

static void Send_ActionAck(uint8_t cmd, uint8_t result)
{
    uint8_t d[3] = { CANUPD_MSG_ACTION_ACK, cmd, result };
    Reply(d, sizeof(d));
}

//Stops the other tasks, switches every output off and restarts the chip.
//The answer (if any) must already be queued: we wait until it has left.
static void Node_SafeReset(void)
{
    vTaskSuspendAll();      //No other task may switch an output on again

    for(uint8_t i = 0; i < NUM_Profet_OUTPUTS; i++)
    {
        Profet_SetState(profetChannels[i], false);
    }

    //Let the last frames leave (at most 100 ms). HAL_GetTick still runs: TIM6 interrupt.
    uint32_t start = HAL_GetTick();
    while(HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) < 3u && (HAL_GetTick() - start) < 100u)
    {
    }

    NVIC_SystemReset();
}

//Leaves a request for the bootloader in the shared RAM, then restarts
static void Node_RequestBootloader(uint32_t request)
{
    BOOT_SHARED->magic = BOOT_SHARED_MAGIC;
    BOOT_SHARED->request = request;
    Node_SafeReset();
}

//Is there a complete firmware in BACKUP? (the bootloader checks the CRC again)
static bool Node_BackupPresent(void)
{
    const SlotTrailer_t *t = (const SlotTrailer_t *)(BACKUP_ADDR + SLOT_MAX_IMAGE);
    return t->magic == SLOT_TRAILER_MAGIC;
}

//Size of a firmware without trailer (loaded with ST-Link): from the end of
//the slot back to the last word that is not erased
static uint32_t Node_TrimmedSize(uint32_t addr)
{
    const uint32_t *w = (const uint32_t *)addr;
    uint32_t words = SLOT_MAX_IMAGE / 4u;
    while(words > 0 && w[words - 1u] == 0xFFFFFFFFu)
    {
        words--;
    }
    return words * 4u;
}

//Month number from the __DATE__ text ("Dec 17 2026" -> 12)
static uint8_t Node_Month(const char *date)
{
    static const char names[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    for(uint8_t m = 0; m < 12; m++)
    {
        if(strncmp(date, &names[m * 3], 3) == 0)
        {
            return (uint8_t)(m + 1);
        }
    }
    return 0;
}

//Two digits of a text as a number ("17" -> 17, " 7" -> 7)
static uint8_t Node_TwoDigits(const char *s)
{
    uint8_t tens = (s[0] >= '0' && s[0] <= '9') ? (uint8_t)(s[0] - '0') : 0;
    return (uint8_t)(tens * 10 + (s[1] - '0'));
}


/* ============================================================================
 * ANSWERS
 * ============================================================================ */

//Heartbeat: 80 state major minor patch
static void Send_Heartbeat(void)
{
    uint8_t d[5] = { CANUPD_MSG_HEARTBEAT, BOOT_STATE_RUNNING,
                     FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH };
    Reply(d, sizeof(d));
}

//Answer to SCAN: INFO_A and INFO_B (same unique ID as the bootloader)
static void Send_Info(void)
{
    uint8_t a[6] = { CANUPD_MSG_INFO_A, CANUPD_CHIP_STM32, HW_REV,
                     FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH };
    Reply(a, sizeof(a));

    //12-byte factory serial number folded into 6 bytes (byte i XOR byte i+6)
    const uint8_t *uid = (const uint8_t *)UID_BASE;
    uint8_t b[7] = { CANUPD_MSG_INFO_B, 0, 0, 0, 0, 0, 0 };
    for(uint32_t i = 0; i < 6u; i++)
    {
        b[1u + i] = uid[i] ^ uid[i + 6u];
    }
    Reply(b, sizeof(b));
}

//One slot for the Details page: slot 0 = APP (running), slot 1 = BACKUP
static void Send_Slot(uint8_t slot)
{
    uint32_t addr = (slot == 0) ? APP_ADDR : BACKUP_ADDR;
    const SlotTrailer_t *t = (const SlotTrailer_t *)(addr + SLOT_MAX_IMAGE);
    const AppDesc_t *d = (const AppDesc_t *)(addr + APP_DESC_OFFSET);
    bool valid = (slot == 0) ? true : (t->magic == SLOT_TRAILER_MAGIC);
    uint8_t flags = 0;
    uint16_t usedKb = 0;

    if(slot == 0)
    {
        flags |= 0x01 | 0x02;   //Running now, starts at the next boot
    }
    if(valid)
    {
        flags |= 0x04;          //Valid image found
    }
    if(t->magic == SLOT_TRAILER_MAGIC)
    {
        usedKb = (uint16_t)((t->size + 1023u) / 1024u);                 //Written by the bootloader
    }
    else if(slot == 0)
    {
        usedKb = (uint16_t)((Node_TrimmedSize(addr) + 1023u) / 1024u);  //Loaded with ST-Link
    }

    //PART_A: slot, flags, address and size in units of 64 KB (offset from the flash start), used KB
    uint8_t a[7] = { CANUPD_MSG_PART_A, slot, flags,
                     (uint8_t)((addr - BOOT_ADDR) / 0x10000u), (uint8_t)(SLOT_SIZE / 0x10000u),
                     (uint8_t)(usedKb & 0xFFu), (uint8_t)(usedKb >> 8) };
    Reply(a, sizeof(a));

    //PART_B: slot, version of the firmware inside (0xFF = none)
    uint8_t b[5] = { CANUPD_MSG_PART_B, slot, 0xFF, 0xFF, 0xFF };
    if(valid && d->magic == APP_DESC_MAGIC)
    {
        b[2] = d->fwMajor;
        b[3] = d->fwMinor;
        b[4] = d->fwPatch;
    }
    Reply(b, sizeof(b));
}

//Answer to DETAILS: 7 frames
static void Send_Details(void)
{
    //DETAIL_A: uptime in seconds, reset reason, CAN TX and RX error counters
    uint32_t uptime = HAL_GetTick() / 1000u;
    uint32_t esr = hcan1.Instance->ESR;             //TEC bits 16..23, REC bits 24..31
    uint8_t a[8] = { CANUPD_MSG_DETAIL_A,
                     (uint8_t)uptime, (uint8_t)(uptime >> 8), (uint8_t)(uptime >> 16), (uint8_t)(uptime >> 24),
                     (uint8_t)BOOT_SHARED->resetReason,
                     (uint8_t)(esr >> 16), (uint8_t)(esr >> 24) };
    Reply(a, sizeof(a));

    //DETAIL_B: board temperature (int8), build date and time from the identity card
    float temp = Pdm_Temp;
    int8_t t8 = (temp > 127.0f) ? 127 : (temp < -127.0f) ? -127 : (int8_t)temp;
    const char *date = appDesc.buildDate;           //"Dec 17 2026"
    const char *time = appDesc.buildTime;           //"16:40:12"
    uint8_t b[7] = { CANUPD_MSG_DETAIL_B, (uint8_t)t8,
                     Node_TwoDigits(&date[9]),       //Year - 2000
                     Node_Month(date),
                     Node_TwoDigits(&date[4]),       //Day
                     Node_TwoDigits(&time[0]),       //Hour
                     Node_TwoDigits(&time[3]) };     //Minute
    Reply(b, sizeof(b));

    //DETAIL_C: git hash not available on the STM32 build
    uint8_t c[6] = { CANUPD_MSG_DETAIL_C, 0, 0, 0, 0, 0 };
    Reply(c, sizeof(c));

    //DETAIL_FRAM: state and save counter of the two parameter copies
    CopyState_t stA, stB;
    uint32_t seqA, seqB;
    Store_GetCopyInfo(0, &stA, &seqA);
    Store_GetCopyInfo(1, &stB, &seqB);
    if(seqA > 0xFFFFu) seqA = 0xFFFFu;          //Shown as 65535+: more than enough
    if(seqB > 0xFFFFu) seqB = 0xFFFFu;
    uint8_t f[8] = { CANUPD_MSG_DETAIL_FRAM, (uint8_t)stA, (uint8_t)stB, Store_GetCopyInUse(),
                     (uint8_t)seqA, (uint8_t)(seqA >> 8), (uint8_t)seqB, (uint8_t)(seqB >> 8) };
    Reply(f, sizeof(f));

    Send_Slot(0);
    Send_Slot(1);
}


/* ============================================================================
 * PARAMETERS (pdm_param_ids.h)
 * ============================================================================
 *   READ   30 param index           -> B0 param index 0 v0 v1 v2 v3
 *                                      or B1 30 param status (error)
 *   WRITE  31 param index 0 v0..v3  -> B1 31 param status
 *   SAVE   32                       -> B1 32 0 status
 *   RESET  33                       -> B1 33 0 status
 * A write works at once, in RAM; SAVE keeps it after a power loss.
 */
static void Send_ParamAck(uint8_t cmd, uint8_t param, uint8_t status)
{
    uint8_t d[4] = { CANUPD_MSG_PARAM_ACK, cmd, param, status };
    Reply(d, sizeof(d));
}

static void Node_ProcessParam(const NodeFrame_t *f)
{
    uint8_t cmd = f->data[0];
    uint8_t param = (f->len > 1u) ? f->data[1] : 0u;
    uint8_t index = (f->len > 2u) ? f->data[2] : 0u;
    uint32_t value = 0;
    uint8_t status;

    switch(cmd)
    {
        case CANUPD_CMD_PARAM_READ:
            if(f->len < 3u)
            {
                Send_ParamAck(cmd, param, CANUPD_ST_INVALID);
                break;
            }
            status = Params_Read(param, index, &value);
            if(status == CANUPD_ST_OK)
            {
                uint8_t d[8] = { CANUPD_MSG_PARAM_VALUE, param, index, 0,
                                 (uint8_t)value, (uint8_t)(value >> 8),
                                 (uint8_t)(value >> 16), (uint8_t)(value >> 24) };
                Reply(d, sizeof(d));
            }
            else
            {
                Send_ParamAck(cmd, param, status);
            }
            break;

        case CANUPD_CMD_PARAM_WRITE:
            if(f->len < 8u)
            {
                Send_ParamAck(cmd, param, CANUPD_ST_INVALID);
                break;
            }
            value = (uint32_t)f->data[4] | ((uint32_t)f->data[5] << 8) |
                    ((uint32_t)f->data[6] << 16) | ((uint32_t)f->data[7] << 24);
            Send_ParamAck(cmd, param, Params_Write(param, index, value));
            break;

        case CANUPD_CMD_PARAM_SAVE:
            Send_ParamAck(cmd, 0, Params_SaveAll());
            break;

        case CANUPD_CMD_PARAM_RESET:
            Send_ParamAck(cmd, 0, Params_FactoryReset());
            break;

        default:
            break;
    }
}


/* ============================================================================
 * ONE RECEIVED FRAME
 * ============================================================================ */

static void Node_ProcessFrame(const NodeFrame_t *f)
{
    //0x600 = to all boards: only SCAN
    if(f->id == CANUPD_ID_BROADCAST)
    {
        if(f->len >= 1u && f->data[0] == CANUPD_CMD_SCAN)
        {
            Send_Info();
        }
        return;
    }

    //Only commands for this node (file data is handled by the bootloader)
    if(f->id != CANUPD_ID_CMD(Params_GetActiveNode()) || f->len == 0)
    {
        return;
    }

    switch(f->data[0])
    {
        case CANUPD_CMD_SCAN:
            Send_Info();
            break;

        case CANUPD_CMD_ENTER_BOOT:
            //No answer here: the bootloader sends BOOT_ACK after the reset
            Node_RequestBootloader(BOOT_REQ_UPDATE);
            break;

        case CANUPD_CMD_DETAILS:
            Send_Details();
            break;

        case CANUPD_CMD_REBOOT:
            Send_ActionAck(CANUPD_CMD_REBOOT, CANUPD_ACT_OK);
            Node_SafeReset();
            break;

        case CANUPD_CMD_IDENTIFY:
            identifyStart = HAL_GetTick();
            identifying = true;
            Send_ActionAck(CANUPD_CMD_IDENTIFY, CANUPD_ACT_OK);
            break;

        case CANUPD_CMD_ROLLBACK:
            if(!Node_BackupPresent())
            {
                Send_ActionAck(CANUPD_CMD_ROLLBACK, CANUPD_ACT_FAILED);
                break;
            }
            Send_ActionAck(CANUPD_CMD_ROLLBACK, CANUPD_ACT_OK);
            Node_RequestBootloader(BOOT_REQ_ROLLBACK);
            break;

        case CANUPD_CMD_PARAM_READ:
        case CANUPD_CMD_PARAM_WRITE:
        case CANUPD_CMD_PARAM_SAVE:
        case CANUPD_CMD_PARAM_RESET:
            Node_ProcessParam(f);
            break;

        default:
            break;      //BEGIN, CRC, BLOCK_END, FINISH, ABORT: only in the bootloader
    }
}


/* ============================================================================
 * PUBLIC FUNCTIONS
 * ============================================================================ */

//CAN RX interrupt: copy the frame into the queue, nothing else
void CanNode_OnFrame(uint32_t stdId, const uint8_t *data, uint8_t len)
{
    uint32_t next = (rxHead + 1u) % RX_QUEUE_SIZE;
    if(next == rxTail)
    {
        return;     //Queue full: frame dropped
    }

    rxQueue[rxHead].id = stdId;
    rxQueue[rxHead].len = (len > 8u) ? 8u : len;
    for(uint32_t i = 0; i < 8u; i++)
    {
        rxQueue[rxHead].data[i] = data[i];
    }
    rxHead = next;
}

//Every 100 ms from the telemetry task
void CanNode_Process(void)
{
    //Tell the bootloader our node (it cannot read the FRAM). It is the node in
    //use now: after ENTER_BOOT the bootloader answers BusWrench with the same one.
    uint8_t node = Params_GetActiveNode();
    BOOT_SHARED->nodeId = node;
    BOOT_SHARED->nodeIdCheck = (uint8_t)~node;
    BOOT_SHARED->canBitrate = CAN_Manager_GetCanCode();

    //Frames received from BusWrench
    while(rxTail != rxHead)
    {
        NodeFrame_t f;
        f.id = rxQueue[rxTail].id;
        f.len = rxQueue[rxTail].len;
        for(uint32_t i = 0; i < 8u; i++)
        {
            f.data[i] = rxQueue[rxTail].data[i];
        }
        rxTail = (rxTail + 1u) % RX_QUEUE_SIZE;

        Node_ProcessFrame(&f);
    }

    //Read the time AFTER the frames: IDENTIFY sets identifyStart. With the
    //time read before, "now - identifyStart" would be negative, i.e. a huge
    //unsigned number, and IDENTIFY would stop at once.
    uint32_t now = HAL_GetTick();

    //Heartbeat every second
    if((now - lastHeartbeat) >= HEARTBEAT_PERIOD_MS)
    {
        lastHeartbeat = now;
        Send_Heartbeat();
    }

    //End of IDENTIFY
    if(identifying && (now - identifyStart) >= IDENTIFY_TIME_MS)
    {
        identifying = false;
    }

    //10 s without a crash: tell the bootloader the firmware is fine
    if(!healthyReported && now >= HEALTHY_TIME_MS)
    {
        BOOT_SHARED->crashCount = 0;
        healthyReported = true;
    }
}

bool CanNode_IsIdentifying(void)
{
    return identifying;
}
