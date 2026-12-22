#ifndef PDM_PARAMS_H
#define PDM_PARAMS_H

#include <stdint.h>
#include <stdbool.h>

/*
 * ============================================================================
 * PDM PARAMETERS
 * ============================================================================
 *
 * Every value that can be changed from BusWrench lives in one structure,
 * PdmParams_t. At start-up it is loaded from the FRAM; if the FRAM is empty
 * or damaged, the factory values of Params_LoadFactory() are used.
 *
 * What is NOT here: the hardware description of the board (PROFET model,
 * KILIS, sense resistor, GPIO pins, ADC channels). That stays in
 * pdm_config.c because it depends on the PCB, not on the car.
 *
 * Units: integers only, so the structure is stored and sent over CAN
 * exactly as it is, with no float conversion.
 *   current      mA
 *   time         ms
 *   temperature  0.1 degC   (850 = 85.0 degC)
 *   voltage      mV         (11500 = 11.5 V)
 *   ratio        1/1000     (1000 = x1.000)
 *
 * Layout rule: fields are only ever ADDED at the end of a block and
 * PARAMS_VERSION is increased. A FRAM image with an older version can then
 * be upgraded instead of being thrown away.
 */

#define PARAMS_VERSION              1       //Increase when the layout changes

#define PARAMS_NUM_OUTPUTS          9       //H1 H2 H3 M1 M2 L1 L2 L3 L4
#define PARAMS_NUM_DIG_INPUTS       4       //D1 ... D4
#define PARAMS_NUM_AN_INPUTS        4       //S1 ... S4
#define PARAMS_NAME_LEN             12      //Characters, '\0' included

#define PARAMS_KEY_NONE             0       //Output not driven by a keypad key
#define PARAMS_INPUT_NONE           0       //Output not driven by an input


/*
 * ============================================================================
 * VALUE LISTS
 * ============================================================================
 */

//What a keypad key does to its output
typedef enum
{
    KEY_MODE_TOGGLE    = 0,     //Press: ON, press again: OFF
    KEY_MODE_MOMENTARY = 1      //ON only while the key is held

} KeyMode_t;

//How an ON output behaves
typedef enum
{
    OUT_MODE_STEADY = 0,        //Always on
    OUT_MODE_FLASH  = 1         //On/off with flashOn_ms / flashOff_ms

} OutputMode_t;

//State of the output right after power-up
typedef enum
{
    POWER_ON_OFF = 0,
    POWER_ON_ON  = 1

} PowerOnState_t;

//MCP9808 ALERT hysteresis: the only values the sensor accepts
typedef enum
{
    ALERT_HYST_0C   = 0,
    ALERT_HYST_1_5C = 1,
    ALERT_HYST_3C   = 2,
    ALERT_HYST_6C   = 3

} AlertHysteresis_t;

//Analog input sensor type (inputs: implemented in a later step)
typedef enum
{
    AN_TYPE_OFF  = 0,
    AN_TYPE_0_5V = 1,
    AN_TYPE_NTC  = 2

} AnalogType_t;


/*
 * ============================================================================
 * ONE OUTPUT
 * ============================================================================
 */

typedef struct
{
    char     name[PARAMS_NAME_LEN];     //Shown in BusWrench, e.g. "Rad fan"
    uint8_t  used;                      //0: output never switched on
    uint8_t  priority;                  //PDM_PRIORITY_HIGH / MEDIUM / LOW (load shedding)
    uint8_t  powerOnState;              //PowerOnState_t

    //Protection
    uint32_t maxCurrent_mA;             //Continuous limit
    uint32_t inrushCurrent_mA;          //Limit during the inrush time
    uint32_t shortCircuit_mA;           //Short circuit threshold
    uint32_t openLoad_mA;               //Below this: open load
    uint16_t inrushTime_ms;             //Inrush time after switch-on
    uint8_t  retryCount;                //Automatic restarts after a hard fault (0 = never)
    uint8_t  reserved1;
    uint16_t retryDelay_ms;             //Wait before each restart

    //Keypad
    uint8_t  key;                       //1 ... 15, PARAMS_KEY_NONE = no key
    uint8_t  keyMode;                   //KeyMode_t
    uint8_t  keyColor;                  //Key LED colour when ON (KeypadLedColor_t)
    uint8_t  outputMode;                //OutputMode_t
    uint16_t flashOn_ms;                //Flash: ON time
    uint16_t flashOff_ms;               //Flash: OFF time

    //Inputs (used in a later step)
    uint8_t  digitalInput;              //1 ... 4, PARAMS_INPUT_NONE = none
    uint8_t  analogInput;               //1 ... 4, PARAMS_INPUT_NONE = none
    int16_t  analogOn;                  //ON above this value (input units)
    int16_t  analogOff;                 //OFF below this value (input units)

    //Calibration
    uint16_t currentGain_permille;      //Measured current x gain / 1000 (1000 = no correction)

} OutputParams_t;


