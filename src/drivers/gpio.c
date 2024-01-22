#include "stm32g4xx_hal.h"
#include "gpio.h"

#define ANALOG_EN_PIN           GPIO_PIN_15
#define ANALOG_EN_PORT          GPIOC

#define nDISP_EN_PIN            GPIO_PIN_2
#define nDISP_EN_PORT           GPIOA

#define OLED_BOOST_EN_PIN       GPIO_PIN_0
#define OLED_BOOST_EN_PORT      GPIOA

#define ADG714_SYNC_PIN         GPIO_PIN_15
#define ADG714_SYNC_PORT        GPIOA

#define ADS127L11_CS_PIN        GPIO_PIN_12
#define ADS127L11_CS_PORT       GPIOB

#define ADS127L11_RESET_PIN     GPIO_PIN_6
#define ADS127L11_RESET_PORT    GPIOC

#define ADS127L11_DRDY_PIN      GPIO_PIN_11
#define ADS127L11_DRDY_PORT     GPIOB

#define FILT_MODE_PIN           GPIO_PIN_6
#define FILT_MODE_PORT          GPIOA

#define MCO_PIN                 GPIO_PIN_8
#define MCO_PORT                GPIOA

#define nBAT_MEAS_PIN           GPIO_PIN_13
#define nBAT_MEAS_PORT          GPIOC

#define nCHARGE_PIN             GPIO_PIN_1
#define nCHARGE_PORT            GPIOA

#define USB_POWER_DET_PIN       GPIO_PIN_9
#define USB_POWER_DET_PORT      GPIOB

#define BUTTON_CW_PIN           GPIO_PIN_6
#define BUTTON_CW_PORT          GPIOB

#define BUTTON_CCW_PIN          GPIO_PIN_3
#define BUTTON_CCW_PORT         GPIOB

#define BUTTON_PUSH_PIN         GPIO_PIN_4
#define BUTTON_PUSH_PORT        GPIOB

