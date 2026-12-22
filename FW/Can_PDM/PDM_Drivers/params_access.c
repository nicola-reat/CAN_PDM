#include "params_access.h"
#include "pdm_params.h"
#include "pdm_param_ids.h"
#include "params_store.h"
#include "can_update_proto.h"
#include "mcp9808.h"
#include "keypad_manager.h"
#include "profet.h"              //profetChannels, output command
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stddef.h>
#include <string.h>
#include <stdbool.h>

//I2C lock, created in freertos.c
extern osMutexId i2cMutexHandle;

/*
 * ============================================================================
 * PARAMETER TABLE
 * ============================================================================
 *
 * One line per numeric parameter: where it is (which block, offset inside
 * the block), how big it is and whether it is signed. Read and write are the
 * same code for every line.
 */

typedef enum
{
    SCOPE_GLOBAL = 0,       //Field of PdmParams_t, index must be 0
    SCOPE_OUTPUT,           //Field of OutputParams_t, index = output
    SCOPE_DIG_INPUT,        //Field of DigitalInputParams_t, index = input
    SCOPE_AN_INPUT          //Field of AnalogInputParams_t, index = input

} ParamScope_t;

typedef struct
{
    uint8_t  id;            //PDM_PAR_...
    uint8_t  scope;         //ParamScope_t
    uint8_t  size;          //1, 2 or 4 bytes
    uint8_t  isSigned;      //1: int16 field
    uint16_t offset;        //offsetof() inside the block

} ParamDesc_t;

#define G(id, field, sg)   { id, SCOPE_GLOBAL,    sizeof(((PdmParams_t *)0)->field),          sg, offsetof(PdmParams_t, field) }
#define O(id, field, sg)   { id, SCOPE_OUTPUT,    sizeof(((OutputParams_t *)0)->field),       sg, offsetof(OutputParams_t, field) }
#define D(id, field, sg)   { id, SCOPE_DIG_INPUT, sizeof(((DigitalInputParams_t *)0)->field), sg, offsetof(DigitalInputParams_t, field) }
#define A(id, field, sg)   { id, SCOPE_AN_INPUT,  sizeof(((AnalogInputParams_t *)0)->field),  sg, offsetof(AnalogInputParams_t, field) }

