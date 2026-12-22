#ifndef PDM_PARAM_IDS_H
#define PDM_PARAM_IDS_H

/*
 * ============================================================================
 * PDM PARAMETER NUMBERS - shared by the PDM firmware and BusWrench
 * ============================================================================
 *
 * Used with PARAM_READ / PARAM_WRITE of can_update_proto.h:
 *   PC -> 0x30 param index      read
 *   PC -> 0x31 param index 0 v0 v1 v2 v3   write (value little endian)
 *
 * The value is always 4 bytes: unsigned fields are sent as they are,
 * signed fields (int16) are sign-extended to 32 bits.
 *
 * Numbers start at 0x50: they never overlap the CAN_GAUGE ones (0x01 ... 0x4F).
 * CANUPD_PAR_NODE_ID (0x04) and CANUPD_PAR_CAN_BITRATE (0x0A, kbit/s) are
 * shared by every board: saved at once, used from the next start.
 *
 * index:
 *   global parameters   0
 *   outputs             0 ... 8  = H1 H2 H3 M1 M2 L1 L2 L3 L4
 *   digital inputs      0 ... 3  = D1 ... D4
 *   analog inputs       0 ... 3  = S1 ... S4
 *   texts               item x 4 + part, part 0 ... 2 = characters 0-3, 4-7, 8-11
 *
 * Units: see pdm_params.h (mA, ms, 0.1 degC, mV, 1/1000).
 */

/* ---------- CAN and keypad (global) ---------- */
#define PDM_PAR_KEYPAD_ADDRESS      0x50    //J1939 address of the keypad
#define PDM_PAR_KEYPAD_BRIGHTNESS   0x51    //0 ... 100 %
#define PDM_PAR_TLM_BASE_ID         0x52    //First telemetry frame ID
#define PDM_PAR_TLM_PERIOD          0x53    //ms

/* ---------- Board temperature, 0.1 degC (global) ---------- */
#define PDM_PAR_TEMP_WARNING        0x58
#define PDM_PAR_TEMP_LOW_OFF        0x59
#define PDM_PAR_TEMP_LOW_ON         0x5A
#define PDM_PAR_TEMP_MEDIUM_OFF     0x5B
#define PDM_PAR_TEMP_MEDIUM_ON      0x5C
#define PDM_PAR_TEMP_CRITICAL_OFF   0x5D
#define PDM_PAR_TEMP_CRITICAL_ON    0x5E
#define PDM_PAR_TEMP_ALERT_LED      0x5F    //ALERT LED of the MCP9808
#define PDM_PAR_TEMP_ALERT_HYST     0x60    //0 = 0 degC, 1 = 1.5, 2 = 3, 3 = 6

/* ---------- Battery voltage, mV (global) ---------- */
#define PDM_PAR_BATT_WARNING        0x61
#define PDM_PAR_BATT_LOW_OFF        0x62
#define PDM_PAR_BATT_LOW_ON         0x63
#define PDM_PAR_BATT_MEDIUM_OFF     0x64
#define PDM_PAR_BATT_MEDIUM_ON      0x65
#define PDM_PAR_BATT_CRITICAL_OFF   0x66
#define PDM_PAR_BATT_CRITICAL_ON    0x67

/* ---------- Fault detection and calibration (global) ---------- */
#define PDM_PAR_SHORT_CONFIRM       0x68    //ms
#define PDM_PAR_OPENLOAD_CONFIRM    0x69    //ms
#define PDM_PAR_OPENLOAD_DELAY      0x6A    //ms
#define PDM_PAR_BATT_GAIN           0x6B    //1/1000

