#include "keypad_manager.h"
#include "can.h"
#include "pdm_config.h"
#include "pdm_params.h"
#include "can_manager.h"
#include "params_access.h"

/*
 * ============================================================================
 * KEYPAD MANAGER
 * ============================================================================
 *
 * One button per output, in the order of profetChannels[] (H1 ... L4).
 * The key number, the LED colour and the brightness are read from the
 * parameters every time they are used, so a change made from BusWrench
 * takes effect at once.
 *
 * Keypad CAN frames (J1939 PGN 0xEF00):
 *   keypad -> PDM : key contact, handled in can_manager.c
 *   PDM -> keypad : 0x18EF0000 | keypad address << 8 | PDM node
 */

KeypadButton_t keypadButtons[NUM_Profet_OUTPUTS];

static void Keypad_SendLEDCommand(uint8_t keyNumber, uint8_t color, uint8_t mode);


//Key of a button, as set in the parameters (KEYPAD_KEY_NONE = no key)
static uint8_t Keypad_KeyOf(const KeypadButton_t *button)
{
    return button->channel->params->key;
}

//CAN ID of the frames from the PDM to the keypad (source = node in use until the next boot)
static uint32_t Keypad_TxId(void)
{
    return CAN_J1939_PROP_A |
           ((uint32_t)pdmParams.keypadAddress << 8) |
           Params_GetActiveNode();
}


/*
 * ============================================================================
 * Keypad_Init
 * ============================================================================
 *
 * Called once in main(), after the parameters are loaded and before the
 * scheduler starts.
 */
void Keypad_Init(void)
{
    for(uint8_t i = 0; i < NUM_Profet_OUTPUTS; i++)
    {
        KeypadButton_t *button = &keypadButtons[i];

        button->channel = profetChannels[i];
        button->lastState = false;
        button->ledKey = Keypad_KeyOf(button);

        //Start with the LED off
        button->lastLedState = KEYPAD_LED_OFF;
        button->lastLedMode = KEYPAD_LED_MODE_OFF;
        button->lastLedUpdate = HAL_GetTick();

        if(button->ledKey != KEYPAD_KEY_NONE)
        {
            Keypad_SendLEDCommand(button->ledKey, KEYPAD_LED_OFF, KEYPAD_LED_MODE_OFF);
        }
    }

    //Brightness: sent by Params_ApplyHardware(), at start-up and when it changes
}


/*
 * ============================================================================
 * Keypad_ProcessMessage
 * ============================================================================
 *
 * Called from the CAN RX interrupt for every key contact message.
 *
 * Press of a key:
 *   - output in fault: the fault is cleared and the output switched on again
 *   - otherwise: the output is toggled
 * Outputs set as not used never react.
 */
void Keypad_ProcessMessage(uint8_t keyNumber, bool pressed)
{
    if(keyNumber == KEYPAD_KEY_NONE)
    {
        return;
    }

    for(uint8_t i = 0; i < NUM_Profet_OUTPUTS; i++)
    {
        KeypadButton_t *button = &keypadButtons[i];

        if(Keypad_KeyOf(button) != keyNumber || !button->channel->params->used)
        {
            continue;
        }

        //Press edge
        if(pressed && !button->lastState)
        {
            if(CHANNEL_FAULTED(button->channel))
            {
                //Reset fault and retry
                Profet_ResetFault(button->channel);
                button->channel->requestedState = true;
            }
            else
            {
                //Normal toggle
                button->channel->requestedState = !button->channel->requestedState;
            }
        }

        button->lastState = pressed;
    }
}


/*
 * ============================================================================
 * Keypad_SendLEDCommand
 * ============================================================================
 */
static void Keypad_SendLEDCommand(uint8_t keyNumber, uint8_t color, uint8_t mode)
{
    CAN_TxHeaderTypeDef txHeader;
    uint8_t txData[8];

    txHeader.ExtId = Keypad_TxId();
    txHeader.IDE = CAN_ID_EXT;
    txHeader.RTR = CAN_RTR_DATA;
    txHeader.DLC = 8;
    txHeader.TransmitGlobalTime = DISABLE;

    txData[0] = 0x04;
    txData[1] = 0x1B;
    txData[2] = 0x01;           //Key LED command
    txData[3] = keyNumber;
    txData[4] = color;
    txData[5] = mode;
    txData[6] = 0xFF;
    txData[7] = 0xFF;

    CAN_Transmit(&txHeader, txData);
}


