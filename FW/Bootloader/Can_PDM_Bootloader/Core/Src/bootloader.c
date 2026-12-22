#include "bootloader.h"         //Bootloader_Run
#include "main.h"               //HAL, GPIO, NVIC, SCB, SysTick
#include "boot_layout.h"        //Flash map, shared RAM
#include "boot_flash.h"         //CRC, slot checks, install
#include "boot_can.h"           //CAN queue and transmit
#include "can_update_proto.h"   //BusWrench protocol codes
#include <string.h>             //memcpy, strncmp

/*
 * ============================================================================
 * WHAT HAPPENS AT EVERY START
 * ============================================================================
 *
 *  1. All PDM outputs are set low (PROFET off).
 *  2. Why did we restart? Watchdog resets in a row are counted.
 *  3. Did the firmware ask for something before the reset?
 *       - ROLLBACK: the previous firmware is copied back into APP.
 *       - UPDATE:   stay here (step 5).
 *  4. No request: if APP holds a firmware, start it. If APP is broken, it is
 *     first repaired from DOWNLOAD or BACKUP.
 *  5. Otherwise stay in the bootloader: heartbeat on the CAN bus, wait for
 *     BusWrench (SCAN, ENTER_BOOT, BEGIN, CRC, data blocks, FINISH).
 *
 * When the bootloader was entered on request and nothing happens for 30 s
 * (or an update is cancelled), it goes back to the firmware: a PC that is
 * closed in the middle never leaves the car without its PDM.
 */


/* ============================================================================
 * SETTINGS
 * ============================================================================ */

#define REQUEST_TIMEOUT_MS      30000u  //After ENTER_BOOT: back to the firmware if no update starts
#define TRANSFER_TIMEOUT_MS     10000u  //During an update: cancel if no frame arrives
#define HEARTBEAT_PERIOD_MS     1000u   //One heartbeat every second
#define IDENTIFY_TIME_MS        4000u   //IDENTIFY: LEDs blink fast for 4 s
#define HW_REV                  'A'     //Hardware revision letter (INFO_A), shown as REV_A

/* ---------- PDM pins that must be low while the bootloader runs ---------- */
/*  PROFET enables: H1 PB14, H2 PB15, H3 PC6, M1 PC7, M2 PC8,
 *                  L1 PB2,  L2 PB0,  L3 PB10, L4 PC9
 *  PROFET diagnosis select: L1/L2 PB1, L3/L4 PA8
 *  Status output PD2, CAN LEDs TX PB12 / RX PB13
 *  (same pins as in the .ioc of the PDM firmware) */
#define OUT_PINS_A      (GPIO_PIN_8)
#define OUT_PINS_B      (GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_10 | GPIO_PIN_14 | GPIO_PIN_15)
#define OUT_PINS_C      (GPIO_PIN_6 | GPIO_PIN_7 | GPIO_PIN_8 | GPIO_PIN_9)
#define OUT_PINS_D      (GPIO_PIN_2)
#define LED_TX_PIN      GPIO_PIN_12     //GPIOB
#define LED_RX_PIN      GPIO_PIN_13     //GPIOB


/* ============================================================================
 * STATE
 * ============================================================================ */

//Why we are in the bootloader
typedef enum
{
    MODE_REQUESTED = 0,     //The firmware asked for an update (ENTER_BOOT from BusWrench)
    MODE_CRASHED,           //The firmware kept crashing: not started again
    MODE_NO_FIRMWARE        //Nothing to start
} BootMode_t;

//Where we are in an update
typedef enum
{
    UPD_IDLE = 0,           //No update running
    UPD_WAIT_CRC,           //BEGIN received, the CRC frame comes next
    UPD_RECEIVING           //DOWNLOAD erased, data blocks arriving
} UpdPhase_t;

//All the variables of the bootloader in one place
static struct
{
    BootMode_t mode;
    uint8_t node;                   //Our node ID: commands arrive on 0x600 + node

    UpdPhase_t phase;
    uint32_t totalSize;             //File size announced by BEGIN
    uint32_t expectedCrc;           //CRC announced by the CRC command
    uint32_t runningCrc;            //CRC state of the bytes written so far
    uint32_t written;               //Bytes already written in DOWNLOAD
    uint16_t nextBlock;             //Number of the block we expect
    uint8_t buf[CANUPD_BLOCK_SIZE]; //Data of the current block (256 bytes)
    uint16_t bufLen;                //Bytes collected in buf
    bool overflow;                  //More than 256 bytes arrived: block must be resent

