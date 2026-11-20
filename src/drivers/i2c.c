#include "i2c.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#include "stm32g4xx_ll_bus.h"
#include "stm32g4xx_ll_gpio.h"
#include "stm32g4xx_ll_i2c.h"

#define I2C_MUTEX_BLOCKING_TICKS    portMAX_DELAY
#define I2C_TRANSACT_TIMEOUT_MS     100

/* Timing for I2C1 kernel clock = PCLK1 (reset default clock source) */
#define I2C1_TIMING                 0x00A0FBFFU
#define I2C1_IRQ_PRIORITY           5U

/* Max NBYTES per hardware chunk */
#define I2C_MAX_NBYTES              255U

/* Master write transaction context, shared between task and ISR */
struct i2c_xfer_s {
    TaskHandle_t task;          /* Task waiting for completion */
    uint8_t mem_addr;           /* First byte to transmit (register/control byte) */
    bool mem_addr_sent;
    const uint8_t *p_data;      /* Payload */
    size_t data_left;           /* Payload bytes not yet written to TXDR */
    size_t chunk_left;          /* Transfer bytes not yet programmed into NBYTES */
    bool error;
};

static SemaphoreHandle_t i2c1_mtx = NULL;
static volatile struct i2c_xfer_s i2c1_xfer;

static void i2c1_gpio_init(void)
{
    /**I2C1 GPIO Configuration
    PB7     ------> I2C1_SDA
    PB8     ------> I2C1_SCL
    */
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOB);

    LL_GPIO_SetPinOutputType(GPIOB, LL_GPIO_PIN_7 | LL_GPIO_PIN_8, LL_GPIO_OUTPUT_OPENDRAIN);

    LL_GPIO_SetPinSpeed(GPIOB, LL_GPIO_PIN_7, LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinPull(GPIOB, LL_GPIO_PIN_7, LL_GPIO_PULL_NO);
    LL_GPIO_SetAFPin_0_7(GPIOB, LL_GPIO_PIN_7, LL_GPIO_AF_4);
    LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_7, LL_GPIO_MODE_ALTERNATE);

    LL_GPIO_SetPinSpeed(GPIOB, LL_GPIO_PIN_8, LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinPull(GPIOB, LL_GPIO_PIN_8, LL_GPIO_PULL_NO);
    LL_GPIO_SetAFPin_8_15(GPIOB, LL_GPIO_PIN_8, LL_GPIO_AF_4);
    LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_8, LL_GPIO_MODE_ALTERNATE);
}

static void i2c1_enable_tx_it(void)
{
    LL_I2C_EnableIT_TX(I2C1);
    LL_I2C_EnableIT_TC(I2C1);
    LL_I2C_EnableIT_STOP(I2C1);
    LL_I2C_EnableIT_NACK(I2C1);
    LL_I2C_EnableIT_ERR(I2C1);
}

static void i2c1_disable_tx_it(void)
{
    LL_I2C_DisableIT_TX(I2C1);
    LL_I2C_DisableIT_TC(I2C1);
    LL_I2C_DisableIT_STOP(I2C1);
    LL_I2C_DisableIT_NACK(I2C1);
    LL_I2C_DisableIT_ERR(I2C1);
}

