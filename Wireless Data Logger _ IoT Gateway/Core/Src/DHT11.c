#include <DHT11.h>

/* ==========================================================================
 * ========================================================================== */
extern TIM_HandleTypeDef htim1;

#define DHT11_TIMEOUT_US   200

void delay_us(uint16_t us)
{
    __HAL_TIM_SET_COUNTER(&htim1, 0);
    while (__HAL_TIM_GET_COUNTER(&htim1) < us);
}

/* ==========================================================================
 * ========================================================================== */

static void DHT11_SetPinOutput(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin   = DHT11_PIN;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(DHT11_PORT, &GPIO_InitStruct);
}

static void DHT11_SetPinInput(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin  = DHT11_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(DHT11_PORT, &GPIO_InitStruct);
}

/* ==========================================================================
 * ========================================================================== */
static uint8_t DHT11_WaitForLevel(GPIO_PinState level, uint16_t timeout_us)
{
    __HAL_TIM_SET_COUNTER(&htim1, 0);
    while (HAL_GPIO_ReadPin(DHT11_PORT, DHT11_PIN) != level)
    {
        if (__HAL_TIM_GET_COUNTER(&htim1) > timeout_us)
        {
            return 0; /* timeout */
        }
    }
    return 1;
}
/* ==========================================================================
 * ========================================================================== */

static void DHT11_Start(void)
{
    DHT11_SetPinOutput();
    HAL_GPIO_WritePin(DHT11_PORT, DHT11_PIN, GPIO_PIN_RESET);
    HAL_Delay(18);

    HAL_GPIO_WritePin(DHT11_PORT, DHT11_PIN, GPIO_PIN_SET);
    delay_us(30);

    DHT11_SetPinInput();
}

static uint8_t DHT11_CheckResponse(void)
{
    if (!DHT11_WaitForLevel(GPIO_PIN_RESET, DHT11_TIMEOUT_US)) return 0;
    if (!DHT11_WaitForLevel(GPIO_PIN_SET,   DHT11_TIMEOUT_US)) return 0;
    if (!DHT11_WaitForLevel(GPIO_PIN_RESET, DHT11_TIMEOUT_US)) return 0;
    return 1;
}

static uint8_t DHT11_ReadBit(uint8_t *ok)
{
    if (!DHT11_WaitForLevel(GPIO_PIN_SET, DHT11_TIMEOUT_US)) { *ok = 0; return 0; }

    __HAL_TIM_SET_COUNTER(&htim1, 0);
    if (!DHT11_WaitForLevel(GPIO_PIN_RESET, DHT11_TIMEOUT_US)) { *ok = 0; return 0; }
    uint16_t elapsed = __HAL_TIM_GET_COUNTER(&htim1);

    *ok = 1;
    return (elapsed > 40) ? 1 : 0;
}

static uint8_t DHT11_ReadByte(uint8_t *ok)
{
    uint8_t data = 0;
    for (uint8_t i = 0; i < 8; i++)
    {
        uint8_t bit_ok = 0;
        uint8_t bit = DHT11_ReadBit(&bit_ok);
        if (!bit_ok) { *ok = 0; return 0; }
        data = (data << 1) | bit;
    }
    *ok = 1;
    return data;
}

/* ==========================================================================
 * ========================================================================== */
DHT11_StatusTypeDef DHT11_ReadData(uint8_t *temperature, uint8_t *humidity)
{
    uint8_t ok;
    uint8_t Rh_byte1, Rh_byte2, Temp_byte1, Temp_byte2, checksum;

    DHT11_Start();

    if (!DHT11_CheckResponse())
    {
        DHT11_SetPinOutput();
        HAL_GPIO_WritePin(DHT11_PORT, DHT11_PIN, GPIO_PIN_SET);
        return DHT11_ERROR_TIMEOUT;
    }

    Rh_byte1   = DHT11_ReadByte(&ok); if (!ok) goto timeout_exit;
    Rh_byte2   = DHT11_ReadByte(&ok); if (!ok) goto timeout_exit;
    Temp_byte1 = DHT11_ReadByte(&ok); if (!ok) goto timeout_exit;
    Temp_byte2 = DHT11_ReadByte(&ok); if (!ok) goto timeout_exit;
    checksum   = DHT11_ReadByte(&ok); if (!ok) goto timeout_exit;


    DHT11_SetPinOutput();
    HAL_GPIO_WritePin(DHT11_PORT, DHT11_PIN, GPIO_PIN_SET);

    if (checksum != (uint8_t)(Rh_byte1 + Rh_byte2 + Temp_byte1 + Temp_byte2))
    {
        return DHT11_ERROR_CHECKSUM;
    }

    *humidity    = Rh_byte1;
    *temperature = Temp_byte1;

    return DHT11_OK;

timeout_exit:
    DHT11_SetPinOutput();
    HAL_GPIO_WritePin(DHT11_PORT, DHT11_PIN, GPIO_PIN_SET);
    return DHT11_ERROR_TIMEOUT;
}