void GPIO_init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();

    // Analog power supply enable
    GPIO_InitStruct.Pin = ANALOG_EN_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(ANALOG_EN_PORT, &GPIO_InitStruct);
    HAL_GPIO_WritePin(ANALOG_EN_PORT, GPIO_InitStruct.Pin, GPIO_PIN_SET);

    // OLED boost enable
    GPIO_InitStruct.Pin = OLED_BOOST_EN_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(OLED_BOOST_EN_PORT, &GPIO_InitStruct);
    HAL_GPIO_WritePin(OLED_BOOST_EN_PORT, GPIO_InitStruct.Pin, GPIO_PIN_SET);

    // Display enable
    GPIO_InitStruct.Pin = nDISP_EN_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(nDISP_EN_PORT, &GPIO_InitStruct);
    HAL_GPIO_WritePin(nDISP_EN_PORT, GPIO_InitStruct.Pin, GPIO_PIN_RESET);

    // ADG714 pins
    // ~SYNC
    GPIO_InitStruct.Pin = ADG714_SYNC_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(ADG714_SYNC_PORT, &GPIO_InitStruct);
    HAL_GPIO_WritePin(ADG714_SYNC_PORT, GPIO_InitStruct.Pin, GPIO_PIN_SET);

    // ADS127L11 pins
    // ~CS
    GPIO_InitStruct.Pin = ADS127L11_CS_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(ADS127L11_CS_PORT, &GPIO_InitStruct);
    HAL_GPIO_WritePin(ADS127L11_CS_PORT, GPIO_InitStruct.Pin, GPIO_PIN_SET);

    // ~RESET
    GPIO_InitStruct.Pin = ADS127L11_RESET_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(ADS127L11_RESET_PORT, &GPIO_InitStruct);
    HAL_GPIO_WritePin(ADS127L11_RESET_PORT, GPIO_InitStruct.Pin, GPIO_PIN_SET);

    // ~DRDY
    GPIO_InitStruct.Pin = ADS127L11_DRDY_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(ADS127L11_DRDY_PORT, &GPIO_InitStruct);

    // Filter mode
    GPIO_InitStruct.Pin = FILT_MODE_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(FILT_MODE_PORT, &GPIO_InitStruct);
    HAL_GPIO_WritePin(FILT_MODE_PORT, GPIO_InitStruct.Pin, GPIO_PIN_RESET);

    // Battery measurement enable
    GPIO_InitStruct.Pin = nBAT_MEAS_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(nBAT_MEAS_PORT, &GPIO_InitStruct);
    HAL_GPIO_WritePin(nBAT_MEAS_PORT, GPIO_InitStruct.Pin, GPIO_PIN_SET);

    // Battery charge pin
    GPIO_InitStruct.Pin = nCHARGE_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(nCHARGE_PORT, &GPIO_InitStruct);

    // USB power det
    GPIO_InitStruct.Pin = USB_POWER_DET_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(USB_POWER_DET_PORT, &GPIO_InitStruct);

    // CW, CCW, PUSH buttons
    GPIO_InitStruct.Pin = BUTTON_CW_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(BUTTON_CW_PORT, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = BUTTON_CCW_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(BUTTON_CCW_PORT, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = BUTTON_PUSH_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(BUTTON_PUSH_PORT, &GPIO_InitStruct);

    // MCO PIN
    // GPIO_InitStruct.Pin = MCO_PIN;
    // GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    // GPIO_InitStruct.Pull = GPIO_NOPULL;
    // GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    // GPIO_InitStruct.Alternate = GPIO_AF0_MCO;
    // HAL_GPIO_Init(MCO_PORT, &GPIO_InitStruct);
}

// Power suppply pins
void GPIO_enable_analog_supply(bool is_enabled)
{
    HAL_GPIO_WritePin(ANALOG_EN_PORT, ANALOG_EN_PIN, is_enabled ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

// ADG714 MUX pins
void GPIO_set_adg714_sync_pin(bool is_set)
{
    HAL_GPIO_WritePin(ADG714_SYNC_PORT, ADG714_SYNC_PIN, is_set ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

// ADS172L11 ADC pins
void GPIO_set_ads127l11_reset_pin(bool is_set)
{
    HAL_GPIO_WritePin(ADS127L11_RESET_PORT, ADS127L11_RESET_PIN, is_set ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void GPIO_set_ads127l11_cs_pin(bool is_set)
{
    HAL_GPIO_WritePin(ADS127L11_CS_PORT, ADS127L11_CS_PIN, is_set ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

bool GPIO_get_ads127l11_drdy_pin(void)
{
    return HAL_GPIO_ReadPin(ADS127L11_DRDY_PORT, ADS127L11_DRDY_PIN) == GPIO_PIN_SET ? 1 : 0;
}

void GPIO_set_filter_low_freq(bool is_set)
{
    HAL_GPIO_WritePin(FILT_MODE_PORT, FILT_MODE_PIN, is_set ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void GPIO_battery_measurement_enable(bool is_enabled)
{
    HAL_GPIO_WritePin(nBAT_MEAS_PORT, nBAT_MEAS_PIN, is_enabled ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

bool GPIO_is_usb_on_power_state()
{
    return HAL_GPIO_ReadPin(USB_POWER_DET_PORT, USB_POWER_DET_PIN) == GPIO_PIN_SET;
}

bool GPIO_is_charging_state()
{
    return HAL_GPIO_ReadPin(nCHARGE_PORT, nCHARGE_PIN) == GPIO_PIN_RESET;
}

bool GPIO_is_cw_pressed()
{
    return HAL_GPIO_ReadPin(BUTTON_CW_PORT, BUTTON_CW_PIN) == GPIO_PIN_RESET;
}

bool GPIO_is_ccw_pressed()
{
    return HAL_GPIO_ReadPin(BUTTON_CCW_PORT, BUTTON_CCW_PIN) == GPIO_PIN_RESET;
}

bool GPIO_is_push_pressed()
{
    return HAL_GPIO_ReadPin(BUTTON_PUSH_PORT, BUTTON_PUSH_PIN) == GPIO_PIN_RESET;
}