void I2C1_init(void)
{
    if (i2c1_mtx == NULL) {
        i2c1_mtx = xSemaphoreCreateMutex();
        configASSERT(i2c1_mtx != NULL);
    }

    i2c1_gpio_init();

    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_I2C1);

    /* Timing and filters can only be configured while the peripheral is disabled */
    LL_I2C_Disable(I2C1);
    i2c1_disable_tx_it();
    LL_I2C_DisableIT_RX(I2C1);
    LL_I2C_DisableIT_ADDR(I2C1);

    LL_I2C_ConfigFilters(I2C1, LL_I2C_ANALOGFILTER_ENABLE, 0U);
    LL_I2C_SetTiming(I2C1, I2C1_TIMING);

    /* Own address 1/2 disabled, general call disabled, clock stretching enabled */
    LL_I2C_DisableOwnAddress1(I2C1);
    LL_I2C_DisableOwnAddress2(I2C1);
    LL_I2C_DisableGeneralCall(I2C1);
    LL_I2C_EnableClockStretching(I2C1);
    LL_I2C_SetMasterAddressingMode(I2C1, LL_I2C_ADDRESSING_MODE_7BIT);

    LL_I2C_Enable(I2C1);

    NVIC_SetPriority(I2C1_EV_IRQn, I2C1_IRQ_PRIORITY);
    NVIC_EnableIRQ(I2C1_EV_IRQn);
    NVIC_SetPriority(I2C1_ER_IRQn, I2C1_IRQ_PRIORITY);
    NVIC_EnableIRQ(I2C1_ER_IRQn);
}

/* Recover the peripheral after a timeout or stuck bus: PE toggle performs a
 * software reset (clears flags, releases SCL/SDA) keeping the configuration. */
static void i2c1_abort(void)
{
    i2c1_disable_tx_it();
    LL_I2C_Disable(I2C1);
    while (LL_I2C_IsEnabled(I2C1)) {
    }
    LL_I2C_Enable(I2C1);
}

/* Take the next chunk (<= 255 bytes) of the transfer and set RELOAD/AUTOEND
 * accordingly. Returns the chunk size for NBYTES. */
static uint32_t i2c1_next_chunk(uint32_t *p_mode)
{
    uint32_t nbytes;

    if (i2c1_xfer.chunk_left > I2C_MAX_NBYTES) {
        nbytes = I2C_MAX_NBYTES;
        *p_mode = LL_I2C_MODE_RELOAD;
    } else {
        nbytes = (uint32_t)i2c1_xfer.chunk_left;
        *p_mode = LL_I2C_MODE_AUTOEND;
    }

    i2c1_xfer.chunk_left -= nbytes;

    return nbytes;
}

int I2C1_mem256_write(uint8_t bus_addr_7bit, uint8_t mem_addr, uint8_t *p_data, size_t len)
{
    int ret = -1;
    uint32_t nbytes;
    uint32_t mode;

    if (p_data == NULL && len > 0U) {
        return ret;
    }

    if (xSemaphoreTake(i2c1_mtx, I2C_MUTEX_BLOCKING_TICKS) != pdPASS) {
        return ret;
    }

    if (LL_I2C_IsActiveFlag_BUSY(I2C1)) {
        /* Bus stuck from a previous failure - reset so the next call can succeed */
        i2c1_abort();
        xSemaphoreGive(i2c1_mtx);
        return ret;
    }

    /* Drop a stale notification possibly left by an earlier timed-out transfer */
    (void)ulTaskNotifyTake(pdTRUE, 0);

    i2c1_xfer.task = xTaskGetCurrentTaskHandle();
    i2c1_xfer.mem_addr = mem_addr;
    i2c1_xfer.mem_addr_sent = false;
    i2c1_xfer.p_data = p_data;
    i2c1_xfer.data_left = len;
    i2c1_xfer.chunk_left = len + 1U; /* memory address byte + payload */
    i2c1_xfer.error = false;

    LL_I2C_ClearFlag_STOP(I2C1);
    LL_I2C_ClearFlag_NACK(I2C1);
    LL_I2C_ClearFlag_BERR(I2C1);
    LL_I2C_ClearFlag_ARLO(I2C1);
    LL_I2C_ClearFlag_OVR(I2C1);
    LL_I2C_ClearFlag_TXE(I2C1);

    nbytes = i2c1_next_chunk(&mode);

    /* Note: the address is passed already left-shifted (8-bit form), same as
     * with the former HAL implementation; it goes to SADD unchanged. */
    LL_I2C_HandleTransfer(I2C1, bus_addr_7bit, LL_I2C_ADDRSLAVE_7BIT, nbytes, mode,
                          LL_I2C_GENERATE_START_WRITE);

    i2c1_enable_tx_it();

    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(I2C_TRANSACT_TIMEOUT_MS)) != 0U) {
        if (!i2c1_xfer.error) {
            ret = 0;
        }
    } else {
        i2c1_abort();
    }

    i2c1_xfer.task = NULL;

    xSemaphoreGive(i2c1_mtx);

    return ret;
}