    uint32_t lastActivity;          //HAL_GetTick() of the last update command or data frame
    uint32_t identifyStart;         //HAL_GetTick() when IDENTIFY started
    bool identifying;
} boot;

//Entry point of the firmware. Static (not a local variable): the stack is
//replaced just before the jump, and a local variable lives on the stack.
static void (*appEntry)(void);


/* ============================================================================
 * SMALL HELPERS
 * ============================================================================ */

//Little endian: the lowest byte comes first (0x03E8 travels as E8 03)
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

//Sends an answer to BusWrench on 0x680 + node
static void Reply(const uint8_t *data, uint8_t len)
{
    BootCan_Send(CANUPD_ID_REPLY(boot.node), data, len);
}

//Answer of 2 bytes: message code + status (BEGIN_ACK, FINISH_ACK, BOOT_ACK)
static void ReplyStatus(uint8_t msg, uint8_t status)
{
    uint8_t d[2] = { msg, status };
    Reply(d, sizeof(d));
}

//Restart the chip, after the last answer has left
static void Restart(void)
{
    BootCan_WaitTxDone(100);
    HAL_Delay(20);
    NVIC_SystemReset();
}


/* ============================================================================
 * START-UP
 * ============================================================================ */

//All PDM outputs low: no load is ever switched on by the bootloader
static void Board_SafeOutputs(void)
{
    GPIO_InitTypeDef gpio = {0};

    //A GPIO port works only with its clock on
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();

    //Level first, then the pin becomes an output: it starts low, no glitch
    HAL_GPIO_WritePin(GPIOA, OUT_PINS_A, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, OUT_PINS_B | LED_TX_PIN | LED_RX_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOC, OUT_PINS_C, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOD, OUT_PINS_D, GPIO_PIN_RESET);

    gpio.Mode = GPIO_MODE_OUTPUT_PP;        //Push-pull output
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;

    gpio.Pin = OUT_PINS_A;                           HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = OUT_PINS_B | LED_TX_PIN | LED_RX_PIN; HAL_GPIO_Init(GPIOB, &gpio);
    gpio.Pin = OUT_PINS_C;                           HAL_GPIO_Init(GPIOC, &gpio);
    gpio.Pin = OUT_PINS_D;                           HAL_GPIO_Init(GPIOD, &gpio);
}

//Reads why the chip restarted, updates the shared RAM and returns the request
static uint32_t Boot_ReadSharedState(void)
{
    volatile BootShared_t *sh = BOOT_SHARED;
    uint32_t reason;
    uint32_t request;

    //The RCC remembers the cause of the last reset in its flags
    if(__HAL_RCC_GET_FLAG(RCC_FLAG_IWDGRST) || __HAL_RCC_GET_FLAG(RCC_FLAG_WWDGRST))
        reason = CANUPD_RST_WATCHDOG;
    else if(__HAL_RCC_GET_FLAG(RCC_FLAG_PORRST))
        reason = CANUPD_RST_POWERON;            //At power on POR and BOR are both set
    else if(__HAL_RCC_GET_FLAG(RCC_FLAG_BORRST))
        reason = CANUPD_RST_BROWNOUT;           //Supply dropped too low
    else if(__HAL_RCC_GET_FLAG(RCC_FLAG_SFTRST))
        reason = CANUPD_RST_SOFTWARE;           //NVIC_SystemReset()
    else if(__HAL_RCC_GET_FLAG(RCC_FLAG_PINRST))
        reason = CANUPD_RST_EXTERNAL;           //Reset pin (ST-Link, button)
    else
        reason = CANUPD_RST_OTHER;

    __HAL_RCC_CLEAR_RESET_FLAGS();              //Otherwise they stay set at the next reset

    //After a power loss the RAM content is random: start clean
    if(sh->magic != BOOT_SHARED_MAGIC || reason == CANUPD_RST_POWERON || reason == CANUPD_RST_BROWNOUT)
    {
        sh->magic = BOOT_SHARED_MAGIC;
        sh->request = BOOT_REQ_NONE;
        sh->crashCount = 0;
        sh->nodeId = 0;             //Unknown until the firmware writes it
        sh->nodeIdCheck = 0;
        sh->canBitrate = 0;         //Default speed until the firmware writes its own
    }

    //One more watchdog reset in a row
    if(reason == CANUPD_RST_WATCHDOG && sh->crashCount < 255u)
    {
        sh->crashCount++;
    }

    sh->resetReason = reason;       //The firmware sends it to BusWrench (DETAIL_A)

    request = sh->request;
    sh->request = BOOT_REQ_NONE;    //A request is used only once
    return request;
}

