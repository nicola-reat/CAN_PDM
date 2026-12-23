/*
 * ============================================================================
 * USB SLCAN
 * ============================================================================
 *
 * See usb_slcan.h. Data paths:
 *
 *   USB interrupt  -> rxRing (text)  -> slcan task: parse the lines
 *                                         - frames for this PDM: CAN_ProcessMessage
 *                                         - frames for the bus:  CAN_TransmitFromUsb
 *   CAN interrupt, CAN_Transmit -> frameRing -> slcan task: text -> txRing -> USB
 *
 * The task runs every millisecond. Everything shared with an interrupt is
 * protected by a short PRIMASK section.
 */

#include "usb_slcan.h"
#include <string.h>

#ifndef SLCAN_HOST_TEST
#include "cmsis_os.h"
#include "usbd_cdc_if.h"
#include "can_manager.h"
#include "params_access.h"      //Params_GetActiveNode
#include "app_desc.h"           //FW_VERSION_...
#include "can_update_proto.h"
extern USBD_HandleTypeDef hUsbDeviceFS;
#else
#include "slcan_host_port.h"    //Host test: stubs for the USB stack and the CAN manager
#endif

/*
 * ============================================================================
 * BUFFERS
 * ============================================================================
 */
#define RX_RING_SIZE        1024u       //Text from the PC
#define TX_RING_SIZE        2048u       //Text to the PC
#define FRAME_RING_SIZE     128u        //Frames waiting to be sent to the PC
#define USB_PACKET          64u         //Full speed bulk packet
#define USB_CHUNK           512u        //Bytes given to the USB stack at once
#define LINE_MAX            40u         //Longest command: "T" + 8 + 1 + 16 = 26 characters
#define TX_STUCK_MS         200u        //USB transfer not completed: the PC is not reading

typedef struct
{
    uint32_t id;
    uint8_t  ext;
    uint8_t  rtr;
    uint8_t  dlc;
    uint8_t  data[8];
} SlcanFrame_t;

static uint8_t rxRing[RX_RING_SIZE];
static volatile uint32_t rxHead, rxTail;            //Written by the USB interrupt / by the task
static volatile bool rxStalled;                     //No room for the next USB packet: re-armed by the task

static uint8_t txRing[TX_RING_SIZE];
static uint32_t txHead, txTail;                     //Task only
static uint8_t txChunk[USB_CHUNK];
static volatile bool txBusy;
static uint32_t txStart;

static SlcanFrame_t frameRing[FRAME_RING_SIZE];
static volatile uint32_t frHead, frTail;

static volatile bool usbConfigured;
static volatile bool channelOpen;
static char line[LINE_MAX];
static uint32_t lineLen;
static bool lineOverflow;

static volatile uint32_t droppedFrames;             //For debugging: frames lost towards the PC

/*
 * ============================================================================
 * SMALL HELPERS
 * ============================================================================
 */
