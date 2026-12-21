#ifndef CAN_NODE_H
#define CAN_NODE_H

#include <stdint.h>
#include <stdbool.h>

/*
 * ============================================================================
 * CAN NODE - BusWrench protocol in the PDM firmware
 * ============================================================================
 *
 * What the PDM answers while it runs (protocol in can_update_proto.h):
 *   SCAN        INFO_A (chip, hardware, version) + INFO_B (unique ID)
 *   HEARTBEAT   sent by itself every second
 *   ENTER_BOOT  outputs off, note in the shared RAM, reset: the bootloader
 *               takes over and answers BOOT_ACK
 *   DETAILS     uptime, reset reason, CAN errors, temperature, build date,
 *               APP and BACKUP slots
 *   REBOOT      restart
 *   IDENTIFY    CAN LEDs blink fast for 4 s
 *   ROLLBACK    outputs off, note in the shared RAM, reset: the bootloader
 *               puts the previous firmware back
 *   PARAM_...   read, write, save and reset the settings (pdm_param_ids.h)
 *
 * The CAN interrupt only copies the frames into a small queue
 * (CanNode_OnFrame); the work is done by CanNode_Process(), called every
 * 10 ms by the telemetry task.
 */

//From the CAN RX interrupt (can_manager.c): frames with ID 0x600 ... 0x7FF
void CanNode_OnFrame(uint32_t stdId, const uint8_t *data, uint8_t len);

//From a task, every 10 ms: answers, heartbeat, healthy-start check
void CanNode_Process(void);

//true while IDENTIFY is active (used by the CAN LED task)
bool CanNode_IsIdentifying(void);

#endif
