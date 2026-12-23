/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "adc_manager.h"
#include "pdm_config.h"
#include "mcp9808.h"
#include "keypad_manager.h"
#include "can_manager.h"
#include "watchdog.h"
#include "io_expander.h"
#include "can_node.h"
#include "pdm_params.h"
#include "usb_slcan.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */
/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
osThreadId acquisitionTaskHandle; //Task acquisition for ADC
osThreadId telemetryTaskHandle; //Task telemetry . Send via can Current etc.
osThreadId powerManagerTaskHandle; //Task power manager for activate / deactivate infineon
osThreadId canLedTaskHandle; //Task for can led
osThreadId outputLedTaskHandle; //Task for o0utputs led

//Only one task at a time may use the I2C bus (MCP9808, PCAL6524, FRAM)
osMutexId i2cMutexHandle;
/* USER CODE END Variables */
osThreadId defaultTaskHandle;

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */
void StartAcquisitionTask(void const * argument); //Task for acquisition
void StartTelemetryTask(void const * argument); //Task telemetry . Send via can Current etc.
void StartPowerManagerTask(void const * argument); //Task PowerManager for activate /deactivate infineon
void StartCanLedTask(void const * argument); //Task for blink can led
void StartOutputLedTask(void const * argument); //Task for outputs led
/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void const * argument);

extern void MX_USB_DEVICE_Init(void);
void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/* GetIdleTaskMemory prototype (linked to static allocation support) */
void vApplicationGetIdleTaskMemory( StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize );

/* USER CODE BEGIN GET_IDLE_TASK_MEMORY */
static StaticTask_t xIdleTaskTCBBuffer;
static StackType_t xIdleStack[configMINIMAL_STACK_SIZE];