//Node ID, in this order:
//  1. written by the firmware in the shared RAM (firmware with the node in the FRAM)
//  2. from the descriptor of a firmware in flash (APP, then DOWNLOAD, then BACKUP)
//  3. rescue node 0x7F
static uint8_t Boot_ChooseNode(void)
{
    const uint32_t slots[3] = { APP_ADDR, DOWNLOAD_ADDR, BACKUP_ADDR };
    uint8_t shared = BOOT_SHARED->nodeId;

    if(BOOT_SHARED->magic == BOOT_SHARED_MAGIC &&
       BOOT_SHARED->nodeIdCheck == (uint8_t)~shared &&
       shared >= 1u && shared < BOOT_RESCUE_NODE)
    {
        return shared;
    }

    for(uint32_t i = 0; i < 3u; i++)
    {
        //APP may also be a firmware loaded with ST-Link; the others must be complete
        bool usable = (i == 0) ? Slot_IsRunnable(slots[i]) : (Slot_Check(slots[i]) == SLOT_VALID);
        const AppDesc_t *d = Slot_GetDesc(slots[i]);
        if(usable && d != NULL && d->nodeId >= 1u && d->nodeId <= 0x7Fu)
        {
            return d->nodeId;
        }
    }
    return BOOT_RESCUE_NODE;        //No firmware tells who we are: 0x7F
}

//Stops everything the bootloader started and jumps to the PDM firmware.
//The firmware must find the chip as after a real reset.
static void Boot_JumpToApp(void)
{
    //Word 0 = stack pointer, word 1 = Reset_Handler of the firmware
    uint32_t appStack = *(volatile const uint32_t *)APP_ADDR;
    appEntry = (void (*)(void))(*(volatile const uint32_t *)(APP_ADDR + 4u));

    BootCan_Stop();                 //CAN off: the firmware sets it up again
    HAL_RCC_DeInit();               //Back to the internal 16 MHz clock, as after a reset

    //SysTick (HAL_GetTick) off
    SysTick->CTRL = 0;
    SysTick->LOAD = 0;
    SysTick->VAL = 0;

    //All interrupts off, nothing pending
    __disable_irq();
    for(uint32_t i = 0; i < 8u; i++)
    {
        NVIC->ICER[i] = 0xFFFFFFFFu;
        NVIC->ICPR[i] = 0xFFFFFFFFu;
    }

    SCB->VTOR = APP_ADDR;           //From now on interrupts use the table of the firmware
    __DSB();                        //Make sure the write is done before going on
    __ISB();

    __set_MSP(appStack);            //Stack of the firmware
    __enable_irq();                 //As after a reset: the firmware expects interrupts enabled
    appEntry();                     //Jump to Reset_Handler of the firmware

    while(1) { }                    //Never reached
}


/* ============================================================================
 * ANSWERS TO BUSWRENCH
 * ============================================================================ */

//Version of the firmware in APP (0xFF 0xFF 0xFF = none)
static void Boot_AppVersion(uint8_t v[3])
{
    const AppDesc_t *d = Slot_GetDesc(APP_ADDR);

    if(Slot_IsRunnable(APP_ADDR) && d != NULL)
    {
        v[0] = d->fwMajor;
        v[1] = d->fwMinor;
        v[2] = d->fwPatch;
    }
    else
    {
        v[0] = v[1] = v[2] = 0xFFu;
    }
}

//Heartbeat: 80 state major minor patch, every second
static void Send_Heartbeat(void)
{
    uint8_t v[3];
    uint8_t state;

    if(boot.phase != UPD_IDLE)                  state = BOOT_STATE_UPDATING;
    else if(boot.mode == MODE_REQUESTED)        state = BOOT_STATE_WAITING;
    else if(boot.mode == MODE_CRASHED)          state = BOOT_STATE_CRASHED;
    else                                        state = BOOT_STATE_NO_FIRMWARE;

    Boot_AppVersion(v);
    uint8_t d[5] = { CANUPD_MSG_HEARTBEAT, state, v[0], v[1], v[2] };
    Reply(d, sizeof(d));
}

