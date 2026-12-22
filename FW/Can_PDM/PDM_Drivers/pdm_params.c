#include "pdm_params.h"
#include "profet.h"             //PDM_PRIORITY_HIGH / MEDIUM / LOW
#include "keypad_manager.h"     //KEYPAD_LED_GREEN, KEYPAD_LED_AMBER_ORANGE
#include <string.h>

/*
 * ============================================================================
 * PARAMETERS IN USE
 * ============================================================================
 *
 * Filled at start-up (FRAM or factory values) and read by every module.
 * Written only by the parameter commands received from BusWrench.
 */

PdmParams_t pdmParams;


/*
 * ============================================================================
 * FACTORY VALUES
 * ============================================================================
 *
 * The values used until now by PDM_1 (front board): node 0x30, telemetry
 * 0x300, same thresholds and same keys. A board with an empty FRAM starts
 * with these values, then node, IDs and keys are changed from BusWrench.
 */

//Protection values of one output, in the order of the table below
typedef struct
{
    const char *name;
    uint8_t  key;
    uint8_t  priority;
    uint32_t maxCurrent_mA;
    uint32_t inrushCurrent_mA;
    uint16_t inrushTime_ms;
    uint32_t shortCircuit_mA;
    uint32_t openLoad_mA;

} OutputFactory_t;

static const OutputFactory_t outputFactory[PARAMS_NUM_OUTPUTS] =
{
    //name          key  priority               max     inrush  time   short   open load
    { "Rad fan",     8,  PDM_PRIORITY_HIGH,    21000,  81000,  1500,  50000,  1000 },   //H1
    { "Heater fan", 14,  PDM_PRIORITY_HIGH,    21000,  81000,  1500,  50000,  1000 },   //H2
    { "Wipers",     10,  PDM_PRIORITY_HIGH,    21000,  41000,  1500,  50000,   500 },   //H3
    { "High beam",   3,  PDM_PRIORITY_MEDIUM,  15000,  40000,  3000,  40000,   500 },   //M1
    { "Low beam",    2,  PDM_PRIORITY_MEDIUM,  15000,  40000,  3000,  40000,   500 },   //M2
    { "Side light",  1,  PDM_PRIORITY_LOW,      7500,  25000,  2500,  25000,   500 },   //L1
    { "L2",          0,  PDM_PRIORITY_LOW,      7500,  25000,  2500,  25000,   500 },   //L2
    { "L3",          0,  PDM_PRIORITY_LOW,      7500,  15000,  2500,  15000,   500 },   //L3
    { "L4",          0,  PDM_PRIORITY_LOW,      7500,  15000,  2500,  15000,   500 }    //L4
};


//Copies a name and always terminates it, even if it is too long
static void SetName(char *dest, const char *src)
{
    strncpy(dest, src, PARAMS_NAME_LEN - 1);
    dest[PARAMS_NAME_LEN - 1] = '\0';
}


/*
 * ============================================================================
 * Params_LoadFactory
 * ============================================================================
 */