static const ParamDesc_t paramTable[] =
{
    G(PDM_PAR_KEYPAD_ADDRESS,     keypadAddress,       0),
    G(PDM_PAR_KEYPAD_BRIGHTNESS,  keypadBrightness,    0),
    G(PDM_PAR_TLM_BASE_ID,        telemetryBaseId,     0),
    G(PDM_PAR_TLM_PERIOD,         telemetryPeriod_ms,  0),

    G(PDM_PAR_TEMP_WARNING,       tempWarning_dC,      1),
    G(PDM_PAR_TEMP_LOW_OFF,       tempLowOff_dC,       1),
    G(PDM_PAR_TEMP_LOW_ON,        tempLowOn_dC,        1),
    G(PDM_PAR_TEMP_MEDIUM_OFF,    tempMediumOff_dC,    1),
    G(PDM_PAR_TEMP_MEDIUM_ON,     tempMediumOn_dC,     1),
    G(PDM_PAR_TEMP_CRITICAL_OFF,  tempCriticalOff_dC,  1),
    G(PDM_PAR_TEMP_CRITICAL_ON,   tempCriticalOn_dC,   1),
    G(PDM_PAR_TEMP_ALERT_LED,     tempAlertLed_dC,     1),
    G(PDM_PAR_TEMP_ALERT_HYST,    tempAlertHyst,       0),

    G(PDM_PAR_BATT_WARNING,       battWarning_mV,      0),
    G(PDM_PAR_BATT_LOW_OFF,       battLowOff_mV,       0),
    G(PDM_PAR_BATT_LOW_ON,        battLowOn_mV,        0),
    G(PDM_PAR_BATT_MEDIUM_OFF,    battMediumOff_mV,    0),
    G(PDM_PAR_BATT_MEDIUM_ON,     battMediumOn_mV,     0),
    G(PDM_PAR_BATT_CRITICAL_OFF,  battCriticalOff_mV,  0),
    G(PDM_PAR_BATT_CRITICAL_ON,   battCriticalOn_mV,   0),

    G(PDM_PAR_SHORT_CONFIRM,      shortConfirm_ms,     0),
    G(PDM_PAR_OPENLOAD_CONFIRM,   openLoadConfirm_ms,  0),
    G(PDM_PAR_OPENLOAD_DELAY,     openLoadDelay_ms,    0),
    G(PDM_PAR_BATT_GAIN,          battGain_permille,   0),

    O(PDM_PAR_OUT_USED,           used,                0),
    O(PDM_PAR_OUT_PRIORITY,       priority,            0),
    O(PDM_PAR_OUT_POWER_ON,       powerOnState,        0),
    O(PDM_PAR_OUT_MAX_CURRENT,    maxCurrent_mA,       0),
    O(PDM_PAR_OUT_INRUSH_CURRENT, inrushCurrent_mA,    0),
    O(PDM_PAR_OUT_INRUSH_TIME,    inrushTime_ms,       0),
    O(PDM_PAR_OUT_SHORT_CIRCUIT,  shortCircuit_mA,     0),
    O(PDM_PAR_OUT_OPEN_LOAD,      openLoad_mA,         0),
    O(PDM_PAR_OUT_RETRY_COUNT,    retryCount,          0),
    O(PDM_PAR_OUT_RETRY_DELAY,    retryDelay_ms,       0),
    O(PDM_PAR_OUT_KEY,            key,                 0),
    O(PDM_PAR_OUT_KEY_MODE,       keyMode,             0),
    O(PDM_PAR_OUT_KEY_COLOR,      keyColor,            0),
    O(PDM_PAR_OUT_MODE,           outputMode,          0),
    O(PDM_PAR_OUT_FLASH_ON,       flashOn_ms,          0),
    O(PDM_PAR_OUT_FLASH_OFF,      flashOff_ms,         0),
    O(PDM_PAR_OUT_DIG_INPUT,      digitalInput,        0),
    O(PDM_PAR_OUT_AN_INPUT,       analogInput,         0),
    O(PDM_PAR_OUT_AN_ON,          analogOn,            1),
    O(PDM_PAR_OUT_AN_OFF,         analogOff,           1),
    O(PDM_PAR_OUT_CURRENT_GAIN,   currentGain_permille, 0),

    D(PDM_PAR_DIN_ACTIVE_LOW,     activeLow,           0),
    D(PDM_PAR_DIN_DEBOUNCE,       debounce_ms,         0),

    A(PDM_PAR_AIN_TYPE,           type,                0),
    A(PDM_PAR_AIN_P1_MV,          point1_mV,           0),
    A(PDM_PAR_AIN_P1_VALUE,       point1Value,         1),
    A(PDM_PAR_AIN_P2_MV,          point2_mV,           0),
    A(PDM_PAR_AIN_P2_VALUE,       point2Value,         1),
    A(PDM_PAR_AIN_NTC_R25,        ntcR25_ohm,          0),
    A(PDM_PAR_AIN_NTC_BETA,       ntcBeta,             0),
    A(PDM_PAR_AIN_PULLUP,         pullUp_ohm,          0),
};

#define PARAM_TABLE_COUNT   (sizeof(paramTable) / sizeof(paramTable[0]))

//Text parameters: one entry per text field
typedef struct
{
    uint8_t id;
    uint8_t scope;
    uint8_t parts;          //4-character parts (3 for a 12-byte field, 2 for the 6-byte unit)
    uint8_t length;         //Field size, '\0' included
    uint16_t offset;

} TextDesc_t;

static const TextDesc_t textTable[] =
{
    { PDM_PAR_OUT_NAME, SCOPE_OUTPUT,    3, PARAMS_NAME_LEN, offsetof(OutputParams_t, name) },
    { PDM_PAR_DIN_NAME, SCOPE_DIG_INPUT, 3, PARAMS_NAME_LEN, offsetof(DigitalInputParams_t, name) },
    { PDM_PAR_AIN_NAME, SCOPE_AN_INPUT,  3, PARAMS_NAME_LEN, offsetof(AnalogInputParams_t, name) },
    { PDM_PAR_AIN_UNIT, SCOPE_AN_INPUT,  2, 6,               offsetof(AnalogInputParams_t, unit) },
};

#define TEXT_TABLE_COUNT    (sizeof(textTable) / sizeof(textTable[0]))

//Copy used to try a change before it reaches pdmParams
static PdmParams_t trial;

//Node of the BusWrench protocol until the next boot (0 = not read yet)
static uint8_t activeNode = 0;


/*
 * ============================================================================
 * HELPERS
 * ============================================================================
 */