//Answer to SCAN: INFO_A (chip, hardware, firmware version) and INFO_B (unique ID)
static void Send_Info(void)
{
    uint8_t v[3];
    Boot_AppVersion(v);

    uint8_t a[6] = { CANUPD_MSG_INFO_A, CANUPD_CHIP_STM32, HW_REV, v[0], v[1], v[2] };
    Reply(a, sizeof(a));

    //Every STM32 has a 12-byte serial number written at the factory (UID_BASE).
    //The protocol has room for 6: byte i is mixed (XOR) with byte i+6.
    const uint8_t *uid = (const uint8_t *)UID_BASE;
    uint8_t b[7] = { CANUPD_MSG_INFO_B, 0, 0, 0, 0, 0, 0 };
    for(uint32_t i = 0; i < 6u; i++)
    {
        b[1u + i] = uid[i] ^ uid[i + 6u];
    }
    Reply(b, sizeof(b));
}

//Answer to REBOOT, IDENTIFY, ROLLBACK: A5 command result
static void Send_ActionAck(uint8_t cmd, uint8_t result)
{
    uint8_t d[3] = { CANUPD_MSG_ACTION_ACK, cmd, result };
    Reply(d, sizeof(d));
}

//Answer to BLOCK_END: 92 block(2 bytes) status
static void Send_BlockAck(uint16_t block, uint8_t status)
{
    uint8_t d[4] = { CANUPD_MSG_BLOCK_ACK, (uint8_t)(block & 0xFFu), (uint8_t)(block >> 8), status };
    Reply(d, sizeof(d));
}


/* ============================================================================
 * LEAVING THE BOOTLOADER
 * ============================================================================ */

//After a cancelled or timed-out update: back to the firmware, if we came from it
static void Boot_LeaveIfPossible(void)
{
    if(boot.mode == MODE_REQUESTED && Slot_IsRunnable(APP_ADDR))
    {
        Restart();      //The next start finds no request and runs the firmware
    }
}

//Forget the update in progress
static void Upd_Cancel(void)
{
    boot.phase = UPD_IDLE;
    boot.bufLen = 0;
    boot.overflow = false;
}


/* ============================================================================
 * UPDATE: BEGIN, CRC, DATA, BLOCK_END, FINISH
 * ============================================================================ */

//BEGIN: 10 size(4 bytes)
static void On_Begin(const BootCanFrame_t *f)
{
    if(f->len < 5u)
    {
        return;
    }

    Upd_Cancel();                       //A new BEGIN always starts from zero
    uint32_t size = rd32(&f->data[1]);

    if(size < 8u)
    {
        ReplyStatus(CANUPD_MSG_BEGIN_ACK, CANUPD_ST_INVALID);
        return;
    }
    if(size > SLOT_MAX_IMAGE)
    {
        ReplyStatus(CANUPD_MSG_BEGIN_ACK, CANUPD_ST_TOO_BIG);
        return;
    }

    boot.totalSize = size;
    boot.phase = UPD_WAIT_CRC;          //The CRC frame follows immediately
}

//CRC: 11 crc(4 bytes) -> erase DOWNLOAD, then BEGIN_ACK
static void On_Crc(const BootCanFrame_t *f)
{
    if(boot.phase != UPD_WAIT_CRC || f->len < 5u)
    {
        return;
    }

    boot.expectedCrc = rd32(&f->data[1]);

    //Erase DOWNLOAD: 1..2 s, the PC waits up to 15 s
    if(!Flash_EraseSector(DOWNLOAD_SECTOR))
    {
        Upd_Cancel();
        ReplyStatus(CANUPD_MSG_BEGIN_ACK, CANUPD_ST_FLASH);
        return;
    }

    boot.written = 0;
    boot.nextBlock = 0;
    boot.runningCrc = CRC32_START;
    boot.bufLen = 0;
    boot.overflow = false;
    boot.phase = UPD_RECEIVING;
    ReplyStatus(CANUPD_MSG_BEGIN_ACK, CANUPD_ST_OK);
}

//Data frame (ID 0x700 + node): collected in the block buffer, no answer here
static void On_Data(const BootCanFrame_t *f)
{
    if(boot.phase != UPD_RECEIVING)
    {
        return;
    }

    if(boot.bufLen + f->len > CANUPD_BLOCK_SIZE)
    {
        boot.overflow = true;           //Too much data: this block will be asked again
        return;
    }
    memcpy(&boot.buf[boot.bufLen], f->data, f->len);
    boot.bufLen += f->len;
}

