#include "gpio.h"

#include "stm32g4xx_ll_bus.h"
#include "stm32g4xx_ll_gpio.h"

#define ANALOG_EN_PIN           LL_GPIO_PIN_15
#define ANALOG_EN_PORT          GPIOC

#define nDISP_EN_PIN            LL_GPIO_PIN_2
#define nDISP_EN_PORT           GPIOA

#define OLED_BOOST_EN_PIN       LL_GPIO_PIN_0
#define OLED_BOOST_EN_PORT      GPIOA

#define ADG714_SYNC_PIN         LL_GPIO_PIN_15
#define ADG714_SYNC_PORT        GPIOA

#define ADS127L11_CS_PIN        LL_GPIO_PIN_12
#define ADS127L11_CS_PORT       GPIOB

#define ADS127L11_RESET_PIN     LL_GPIO_PIN_6
#define ADS127L11_RESET_PORT    GPIOC

#define ADS127L11_DRDY_PIN      LL_GPIO_PIN_11
#define ADS127L11_DRDY_PORT     GPIOB

#define FILT_MODE_PIN           LL_GPIO_PIN_6
#define FILT_MODE_PORT          GPIOA

#define MCO_PIN                 LL_GPIO_PIN_8
#define MCO_PORT                GPIOA

#define nBAT_MEAS_PIN           LL_GPIO_PIN_13
#define nBAT_MEAS_PORT          GPIOC

#define nCHARGE_PIN             LL_GPIO_PIN_1
#define nCHARGE_PORT            GPIOA

#define USB_POWER_DET_PIN       LL_GPIO_PIN_9
#define USB_POWER_DET_PORT      GPIOB

#define BUTTON_CW_PIN           LL_GPIO_PIN_6
#define BUTTON_CW_PORT          GPIOB

#define BUTTON_CCW_PIN          LL_GPIO_PIN_3
#define BUTTON_CCW_PORT         GPIOB

#define BUTTON_PUSH_PIN         LL_GPIO_PIN_4
#define BUTTON_PUSH_PORT        GPIOB

#define SPI2_SCK_PIN            LL_GPIO_PIN_13
#define SPI2_MISO_PIN           LL_GPIO_PIN_14
#define SPI2_MOSI_PIN           LL_GPIO_PIN_15
#define SPI2_PORT               GPIOB

#define SPI3_SCK_PIN            LL_GPIO_PIN_10
#define SPI3_SCK_PORT           GPIOC
#define SPI3_MOSI_PIN           LL_GPIO_PIN_5
#define SPI3_MOSI_PORT          GPIOB

#define USART1_TX_PIN           LL_GPIO_PIN_9
#define USART1_RX_PIN           LL_GPIO_PIN_10
#define USART1_PORT             GPIOA

#define ADC1_IN4_PIN            LL_GPIO_PIN_3
#define ADC1_IN4_PORT           GPIOA

static inline void gpio_write(GPIO_TypeDef *port, uint32_t pin, bool level)
{
    if (level) {
        LL_GPIO_SetOutputPin(port, pin);
    } else {
        LL_GPIO_ResetOutputPin(port, pin);
    }
}

static inline bool gpio_read(GPIO_TypeDef *port, uint32_t pin)
{
    return LL_GPIO_IsInputPinSet(port, pin) != 0U;
}

/* Push-pull output, no pull. The output level is latched before the pin is
 * switched to output mode, so there is no glitch on the line. */
