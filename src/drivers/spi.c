#include "spi.h"
#include "gpio.h"
#include "FreeRTOS.h"
#include "task.h"

#include "stm32g4xx_ll_bus.h"
#include "stm32g4xx_ll_dma.h"
#include "stm32g4xx_ll_dmamux.h"
#include "stm32g4xx_ll_spi.h"

#define SPI_IRQ_PRIORITY        5U

/* Max bytes written to TX FIFO but not yet read from RX FIFO.
 * RX FIFO is 4 bytes deep, so keeping this <= 4 makes RX overrun impossible. */
#define SPI_MAX_BYTES_IN_FLIGHT 2U

/* SPI2 DMA channels (DMA1) */
#define SPI2_DMA                DMA1
#define SPI2_DMA_TX_CHANNEL     LL_DMA_CHANNEL_1
#define SPI2_DMA_RX_CHANNEL     LL_DMA_CHANNEL_2

/* Interrupt-driven full-duplex transaction context, shared between task and ISR */
struct spi_xfer_s {
    SPI_TypeDef *instance;
    TaskHandle_t task;
    const uint8_t *p_tx;
    uint8_t *p_rx;
    size_t tx_left;
    size_t rx_left;
    bool error;
};

static volatile struct spi_xfer_s spi2_xfer = { .instance = SPI2 };
static volatile struct spi_xfer_s spi3_xfer = { .instance = SPI3 };

static void (*spi2_cs_control)(bool is_high) = NULL;
static uint8_t dummy_tx;
static uint32_t spi2_rx_len;

/* ------------------------------------------------------------------------- */
/* Common helpers                                                            */
/* ------------------------------------------------------------------------- */

/* Master, full duplex, 8 bit, CPOL = 0, CPHA = 1 (mode 1), soft NSS, MSB first,
 * Motorola frame format, no CRC, no NSS pulse, RXNE on 8 bit (quarter) FIFO level */
static void spi_config_master_mode1(SPI_TypeDef *spi, uint32_t prescaler)
{
    LL_SPI_Disable(spi);

    LL_SPI_SetMode(spi, LL_SPI_MODE_MASTER);
    LL_SPI_SetTransferDirection(spi, LL_SPI_FULL_DUPLEX);
    LL_SPI_SetDataWidth(spi, LL_SPI_DATAWIDTH_8BIT);
    LL_SPI_SetClockPolarity(spi, LL_SPI_POLARITY_LOW);
    LL_SPI_SetClockPhase(spi, LL_SPI_PHASE_2EDGE);
    LL_SPI_SetNSSMode(spi, LL_SPI_NSS_SOFT);
    LL_SPI_SetBaudRatePrescaler(spi, prescaler);
    LL_SPI_SetTransferBitOrder(spi, LL_SPI_MSB_FIRST);
    LL_SPI_SetStandard(spi, LL_SPI_PROTOCOL_MOTOROLA);
    LL_SPI_DisableCRC(spi);
    LL_SPI_SetCRCPolynomial(spi, 7U);
    LL_SPI_DisableNSSPulseMgt(spi);
    LL_SPI_SetRxFIFOThreshold(spi, LL_SPI_RX_FIFO_TH_QUARTER);
}

/* Drain RX FIFO and clear overrun */
static void spi_flush_rx(SPI_TypeDef *spi)
{
    while (LL_SPI_GetRxFIFOLevel(spi) != LL_SPI_RX_FIFO_EMPTY) {
        (void)LL_SPI_ReceiveData8(spi);
    }
    LL_SPI_ClearFlag_OVR(spi);
}

/* Push TX bytes while the in-flight window allows */
static void spi_fill_tx(volatile struct spi_xfer_s *xfer)
{
    while (xfer->tx_left > 0U &&
           (xfer->rx_left - xfer->tx_left) < SPI_MAX_BYTES_IN_FLIGHT &&
           LL_SPI_IsActiveFlag_TXE(xfer->instance)) {
        LL_SPI_TransmitData8(xfer->instance, *xfer->p_tx);
        xfer->p_tx++;
        xfer->tx_left--;
    }
}