//BLOCK_END: 12 block(2 bytes) length(2 bytes)
static void On_BlockEnd(const BootCanFrame_t *f)
{
    if(boot.phase != UPD_RECEIVING || f->len < 5u)
    {
        return;
    }

    uint16_t block = rd16(&f->data[1]);
    uint16_t len = rd16(&f->data[3]);

    //Case 1 - repeated block (our answer was lost): confirm again, do not write twice
    if(boot.nextBlock > 0 && block == (uint16_t)(boot.nextBlock - 1u))
    {
        boot.bufLen = 0;
        boot.overflow = false;
        Send_BlockAck(block, CANUPD_ST_OK);
        return;
    }

    //Case 2 - wrong block, missing frames or too much data: ask the PC to send it again
    if(block != boot.nextBlock || boot.overflow || len == 0 ||
       len != boot.bufLen || (boot.written + len) > boot.totalSize)
    {
        boot.bufLen = 0;
        boot.overflow = false;
        Send_BlockAck(block, CANUPD_ST_RETRY);
        return;
    }

    //Case 3 - block is correct: write it into DOWNLOAD
    if(!Flash_Write(DOWNLOAD_ADDR + boot.written, boot.buf, len))
    {
        Upd_Cancel();
        Send_BlockAck(block, CANUPD_ST_FLASH);
        return;
    }

    boot.runningCrc = Crc32_Update(boot.runningCrc, boot.buf, len);
    boot.written += len;
    boot.nextBlock++;
    boot.bufLen = 0;
    Send_BlockAck(block, CANUPD_ST_OK);
}

//Is the received file a CAN_PDM firmware for this board?
static bool Upd_ImageAccepted(void)
{
    //Linked for APP_ADDR (stack pointer and reset vector)
    if(!Slot_VectorsOk(DOWNLOAD_ADDR))
    {
        return false;
    }

    //Descriptor present, inside the file, with the right project name
    if(boot.totalSize < (APP_DESC_OFFSET + sizeof(AppDesc_t)))
    {
        return false;
    }
    const AppDesc_t *d = Slot_GetDesc(DOWNLOAD_ADDR);
    if(d == NULL || strncmp(d->project, APP_PROJECT_NAME, sizeof(d->project)) != 0)
    {
        return false;
    }

    //A PDM_2 firmware must not go into PDM_1 (and the other way round)
    if(boot.node != BOOT_RESCUE_NODE && d->nodeId != 0 && d->nodeId != boot.node)
    {
        return false;
    }

    return true;
}

//FINISH: 13 -> check, install, FINISH_ACK, restart
static void On_Finish(void)
{
    if(boot.phase != UPD_RECEIVING)
    {
        ReplyStatus(CANUPD_MSG_FINISH_ACK, CANUPD_ST_INVALID);
        return;
    }

    //All bytes received, CRC equal to the one announced, right kind of file?
    if(boot.written != boot.totalSize ||
       Crc32_Final(boot.runningCrc) != boot.expectedCrc ||
       !Upd_ImageAccepted())
    {
        Upd_Cancel();
        ReplyStatus(CANUPD_MSG_FINISH_ACK, CANUPD_ST_INVALID);
        return;
    }

    //DOWNLOAD becomes a complete image: from now on even a power loss is safe
    if(!Slot_WriteTrailer(DOWNLOAD_ADDR, boot.totalSize, boot.expectedCrc))
    {
        Upd_Cancel();
        ReplyStatus(CANUPD_MSG_FINISH_ACK, CANUPD_ST_FLASH);
        return;
    }

    //Old firmware -> BACKUP, new firmware -> APP (a few seconds, the PC waits 10 s)
    if(!Boot_Install())
    {
        Upd_Cancel();
        ReplyStatus(CANUPD_MSG_FINISH_ACK, CANUPD_ST_FLASH);
        return;
    }

    Upd_Cancel();
    BOOT_SHARED->crashCount = 0;    //New firmware: give it a clean start
    ReplyStatus(CANUPD_MSG_FINISH_ACK, CANUPD_ST_OK);
    Restart();                      //The next start runs the new firmware
}


/* ============================================================================
 * ACTIONS: ROLLBACK (REBOOT and IDENTIFY are in Boot_ProcessFrame)
 * ============================================================================ */