/*
 * ============================================================================
 * Keypad_UpdateLEDs
 * ============================================================================
 *
 * Called by the telemetry task. For every output with a key:
 *   - fault:    blinking, colour of the fault (fixed)
 *   - ON:       steady, colour from the parameters (keyColor)
 *   - OFF:      LED off
 * A frame is sent when the LED changes, and repeated every 100 ms in case a
 * frame was lost.
 */
void Keypad_UpdateLEDs(void)
{
    uint32_t now = HAL_GetTick();

    for(uint8_t i = 0; i < NUM_Profet_OUTPUTS; i++)
    {
        KeypadButton_t *button = &keypadButtons[i];
        uint8_t key = Keypad_KeyOf(button);
        uint8_t newLedState;
        uint8_t newLedMode;

        /*
         * =====================================================================
         * Key changed from BusWrench: switch the old key LED off
         * =====================================================================
         */
        if(key != button->ledKey)
        {
            if(button->ledKey != KEYPAD_KEY_NONE)
            {
                Keypad_SendLEDCommand(button->ledKey, KEYPAD_LED_OFF, KEYPAD_LED_MODE_OFF);
            }

            button->ledKey = key;

            //Force a frame for the new key
            button->lastLedState = 0xFF;
            button->lastLedMode = 0xFF;
        }

        if(key == KEYPAD_KEY_NONE)
        {
            continue; //Output without a key: nothing to show on the keypad
        }

        /*
         * =====================================================================
         * Determine LED color and mode
         * =====================================================================
         */
        switch(button->channel->faultType)
        {
            case FAULT_OPEN_LOAD:
                newLedState = KEYPAD_LED_YELLOW;
                newLedMode = KEYPAD_LED_MODE_BLINK;
                break;

            case FAULT_OVERCURRENT:
                newLedState = KEYPAD_LED_AMBER_ORANGE;
                newLedMode = KEYPAD_LED_MODE_BLINK;
                break;

            case FAULT_SHORT_CIRCUIT:
                newLedState = KEYPAD_LED_RED;
                newLedMode = KEYPAD_LED_MODE_BLINK;
                break;

            case FAULT_THERMAL:
                newLedState = KEYPAD_LED_CYAN;
                newLedMode = KEYPAD_LED_MODE_BLINK;
                break;

            default:
                newLedState = button->channel->params->keyColor;
                newLedMode = button->channel->enabled ? KEYPAD_LED_MODE_ON : KEYPAD_LED_MODE_OFF;
                break;
        }

        /*
         * =====================================================================
         * Send LED update if state changed, refresh every 100 ms
         * =====================================================================
         */
        if((newLedState != button->lastLedState) ||
           (newLedMode != button->lastLedMode) ||
           ((now - button->lastLedUpdate) >= 100))
        {
            Keypad_SendLEDCommand(key, newLedState, newLedMode);

            button->lastLedState = newLedState;
            button->lastLedMode = newLedMode;
            button->lastLedUpdate = now;
        }
    }
}


/*
 * ============================================================================
 * Keypad_SetBrightness
 * ============================================================================
 *
 * Same brightness for every key. Called by Params_ApplyHardware().
 */
void Keypad_SetBrightness(uint8_t percent)
{
    CAN_TxHeaderTypeDef txHeader;
    uint8_t txData[8];

    //Limit brightness percentage
    if(percent > 100)
    {
        percent = 100;
    }

    txHeader.ExtId = Keypad_TxId();
    txHeader.IDE = CAN_ID_EXT;
    txHeader.RTR = CAN_RTR_DATA;
    txHeader.DLC = 8;
    txHeader.TransmitGlobalTime = DISABLE;

    txData[0] = 0x04;
    txData[1] = 0x1B;
    txData[2] = 0x02;                       //Brightness command
    txData[3] = (uint8_t)((percent * 63U) / 100U);   //0-100 % -> 0x00-0x3F
    txData[4] = 0xFF;
    txData[5] = 0xFF;
    txData[6] = 0xFF;
    txData[7] = 0xFF;

    CAN_Transmit(&txHeader, txData);
}