/*
 * ============================================================================
 * INPUTS (used in a later step)
 * ============================================================================
 */

typedef struct
{
    char     name[PARAMS_NAME_LEN];
    uint8_t  activeLow;                 //1: active when the contact closes to ground
    uint8_t  reserved;
    uint16_t debounce_ms;

} DigitalInputParams_t;

typedef struct
{
    char     name[PARAMS_NAME_LEN];
    char     unit[6];                   //e.g. "bar", "C"
    uint8_t  type;                      //AnalogType_t
    uint8_t  reserved;

    //0-5 V: straight line through two points
    uint16_t point1_mV;
    int16_t  point1Value;
    uint16_t point2_mV;
    int16_t  point2Value;

    //NTC
    uint32_t ntcR25_ohm;
    uint16_t ntcBeta;
    uint16_t reserved2;
    uint32_t pullUp_ohm;

} AnalogInputParams_t;


/*
 * ============================================================================
 * ALL PARAMETERS
 * ============================================================================
 */

typedef struct
{
    //CAN
    uint8_t  nodeId;                    //BusWrench node: 0x30 PDM_1, 0x31 PDM_2
    uint8_t  keypadAddress;             //J1939 address of the keypad (0x21)
    uint8_t  keypadBrightness;          //Key LEDs, 0 ... 100 %
    uint8_t  canBitrate;                //Bus speed / 125 kbit/s: 1, 2, 4, 8 (0 = 250, older FRAM image)
    uint16_t telemetryBaseId;           //Status frame ID, the others follow (0x300 / 0x400)
    uint16_t telemetryPeriod_ms;        //Telemetry interval

    //Board temperature: load shedding thresholds
    int16_t  tempWarning_dC;
    int16_t  tempLowOff_dC;             //LOW priority outputs OFF above this
    int16_t  tempLowOn_dC;              //... and back ON below this
    int16_t  tempMediumOff_dC;
    int16_t  tempMediumOn_dC;
    int16_t  tempCriticalOff_dC;        //All outputs OFF
    int16_t  tempCriticalOn_dC;

    //Board temperature: ALERT LED driven by the MCP9808
    int16_t  tempAlertLed_dC;
    uint8_t  tempAlertHyst;             //AlertHysteresis_t
    uint8_t  reserved2;

    //Battery voltage: load shedding thresholds
    uint16_t battWarning_mV;
    uint16_t battLowOff_mV;             //LOW priority outputs OFF below this
    uint16_t battLowOn_mV;              //... and back ON above this
    uint16_t battMediumOff_mV;
    uint16_t battMediumOn_mV;
    uint16_t battCriticalOff_mV;        //All outputs OFF
    uint16_t battCriticalOn_mV;

    //Fault detection times
    uint16_t shortConfirm_ms;           //Current above the short threshold for this long
    uint16_t openLoadConfirm_ms;        //Current below the open load threshold for this long
    uint16_t openLoadDelay_ms;          //No open load check in the first ms after switch-on

    //Calibration
    uint16_t battGain_permille;         //Measured voltage x gain / 1000

    OutputParams_t       output[PARAMS_NUM_OUTPUTS];
    DigitalInputParams_t digitalInput[PARAMS_NUM_DIG_INPUTS];
    AnalogInputParams_t  analogInput[PARAMS_NUM_AN_INPUTS];

} PdmParams_t;


/*
 * ============================================================================
 * PUBLIC DATA AND FUNCTIONS
 * ============================================================================
 */

extern PdmParams_t pdmParams;           //Parameters in use

void Params_LoadFactory(PdmParams_t *p);            //Fill with the factory values
bool Params_Check(const PdmParams_t *p);            //true if every value is in its range
uint8_t Params_CanCode(const PdmParams_t *p);        //CAN speed code 1/2/4/8 (BOOT_CAN_CODE_...)

#endif