//Start of the block of 'scope' number 'index' inside p, NULL if the index is out of range
static uint8_t *Params_Block(PdmParams_t *p, uint8_t scope, uint8_t index)
{
    switch(scope)
    {
        case SCOPE_GLOBAL:
            return (index == 0u) ? (uint8_t *)p : NULL;

        case SCOPE_OUTPUT:
            return (index < PARAMS_NUM_OUTPUTS) ? (uint8_t *)&p->output[index] : NULL;

        case SCOPE_DIG_INPUT:
            return (index < PARAMS_NUM_DIG_INPUTS) ? (uint8_t *)&p->digitalInput[index] : NULL;

        case SCOPE_AN_INPUT:
            return (index < PARAMS_NUM_AN_INPUTS) ? (uint8_t *)&p->analogInput[index] : NULL;

        default:
            return NULL;
    }
}

static const ParamDesc_t *Params_Find(uint8_t id)
{
    for(uint32_t i = 0; i < PARAM_TABLE_COUNT; i++)
    {
        if(paramTable[i].id == id)
        {
            return &paramTable[i];
        }
    }
    return NULL;
}

static const TextDesc_t *Params_FindText(uint8_t id)
{
    for(uint32_t i = 0; i < TEXT_TABLE_COUNT; i++)
    {
        if(textTable[i].id == id)
        {
            return &textTable[i];
        }
    }
    return NULL;
}

//Field -> 32-bit value (int16 sign-extended)
static uint32_t Params_GetField(const uint8_t *field, const ParamDesc_t *d)
{
    switch(d->size)
    {
        case 1:
            return *field;

        case 2:
        {
            uint16_t v;
            memcpy(&v, field, 2);
            return d->isSigned ? (uint32_t)(int32_t)(int16_t)v : v;
        }

        default:
        {
            uint32_t v;
            memcpy(&v, field, 4);
            return v;
        }
    }
}

//32-bit value -> field. false if the value does not fit in the field.
static bool Params_SetField(uint8_t *field, const ParamDesc_t *d, uint32_t value)
{
    switch(d->size)
    {
        case 1:
            if(value > 0xFFu)
            {
                return false;
            }
            *field = (uint8_t)value;
            return true;

        case 2:
        {
            uint16_t v;

            if(d->isSigned)
            {
                int32_t s = (int32_t)value;
                if(s < -32768 || s > 32767)
                {
                    return false;
                }
                v = (uint16_t)(int16_t)s;
            }
            else
            {
                if(value > 0xFFFFu)
                {
                    return false;
                }
                v = (uint16_t)value;
            }

            memcpy(field, &v, 2);
            return true;
        }

        default:
            memcpy(field, &value, 4);
            return true;
    }
}


/*
 * ============================================================================
 * Params_Read
 * ============================================================================
 */
uint8_t Params_Read(uint8_t param, uint8_t index, uint32_t *value)
{
    const ParamDesc_t *d = Params_Find(param);
    const TextDesc_t *t = Params_FindText(param);

    if(d != NULL)
    {
        const uint8_t *block = Params_Block(&pdmParams, d->scope, index);
        if(block == NULL)
        {
            return CANUPD_ST_UNKNOWN;
        }
        *value = Params_GetField(block + d->offset, d);
        return CANUPD_ST_OK;
    }

    if(t != NULL)
    {
        uint8_t item = index / 4u;
        uint8_t part = index % 4u;
        const uint8_t *block = Params_Block(&pdmParams, t->scope, item);

        if(block == NULL || part >= t->parts)
        {
            return CANUPD_ST_UNKNOWN;
        }

        //4 characters, the last part of a short field padded with 0
        uint8_t chars[4] = { 0, 0, 0, 0 };
        for(uint8_t i = 0; i < 4u; i++)
        {
            uint8_t pos = (uint8_t)(part * 4u + i);
            if(pos < t->length)
            {
                chars[i] = block[t->offset + pos];
            }
        }
        memcpy(value, chars, 4);
        return CANUPD_ST_OK;
    }

    switch(param)
    {
        case CANUPD_PAR_NODE_ID:
            if(index != 0u) return CANUPD_ST_UNKNOWN;
            *value = pdmParams.nodeId;
            return CANUPD_ST_OK;

        case CANUPD_PAR_CAN_BITRATE:        //Speed for the next start, in kbit/s
            if(index != 0u) return CANUPD_ST_UNKNOWN;
            *value = (uint32_t)Params_CanCode(&pdmParams) * 125u;
            return CANUPD_ST_OK;

        case PDM_PAR_INFO_SOURCE:
            if(index != 0u) return CANUPD_ST_UNKNOWN;
            *value = (uint32_t)Store_GetSource();
            return CANUPD_ST_OK;

        case PDM_PAR_INFO_SEQUENCE:
            if(index != 0u) return CANUPD_ST_UNKNOWN;
            *value = Store_GetSequence();
            return CANUPD_ST_OK;

        case PDM_PAR_INFO_VERSION:
            if(index != 0u) return CANUPD_ST_UNKNOWN;
            *value = PARAMS_VERSION;
            return CANUPD_ST_OK;

        case PDM_PAR_INFO_ACTIVE_NODE:
            if(index != 0u) return CANUPD_ST_UNKNOWN;
            *value = Params_GetActiveNode();
            return CANUPD_ST_OK;

        default:
            return CANUPD_ST_UNKNOWN;
    }
}