void vApplicationGetIdleTaskMemory( StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize )
{
  *ppxIdleTaskTCBBuffer = &xIdleTaskTCBBuffer;
  *ppxIdleTaskStackBuffer = &xIdleStack[0];
  *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
  /* place for user code */
}
/* USER CODE END GET_IDLE_TASK_MEMORY */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  osMutexDef(i2cMutex);
  i2cMutexHandle = osMutexCreate(osMutex(i2cMutex));
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* definition and creation of defaultTask */
  osThreadDef(defaultTask, StartDefaultTask, osPriorityNormal, 0, 128);
  defaultTaskHandle = osThreadCreate(osThread(defaultTask), NULL);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  osThreadDef(acquisitionTask, StartAcquisitionTask, osPriorityAboveNormal, 0, 256);
  acquisitionTaskHandle = osThreadCreate(osThread(acquisitionTask),NULL);

  osThreadDef(telemetryTask,StartTelemetryTask,osPriorityLow,0,256);
  telemetryTaskHandle =osThreadCreate(osThread(telemetryTask),NULL);

  osThreadDef(powerManagerTask,StartPowerManagerTask,osPriorityLow,0,256);
  powerManagerTaskHandle =osThreadCreate(osThread(powerManagerTask),NULL);

  osThreadDef(canLedTask,StartCanLedTask,osPriorityLow,0,256);
  canLedTaskHandle =osThreadCreate(osThread(canLedTask),NULL);

  osThreadDef(outputLedTask,StartOutputLedTask,osPriorityLow,0,256);
  outputLedTaskHandle =osThreadCreate(osThread(outputLedTask),NULL);

  //USB virtual COM port: slcan adapter for BusWrench (static stack, not from the heap)
  Slcan_Init();

  /* USER CODE END RTOS_THREADS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void const * argument)
{
  /* init code for USB_DEVICE */
  MX_USB_DEVICE_Init();
  /* USER CODE BEGIN StartDefaultTask */
  /* Infinite loop: watchdog supervisor */
  for(;;)
  {
    osDelay(WATCHDOG_CHECK_PERIOD_MS);
    Watchdog_Supervise(); //Refresh the watchdog only if every critical task is running
  }
  /* USER CODE END StartDefaultTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

//Task acquisition
void StartAcquisitionTask(void const * argument)
{
    for(;;)
    {
        // Update battery voltage
        Batt_Sense = ADC_GetBatteryVoltage();

        // Update PDM temperature
        float temperature;
        HAL_StatusTypeDef tempStatus;

        //The I2C bus is shared with the LED expander: take the lock only for the transfer
        osMutexWait(i2cMutexHandle, osWaitForever);
        tempStatus = MCP9808_ReadTemperature(&temperature);
        osMutexRelease(i2cMutexHandle);

        if (tempStatus == HAL_OK)
        {
            Pdm_Temp = temperature;
        }

        // Update all PROFET currents and check their faults
        Profet_AcquireAll();

        Watchdog_ReportAlive(WATCHDOG_TASK_ACQUISITION);
        osDelay(10);
    }
}

//Task telemetry . Send via can Current etc.
void StartTelemetryTask(void const * argument)
{
    uint32_t lastTelemetry = 0;

    for(;;)
    {
        //Telemetry frames every pdmParams.telemetryPeriod_ms
        if((HAL_GetTick() - lastTelemetry) >= pdmParams.telemetryPeriod_ms)
        {
            lastTelemetry = HAL_GetTick();

            //Global PDM status
            CAN_SendPDMStatus();
            //Outputs telemetry
            CAN_SendHighOutputsStatus();
            CAN_SendHighOutputsFaults();
            CAN_SendMediumOutputsStatus();
            CAN_SendMediumOutputsFaults();
            CAN_SendLowOutputs1Status();
            CAN_SendLow1OutputsFaults();
            CAN_SendLowOutputs2Status();
            CAN_SendLow2OutputsFaults();
        }

        //Keypad LEDs: sent on change, refreshed every 100 ms by Keypad_UpdateLEDs itself
        Keypad_UpdateLEDs();
        //BusWrench: answers, heartbeat
        CanNode_Process();
        Watchdog_ReportAlive(WATCHDOG_TASK_TELEMETRY);
        osDelay(10);
    }
}

//Task Power manager for activate /deactivate profet
void StartPowerManagerTask(void const * argument)
{
	//Temperature
    static bool criticalThermalShutdownActive = false;
    static bool mediumThermalShutdownActive = false;
    static bool lowThermalShutdownActive = false;
    //battery voltage
    static bool lowVoltageShutdownActive = false;
    static bool mediumVoltageShutdownActive = false;
    static bool criticalVoltageShutdownActive = false;
    for(;;)
    {
        //Same units as the parameters: 0.1 degC and mV
        int32_t temp_dC = (int32_t)(Pdm_Temp * 10.0f);
        int32_t batt_mV = (int32_t)(Batt_Sense * 1000.0f);

        //Default state
        pdmState = PDM_STATE_RUN;

        //Undervoltage warning
        if(batt_mV < pdmParams.battWarning_mV)
        {
            pdmState = PDM_STATE_UNDERVOLTAGE;
        }

        //Overtemperature warning
        if(temp_dC > pdmParams.tempWarning_dC)
        {
            pdmState = PDM_STATE_OVERTEMP;
        }

        //Activate LOW thermal shutdown
        if(temp_dC > pdmParams.tempLowOff_dC)
        {
            lowThermalShutdownActive = true;
        }

        //Recover from LOW thermal shutdown
        if(temp_dC < pdmParams.tempLowOn_dC)
        {
            lowThermalShutdownActive = false;
        }

        //Activate MEDIUM thermal shutdown
        if(temp_dC > pdmParams.tempMediumOff_dC)
        {
            mediumThermalShutdownActive = true;
        }

        //Recover from MEDIUM thermal shutdown
        if(temp_dC < pdmParams.tempMediumOn_dC)
        {
            mediumThermalShutdownActive = false;
        }

        //Activate critical thermal shutdown
        if(temp_dC > pdmParams.tempCriticalOff_dC)
        {
            criticalThermalShutdownActive = true;
        }

        //Recover from critical thermal shutdown
        if(temp_dC < pdmParams.tempCriticalOn_dC)
        {
            criticalThermalShutdownActive = false;
        }

        //Battery
        //Activate LOW voltage shutdown
        if(batt_mV < pdmParams.battLowOff_mV)
        {
            lowVoltageShutdownActive = true;
        }

        //Recover from LOW voltage shutdown
        if(batt_mV > pdmParams.battLowOn_mV)
        {
            lowVoltageShutdownActive = false;
        }

        //Activate MEDIUM voltage shutdown
        if(batt_mV < pdmParams.battMediumOff_mV)
        {
            mediumVoltageShutdownActive = true;
        }

        //Recover from MEDIUM voltage shutdown
        if(batt_mV > pdmParams.battMediumOn_mV)
        {
            mediumVoltageShutdownActive = false;
        }

        //Recover from Critical voltage
        if(batt_mV < pdmParams.battCriticalOff_mV)
        {
            criticalVoltageShutdownActive = true;
        }

        if(batt_mV > pdmParams.battCriticalOn_mV)
        {
            criticalVoltageShutdownActive = false;
        }


        //Process all outputs
        for(uint8_t i = 0; i < NUM_Profet_OUTPUTS; i++)
        {
            ProfetChannel_t *channel = profetChannels[i];

            //Output not used on this car: never switched on
            if(!channel->params->used)
            {
                Profet_SetState(channel, false);
                continue;
            }

            //Skip hard-faulted outputs
            if(CHANNEL_HARD_FAULT(channel))
            {
                Profet_SetState(channel, false);
                continue;
            }
            //LOW thermal shutdown
            if(lowThermalShutdownActive &&
               channel->params->priority == PDM_PRIORITY_LOW)
            {
                Profet_SetState(channel, false);
                continue;
            }

            //MEDIUM thermal shutdown
            if(mediumThermalShutdownActive &&
               channel->params->priority >= PDM_PRIORITY_MEDIUM)
            {
                Profet_SetState(channel, false);
                continue;
            }

            //CRITICAL thermal shutdown
            if(criticalThermalShutdownActive)
            {
                Profet_SetState(channel, false);
                continue;
            }

            //UnderVoltage protection
            //LOW voltage shutdown
            if(lowVoltageShutdownActive &&
               channel->params->priority == PDM_PRIORITY_LOW)
            {
                Profet_SetState(channel, false);
                continue;
            }

            //MEDIUM voltage shutdown
            if(mediumVoltageShutdownActive &&
               channel->params->priority >= PDM_PRIORITY_MEDIUM)
            {
                Profet_SetState(channel, false);
                continue;
            }

            //critical voltage shutdown
            if(criticalVoltageShutdownActive)
            {
                Profet_SetState(channel, false);
                continue;
            }

            //Apply requested state
            Profet_SetState(channel, channel->requestedState);
        }

        Watchdog_ReportAlive(WATCHDOG_TASK_POWER);
        osDelay(100);
    }

}

void StartCanLedTask(void const * argument)
{
    for(;;)
    {
        //IDENTIFY from BusWrench: both CAN LEDs blink fast together for 4 s
        if(CanNode_IsIdentifying())
        {
            GPIO_PinState on = ((HAL_GetTick() / 125u) & 1u) ? GPIO_PIN_SET : GPIO_PIN_RESET;
            HAL_GPIO_WritePin(PDM_LED_CAN_TX_GPIO_Port, PDM_LED_CAN_TX_Pin, on);
            HAL_GPIO_WritePin(PDM_LED_CAN_RX_GPIO_Port, PDM_LED_CAN_RX_Pin, on);
            canTxActivity = false;
            canRxActivity = false;
            osDelay(25);
            continue;
        }

        //CAN TX LED: on for one cycle (25 ms) after a frame was sent, then off
        HAL_GPIO_WritePin(PDM_LED_CAN_TX_GPIO_Port, PDM_LED_CAN_TX_Pin,
                          canTxActivity ? GPIO_PIN_SET : GPIO_PIN_RESET);
        canTxActivity = false; //Reset tx activity

        //CAN RX LED: on for one cycle (25 ms) after a frame was received, then off
        HAL_GPIO_WritePin(PDM_LED_CAN_RX_GPIO_Port, PDM_LED_CAN_RX_Pin,
                          canRxActivity ? GPIO_PIN_SET : GPIO_PIN_RESET);
        canRxActivity = false; //Reset rx activity

        osDelay(25);
    }
}

void StartOutputLedTask(void const * argument)
{
  /* Infinite loop */
  for(;;)
  {
	  //The I2C bus is shared with the temperature sensor: take the lock only for the transfer
	  osMutexWait(i2cMutexHandle, osWaitForever);
	  IOExpander_Update();
	  osMutexRelease(i2cMutexHandle);
	  osDelay(50);
  }
}


/* USER CODE END Application */
