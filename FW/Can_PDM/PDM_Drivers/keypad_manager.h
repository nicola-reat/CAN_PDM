#ifndef INC_KEYPAD_MANAGER_H_
#define INC_KEYPAD_MANAGER_H_

#include <stdint.h>
#include <stdbool.h>

#include "profet.h"
#include "pdm_params.h"

//The keypad has 15 keys (1..15): 0 means "this output has no key"
#define KEYPAD_KEY_NONE   PARAMS_KEY_NONE

//One button per output: the key number is in channel->params->key
typedef struct
{
    ProfetChannel_t *channel;   //Output driven by this button
    bool lastState;             //Key pressed at the last message (press edge detection)
    uint8_t ledKey;             //Key whose LED is driven now (follows a change from BusWrench)
    uint8_t lastLedMode;
    uint8_t lastLedState;
    uint32_t lastLedUpdate;
} KeypadButton_t;


typedef enum
{
    KEYPAD_LED_OFF     		 = 0x00,
    KEYPAD_LED_RED     		 = 0x01,
    KEYPAD_LED_GREEN   		 = 0x02,
    KEYPAD_LED_BLUE    		 = 0x03,
    KEYPAD_LED_YELLOW  		 = 0x04,
    KEYPAD_LED_CYAN          = 0x05,
    KEYPAD_LED_MAGENTA       = 0x06,
    KEYPAD_LED_WHITE   		 = 0x07,
	KEYPAD_LED_AMBER_ORANGE  = 0x08,
	KEYPAD_LED_YELLOW_GREEN  = 0x09

} KeypadLedColor_t;

//Keypad led mode
typedef enum
{
    KEYPAD_LED_MODE_OFF   = 0x00,
    KEYPAD_LED_MODE_ON    = 0x01,
    KEYPAD_LED_MODE_BLINK = 0x02

} KeypadLedMode_t;

void Keypad_Init(void);
void Keypad_ProcessMessage(uint8_t keyNumber,bool pressed);
void Keypad_UpdateLEDs(void);
void Keypad_SetBrightness(uint8_t percent);    //0 ... 100 %, every key

#endif
