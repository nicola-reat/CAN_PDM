#ifndef WATCHDOG_H
#define WATCHDOG_H

#include <stdint.h>

/*
 * ============================================================================
 * WATCHDOG
 * ============================================================================
 *
 * Independent watchdog (IWDG), configured in CubeMX (prescaler 64,
 * reload 499: about 1 s) and started by MX_IWDG_Init() in main.c.
 * If it is not refreshed in time, the microcontroller resets. It runs from
 * its own clock (LSI), so it works even if the main clock stops, and once
 * started it cannot be stopped.
 *
 * It is refreshed only when every critical task has completed at least one
 * loop since the previous check: if one task hangs, the board resets even if
 * the others keep running.
 */

//Critical tasks: one bit each
#define WATCHDOG_TASK_ACQUISITION   (1u << 0)   //Current, voltage, faults
#define WATCHDOG_TASK_POWER         (1u << 1)   //Outputs on/off, load shedding
#define WATCHDOG_TASK_TELEMETRY     (1u << 2)   //CAN frames, keypad LEDs
#define WATCHDOG_TASK_ALL           (WATCHDOG_TASK_ACQUISITION | WATCHDOG_TASK_POWER | WATCHDOG_TASK_TELEMETRY)

//How often the supervisor checks the tasks (well below the ~1 s timeout)
#define WATCHDOG_CHECK_PERIOD_MS    250

//Call once in main, after MX_IWDG_Init() and before the scheduler starts
void Watchdog_Init(void);

//Called by each critical task at the end of every loop
void Watchdog_ReportAlive(uint32_t taskBit);

//Called every WATCHDOG_CHECK_PERIOD_MS by the supervisor task
void Watchdog_Supervise(void);

#endif