static void On_Rollback(void)
{
    if(Slot_Check(BACKUP_ADDR) != SLOT_VALID)
    {
        Send_ActionAck(CANUPD_CMD_ROLLBACK, CANUPD_ACT_FAILED);    //No previous firmware
        return;
    }

    Upd_Cancel();
    if(!Boot_Rollback())
    {
        Send_ActionAck(CANUPD_CMD_ROLLBACK, CANUPD_ACT_FAILED);
        return;
    }

    BOOT_SHARED->crashCount = 0;
    Send_ActionAck(CANUPD_CMD_ROLLBACK, CANUPD_ACT_OK);
    Restart();
}


/* ============================================================================
 * ONE RECEIVED FRAME
 * ============================================================================ */

static void Boot_ProcessFrame(const BootCanFrame_t *f)
{
    //0x600 = to all boards: only SCAN is accepted
    if(f->id == CANUPD_ID_BROADCAST)
    {
        if(f->len >= 1u && f->data[0] == CANUPD_CMD_SCAN)
        {
            Send_Info();
        }
        return;
    }

    //0x700 + node = file data
    if(f->id == CANUPD_ID_DATA(boot.node))
    {
        boot.lastActivity = HAL_GetTick();
        On_Data(f);
        return;
    }

    //0x600 + node = a command for us; anything else is not for us
    if(f->id != CANUPD_ID_CMD(boot.node) || f->len == 0)
    {
        return;
    }

    //Only the update commands keep the bootloader waiting. SCAN, DETAILS,
    //IDENTIFY... are answered but do not restart the 30 s timeout:
    //a BusWrench page left open must not keep the car without its firmware.
    if(f->data[0] == CANUPD_CMD_ENTER_BOOT ||
       (f->data[0] >= CANUPD_CMD_BEGIN && f->data[0] <= CANUPD_CMD_FINISH))
    {
        boot.lastActivity = HAL_GetTick();
    }

    switch(f->data[0])      //First byte = which command
    {
        case CANUPD_CMD_SCAN:
            Send_Info();
            break;

        case CANUPD_CMD_ENTER_BOOT:
            Upd_Cancel();       //Already in the bootloader: just ready again
            ReplyStatus(CANUPD_MSG_BOOT_ACK, CANUPD_ST_OK);
            break;

        case CANUPD_CMD_BEGIN:
            On_Begin(f);
            break;

        case CANUPD_CMD_CRC:
            On_Crc(f);
            break;

        case CANUPD_CMD_BLOCK_END:
            On_BlockEnd(f);
            break;

        case CANUPD_CMD_FINISH:
            On_Finish();
            break;

        case CANUPD_CMD_ABORT:
            Upd_Cancel();
            Boot_LeaveIfPossible();
            break;

        case CANUPD_CMD_REBOOT:
            BOOT_SHARED->crashCount = 0;    //Reboot from BusWrench = try the firmware again
            Send_ActionAck(CANUPD_CMD_REBOOT, CANUPD_ACT_OK);
            Restart();
            break;

        case CANUPD_CMD_IDENTIFY:
            boot.identifying = true;
            boot.identifyStart = HAL_GetTick();
            Send_ActionAck(CANUPD_CMD_IDENTIFY, CANUPD_ACT_OK);
            break;

        case CANUPD_CMD_ROLLBACK:
            On_Rollback();
            break;

        case CANUPD_CMD_PARAM_READ:
        case CANUPD_CMD_PARAM_WRITE:
        case CANUPD_CMD_PARAM_SAVE:
        case CANUPD_CMD_PARAM_RESET:
        {
            //No parameters in the bootloader: "busy"
            uint8_t d[4] = { CANUPD_MSG_PARAM_ACK, f->data[0], (f->len > 1u) ? f->data[1] : 0u, CANUPD_ST_BUSY };
            Reply(d, sizeof(d));
            break;
        }

        default:
            break;      //DETAILS and unknown commands: no answer
    }
}


/* ============================================================================
 * LEDS
 * ============================================================================
 *
 * Bootloader waiting: TX and RX LEDs blink one after the other (2 Hz).
 * Identify: both LEDs blink fast together for 4 s.
 * Non-blocking: the pattern is computed from HAL_GetTick(), no HAL_Delay.
 */
