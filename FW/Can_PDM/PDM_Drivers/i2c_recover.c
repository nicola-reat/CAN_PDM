#include "i2c_recover.h"
#include "main.h"

//I2C1 pins (see i2c.c): PB6 = SCL, PB7 = SDA, pull-ups on the board
#define I2C_PORT        GPIOB
#define I2C_SCL_PIN     GPIO_PIN_6
#define I2C_SDA_PIN     GPIO_PIN_7
#define I2C_MAX_CLOCKS  9u

//Half period of the recovery clock: 1 ms (500 Hz). I2C has no minimum speed.
static void HalfPeriod(void)
{
    HAL_Delay(1);
}

static bool SdaHigh(void)
{
    return HAL_GPIO_ReadPin(I2C_PORT, I2C_SDA_PIN) == GPIO_PIN_SET;
}

bool I2C1_BusRecover(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();

    //Both lines released (high) before they become outputs: no false START
    HAL_GPIO_WritePin(I2C_PORT, I2C_SCL_PIN | I2C_SDA_PIN, GPIO_PIN_SET);
    gpio.Pin = I2C_SCL_PIN | I2C_SDA_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(I2C_PORT, &gpio);
    HalfPeriod();

    //A chip holding SDA low: give it the clocks it is waiting for
    for(uint32_t i = 0; i < I2C_MAX_CLOCKS && !SdaHigh(); i++)
    {
        HAL_GPIO_WritePin(I2C_PORT, I2C_SCL_PIN, GPIO_PIN_RESET);
        HalfPeriod();
        HAL_GPIO_WritePin(I2C_PORT, I2C_SCL_PIN, GPIO_PIN_SET);
        HalfPeriod();
    }

    //STOP: SDA goes from low to high while SCL is high
    HAL_GPIO_WritePin(I2C_PORT, I2C_SCL_PIN, GPIO_PIN_RESET);
    HalfPeriod();
    HAL_GPIO_WritePin(I2C_PORT, I2C_SDA_PIN, GPIO_PIN_RESET);
    HalfPeriod();
    HAL_GPIO_WritePin(I2C_PORT, I2C_SCL_PIN, GPIO_PIN_SET);
    HalfPeriod();
    HAL_GPIO_WritePin(I2C_PORT, I2C_SDA_PIN, GPIO_PIN_SET);
    HalfPeriod();

    bool busFree = SdaHigh();

    //Back to reset state: MX_I2C1_Init() sets the pins for the I2C peripheral
    HAL_GPIO_DeInit(I2C_PORT, I2C_SCL_PIN | I2C_SDA_PIN);
    return busFree;
}
