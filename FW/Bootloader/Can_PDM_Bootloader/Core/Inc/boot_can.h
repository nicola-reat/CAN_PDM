#ifndef BOOT_CAN_H
#define BOOT_CAN_H

#include <stdint.h>     //uint8_t, uint32_t
#include <stdbool.h>    //bool

/*
 * ============================================================================
 * BOOT CAN - receive queue and transmit for the bootloader
 * ============================================================================
 *
 * Only standard frames with ID 0x600 ... 0x7FF (the BusWrench protocol) pass
 * the hardware filter: keypad, telemetry and engine frames are dropped by the
 * CAN peripheral itself.
 *
 * The receive interrupt copies every frame into a queue of 64 frames:
 * the PC sends 32 data frames back to back, and the hardware FIFO holds only 3.
 * The main loop then reads the queue with BootCan_Receive().
 */

//One received frame, reduced to what the protocol needs
typedef struct
{
    uint32_t id;        //Standard 11-bit ID
    uint8_t  len;       //Number of data bytes (0..8)
    uint8_t  data[8];   //Data bytes
} BootCanFrame_t;

//Set to true at every frame sent / received (for activity LEDs)
extern volatile bool bootCanTxActivity;
extern volatile bool bootCanRxActivity;

bool BootCan_Start(void);                                         //Filter, start, RX interrupt on
void BootCan_Stop(void);                                          //Everything off, before jumping to the firmware
bool BootCan_Receive(BootCanFrame_t *frame);                      //Next frame of the queue, false if empty
bool BootCan_Send(uint32_t id, const uint8_t *data, uint8_t len); //Sends one standard frame (max 10 ms wait)
void BootCan_WaitTxDone(uint32_t timeoutMs);                      //Waits until every frame has left (before a reset)

#endif