void Params_LoadFactory(PdmParams_t *p)
{
    //Every field not written below (reserved bytes, unused name characters) is 0
    memset(p, 0, sizeof(PdmParams_t));

    //CAN
    p->nodeId             = 0x30;
    p->keypadAddress      = 0x21;
    p->keypadBrightness   = 100;
    p->canBitrate         = 2;          //250 kbit/s
    p->telemetryBaseId    = 0x300;
    p->telemetryPeriod_ms = 100;

    //Board temperature (0.1 degC)
    p->tempWarning_dC     = 700;
    p->tempLowOff_dC      = 850;
    p->tempLowOn_dC       = 800;
    p->tempMediumOff_dC   = 950;
    p->tempMediumOn_dC    = 900;
    p->tempCriticalOff_dC = 1000;
    p->tempCriticalOn_dC  = 950;

    p->tempAlertLed_dC    = 800;
    p->tempAlertHyst      = ALERT_HYST_1_5C;

    //Battery voltage (mV)
    p->battWarning_mV     = 11800;
    p->battLowOff_mV      = 11500;
    p->battLowOn_mV       = 12000;
    p->battMediumOff_mV   = 11200;
    p->battMediumOn_mV    = 11800;
    p->battCriticalOff_mV = 9500;
    p->battCriticalOn_mV  = 10500;

    //Fault detection times
    p->shortConfirm_ms    = 50;
    p->openLoadConfirm_ms = 200;
    p->openLoadDelay_ms   = 500;

    //Calibration
    p->battGain_permille  = 1000;

    //Outputs
    for(uint8_t i = 0; i < PARAMS_NUM_OUTPUTS; i++)
    {
        OutputParams_t *out = &p->output[i];
        const OutputFactory_t *f = &outputFactory[i];

        SetName(out->name, f->name);
        out->used                 = (f->key != PARAMS_KEY_NONE) ? 1 : 0;
        out->priority             = f->priority;
        out->powerOnState         = POWER_ON_OFF;

        out->maxCurrent_mA        = f->maxCurrent_mA;
        out->inrushCurrent_mA     = f->inrushCurrent_mA;
        out->inrushTime_ms        = f->inrushTime_ms;
        out->shortCircuit_mA      = f->shortCircuit_mA;
        out->openLoad_mA          = f->openLoad_mA;
        out->retryCount           = 0;          //Same as now: restart only from the key
        out->retryDelay_ms        = 1000;

        out->key                  = f->key;
        out->keyMode              = KEY_MODE_TOGGLE;
        out->keyColor             = KEYPAD_LED_GREEN;
        out->outputMode           = OUT_MODE_STEADY;
        out->flashOn_ms           = 400;
        out->flashOff_ms          = 400;

        out->digitalInput         = PARAMS_INPUT_NONE;
        out->analogInput          = PARAMS_INPUT_NONE;
        out->analogOn             = 0;
        out->analogOff            = 0;

        out->currentGain_permille = 1000;
    }

    //Digital inputs: contact to ground (pull-up fitted on the board)
    for(uint8_t i = 0; i < PARAMS_NUM_DIG_INPUTS; i++)
    {
        DigitalInputParams_t *in = &p->digitalInput[i];

        in->name[0]     = 'D';
        in->name[1]     = (char)('1' + i);
        in->activeLow   = 1;
        in->debounce_ms = 20;
    }

    //Analog inputs: off, 0.5 V = 0 ... 4.5 V = 100 if switched to 0-5 V
    for(uint8_t i = 0; i < PARAMS_NUM_AN_INPUTS; i++)
    {
        AnalogInputParams_t *in = &p->analogInput[i];

        in->name[0]     = 'S';
        in->name[1]     = (char)('1' + i);
        in->type        = AN_TYPE_OFF;
        in->point1_mV   = 500;
        in->point1Value = 0;
        in->point2_mV   = 4500;
        in->point2Value = 100;
        in->ntcR25_ohm  = 10000;
        in->ntcBeta     = 3950;
        in->pullUp_ohm  = 2200;
    }
}


/*
 * ============================================================================
 * Params_Check
 * ============================================================================
 *
 * Checks that every value is in a range the firmware can use. Called on the
 * values read from the FRAM and on every change received from BusWrench:
 * a wrong value is refused instead of reaching the outputs.
 */

//true if the text has its '\0' inside the field
static bool NameOk(const char *name, uint8_t size)
{
    return memchr(name, '\0', size) != NULL;
}

static bool OutputOk(const OutputParams_t *out)
{
    if(!NameOk(out->name, PARAMS_NAME_LEN))                         return false;
    if(out->used > 1 || out->powerOnState > POWER_ON_ON)            return false;
    if(out->priority < PDM_PRIORITY_HIGH ||
       out->priority > PDM_PRIORITY_LOW)                            return false;

    //Currents: open load < continuous <= inrush, continuous <= short circuit
    if(out->maxCurrent_mA == 0 || out->maxCurrent_mA > 100000)      return false;
    if(out->openLoad_mA >= out->maxCurrent_mA)                      return false;
    if(out->inrushCurrent_mA < out->maxCurrent_mA ||
       out->inrushCurrent_mA > 150000)                              return false;
    if(out->shortCircuit_mA < out->maxCurrent_mA ||
       out->shortCircuit_mA > 150000)                               return false;
    if(out->inrushTime_ms > 10000)                                  return false;
    if(out->retryCount > 10)                                        return false;
    if(out->retryDelay_ms < 100 || out->retryDelay_ms > 60000)      return false;

    //Keypad
    if(out->key > 15)                                               return false;
    if(out->keyMode > KEY_MODE_MOMENTARY)                           return false;
    if(out->keyColor > KEYPAD_LED_AMBER_ORANGE)                     return false;
    if(out->outputMode > OUT_MODE_FLASH)                            return false;
    if(out->outputMode == OUT_MODE_FLASH &&
       (out->flashOn_ms < 50 || out->flashOff_ms < 50))             return false;

    //Inputs
    if(out->digitalInput > PARAMS_NUM_DIG_INPUTS)                   return false;
    if(out->analogInput > PARAMS_NUM_AN_INPUTS)                     return false;
    if(out->analogInput != PARAMS_INPUT_NONE &&
       out->analogOff >= out->analogOn)                             return false;

    //Calibration: +/- 50 %
    if(out->currentGain_permille < 500 ||
       out->currentGain_permille > 1500)                            return false;

    return true;
}

