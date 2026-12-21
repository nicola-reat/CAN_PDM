#ifndef PDM_CONFIG_H
#define PDM_CONFIG_H

/*
 * One firmware for every PDM: node, CAN IDs and keypad address are
 * parameters (pdmParams), set from BusWrench and stored in the FRAM.
 */

//Battery sense resistor divider (hardware). Fine correction: pdmParams.battGain_permille
#define PDM_BATTERY_DIVIDER_RATIO    7.8f
//Global Battery sense config
extern float Batt_Sense;
//Temperature
extern float Pdm_Temp;

//Enum for pdm status
typedef enum
{
    PDM_STATE_INIT = 0,
    PDM_STATE_RUN,
    PDM_STATE_FAULT,
    PDM_STATE_OVERTEMP,
	PDM_STATE_UNDERVOLTAGE,
    PDM_STATE_SLEEP

} PDM_State_t;

extern PDM_State_t pdmState; //pdm state

#endif