/* ---------- Outputs (index = output 0 ... 8) ---------- */
#define PDM_PAR_OUT_NAME            0x70    //Text, index = output x 4 + part
#define PDM_PAR_OUT_USED            0x71
#define PDM_PAR_OUT_PRIORITY        0x72    //1 high, 2 medium, 3 low
#define PDM_PAR_OUT_POWER_ON        0x73    //0 off, 1 on
#define PDM_PAR_OUT_MAX_CURRENT     0x74    //mA
#define PDM_PAR_OUT_INRUSH_CURRENT  0x75    //mA
#define PDM_PAR_OUT_INRUSH_TIME     0x76    //ms
#define PDM_PAR_OUT_SHORT_CIRCUIT   0x77    //mA
#define PDM_PAR_OUT_OPEN_LOAD       0x78    //mA
#define PDM_PAR_OUT_RETRY_COUNT     0x79
#define PDM_PAR_OUT_RETRY_DELAY     0x7A    //ms
#define PDM_PAR_OUT_KEY             0x7B    //1 ... 15, 0 = none
#define PDM_PAR_OUT_KEY_MODE        0x7C    //0 toggle, 1 momentary
#define PDM_PAR_OUT_KEY_COLOR       0x7D    //Keypad LED colour when ON
#define PDM_PAR_OUT_MODE            0x7E    //0 steady, 1 flash
#define PDM_PAR_OUT_FLASH_ON        0x7F    //ms
#define PDM_PAR_OUT_FLASH_OFF       0x80    //ms
#define PDM_PAR_OUT_DIG_INPUT       0x81    //1 ... 4, 0 = none
#define PDM_PAR_OUT_AN_INPUT        0x82    //1 ... 4, 0 = none
#define PDM_PAR_OUT_AN_ON           0x83    //int16, input units
#define PDM_PAR_OUT_AN_OFF          0x84    //int16, input units
#define PDM_PAR_OUT_CURRENT_GAIN    0x85    //1/1000

/* ---------- Digital inputs (index = input 0 ... 3) ---------- */
#define PDM_PAR_DIN_NAME            0x90    //Text, index = input x 4 + part
#define PDM_PAR_DIN_ACTIVE_LOW      0x91
#define PDM_PAR_DIN_DEBOUNCE        0x92    //ms

/* ---------- Analog inputs (index = input 0 ... 3) ---------- */
#define PDM_PAR_AIN_NAME            0xA0    //Text, index = input x 4 + part
#define PDM_PAR_AIN_UNIT            0xA1    //Text, index = input x 4 + part (part 0 ... 1, 5 characters)
#define PDM_PAR_AIN_TYPE            0xA2    //0 off, 1 0-5 V, 2 NTC
#define PDM_PAR_AIN_P1_MV           0xA3
#define PDM_PAR_AIN_P1_VALUE        0xA4    //int16
#define PDM_PAR_AIN_P2_MV           0xA5
#define PDM_PAR_AIN_P2_VALUE        0xA6    //int16
#define PDM_PAR_AIN_NTC_R25         0xA7    //ohm
#define PDM_PAR_AIN_NTC_BETA        0xA8
#define PDM_PAR_AIN_PULLUP          0xA9    //ohm

/* ---------- Information, read only (global) ---------- */
#define PDM_PAR_INFO_SOURCE         0xF0    //StoreSource_t: 0 FRAM A, 1 FRAM B, 2 factory (empty), 3 factory (error)
#define PDM_PAR_INFO_SEQUENCE       0xF1    //Save counter of the copy in use
#define PDM_PAR_INFO_VERSION        0xF2    //PARAMS_VERSION
#define PDM_PAR_INFO_ACTIVE_NODE    0xF3    //Node in use now (NODE_ID is the one for the next boot)

/* ---------- Maintenance (write only, global) ---------- */
#define PDM_PAR_FRAM_ERASE          0xF8    //Write PDM_FRAM_ERASE_KEY: both FRAM copies erased,
                                            //factory values (node included) at the next start
#define PDM_FRAM_ERASE_KEY          0x45524153u     //"ERAS": any other value is refused

/* ---------- Output command (write only, index = output, not saved) ---------- */
#define PDM_PAR_OUTPUT_CMD          0xF9    //0 = OFF, 1 = ON (an output in fault is reset and
                                            //switched on, as with a key press)

#endif
