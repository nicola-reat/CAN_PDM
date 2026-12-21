#include "pdm_config.h"
#include "profet.h"
#include "pdm_params.h"

/*
 * ============================================================================
 * PDM HARDWARE DESCRIPTION
 * ============================================================================
 *
 * This file describes the board: PROFET models, enable pins, current sense
 * channels, KILIS and sense resistors. These values depend on the PCB only.
 *
 * Everything that depends on the car (current limits, priorities, keys,
 * thresholds) is in pdm_params.c. Each output points to its own settings
 * with .params.
 */

//Battery Sense
float Batt_Sense = 0.0f;
//Temperature
float Pdm_Temp = 0.0f;

PDM_State_t pdmState = PDM_STATE_INIT; //Set default state pdm init
//Array pointers for profet channels
ProfetChannel_t* profetChannels[] =
{
    &profet_H1,
    &profet_H2,
    &profet_H3,
    &profet_M1,
    &profet_M2,
    &profet_L1,
    &profet_L2,
    &profet_L3,
    &profet_L4
};

/*
 * ============================================================================
 * HIGH SIDE OUTPUTS
 * ============================================================================
 *
 * BTS7002-1EPP
 * 3x High current outputs
 *
 */

ProfetChannel_t profet_H1 =
{
    .model = PROFET_BTS7002_1EPP,
    .enablePort = PDM_H_OUT1_EN_GPIO_Port,
    .enablePin = PDM_H_OUT1_EN_Pin,
    .adcChannel = ADC_CH_IS_H1,
    .kilis = 22900.0f,
    .rSense = 1200.0f,
    .params = &pdmParams.output[0], //H1 settings
};

ProfetChannel_t profet_H2 =
{
    .model = PROFET_BTS7002_1EPP,
    .enablePort = PDM_H_OUT2_EN_GPIO_Port,
    .enablePin = PDM_H_OUT2_EN_Pin,
    .adcChannel = ADC_CH_IS_H2,
    .kilis = 22900.0f,
    .rSense = 1200.0f,
    .params = &pdmParams.output[1], //H2 settings
};

ProfetChannel_t profet_H3 =
{
    .model = PROFET_BTS7002_1EPP,
    .enablePort = PDM_H_OUT3_EN_GPIO_Port,
    .enablePin = PDM_H_OUT3_EN_Pin,
    .adcChannel = ADC_CH_IS_H3,
    .kilis = 22900.0f,
    .rSense = 1200.0f,
    .params = &pdmParams.output[2], //H3 settings
};


/*
 * ============================================================================
 * MEDIUM SIDE OUTPUTS
 * ============================================================================
 *
 * BTS7004-1EPZ
 * 2x Medium current outputs
 *
 */

ProfetChannel_t profet_M1 =
{
    .model = PROFET_BTS7004_1EPZ,
    .enablePort = PDM_M_OUT1_EN_GPIO_Port,
    .enablePin = PDM_M_OUT1_EN_Pin,
    .adcChannel = ADC_CH_IS_M1,
    .kilis = 20000.0f,
    .rSense = 1200.0f,
    .params = &pdmParams.output[3], //M1 settings
};

ProfetChannel_t profet_M2 =
{
    .model = PROFET_BTS7004_1EPZ,
    .enablePort = PDM_M_OUT2_EN_GPIO_Port,
    .enablePin = PDM_M_OUT2_EN_Pin,
    .adcChannel = ADC_CH_IS_M2,
    .kilis = 20000.0f,
    .rSense = 1200.0f,
    .params = &pdmParams.output[4], //M2 settings
};


/*
 * ============================================================================
 * LOW SIDE OUTPUTS
 * ============================================================================
 *
 * BTS7008-2EPZ
 * Dual channel PROFET devices
 *
 * NOTE:
 * L1/L2 share the same current sense pin, selected by DSEL1_2
 * L3/L4 share the same current sense pin, selected by DSEL3_4
 * L1 and L3 are channel 0 (IN0), L2 and L4 are channel 1 (IN1)
 *
 */

ProfetChannel_t profet_L1 =
{
    .model = PROFET_BTS7008_2EPZ,

    .enablePort = PDM_L_OUT1_EN_GPIO_Port,
    .enablePin = PDM_L_OUT1_EN_Pin,
    .adcChannel = ADC_CH_IS_L1_2,
    .dselPort = PDM_L_DSEL1_2_GPIO_Port,
    .dselPin = PDM_L_DSEL1_2_Pin,
    .dselChannel = 0,
    .kilis = 9500.0f,
    .rSense = 1200.0f,
    .params = &pdmParams.output[5], //L1 settings
};

ProfetChannel_t profet_L2 =
{
    .model = PROFET_BTS7008_2EPZ,
    .enablePort = PDM_L_OUT2_EN_GPIO_Port,
    .enablePin = PDM_L_OUT2_EN_Pin,
    .adcChannel = ADC_CH_IS_L1_2,
    .dselPort = PDM_L_DSEL1_2_GPIO_Port,
    .dselPin = PDM_L_DSEL1_2_Pin,
    .dselChannel = 1,
    .kilis = 9500.0f,
    .rSense = 1200.0f,
    .params = &pdmParams.output[6], //L2 settings
};

ProfetChannel_t profet_L3 =
{
    .model = PROFET_BTS7008_2EPZ,
    .enablePort = PDM_L_OUT3_EN_GPIO_Port,
    .enablePin = PDM_L_OUT3_EN_Pin,
    .adcChannel = ADC_CH_IS_L3_4,
    .dselPort = PDM_L_DSEL3_4_GPIO_Port,
    .dselPin = PDM_L_DSEL3_4_Pin,
    .dselChannel = 0,
    .kilis = 9500.0f,
    .rSense = 1200.0f,
    .params = &pdmParams.output[7], //L3 settings
};

ProfetChannel_t profet_L4 =
{
    .model = PROFET_BTS7008_2EPZ,
    .enablePort = PDM_L_OUT4_EN_GPIO_Port,
    .enablePin = PDM_L_OUT4_EN_Pin,
    .adcChannel = ADC_CH_IS_L3_4,
    .dselPort = PDM_L_DSEL3_4_GPIO_Port,
    .dselPin = PDM_L_DSEL3_4_Pin,
    .dselChannel = 1,
    .kilis = 9500.0f,
    .rSense = 1200.0f,
    .params = &pdmParams.output[8], //L4 settings
};
