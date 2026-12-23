#ifndef I2C_RECOVER_H
#define I2C_RECOVER_H

/*
 * ============================================================================
 * I2C BUS RECOVERY
 * ============================================================================
 *
 * A reset of the STM32 in the middle of an I2C transfer (restart from
 * BusWrench, watchdog) does not reset the chips on the bus: the one that was
 * answering (FRAM, MCP9808, PCAL6524) can stay in the middle of a byte and
 * keep SDA low. Every transfer after the restart then fails, the start-up
 * takes longer than the watchdog and the board ends in the bootloader.
 *
 * I2C1_BusRecover() is called once at start-up, before MX_I2C1_Init(): with
 * the pins as plain open-drain outputs it clocks SCL until the chip releases
 * SDA (at most 9 clocks: the rest of a byte and its acknowledge), then sends
 * a STOP so every chip goes back to idle. When the bus is free it only sends
 * the STOP. Takes about 20 ms in the worst case.
 */

#include <stdbool.h>

bool I2C1_BusRecover(void);     //true if SDA is high at the end (bus free)

#endif