static void gpio_init_output(GPIO_TypeDef *port, uint32_t pin, uint32_t speed, bool initial_level)
{
    gpio_write(port, pin, initial_level);
    LL_GPIO_SetPinSpeed(port, pin, speed);
    LL_GPIO_SetPinOutputType(port, pin, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinPull(port, pin, LL_GPIO_PULL_NO);
    LL_GPIO_SetPinMode(port, pin, LL_GPIO_MODE_OUTPUT);
}

static void gpio_init_input(GPIO_TypeDef *port, uint32_t pin, uint32_t pull)
{
    LL_GPIO_SetPinPull(port, pin, pull);
    LL_GPIO_SetPinMode(port, pin, LL_GPIO_MODE_INPUT);
}

/* Push-pull alternate function. Single pin only. */
static void gpio_init_af(GPIO_TypeDef *port, uint32_t pin, uint32_t speed, uint32_t pull, uint32_t af)
{
    LL_GPIO_SetPinSpeed(port, pin, speed);
    LL_GPIO_SetPinOutputType(port, pin, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinPull(port, pin, pull);
    if (pin < LL_GPIO_PIN_8) {
        LL_GPIO_SetAFPin_0_7(port, pin, af);
    } else {
        LL_GPIO_SetAFPin_8_15(port, pin, af);
    }
    LL_GPIO_SetPinMode(port, pin, LL_GPIO_MODE_ALTERNATE);
}

/* Return pin to its reset state (analog, AF0, low speed, push-pull, no pull). Single pin only. */
static void gpio_deinit_pin(GPIO_TypeDef *port, uint32_t pin)
{
    LL_GPIO_SetPinMode(port, pin, LL_GPIO_MODE_ANALOG);
    if (pin < LL_GPIO_PIN_8) {
        LL_GPIO_SetAFPin_0_7(port, pin, LL_GPIO_AF_0);
    } else {
        LL_GPIO_SetAFPin_8_15(port, pin, LL_GPIO_AF_0);
    }
    LL_GPIO_SetPinSpeed(port, pin, LL_GPIO_SPEED_FREQ_LOW);
    LL_GPIO_SetPinOutputType(port, pin, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinPull(port, pin, LL_GPIO_PULL_NO);
}

void GPIO_init(void)
{
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA |
                             LL_AHB2_GRP1_PERIPH_GPIOB |
                             LL_AHB2_GRP1_PERIPH_GPIOC |
                             LL_AHB2_GRP1_PERIPH_GPIOD |
                             LL_AHB2_GRP1_PERIPH_GPIOE);

    // Analog power supply enable
    gpio_init_output(ANALOG_EN_PORT, ANALOG_EN_PIN, LL_GPIO_SPEED_FREQ_HIGH, true);

    // OLED boost enable
    gpio_init_output(OLED_BOOST_EN_PORT, OLED_BOOST_EN_PIN, LL_GPIO_SPEED_FREQ_HIGH, true);

    // Display enable
    gpio_init_output(nDISP_EN_PORT, nDISP_EN_PIN, LL_GPIO_SPEED_FREQ_HIGH, false);

    // ADG714 pins
    // ~SYNC
    gpio_init_output(ADG714_SYNC_PORT, ADG714_SYNC_PIN, LL_GPIO_SPEED_FREQ_HIGH, true);

    // ADS127L11 pins
    // ~CS
    gpio_init_output(ADS127L11_CS_PORT, ADS127L11_CS_PIN, LL_GPIO_SPEED_FREQ_HIGH, true);

    // ~RESET
    gpio_init_output(ADS127L11_RESET_PORT, ADS127L11_RESET_PIN, LL_GPIO_SPEED_FREQ_LOW, true);

    // ~DRDY (EXTI line is configured in ext_interrupts.c)
    gpio_init_input(ADS127L11_DRDY_PORT, ADS127L11_DRDY_PIN, LL_GPIO_PULL_UP);

    // Filter mode
    gpio_init_output(FILT_MODE_PORT, FILT_MODE_PIN, LL_GPIO_SPEED_FREQ_LOW, false);

    // Battery measurement enable
    gpio_init_output(nBAT_MEAS_PORT, nBAT_MEAS_PIN, LL_GPIO_SPEED_FREQ_HIGH, true);

    // Battery charge pin
    gpio_init_input(nCHARGE_PORT, nCHARGE_PIN, LL_GPIO_PULL_UP);

    // USB power det
    gpio_init_input(USB_POWER_DET_PORT, USB_POWER_DET_PIN, LL_GPIO_PULL_DOWN);

    // CW, CCW, PUSH buttons (EXTI lines are configured in ext_interrupts.c)
    gpio_init_input(BUTTON_CW_PORT, BUTTON_CW_PIN, LL_GPIO_PULL_UP);
    gpio_init_input(BUTTON_CCW_PORT, BUTTON_CCW_PIN, LL_GPIO_PULL_UP);
    gpio_init_input(BUTTON_PUSH_PORT, BUTTON_PUSH_PIN, LL_GPIO_PULL_UP);

    // MCO PIN
    // LL_GPIO_SetPinSpeed(MCO_PORT, MCO_PIN, LL_GPIO_SPEED_FREQ_LOW);
    // LL_GPIO_SetPinOutputType(MCO_PORT, MCO_PIN, LL_GPIO_OUTPUT_PUSHPULL);
    // LL_GPIO_SetPinPull(MCO_PORT, MCO_PIN, LL_GPIO_PULL_NO);
    // LL_GPIO_SetAFPin_8_15(MCO_PORT, MCO_PIN, LL_GPIO_AF_0);
    // LL_GPIO_SetPinMode(MCO_PORT, MCO_PIN, LL_GPIO_MODE_ALTERNATE);
}

// SPI2 pins: PB13 SCK, PB14 MISO, PB15 MOSI
void GPIO_init_spi2_pins(void)
{
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOB);

    gpio_init_af(SPI2_PORT, SPI2_SCK_PIN, LL_GPIO_SPEED_FREQ_HIGH, LL_GPIO_PULL_NO, LL_GPIO_AF_5);
    gpio_init_af(SPI2_PORT, SPI2_MISO_PIN, LL_GPIO_SPEED_FREQ_HIGH, LL_GPIO_PULL_NO, LL_GPIO_AF_5);
    gpio_init_af(SPI2_PORT, SPI2_MOSI_PIN, LL_GPIO_SPEED_FREQ_HIGH, LL_GPIO_PULL_NO, LL_GPIO_AF_5);
}

void GPIO_deinit_spi2_pins(void)
{
    gpio_deinit_pin(SPI2_PORT, SPI2_SCK_PIN);
    gpio_deinit_pin(SPI2_PORT, SPI2_MISO_PIN);
    gpio_deinit_pin(SPI2_PORT, SPI2_MOSI_PIN);
}

// SPI3 pins: PC10 SCK, PB5 MOSI
void GPIO_init_spi3_pins(void)
{
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOB | LL_AHB2_GRP1_PERIPH_GPIOC);

    gpio_init_af(SPI3_SCK_PORT, SPI3_SCK_PIN, LL_GPIO_SPEED_FREQ_LOW, LL_GPIO_PULL_NO, LL_GPIO_AF_6);
    gpio_init_af(SPI3_MOSI_PORT, SPI3_MOSI_PIN, LL_GPIO_SPEED_FREQ_LOW, LL_GPIO_PULL_NO, LL_GPIO_AF_6);
}

