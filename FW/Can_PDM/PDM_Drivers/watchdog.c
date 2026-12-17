#include "watchdog.h"
#include "main.h"
#include "iwdg.h"
#include "FreeRTOS.h"
#include "task.h"

/*
 * ============================================================================
 * TIMING
 * ============================================================================
 *
 * The IWDG counts the LSI clock (about 32 kHz) divided by the prescaler:
 * prescaler 64 -> one count every 2 ms, reload 499 -> about 1 s.
 * The LSI is not precise (17..47 kHz), so the real timeout is between
 * about 0.7 s and 1.9 s: the supervisor refreshes every 250 ms.
 */

//Bits set by the tasks since the last check
static volatile uint32_t tasksAlive = 0;


void Watchdog_Init(void)
{
    //Stop the watchdog while the debugger halts the CPU, or every breakpoint resets the board
    __HAL_DBGMCU_FREEZE_IWDG();

    //Full timeout available until the supervisor task starts
    HAL_IWDG_Refresh(&hiwdg);
}


void Watchdog_ReportAlive(uint32_t taskBit)
{
    //Read-modify-write: no task switch in the middle, or another task's bit could be lost
    taskENTER_CRITICAL();
    tasksAlive |= taskBit;
    taskEXIT_CRITICAL();
}


void Watchdog_Supervise(void)
{
    uint32_t alive;

    //Take the bits and clear them in one step
    taskENTER_CRITICAL();
    alive = tasksAlive;
    tasksAlive = 0;
    taskEXIT_CRITICAL();

    //Refresh only if every critical task has completed a loop since the last check
    if(alive == WATCHDOG_TASK_ALL)
    {
        HAL_IWDG_Refresh(&hiwdg);
    }
}
