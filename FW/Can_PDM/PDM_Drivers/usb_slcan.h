#ifndef USB_SLCAN_H
#define USB_SLCAN_H

/*
 * ============================================================================
 * USB SLCAN
 * ============================================================================
 *
 * The USB port of the PDM is a virtual COM port (CDC) that speaks slcan
 * (Lawicel protocol). For BusWrench, or any slcan tool, the PDM is a USB-CAN
 * adapter:
 *
 *   - frames sent from the PC reach the PDM itself and go out on the CAN bus,
 *     so the other PDM and the gauges are reachable with one USB cable;
 *   - frames received from the bus and frames sent by the PDM go to the PC.
 *
 * The CAN speed is the one saved in the PDM (parameter CAN_BITRATE): the "S"
 * command is accepted but does not change it. "V" answers with
 * "VCAN_PDM <version>, <speed> kbit/s, node <node>" so BusWrench knows what is
 * on the other side of the cable.
 *
 * Every frame accepted from the PC is answered with "z" (standard ID) or
 * "Z" (extended ID), as in the Lawicel protocol: BusWrench uses it to send
 * the next frame only when the previous ones have been taken.
 *
 * ENTER_BOOT for this PDM is ignored on USB: the bootloader has no USB, so the
 * link would be lost in the middle of the update. The PDM is updated over CAN.
 */

#include <stdint.h>
#include <stdbool.h>
#include "stm32f4xx_hal.h"

void Slcan_Init(void);                     //Creates the slcan task (call before the scheduler starts)

//From the USB stack (usbd_cdc_if.c, USB interrupt)
bool Slcan_UsbReceive(const uint8_t *buf, uint32_t len);   //false: do not re-arm, the task does it later
void Slcan_UsbConnected(bool connected);   //CDC_Init_FS / CDC_DeInit_FS
void Slcan_UsbTxDone(void);                //CDC_TransmitCplt_FS

void Slcan_Poll(void);                     //Body of the slcan task, every millisecond

//From the CAN manager: one frame seen on the bus or sent by the PDM.
//Safe from interrupts and from tasks.
void Slcan_OnCanFrame(const CAN_RxHeaderTypeDef *hdr, const uint8_t *data);
void Slcan_OnCanTx(const CAN_TxHeaderTypeDef *hdr, const uint8_t *data);

bool Slcan_IsOpen(void);                   //true while a PC has the channel open

#endif