void GPIO_deinit_spi3_pins(void)
{
    gpio_deinit_pin(SPI3_SCK_PORT, SPI3_SCK_PIN);
    gpio_deinit_pin(SPI3_MOSI_PORT, SPI3_MOSI_PIN);
}

// USART1 pins: PA9 TX, PA10 RX
void GPIO_init_usart1_pins(void)
{
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);

    gpio_init_af(USART1_PORT, USART1_TX_PIN, LL_GPIO_SPEED_FREQ_HIGH, LL_GPIO_PULL_UP, LL_GPIO_AF_7);
    gpio_init_af(USART1_PORT, USART1_RX_PIN, LL_GPIO_SPEED_FREQ_HIGH, LL_GPIO_PULL_UP, LL_GPIO_AF_7);
}

void GPIO_deinit_usart1_pins(void)
{
    gpio_deinit_pin(USART1_PORT, USART1_TX_PIN);
    gpio_deinit_pin(USART1_PORT, USART1_RX_PIN);
}

// ADC1 pins: PA3 ADC1_IN4
void GPIO_init_adc1_pins(void)
{
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);

    LL_GPIO_SetPinPull(ADC1_IN4_PORT, ADC1_IN4_PIN, LL_GPIO_PULL_NO);
    LL_GPIO_SetPinMode(ADC1_IN4_PORT, ADC1_IN4_PIN, LL_GPIO_MODE_ANALOG);
}

void GPIO_deinit_adc1_pins(void)
{
    gpio_deinit_pin(ADC1_IN4_PORT, ADC1_IN4_PIN);
}

// Power suppply pins
void GPIO_enable_analog_supply(bool is_enabled)
{
    gpio_write(ANALOG_EN_PORT, ANALOG_EN_PIN, is_enabled);
}

// ADG714 MUX pins
void GPIO_set_adg714_sync_pin(bool is_set)
{
    gpio_write(ADG714_SYNC_PORT, ADG714_SYNC_PIN, is_set);
}

// ADS172L11 ADC pins
void GPIO_set_ads127l11_reset_pin(bool is_set)
{
    gpio_write(ADS127L11_RESET_PORT, ADS127L11_RESET_PIN, is_set);
}

void GPIO_set_ads127l11_cs_pin(bool is_set)
{
    gpio_write(ADS127L11_CS_PORT, ADS127L11_CS_PIN, is_set);
}

bool GPIO_get_ads127l11_drdy_pin(void)
{
    return gpio_read(ADS127L11_DRDY_PORT, ADS127L11_DRDY_PIN);
}

void GPIO_set_filter_low_freq(bool is_set)
{
    gpio_write(FILT_MODE_PORT, FILT_MODE_PIN, is_set);
}

void GPIO_battery_measurement_enable(bool is_enabled)
{
    gpio_write(nBAT_MEAS_PORT, nBAT_MEAS_PIN, !is_enabled);
}

bool GPIO_is_usb_on_power_state()
{
    return gpio_read(USB_POWER_DET_PORT, USB_POWER_DET_PIN);
}

bool GPIO_is_charging_state()
{
    return !gpio_read(nCHARGE_PORT, nCHARGE_PIN);
}

bool GPIO_is_cw_pressed()
{
    return !gpio_read(BUTTON_CW_PORT, BUTTON_CW_PIN);
}

bool GPIO_is_ccw_pressed()
{
    return !gpio_read(BUTTON_CCW_PORT, BUTTON_CCW_PIN);
}

bool GPIO_is_push_pressed()
{
    return !gpio_read(BUTTON_PUSH_PORT, BUTTON_PUSH_PIN);
}