bool Params_Check(const PdmParams_t *p)
{
    //CAN: node 0x7F is the rescue node of the bootloader
    if(p->nodeId == 0 || p->nodeId >= 0x7F)                         return false;
    if(p->keypadBrightness > 100)                                   return false;
    if(p->canBitrate != 0 && p->canBitrate != 1 && p->canBitrate != 2 &&
       p->canBitrate != 4 && p->canBitrate != 8)                    return false;

    //Telemetry: the last frame is base + 0x13 and must stay below 0x600
    if(p->telemetryBaseId == 0 ||
       p->telemetryBaseId + 0x13 >= 0x600)                          return false;
    if(p->telemetryPeriod_ms < 20 || p->telemetryPeriod_ms > 1000)  return false;

    //Temperature: each level switches back on below the switch-off value
    if(p->tempLowOn_dC      >= p->tempLowOff_dC)                    return false;
    if(p->tempMediumOn_dC   >= p->tempMediumOff_dC)                 return false;
    if(p->tempCriticalOn_dC >= p->tempCriticalOff_dC)               return false;
    if(p->tempCriticalOff_dC > 1250 || p->tempWarning_dC < 0)       return false;
    if(p->tempAlertLed_dC < 0 || p->tempAlertLed_dC > 1250)         return false;
    if(p->tempAlertHyst > ALERT_HYST_6C)                            return false;

    //Battery: each level switches back on above the switch-off value
    if(p->battLowOn_mV      <= p->battLowOff_mV)                    return false;
    if(p->battMediumOn_mV   <= p->battMediumOff_mV)                 return false;
    if(p->battCriticalOn_mV <= p->battCriticalOff_mV)               return false;
    if(p->battCriticalOff_mV < 6000 || p->battLowOn_mV > 16000)     return false;

    //Fault detection times
    if(p->shortConfirm_ms    < 10 || p->shortConfirm_ms    > 1000)  return false;
    if(p->openLoadConfirm_ms < 50 || p->openLoadConfirm_ms > 5000)  return false;
    if(p->openLoadDelay_ms > 10000)                                 return false;

    if(p->battGain_permille < 500 || p->battGain_permille > 1500)   return false;

    for(uint8_t i = 0; i < PARAMS_NUM_OUTPUTS; i++)
    {
        if(!OutputOk(&p->output[i]))                             return false;
    }

    for(uint8_t i = 0; i < PARAMS_NUM_DIG_INPUTS; i++)
    {
        const DigitalInputParams_t *in = &p->digitalInput[i];

        if(!NameOk(in->name, PARAMS_NAME_LEN))                      return false;
        if(in->activeLow > 1 || in->debounce_ms > 1000)             return false;
    }

    for(uint8_t i = 0; i < PARAMS_NUM_AN_INPUTS; i++)
    {
        const AnalogInputParams_t *in = &p->analogInput[i];

        if(!NameOk(in->name, PARAMS_NAME_LEN))                      return false;
        if(!NameOk(in->unit, sizeof(in->unit)))                     return false;
        if(in->type > AN_TYPE_NTC)                                  return false;
        if(in->point1_mV >= in->point2_mV || in->point2_mV > 5000)  return false;
    }

    return true;
}


/*
 * ============================================================================
 * Params_CanCode
 * ============================================================================
 *
 * CAN speed code (kbit/s / 125). 0 is found in FRAM images saved before this
 * field existed: those boards ran at 250 kbit/s.
 */
uint8_t Params_CanCode(const PdmParams_t *p)
{
    return (p->canBitrate == 0u) ? 2u : p->canBitrate;
}