static void Boot_UpdateLeds(uint32_t now)
{
    if(boot.identifying && (now - boot.identifyStart) >= IDENTIFY_TIME_MS)
    {
        boot.identifying = false;
    }

    if(boot.identifying)
    {
        GPIO_PinState on = ((now / 125u) & 1u) ? GPIO_PIN_SET : GPIO_PIN_RESET;    //Changes every 125 ms
        HAL_GPIO_WritePin(GPIOB, LED_TX_PIN | LED_RX_PIN, on);
    }
    else
    {
        bool phase = ((now / 250u) & 1u) != 0;                                      //Changes every 250 ms
        HAL_GPIO_WritePin(GPIOB, LED_TX_PIN, phase ? GPIO_PIN_SET : GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOB, LED_RX_PIN, phase ? GPIO_PIN_RESET : GPIO_PIN_SET);
    }
}


/* ============================================================================
 * MAIN
 * ============================================================================ */

void Bootloader_Run(void)
{
    uint32_t request;
    bool appOk;

    Board_SafeOutputs();                //1. Outputs low, first of all
    Crc32_Init();

    request = Boot_ReadSharedState();   //2. Why did we restart, what does the firmware want

    //3a. Rollback asked by the firmware: done here, then start normally
    if(request == BOOT_REQ_ROLLBACK)
    {
        if(Boot_Rollback())
        {
            BOOT_SHARED->crashCount = 0;
        }
        request = BOOT_REQ_NONE;
    }

    appOk = Slot_IsRunnable(APP_ADDR);

    //4. No update requested: start the firmware if possible
    if(request != BOOT_REQ_UPDATE)
    {
        //APP broken (update or rollback cut by a power loss): repair it
        if(!appOk)
        {
            appOk = Boot_Repair();
        }

        //Normal case: start the PDM firmware (it never comes back)
        if(appOk && BOOT_SHARED->crashCount < BOOT_CRASH_LIMIT)
        {
            Boot_JumpToApp();
        }
    }

    /* ---------- 5. Stay in the bootloader ---------- */
    if(request == BOOT_REQ_UPDATE)  boot.mode = MODE_REQUESTED;
    else if(appOk)                  boot.mode = MODE_CRASHED;
    else                            boot.mode = MODE_NO_FIRMWARE;

    boot.node = Boot_ChooseNode();
    boot.phase = UPD_IDLE;
    boot.lastActivity = HAL_GetTick();

    if(!BootCan_Start())
    {
        HAL_Delay(1000);
        NVIC_SystemReset();             //CAN did not start: try again from the beginning
    }

    //BusWrench sent ENTER_BOOT to the firmware: tell it we are ready
    if(boot.mode == MODE_REQUESTED)
    {
        ReplyStatus(CANUPD_MSG_BOOT_ACK, CANUPD_ST_OK);
    }
    Send_Heartbeat();

    uint32_t lastHeartbeat = HAL_GetTick();
    BootCanFrame_t frame;

    //Main loop: CAN frames, heartbeat, timeouts, LEDs
    while(1)
    {
        //Every frame waiting in the queue
        while(BootCan_Receive(&frame))
        {
            Boot_ProcessFrame(&frame);
        }

        //Read the time AFTER the frames: processing them updates lastActivity
        //and identifyStart. With the time read before, "now - lastActivity"
        //would be negative, i.e. a huge unsigned number: a false timeout.
        uint32_t now = HAL_GetTick();

        //Every second: heartbeat, and look for a firmware written with ST-Link
        if((now - lastHeartbeat) >= HEARTBEAT_PERIOD_MS)
        {
            lastHeartbeat = now;
            Send_Heartbeat();

            //No firmware at start-up, but now there is one (loaded from CubeIDE
            //while the bootloader was running): restart, the next start runs it
            if(boot.mode == MODE_NO_FIRMWARE && boot.phase == UPD_IDLE &&
               Slot_IsRunnable(APP_ADDR))
            {
                Restart();
            }
        }

        //Update stopped in the middle (cable unplugged, PC closed)
        if(boot.phase != UPD_IDLE && (now - boot.lastActivity) >= TRANSFER_TIMEOUT_MS)
        {
            Upd_Cancel();
            Boot_LeaveIfPossible();
            boot.lastActivity = now;
        }

        //Entered on request, but BusWrench never started the update
        if(boot.phase == UPD_IDLE && (now - boot.lastActivity) >= REQUEST_TIMEOUT_MS)
        {
            Boot_LeaveIfPossible();
            boot.lastActivity = now;
        }

        Boot_UpdateLeds(now);
    }
}