static void i2c1_complete_from_isr(void)
{
    BaseType_t higher_prio_task_woken = pdFALSE;
    TaskHandle_t task = i2c1_xfer.task;

    i2c1_disable_tx_it();

    /* Flush TXDR in case a byte was loaded but not sent (e.g. after NACK) */
    LL_I2C_ClearFlag_TXE(I2C1);
    LL_I2C_DisableReloadMode(I2C1);
    LL_I2C_SetTransferSize(I2C1, 0U);

    i2c1_xfer.task = NULL;

    if (task != NULL) {
        vTaskNotifyGiveFromISR(task, &higher_prio_task_woken);
    }

    portYIELD_FROM_ISR(higher_prio_task_woken);
}

void I2C1_ev_irq_handler(void)
{
    if (LL_I2C_IsActiveFlag_NACK(I2C1) && LL_I2C_IsEnabledIT_NACK(I2C1)) {
        LL_I2C_ClearFlag_NACK(I2C1);
        i2c1_xfer.error = true;
        /* With AUTOEND the STOP is sent by HW; in RELOAD mode it must be sent here */
        if (!LL_I2C_IsEnabledAutoEndMode(I2C1)) {
            LL_I2C_GenerateStopCondition(I2C1);
        }
        /* Completion is signalled on STOPF */
        return;
    }

    if (LL_I2C_IsActiveFlag_TXIS(I2C1) && LL_I2C_IsEnabledIT_TX(I2C1)) {
        if (!i2c1_xfer.mem_addr_sent) {
            i2c1_xfer.mem_addr_sent = true;
            LL_I2C_TransmitData8(I2C1, i2c1_xfer.mem_addr);
        } else if (i2c1_xfer.data_left > 0U) {
            LL_I2C_TransmitData8(I2C1, *i2c1_xfer.p_data);
            i2c1_xfer.p_data++;
            i2c1_xfer.data_left--;
        }
    }

    if (LL_I2C_IsActiveFlag_TCR(I2C1) && LL_I2C_IsEnabledIT_TC(I2C1)) {
        /* NBYTES chunk done in RELOAD mode: program the next chunk */
        uint32_t mode;
        uint32_t nbytes = i2c1_next_chunk(&mode);

        if (mode == LL_I2C_MODE_AUTOEND) {
            LL_I2C_EnableAutoEndMode(I2C1);
            LL_I2C_DisableReloadMode(I2C1);
        }
        /* Writing NBYTES releases SCL and resumes the transfer */
        LL_I2C_SetTransferSize(I2C1, nbytes);
    }

    if (LL_I2C_IsActiveFlag_STOP(I2C1) && LL_I2C_IsEnabledIT_STOP(I2C1)) {
        LL_I2C_ClearFlag_STOP(I2C1);
        if (i2c1_xfer.data_left != 0U || !i2c1_xfer.mem_addr_sent) {
            i2c1_xfer.error = true;
        }
        i2c1_complete_from_isr();
    }
}

void I2C1_er_irq_handler(void)
{
    if (LL_I2C_IsActiveFlag_BERR(I2C1) ||
        LL_I2C_IsActiveFlag_ARLO(I2C1) ||
        LL_I2C_IsActiveFlag_OVR(I2C1)) {
        LL_I2C_ClearFlag_BERR(I2C1);
        LL_I2C_ClearFlag_ARLO(I2C1);
        LL_I2C_ClearFlag_OVR(I2C1);
        i2c1_xfer.error = true;

        /* Bus error / arbitration loss release the bus: no STOPF will follow */
        i2c1_complete_from_isr();
    }
}