static inline uint32_t Lock(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static inline void Unlock(uint32_t primask)
{
    __set_PRIMASK(primask);
}

static const char hexDigit[] = "0123456789ABCDEF";

static int HexValue(char c)
{
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static bool ParseHex(const char *s, uint32_t n, uint32_t *out)
{
    uint32_t v = 0;
    for(uint32_t i = 0; i < n; i++)
    {
        int h = HexValue(s[i]);
        if(h < 0) return false;
        v = (v << 4) | (uint32_t)h;
    }
    *out = v;
    return true;
}

static uint32_t TxFree(void)
{
    return (txTail + TX_RING_SIZE - txHead - 1u) % TX_RING_SIZE;
}

static bool TxPut(const char *s, uint32_t n)
{
    if(n > TxFree()) return false;
    for(uint32_t i = 0; i < n; i++)
    {
        txRing[txHead] = (uint8_t)s[i];
        txHead = (txHead + 1u) % TX_RING_SIZE;
    }
    return true;
}

static void Reply(const char *s)
{
    TxPut(s, (uint32_t)strlen(s));
}

/*
 * ============================================================================
 * FRAMES TOWARDS THE PC
 * ============================================================================
 */
static void FramePush(uint32_t id, bool ext, bool rtr, uint8_t dlc, const uint8_t *data)
{
    if(!channelOpen) return;

    uint32_t pm = Lock();
    uint32_t next = (frHead + 1u) % FRAME_RING_SIZE;
    if(next == frTail)
    {
        droppedFrames++;
    }
    else
    {
        SlcanFrame_t *f = &frameRing[frHead];
        f->id = id; f->ext = ext; f->rtr = rtr;
        f->dlc = (dlc > 8u) ? 8u : dlc;
        if(!rtr) memcpy(f->data, data, f->dlc);
        frHead = next;
    }
    Unlock(pm);
}

void Slcan_OnCanFrame(const CAN_RxHeaderTypeDef *hdr, const uint8_t *data)
{
    bool ext = (hdr->IDE == CAN_ID_EXT);
    FramePush(ext ? hdr->ExtId : hdr->StdId, ext, hdr->RTR == CAN_RTR_REMOTE, (uint8_t)hdr->DLC, data);
}

void Slcan_OnCanTx(const CAN_TxHeaderTypeDef *hdr, const uint8_t *data)
{
    bool ext = (hdr->IDE == CAN_ID_EXT);
    FramePush(ext ? hdr->ExtId : hdr->StdId, ext, hdr->RTR == CAN_RTR_REMOTE, (uint8_t)hdr->DLC, data);
}

//Frames waiting -> text, as long as there is room in the USB buffer
static void FramesToText(void)
{
    char t[1 + 8 + 1 + 16 + 1];

    while(frTail != frHead && TxFree() >= sizeof(t))
    {
        SlcanFrame_t f = frameRing[frTail];
        uint32_t n = 0;

        if(f.ext)
        {
            t[n++] = f.rtr ? 'R' : 'T';
            for(int s = 28; s >= 0; s -= 4) t[n++] = hexDigit[(f.id >> s) & 0xFu];
        }
        else
        {
            t[n++] = f.rtr ? 'r' : 't';
            for(int s = 8; s >= 0; s -= 4) t[n++] = hexDigit[(f.id >> s) & 0xFu];
        }
        t[n++] = hexDigit[f.dlc];
        if(!f.rtr)
        {
            for(uint32_t i = 0; i < f.dlc; i++)
            {
                t[n++] = hexDigit[f.data[i] >> 4];
                t[n++] = hexDigit[f.data[i] & 0xFu];
            }
        }
        t[n++] = '\r';
        TxPut(t, n);

        uint32_t pm = Lock();
        frTail = (frTail + 1u) % FRAME_RING_SIZE;
        Unlock(pm);
    }
}

/*
 * ============================================================================
 * USB
 * ============================================================================
 */
bool Slcan_UsbReceive(const uint8_t *buf, uint32_t len)
{
    //USB interrupt: copy what fits, the PC never sends more than a few lines
    //ahead because it waits for the "z" of every frame.
    for(uint32_t i = 0; i < len; i++)
    {
        uint32_t next = (rxHead + 1u) % RX_RING_SIZE;
        if(next == rxTail) break;               //Full: the rest is lost (should not happen)
        rxRing[rxHead] = buf[i];
        rxHead = next;
    }

    uint32_t freeSpace = (rxTail + RX_RING_SIZE - rxHead - 1u) % RX_RING_SIZE;
    if(freeSpace < USB_PACKET)
    {
        rxStalled = true;                       //Re-armed by the task when there is room again
        return false;
    }
    return true;
}

void Slcan_UsbConnected(bool connected)
{
    usbConfigured = connected;
    if(!connected)
    {
        channelOpen = false;
        txBusy = false;
    }
}

void Slcan_UsbTxDone(void)
{
    txBusy = false;
}

bool Slcan_IsOpen(void)
{
    return channelOpen;
}

static void UsbFlush(void)
{
    if(txBusy)
    {
        //The PC opened the port and stopped reading: give up this transfer
        if((HAL_GetTick() - txStart) > TX_STUCK_MS && !channelOpen)
        {
            txBusy = false;
            txTail = txHead;
        }
        return;
    }
    if(txHead == txTail || !usbConfigured) return;

    uint32_t n = 0;
    while(txTail != txHead && n < USB_CHUNK)
    {
        txChunk[n++] = txRing[txTail];
        txTail = (txTail + 1u) % TX_RING_SIZE;
    }

    txBusy = true;
    txStart = HAL_GetTick();
    if(CDC_Transmit_FS(txChunk, (uint16_t)n) != USBD_OK)
    {
        //Busy or not configured: put the bytes back in front
        txTail = (txTail + TX_RING_SIZE - n) % TX_RING_SIZE;
        txBusy = false;
    }
}

static void UsbRearm(void)
{
    if(!rxStalled) return;
    uint32_t freeSpace = (rxTail + RX_RING_SIZE - rxHead - 1u) % RX_RING_SIZE;
    if(freeSpace < USB_PACKET) return;

    uint32_t pm = Lock();
    rxStalled = false;
    USBD_CDC_ReceivePacket(&hUsbDeviceFS);
    Unlock(pm);
}

/*
 * ============================================================================
 * COMMANDS FROM THE PC
 * ============================================================================
 */
static void ReplyVersion(void)
{
    char t[64];
    uint32_t n = 0;
    const char *name = "VCAN_PDM ";
    while(*name) t[n++] = *name++;

    uint32_t parts[3] = { FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH };
    for(int i = 0; i < 3; i++)
    {
        uint32_t v = parts[i];
        if(v >= 10u) t[n++] = (char)('0' + (v / 10u) % 10u);
        t[n++] = (char)('0' + v % 10u);
        if(i < 2) t[n++] = '.';
    }

    const char *mid = ", ";
    while(*mid) t[n++] = *mid++;
    uint32_t kbit = (uint32_t)CAN_Manager_GetCanCode() * 125u;
    if(kbit >= 1000u) t[n++] = (char)('0' + kbit / 1000u);
    if(kbit >= 100u)  t[n++] = (char)('0' + (kbit / 100u) % 10u);
    t[n++] = (char)('0' + (kbit / 10u) % 10u);
    t[n++] = (char)('0' + kbit % 10u);

    const char *tail = " kbit/s, node ";
    while(*tail) t[n++] = *tail++;
    uint8_t node = Params_GetActiveNode();
    t[n++] = hexDigit[node >> 4];
    t[n++] = hexDigit[node & 0xFu];
    t[n++] = '\r';
    TxPut(t, n);
}

/*
 * A frame from the PC. Frames for this PDM are handled here, as if they came
 * from the bus (the CAN controller does not receive its own frames); all the
 * others go out on the bus.
 */
static bool HandleFrame(uint32_t id, bool ext, bool rtr, uint8_t dlc, const uint8_t *data)
{
    uint8_t node = Params_GetActiveNode();
    bool local = true;
    bool toBus = true;

    if(!ext && id >= 0x600u && id <= 0x7FFu)
    {
        //BusWrench protocol: only the broadcast and our own node are for us
        bool own = (id == CANUPD_ID_CMD(node) || id == CANUPD_ID_DATA(node));
        local = own || (id == CANUPD_ID_BROADCAST);
        toBus = !own;

        //No update of this PDM through its own USB: the bootloader has no USB
        if(id == CANUPD_ID_CMD(node) && dlc > 0u && data[0] == CANUPD_CMD_ENTER_BOOT)
        {
            return true;
        }
    }

    if(local && !rtr)
    {
        CAN_RxHeaderTypeDef rx = {0};
        rx.IDE = ext ? CAN_ID_EXT : CAN_ID_STD;
        rx.StdId = ext ? 0u : id;
        rx.ExtId = ext ? id : 0u;
        rx.RTR = CAN_RTR_DATA;
        rx.DLC = dlc;
        uint8_t copy[8] = {0};
        memcpy(copy, data, dlc);

        //Same context as the CAN receive interrupt (it is masked meanwhile)
        uint32_t pm = Lock();
        CAN_ProcessMessage(&rx, copy);
        Unlock(pm);
    }

    if(toBus)
    {
        CAN_TxHeaderTypeDef tx = {0};
        tx.IDE = ext ? CAN_ID_EXT : CAN_ID_STD;
        tx.StdId = ext ? 0u : id;
        tx.ExtId = ext ? id : 0u;
        tx.RTR = rtr ? CAN_RTR_REMOTE : CAN_RTR_DATA;
        tx.DLC = dlc;
        uint8_t copy[8] = {0};
        if(!rtr) memcpy(copy, data, dlc);
        return CAN_TransmitFromUsb(&tx, copy) == HAL_OK;
    }
    return true;
}

static void ParseFrame(const char *s, uint32_t n)
{
    bool ext = (s[0] == 'T' || s[0] == 'R');
    bool rtr = (s[0] == 'r' || s[0] == 'R');
    uint32_t idLen = ext ? 8u : 3u;
    uint32_t id, dlc;
    uint8_t data[8] = {0};

    if(!channelOpen || n < 1u + idLen + 1u ||
       !ParseHex(&s[1], idLen, &id) || !ParseHex(&s[1 + idLen], 1, &dlc) || dlc > 8u ||
       (ext ? id > 0x1FFFFFFFu : id > 0x7FFu))
    {
        Reply("\a");
        return;
    }
    if(!rtr)
    {
        if(n != 1u + idLen + 1u + 2u * dlc)
        {
            Reply("\a");
            return;
        }
        for(uint32_t i = 0; i < dlc; i++)
        {
            uint32_t b;
            if(!ParseHex(&s[2 + idLen + 2 * i], 2, &b))
            {
                Reply("\a");
                return;
            }
            data[i] = (uint8_t)b;
        }
    }

    if(HandleFrame(id, ext, rtr, (uint8_t)dlc, data))
    {
        Reply(ext ? "Z\r" : "z\r");
    }
    else
    {
        Reply("\a");        //The bus did not take the frame (no other node, bus off)
    }
}

static void ParseLine(const char *s, uint32_t n)
{
    if(n == 0u)
    {
        return;             //Empty line ("\r" alone): nothing to answer
    }

    switch(s[0])
    {
        case 'O':           //Open
        case 'L':           //Open listen only: the PDM is always a normal node
        case 'l':
            channelOpen = true;
            Reply("\r");
            break;

        case 'C':           //Close
            channelOpen = false;
            Reply("\r");
            break;

        case 'V':
        case 'v':
            ReplyVersion();
            break;

        case 'N':           //Serial number: the node of the PDM
        {
            uint8_t node = Params_GetActiveNode();
            char t[7] = { 'N', '0', '0', hexDigit[node >> 4], hexDigit[node & 0xFu], '\r', 0 };
            Reply(t);
            break;
        }

        case 'F':           //Status flags: nothing to report
            Reply("F00\r");
            break;

        case 'S': case 's': //Speed: the saved one is used (see usb_slcan.h)
        case 'A': case 'Z': //Retransmission, timestamps: always on / not used
        case 'M': case 'm': case 'X': case 'W': case 'Q': case 'E':
            Reply("\r");
            break;

        case 't': case 'T': case 'r': case 'R':
            ParseFrame(s, n);
            break;

        default:
            Reply("\a");
            break;
    }
}

static void ProcessRx(void)
{
    //Stop when the answers would not fit: they are sent first
    while(rxTail != rxHead && TxFree() >= 64u)
    {
        char c = (char)rxRing[rxTail];
        rxTail = (rxTail + 1u) % RX_RING_SIZE;

        if(c == '\r' || c == '\n')
        {
            if(lineOverflow)
            {
                Reply("\a");
            }
            else if(c == '\r' || lineLen > 0u)
            {
                ParseLine(line, lineLen);
            }
            lineLen = 0;
            lineOverflow = false;
        }
        else if(lineLen < LINE_MAX)
        {
            line[lineLen++] = c;
        }
        else
        {
            lineOverflow = true;
        }
    }
}

/*
 * ============================================================================
 * TASK
 * ============================================================================
 */
void Slcan_Poll(void)
{
    if(usbConfigured && hUsbDeviceFS.dev_state != USBD_STATE_CONFIGURED)
    {
        Slcan_UsbConnected(false);      //Cable unplugged or PC asleep
    }

    ProcessRx();
    UsbRearm();
    FramesToText();
    UsbFlush();
}

#ifndef SLCAN_HOST_TEST
static void SlcanTask(void const *argument)
{
    (void)argument;
    for(;;)
    {
        Slcan_Poll();
        osDelay(1);
    }
}

static uint32_t slcanStack[384];
static osStaticThreadDef_t slcanControl;

void Slcan_Init(void)
{
    osThreadStaticDef(slcanTask, SlcanTask, osPriorityAboveNormal, 0, 384, slcanStack, &slcanControl);
    osThreadCreate(osThread(slcanTask), NULL);
}
#endif