static int spi_transmit_receive(volatile struct spi_xfer_s *xfer, uint8_t *p_tx_buffer,
                                uint8_t *p_rx_buffer, size_t len, uint32_t timeout_ms)
{
    SPI_TypeDef *spi = xfer->instance;
    int ret = -1;

    if (p_tx_buffer == NULL || p_rx_buffer == NULL || len == 0U) {
        return ret;
    }

    /* Drop a stale notification possibly left by an earlier timed-out transfer */
    (void)ulTaskNotifyTake(pdTRUE, 0);

    if (!LL_SPI_IsEnabled(spi)) {
        LL_SPI_Enable(spi);
    }
    spi_flush_rx(spi);

    xfer->task = xTaskGetCurrentTaskHandle();
    xfer->p_tx = p_tx_buffer;
    xfer->p_rx = p_rx_buffer;
    xfer->tx_left = len;
    xfer->rx_left = len;
    xfer->error = false;

    /* SPI interrupts are still disabled here, so no race with the ISR */
    spi_fill_tx(xfer);

    LL_SPI_EnableIT_ERR(spi);
    LL_SPI_EnableIT_RXNE(spi);

    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(timeout_ms)) != 0U) {
        if (!xfer->error) {
            ret = 0;
        }
    } else {
        LL_SPI_DisableIT_RXNE(spi);
        LL_SPI_DisableIT_ERR(spi);
        /* Abort: SPE toggle flushes the TX FIFO */
        LL_SPI_Disable(spi);
        spi_flush_rx(spi);
    }

    xfer->task = NULL;

    return ret;
}

static void spi_complete_from_isr(volatile struct spi_xfer_s *xfer)
{
    BaseType_t higher_prio_task_woken = pdFALSE;
    TaskHandle_t task = xfer->task;

    LL_SPI_DisableIT_RXNE(xfer->instance);
    LL_SPI_DisableIT_ERR(xfer->instance);

    xfer->task = NULL;

    if (task != NULL) {
        vTaskNotifyGiveFromISR(task, &higher_prio_task_woken);
    }

    portYIELD_FROM_ISR(higher_prio_task_woken);
}

static void spi_irq_handler(volatile struct spi_xfer_s *xfer)
{
    SPI_TypeDef *spi = xfer->instance;

    if (LL_SPI_IsActiveFlag_OVR(spi) && LL_SPI_IsEnabledIT_ERR(spi)) {
        spi_flush_rx(spi);
        xfer->error = true;
        spi_complete_from_isr(xfer);
        return;
    }

    if (!LL_SPI_IsEnabledIT_RXNE(spi)) {
        return;
    }

    while (xfer->rx_left > 0U && LL_SPI_IsActiveFlag_RXNE(spi)) {
        *xfer->p_rx = LL_SPI_ReceiveData8(spi);
        xfer->p_rx++;
        xfer->rx_left--;
    }

    if (xfer->rx_left == 0U) {
        spi_complete_from_isr(xfer);
    } else {
        spi_fill_tx(xfer);
    }
}

/* ------------------------------------------------------------------------- */
/* SPI2                                                                      */
/* ------------------------------------------------------------------------- */

static void spi2_dma_init(void)
{
    LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_DMAMUX1);
    LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_DMA1);

    /* SPI2_RX: peripheral -> memory, memory increment, bytes, normal mode, high priority */
    LL_DMA_DisableChannel(SPI2_DMA, SPI2_DMA_RX_CHANNEL);
    LL_DMA_SetPeriphRequest(SPI2_DMA, SPI2_DMA_RX_CHANNEL, LL_DMAMUX_REQ_SPI2_RX);
    LL_DMA_ConfigTransfer(SPI2_DMA, SPI2_DMA_RX_CHANNEL,
                          LL_DMA_DIRECTION_PERIPH_TO_MEMORY |
                          LL_DMA_MODE_NORMAL |
                          LL_DMA_PERIPH_NOINCREMENT |
                          LL_DMA_MEMORY_INCREMENT |
                          LL_DMA_PDATAALIGN_BYTE |
                          LL_DMA_MDATAALIGN_BYTE |
                          LL_DMA_PRIORITY_HIGH);
    LL_DMA_SetPeriphAddress(SPI2_DMA, SPI2_DMA_RX_CHANNEL, LL_SPI_DMA_GetRegAddr(SPI2));

    /* SPI2_TX: memory -> peripheral, fixed (dummy) source, bytes, normal mode, high priority */
    LL_DMA_DisableChannel(SPI2_DMA, SPI2_DMA_TX_CHANNEL);
    LL_DMA_SetPeriphRequest(SPI2_DMA, SPI2_DMA_TX_CHANNEL, LL_DMAMUX_REQ_SPI2_TX);
    LL_DMA_ConfigTransfer(SPI2_DMA, SPI2_DMA_TX_CHANNEL,
                          LL_DMA_DIRECTION_MEMORY_TO_PERIPH |
                          LL_DMA_MODE_NORMAL |
                          LL_DMA_PERIPH_NOINCREMENT |
                          LL_DMA_MEMORY_NOINCREMENT |
                          LL_DMA_PDATAALIGN_BYTE |
                          LL_DMA_MDATAALIGN_BYTE |
                          LL_DMA_PRIORITY_HIGH);
    LL_DMA_SetPeriphAddress(SPI2_DMA, SPI2_DMA_TX_CHANNEL, LL_SPI_DMA_GetRegAddr(SPI2));
    LL_DMA_SetMemoryAddress(SPI2_DMA, SPI2_DMA_TX_CHANNEL, (uint32_t)&dummy_tx);

    LL_DMA_ClearFlag_GI1(SPI2_DMA);
    LL_DMA_ClearFlag_GI2(SPI2_DMA);
}