/*
 * ============================================================================
 * Params_Write
 * ============================================================================
 *
 * The change is made on a copy and the WHOLE copy is checked with
 * Params_Check(). Only if it passes is the field written into pdmParams:
 * a wrong combination never reaches the outputs, not even for a moment.
 *
 * The node ID is special: saved into the FRAM at once, used from the next
 * boot (changing it now would cut the dialogue with BusWrench).
 */
uint8_t Params_Write(uint8_t param, uint8_t index, uint32_t value)
{
    const ParamDesc_t *d = Params_Find(param);
    const TextDesc_t *t = Params_FindText(param);
    uint8_t *trialField;
    uint8_t *liveField;
    uint8_t length;

    memcpy(&trial, &pdmParams, sizeof(PdmParams_t));

    if(d != NULL)
    {
        uint8_t *block = Params_Block(&trial, d->scope, index);
        if(block == NULL)
        {
            return CANUPD_ST_UNKNOWN;
        }
        if(!Params_SetField(block + d->offset, d, value))
        {
            return CANUPD_ST_INVALID;
        }

        trialField = block + d->offset;
        liveField = Params_Block(&pdmParams, d->scope, index) + d->offset;
        length = d->size;
    }
    else if(t != NULL)
    {
        uint8_t item = index / 4u;
        uint8_t part = index % 4u;
        uint8_t *block = Params_Block(&trial, t->scope, item);

        if(block == NULL || part >= t->parts)
        {
            return CANUPD_ST_UNKNOWN;
        }

        //Copy the 4 characters of this part, then make sure the text ends inside the field
        uint8_t chars[4];
        memcpy(chars, &value, 4);
        for(uint8_t i = 0; i < 4u; i++)
        {
            uint8_t pos = (uint8_t)(part * 4u + i);
            if(pos < t->length)
            {
                block[t->offset + pos] = chars[i];
            }
        }
        block[t->offset + t->length - 1u] = '\0';

        trialField = block + t->offset;
        liveField = Params_Block(&pdmParams, t->scope, item) + t->offset;
        length = t->length;
    }
    else if(param == CANUPD_PAR_NODE_ID)
    {
        if(index != 0u || value == 0u || value >= 0x7Fu)
        {
            return CANUPD_ST_INVALID;
        }

        uint8_t oldNode = pdmParams.nodeId;
        (void)Params_GetActiveNode();       //Keep the current node for this session

        pdmParams.nodeId = (uint8_t)value;
        if(!Store_Save(&pdmParams))
        {
            pdmParams.nodeId = oldNode;
            return CANUPD_ST_FLASH;
        }
        return CANUPD_ST_OK;
    }
    else if(param == CANUPD_PAR_CAN_BITRATE)
    {
        //Saved at once, used from the next start (the bus keeps working until then)
        if(index != 0u || (value != 125u && value != 250u && value != 500u && value != 1000u))
        {
            return CANUPD_ST_INVALID;
        }

        uint8_t oldCode = pdmParams.canBitrate;
        pdmParams.canBitrate = (uint8_t)(value / 125u);
        if(!Store_Save(&pdmParams))
        {
            pdmParams.canBitrate = oldCode;
            return CANUPD_ST_FLASH;
        }
        return CANUPD_ST_OK;
    }
    else if(param == PDM_PAR_OUTPUT_CMD)
    {
        //Same as a key press: the keypad LED follows and the key still works.
        //Load shedding and the protections keep priority over this command.
        if(index >= PARAMS_NUM_OUTPUTS || value > 1u)
        {
            return CANUPD_ST_INVALID;
        }

        ProfetChannel_t *channel = profetChannels[index];
        if(!channel->params->used)
        {
            return CANUPD_ST_INVALID;
        }

        if(value == 1u && CHANNEL_FAULTED(channel))
        {
            Profet_ResetFault(channel);
        }
        channel->requestedState = (value == 1u);
        return CANUPD_ST_OK;
    }
    else if(param == PDM_PAR_FRAM_ERASE)
    {
        //Only with the key: a wrong frame never erases the settings
        if(index != 0u || value != PDM_FRAM_ERASE_KEY)
        {
            return CANUPD_ST_INVALID;
        }
        return Store_Erase() ? CANUPD_ST_OK : CANUPD_ST_FLASH;
    }
    else
    {
        return CANUPD_ST_UNKNOWN;     //Unknown, or read-only information
    }

    if(!Params_Check(&trial))
    {
        return CANUPD_ST_INVALID;
    }

    //Accepted: copy only this field, the rest of pdmParams is untouched.
    //Numbers are copied with one aligned store, so a task reading the field
    //at the same moment sees either the old or the new value, never a mix.
    switch(length)
    {
        case 1:  *liveField = *trialField;                                  break;
        case 2:  *(volatile uint16_t *)liveField = *(uint16_t *)trialField; break;
        case 4:  *(volatile uint32_t *)liveField = *(uint32_t *)trialField; break;
        default: memcpy(liveField, trialField, length);                     break;   //Texts
    }

    //Settings kept by other chips
    if(param == PDM_PAR_TEMP_ALERT_LED || param == PDM_PAR_TEMP_ALERT_HYST ||
       param == PDM_PAR_TEMP_CRITICAL_OFF || param == PDM_PAR_KEYPAD_BRIGHTNESS)
    {
        Params_ApplyHardware();
    }

    return CANUPD_ST_OK;
}


