#include "i2c.h"
#include "system_error.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#define I2C_MUTEX_BLOCKING_TICKS portMAX_DELAY
#define I2C_TRANSACT_BLOCKING_TICKS 100

I2C_HandleTypeDef hi2c1;
SemaphoreHandle_t mtx = NULL;

static TaskHandle_t i2c1_task_to_notify = NULL;

void I2C1_init(void)
{
    if(mtx == NULL) {
        mtx = xSemaphoreCreateMutex();
    }

    hi2c1.Instance = I2C1;
    hi2c1.Init.Timing =0x0010020A;
    hi2c1.Init.OwnAddress1 = 0;
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2 = 0;
    hi2c1.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) {
        error_handler();
    }

    if (HAL_I2CEx_ConfigAnalogFilter(&hi2c1, I2C_ANALOGFILTER_ENABLE) != HAL_OK) {
        error_handler();
    }

    if (HAL_I2CEx_ConfigDigitalFilter(&hi2c1, 0) != HAL_OK) {
        error_handler();
    }
}

int I2C1_mem256_write(uint8_t bus_addr_7bit, uint8_t mem_addr, uint8_t *p_data, size_t len)
{
    int ret = -1;

    if( xSemaphoreTake(mtx, I2C_MUTEX_BLOCKING_TICKS ) != pdPASS) {
        return ret;
    }

    i2c1_task_to_notify = xTaskGetCurrentTaskHandle();

    if( HAL_I2C_Mem_Write_IT(&hi2c1, bus_addr_7bit, mem_addr, I2C_MEMADD_SIZE_8BIT, p_data, len) == HAL_OK &&
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(I2C_TRANSACT_BLOCKING_TICKS)) == pdPASS &&
        hi2c1.ErrorCode == HAL_I2C_ERROR_NONE) {
            ret = 0;
    }

    xSemaphoreGive(mtx);

    return ret;
}

void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    BaseType_t higher_prio_task_woken = pdFALSE;

    if(hi2c == &hi2c1) {
        vTaskNotifyGiveFromISR( i2c1_task_to_notify,
                                &higher_prio_task_woken );

        i2c1_task_to_notify = NULL;
        portYIELD_FROM_ISR(higher_prio_task_woken);
    } 
}

void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
    BaseType_t higher_prio_task_woken = pdFALSE;

    if(hi2c == &hi2c1) {
        vTaskNotifyGiveFromISR( i2c1_task_to_notify,
                                &higher_prio_task_woken );

        i2c1_task_to_notify = NULL;
        portYIELD_FROM_ISR(higher_prio_task_woken);
    } 
}

void HAL_I2C_MspInit(I2C_HandleTypeDef *i2cHandle)
{

    GPIO_InitTypeDef GPIO_InitStruct = {0};
    if (i2cHandle->Instance == I2C1) {
        __HAL_RCC_GPIOA_CLK_ENABLE();
        __HAL_RCC_GPIOB_CLK_ENABLE();
        /**I2C1 GPIO Configuration
        PA15     ------> I2C1_SCL
        PB7     ------> I2C1_SDA
        */
        GPIO_InitStruct.Pin = GPIO_PIN_15;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_OD;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
        GPIO_InitStruct.Alternate = GPIO_AF4_I2C1;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

        GPIO_InitStruct.Pin = GPIO_PIN_7;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_OD;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
        GPIO_InitStruct.Alternate = GPIO_AF4_I2C1;
        HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

        /* I2C1 clock enable */
        __HAL_RCC_I2C1_CLK_ENABLE();

        /* I2C1 interrupt Init */
        HAL_NVIC_SetPriority(I2C1_EV_IRQn, 5, 0);
        HAL_NVIC_EnableIRQ(I2C1_EV_IRQn);
    }
}

void HAL_I2C_MspDeInit(I2C_HandleTypeDef *i2cHandle)
{
    if (i2cHandle->Instance == I2C1) {
        /* Peripheral clock disable */
        __HAL_RCC_I2C1_CLK_DISABLE();

        /**I2C1 GPIO Configuration
        PA15     ------> I2C1_SCL
        PB7     ------> I2C1_SDA
        */
        HAL_GPIO_DeInit(GPIOA, GPIO_PIN_15);

        HAL_GPIO_DeInit(GPIOB, GPIO_PIN_7);

        /* I2C1 interrupt Deinit */
        HAL_NVIC_DisableIRQ(I2C1_EV_IRQn);
    }
}