/**
 * @brief Initializes SPI2 module. Call before using transaction func.
 *
 */
void SPI2_init(void)
{
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_SPI2);

    GPIO_init_spi2_pins();

    spi_config_master_mode1(SPI2, LL_SPI_BAUDRATEPRESCALER_DIV4);

    spi2_dma_init();

    NVIC_SetPriority(SPI2_IRQn, SPI_IRQ_PRIORITY);
    NVIC_EnableIRQ(SPI2_IRQn);
}

/**
 * @brief SPI2 non thread safe communication.
 * @brief function performs full duplex SPI communication.
 * @brief Interrupts based.
 * @brief Caller task will be blocked until the end of the communication process.
 *
 * @param p_tx_buffer pointer to the transmitting buffer
 * @param p_rx_buffer pointer to the receiving buffer
 * @param len length of the rx & tx buffer
 * @return int non zero - error (timeout or overrun)
 */
int SPI2_transmit_receive(uint8_t *p_tx_buffer, uint8_t *p_rx_buffer, size_t len)
{
    return spi_transmit_receive(&spi2_xfer, p_tx_buffer, p_rx_buffer, len, SPI2_TIMEOUT_MS);
}

void SPI2_IRQ_handler(void)
{
    spi_irq_handler(&spi2_xfer);
}

/**
 * @brief SPI2 RX DMA IRQ handler. Handles only TC events and no error events.
 *        Ends the DMA transaction and releases the CS line.
 */
void SPI2_DMA_IRQ_handler(void)
{
    if (LL_DMA_IsActiveFlag_TC2(SPI2_DMA) && LL_DMA_IsEnabledIT_TC(SPI2_DMA, SPI2_DMA_RX_CHANNEL)) {
        LL_DMA_DisableChannel(SPI2_DMA, SPI2_DMA_RX_CHANNEL);
        LL_DMA_DisableChannel(SPI2_DMA, SPI2_DMA_TX_CHANNEL);

        LL_DMA_ClearFlag_GI2(SPI2_DMA);
        LL_DMA_ClearFlag_GI1(SPI2_DMA);

        LL_SPI_DisableDMAReq_RX(SPI2);
        LL_SPI_DisableDMAReq_TX(SPI2);
        LL_SPI_Disable(SPI2);
    }

    if (spi2_cs_control != NULL) {
        spi2_cs_control(1);
    }
}

/**
 * @brief SPI2 TX DMA IRQ handler. No TX DMA interrupts are enabled,
 *        just clear the flags in case of a spurious entry.
 */
void SPI2_DMA_tx_IRQ_handler(void)
{
    LL_DMA_ClearFlag_GI1(SPI2_DMA);
}

/**
 * @brief This function prepares both DMA and SPI2 module to transfer data
 *        This function should be used with the SPI2_rx_start() function.
 *        No SPI2_xx functions are allowed in between these two.
 * @param rx_buffer is a byte buffer to write information to
 * @param len is a buffer length in bytes
 * @param cs_control is a function pointer that allows to control CS line of the SPI device
 *
 */