/*
 * ============================================================================
 * Params_SaveAll / Params_FactoryReset
 * ============================================================================
 */
uint8_t Params_SaveAll(void)
{
    if(!Params_Check(&pdmParams))
    {
        return CANUPD_ST_INVALID;
    }

    return Store_Save(&pdmParams) ? CANUPD_ST_OK : CANUPD_ST_FLASH;
}

uint8_t Params_FactoryReset(void)
{
    Params_LoadFactory(&trial);

    //The identity of the board stays: it is still the same PDM on the same bus
    trial.nodeId = pdmParams.nodeId;
    trial.telemetryBaseId = pdmParams.telemetryBaseId;
    trial.keypadAddress = pdmParams.keypadAddress;
    trial.canBitrate = pdmParams.canBitrate;

    memcpy(&pdmParams, &trial, sizeof(PdmParams_t));
    Params_ApplyHardware();

    return Store_Save(&pdmParams) ? CANUPD_ST_OK : CANUPD_ST_FLASH;
}


/*
 * ============================================================================
 * Params_GetActiveNode
 * ============================================================================
 *
 * The node read at start-up, kept until the next boot.
 */
uint8_t Params_GetActiveNode(void)
{
    if(activeNode == 0u)
    {
        activeNode = pdmParams.nodeId;
    }
    return activeNode;
}


/*
 * ============================================================================
 * Params_ApplyHardware
 * ============================================================================
 *
 * MCP9808: ALERT LED threshold, hysteresis and critical limit are registers
 * of the sensor, written here. Keypad: the brightness is a command.
 * Called at start-up (main) and when one of these parameters changes.
 */
void Params_ApplyHardware(void)
{
    static const uint16_t alertHyst[] = { MCP9808_HYSTERESIS_0C, MCP9808_HYSTERESIS_1_5C,
                                          MCP9808_HYSTERESIS_3C, MCP9808_HYSTERESIS_6C };
    bool rtosRunning = (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING);

    if(rtosRunning)
    {
        osMutexWait(i2cMutexHandle, osWaitForever);
    }

    MCP9808_Init((float)pdmParams.tempAlertLed_dC / 10.0f,
                 (float)pdmParams.tempCriticalOff_dC / 10.0f,
                 alertHyst[pdmParams.tempAlertHyst & 3U]);

    if(rtosRunning)
    {
        osMutexRelease(i2cMutexHandle);
    }

    Keypad_SetBrightness(pdmParams.keypadBrightness);
}