void SPI2_DMA_rx_config(uint8_t *rx_buffer, uint32_t len, void (*cs_control)(bool is_high))
{
    if (cs_control == NULL) {
        return;
    }

    spi2_cs_control = cs_control;
    spi2_rx_len = len;

    LL_SPI_Disable(SPI2);

    if (len & 0x01U) {
        LL_SPI_SetDMAParity_RX(SPI2, LL_SPI_DMA_PARITY_ODD);
        LL_SPI_SetDMAParity_TX(SPI2, LL_SPI_DMA_PARITY_ODD);
    } else {
        LL_SPI_SetDMAParity_RX(SPI2, LL_SPI_DMA_PARITY_EVEN);
        LL_SPI_SetDMAParity_TX(SPI2, LL_SPI_DMA_PARITY_EVEN);
    }

    LL_SPI_SetRxFIFOThreshold(SPI2, LL_SPI_RX_FIFO_TH_QUARTER);

    LL_DMA_DisableChannel(SPI2_DMA, SPI2_DMA_RX_CHANNEL);
    LL_DMA_DisableChannel(SPI2_DMA, SPI2_DMA_TX_CHANNEL);

    LL_DMA_ClearFlag_GI2(SPI2_DMA);
    LL_DMA_SetMemoryAddress(SPI2_DMA, SPI2_DMA_RX_CHANNEL, (uint32_t)rx_buffer);
    LL_DMA_EnableIT_TC(SPI2_DMA, SPI2_DMA_RX_CHANNEL);

    LL_DMA_ClearFlag_GI1(SPI2_DMA);
    LL_DMA_SetMemoryAddress(SPI2_DMA, SPI2_DMA_TX_CHANNEL, (uint32_t)&dummy_tx);
}

/**
 * @brief Starts SPI2 DMA based transaction.
 *        It can be call as much as needed to trigger the same transaction as set up in SPI2_DMA_rx_config()
 *        Be sure that no SPI2_xx functions are called in between.
 */
void SPI2_DMA_rx_start(void)
{
    // Set ~CS
    spi2_cs_control(0);

    LL_DMA_SetDataLength(SPI2_DMA, SPI2_DMA_RX_CHANNEL, spi2_rx_len);
    LL_DMA_SetDataLength(SPI2_DMA, SPI2_DMA_TX_CHANNEL, spi2_rx_len);

    LL_DMA_EnableChannel(SPI2_DMA, SPI2_DMA_RX_CHANNEL);
    LL_DMA_EnableChannel(SPI2_DMA, SPI2_DMA_TX_CHANNEL);

    LL_SPI_Enable(SPI2);
    LL_SPI_EnableDMAReq_RX(SPI2);
    LL_SPI_EnableDMAReq_TX(SPI2);
}

/**
 * @brief This function performs DMA based SPI communications. Only receive bytes. All tx bytes are 0.
 * @brief It's calling overhead lower than in the HAL libraries due to less check procedures.
 *
 * @param rx_buffer pointer to the byte buffer to save data to.
 * @param len length of array in bytes
 * @param cs_control function to set CS level, cannot be NULL.
 */
void SPI2_fast_rx_request(uint8_t *rx_buffer, uint32_t len, void (*cs_control)(bool is_high))
{
    if (cs_control == NULL) {
        return;
    }

    SPI2_DMA_rx_config(rx_buffer, len, cs_control);
    SPI2_DMA_rx_start();
}

/* ------------------------------------------------------------------------- */
/* SPI3                                                                      */
/* ------------------------------------------------------------------------- */

/**
 * @brief SPI3 module initialization. Call before using transaction func.
 *
 */
void SPI3_init(void)
{
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_SPI3);

    GPIO_init_spi3_pins();

    spi_config_master_mode1(SPI3, LL_SPI_BAUDRATEPRESCALER_DIV16);

    NVIC_SetPriority(SPI3_IRQn, SPI_IRQ_PRIORITY);
    NVIC_EnableIRQ(SPI3_IRQn);
}

/** @brief SPI3 non thread safe SPI3 communication
 * @param p_tx_buffer tx buffer pointer
 * @param p_rx_buffer rx buffer pointer
 * @param len buffer length, buffers should have equal length
 * @return int non zero - error (timeout or overrun)
 */
int SPI3_transmit_receive(uint8_t *p_tx_buffer, uint8_t *p_rx_buffer, size_t len)
{
    return spi_transmit_receive(&spi3_xfer, p_tx_buffer, p_rx_buffer, len, SPI3_TIMEOUT_MS);
}

void SPI3_IRQ_handler(void)
{
    spi_irq_handler(&spi3_xfer);
}
