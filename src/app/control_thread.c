#include "control_thread.h"
#include "console.h"
#include "display_thread_topics.h"
#include "measurement_thread_topics.h"
#include "power_manager_thread_topics.h"

#include "program-modules/fsm/fsm_base.h"
#include "ext_interrupts.h"
#include "gpio.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "timers.h"

/**
 * @brief COntrol task RTOS definitions
 * 
 */
#define CONTROL_TASK_PRIORITY    1
#define CONTROL_TASK_STACK_SIZE (4 * configMINIMAL_STACK_SIZE)

static void control_thread_func(void* argument);
static TaskHandle_t control_task_handle = NULL;
static StaticTask_t control_task_h;
static StackType_t control_task_stack[CONTROL_TASK_STACK_SIZE];

/**
 * @brief Buttons events queue and signals
 * @brief EXTI lines to config
 * @brief BUTTON_DEBOUNCE_TIME - in ticks should be set to exclude
 *        false transitions on buttons
 */
static TimerHandle_t button_timer;
static bool is_buttons_timeout = false;
#define NO_ACTION_TIMEOUT_TICKS   pdMS_TO_TICKS(10000)
#define BUTTONS_QUEUE_SIZE      1
#define BUTTONS_QUEUE_ITEM_SIZE sizeof(enum button_code_n)
static QueueHandle_t buttons_queue;
enum button_code_n {
    BUTTON_CW,
    BUTTON_CCW,
    BUTTON_PUSH
};

#define BUTTON_CW_EXTI_LINE     6
#define BUTTON_CCW_EXTI_LINE    3
#define BUTTON_PUSH_EXTI_LINE   4

#define BUTTON_DEBOUNCE_TIME_TICKS         pdMS_TO_TICKS(100)
#define BUTTON_LONG_PRESS_TICKS            pdMS_TO_TICKS(2000)
#define LONG_PRESS_COUNT_PERIOD_TICK       1


// Power manager topic
static struct topic_subs_s pwr_topic;
static void on_pwr_cb(struct  topic_message_s *msg);
static QueueHandle_t pwr_queue = NULL;
#define PWR_QUEUE_SIZE 4

static struct topic_subs_s calibration_result_subscription;
static QueueHandle_t calibration_result_queue;
static struct measurement_result_topic_s latest_measurement;
static uint8_t calibration_menu_selection;
static bool calibration_menu_running;

static void on_calibration_result(struct topic_message_s *msg)
{
    xQueueOverwrite(calibration_result_queue, msg->p_data);
}

/**
 * @brief Logger wrappers
 * 
 */
#define LOG(...)       console_logger_message(LOG_LL_INFO, "BUTTONS", __VA_ARGS__)
#define LOG_TEXT(text) console_logger_message(LOG_LL_INFO, "BUTTONS", text)


/**
 * @brief Control block menu's. Containing each menu point selectable items.
 * 
 */
#define LUT32_MAX_INDEX(LUT) (sizeof(LUT)/sizeof(uint32_t) - 1)
static const uint32_t disp_aux_dqr_lut[] = {
    DISP_CMD_CODE_AUX_DQ,
    DISP_CMD_CODE_AUX_R};
static const uint32_t meas_range_lut[] = {
    MEAS_CMD_CODE_RANGE_AUTO,
    MEAS_CMD_CODE_RANGE_1,
    MEAS_CMD_CODE_RANGE_2,
    MEAS_CMD_CODE_RANGE_3,
    MEAS_CMD_CODE_RANGE_4,
    MEAS_CMD_CODE_RANGE_5,
    MEAS_CMD_CODE_RANGE_6,
    MEAS_CMD_CODE_RANGE_7
};
static const uint32_t disp_series_parallel_lut[] = {
    DISP_CMD_CODE_SERIES_C_MODE,
    DISP_CMD_CODE_PARALLEL_C_MODE,
    DISP_CMD_CODE_SERIES_L_MODE,
    DISP_CMD_CODE_PARALLEL_L_MODE
};
static const uint32_t meas_voltage_lut[] = {
    MEAS_CMD_CODE_VOLTAGE_1V,
    MEAS_CMD_CODE_VOLTAGE_100mV
};
static const uint32_t meas_offset_lut[] = {
    MEAS_CMD_CODE_OFFSET_OFF,
    MEAS_CMD_CODE_OFFSET_ON
};
static const uint32_t meas_freq_lut[] = {
    MEAS_CMD_CODE_FREQ100,
    MEAS_CMD_CODE_FREQ1k,
    MEAS_CMD_CODE_FREQ10k
};

static void disp_cmd_sender(uint32_t cmd);
static void meas_cmd_sender(uint32_t cmd);

static uint8_t control_block_menu_index = 0;
static struct control_block_menu_item_s {
    uint8_t index;
    uint8_t index_max;
    const uint32_t selector_code;
    const uint32_t *p_lut;
    void (*cmd_sender)(uint32_t cmd);
} control_block_menu_items[] = {
    {0, LUT32_MAX_INDEX(disp_aux_dqr_lut),         DISP_CMD_CODE_SELECT_DQR,     disp_aux_dqr_lut,         disp_cmd_sender},
    {0, LUT32_MAX_INDEX(meas_range_lut),           DISP_CMD_CODE_SELECT_RANGE,   meas_range_lut,           meas_cmd_sender},
    {0, LUT32_MAX_INDEX(disp_series_parallel_lut), DISP_CMD_CODE_SELECT_SCHEME,  disp_series_parallel_lut, disp_cmd_sender},
    {0, LUT32_MAX_INDEX(meas_voltage_lut),         DISP_CMD_CODE_SELECT_VOLTAGE, meas_voltage_lut,         meas_cmd_sender},
    {0, LUT32_MAX_INDEX(meas_offset_lut),          DISP_CMD_CODE_SELECT_OFFSET,  meas_offset_lut,          meas_cmd_sender},
    {0, LUT32_MAX_INDEX(meas_freq_lut),            DISP_CMD_CODE_SELECT_FREQ,    meas_freq_lut,            meas_cmd_sender}
};
#define CONTROL_BLOCK_MENU_ITEMS_NUM sizeof(control_block_menu_items)/sizeof(struct control_block_menu_item_s)
// ------- End of control block menu ------


// Control State Machine
enum {
    UX_FSM_EVT_BUTTON_SHORT_PUSH = 1,
    UX_FSM_EVT_BUTTON_LONG_PUSH,
    UX_FSM_EVT_BUTTON_CW,
    UX_FSM_EVT_BUTTON_CCW,
    UX_FSM_EVT_SELECT_EXIT,
};

// State structures forward declarations
static const struct fsm_base_state_s ux_idle_state;
static const struct fsm_base_state_s ux_control_block_select_state;
static const struct fsm_base_state_s ux_calibration_state;
static const struct fsm_base_transition_s ux_idle_state_transitions[];
static const struct fsm_base_transition_s ux_control_block_select_transitions[];

static void ux_idle_state_func();
static void ux_idle_state_to_select_state_func();

static void ux_control_block_select_state_func();
static void ux_control_block_select_exit_func();
static void ux_control_block_select_on_push_transition();
static void ux_control_block_select_on_cw_transition();
static void ux_control_block_select_on_ccw_transition();

static void calibration_menu_enter(void);
static void calibration_menu_exit(void);
static void calibration_menu_push(void);
static void calibration_menu_rotate(void);
static void calibration_menu_rotate_back(void);

// Transitions
static const struct fsm_base_transition_s ux_idle_state_transitions[] = {
    {UX_FSM_EVT_BUTTON_SHORT_PUSH, &ux_control_block_select_state, ux_idle_state_to_select_state_func},
    {UX_FSM_EVT_BUTTON_LONG_PUSH, &ux_calibration_state, calibration_menu_enter}
};
static const struct fsm_base_transition_s ux_control_block_select_transitions[] = {
    {UX_FSM_EVT_BUTTON_SHORT_PUSH,  &ux_control_block_select_state,     ux_control_block_select_on_push_transition},
    {UX_FSM_EVT_BUTTON_LONG_PUSH,   &ux_idle_state,                     ux_control_block_select_exit_func},
    {UX_FSM_EVT_BUTTON_CCW,         &ux_control_block_select_state,     ux_control_block_select_on_ccw_transition},
    {UX_FSM_EVT_BUTTON_CW,          &ux_control_block_select_state,     ux_control_block_select_on_cw_transition},
    {UX_FSM_EVT_SELECT_EXIT,        &ux_idle_state,                  ux_control_block_select_exit_func}
};

// IDLE state
static const struct fsm_base_state_s ux_idle_state = {
    NULL,
    ux_idle_state_func,
    NULL,
    ux_idle_state_transitions,
    STATE_TRANSITIONS_COUNT(ux_idle_state_transitions)
};

// SELECT state
static const struct fsm_base_state_s ux_control_block_select_state = {
    NULL,
    ux_control_block_select_state_func,
    ux_control_block_select_exit_func,
    ux_control_block_select_transitions,
    STATE_TRANSITIONS_COUNT(ux_control_block_select_transitions)
};

static const struct fsm_base_transition_s ux_calibration_transitions[] = {
    {UX_FSM_EVT_BUTTON_SHORT_PUSH, &ux_calibration_state, calibration_menu_push},
    {UX_FSM_EVT_BUTTON_LONG_PUSH, &ux_idle_state, NULL},
    {UX_FSM_EVT_BUTTON_CW, &ux_calibration_state, calibration_menu_rotate},
    {UX_FSM_EVT_BUTTON_CCW, &ux_calibration_state, calibration_menu_rotate_back},
    {UX_FSM_EVT_SELECT_EXIT, &ux_idle_state, NULL}
};

static const struct fsm_base_state_s ux_calibration_state = {
    NULL, NULL, calibration_menu_exit,
    ux_calibration_transitions, STATE_TRANSITIONS_COUNT(ux_calibration_transitions)
};

static void calibration_menu_show(void)
{
    disp_cmd_sender(DISP_CMD_CODE_CAL_MENU_OPEN + calibration_menu_selection);
}

static void calibration_menu_enter(void)
{
    xTimerStop(button_timer, 0);
    is_buttons_timeout = false;
    calibration_menu_selection = 0;
    calibration_menu_running = false;
    calibration_menu_show();
}

static void calibration_menu_exit(void)
{
    if (calibration_menu_running) meas_cmd_sender(MEAS_CMD_CODE_CALIBRATE_CANCEL);
    calibration_menu_running = false;
    disp_cmd_sender(DISP_CMD_CODE_CAL_CLOSE);
}

static void calibration_menu_push(void)
{
    if (calibration_menu_running) {
        enum calibration_state state = latest_measurement.data.calibration.state;
        if (state >= CALIBRATION_DONE) {
            calibration_menu_running = false;
            calibration_menu_show();
        }
        return;
    }
    if (calibration_menu_selection == 2) {
        // An exit event will be consumed by the next control loop iteration.
        is_buttons_timeout = true;
        return;
    }
    calibration_menu_running = true;
    latest_measurement.data.calibration.state = CALIBRATION_IDLE;
    meas_cmd_sender(calibration_menu_selection == 0 ? MEAS_CMD_CODE_CALIBRATE_OPEN : MEAS_CMD_CODE_CALIBRATE_CLOSED);
    disp_cmd_sender(DISP_CMD_CODE_CAL_PROGRESS);
}

static void calibration_menu_rotate(void)
{
    if (calibration_menu_running) return;
    calibration_menu_selection = (calibration_menu_selection + 1) % 3;
    calibration_menu_show();
}

static void calibration_menu_rotate_back(void)
{
    if (calibration_menu_running) return;
    calibration_menu_selection = (calibration_menu_selection + 2) % 3;
    calibration_menu_show();
}

// FSM states & transitions functions
// ------- IDLE state -----------
static void ux_idle_state_func()
{
    // No action
}

static void ux_idle_state_to_select_state_func()
{
    control_block_menu_index = 0;
    uint32_t selector = control_block_menu_items[control_block_menu_index].selector_code;
    xTimerStart(button_timer, 0);
    disp_cmd_sender(selector);
}
// ------ END OF IDLE STATE -------

// ------- SELECT state -----------
static void ux_control_block_select_state_func()
{
    // no action
}

// Disable display selector highlighting on exit from control block
static void ux_control_block_select_exit_func()
{
    xTimerStop(button_timer, 0);
    disp_cmd_sender(DISP_CMD_CODE_SELECT_NONE);
}

// Change selector on PUSH
static void ux_control_block_select_on_push_transition()
{
    control_block_menu_index++;
    if(control_block_menu_index > (CONTROL_BLOCK_MENU_ITEMS_NUM - 1)) {
        control_block_menu_index = 0;
    }

    uint32_t selector = control_block_menu_items[control_block_menu_index].selector_code;
    disp_cmd_sender(selector);

    xTimerReset(button_timer, 0);
}

// Change selected value on CW
static void ux_control_block_select_on_cw_transition()
{
    struct control_block_menu_item_s *mi = &control_block_menu_items[control_block_menu_index];
    
    mi->index++;
    if(mi->index > mi->index_max) {
        mi->index = 0;
    }

    mi->cmd_sender(mi->p_lut[mi->index]);

    xTimerReset(button_timer, 0);
}

// Change selected value on CCW
static void ux_control_block_select_on_ccw_transition()
{
   struct control_block_menu_item_s *mi = &control_block_menu_items[control_block_menu_index];
    
    if(mi->index != 0) {
        mi->index--;
    } else {
        mi->index = mi->index_max;
    }

    mi->cmd_sender(mi->p_lut[mi->index]);

    xTimerReset(button_timer, 0);
}
// ------- END OF SELECT STATE --------

/**
 * @brief Helper function to send commands to the measurement module
 * 
 * @param cmd_code - code to send, should be from MEAS topic
 */
static void meas_cmd_sender(uint32_t cmd_code)
{
    struct topic_message_s msg;
    struct measurement_cmd_topic_s cmd;

    cmd.data.parameter = 0;
    cmd.data.cmd_code = cmd_code;

    msg.p_data = &cmd;
    msg.len = MEASUREMENT_TOPIC_CMD_SIZE;
    topics_publish(MEASUREMENT_TOPIC_CMD_NAME, &msg);
}

/**
 * @brief Helper to send commands to the display module
 * 
 * @param cmd_code - code to send, should be from DISP topic
 */
static void disp_cmd_sender(uint32_t cmd_code)
{
    struct topic_message_s msg;
    struct display_cmd_topic_s cmd;

    cmd.data.cmd_code = cmd_code;

    msg.p_data = &cmd;
    msg.len = DISP_TOPIC_CMD_SIZE;
    topics_publish(DISP_CMD_TOPIC_NAME, &msg);
}

static void button_cw_callback(void)
{
    enum button_code_n state = BUTTON_CW;
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    xQueueSendToBackFromISR(buttons_queue, &state, &xHigherPriorityTaskWoken);
}

static void button_ccw_callback(void)
{
    enum button_code_n state = BUTTON_CCW;
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    xQueueSendToBackFromISR(buttons_queue, &state, &xHigherPriorityTaskWoken);
}

static void button_push_callback(void)
{
    enum button_code_n state = BUTTON_PUSH;
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    xQueueSendToBackFromISR(buttons_queue, &state, &xHigherPriorityTaskWoken);
}

static void on_pwr_cb(struct topic_message_s *msg)
{
    xQueueSendToBack(pwr_queue, msg->p_data, 0);
}

static void no_action_timer_cb(TimerHandle_t timer)
{
    is_buttons_timeout = true;
}


static void control_thread_func(void *argument)
{
    enum button_code_n button_code;
    // FSM context structure
    struct fsm_base_s ux_fsm;

    buttons_queue = xQueueCreate(BUTTONS_QUEUE_SIZE, BUTTONS_QUEUE_ITEM_SIZE);

    // Initialize UX FSM
    ux_fsm.pending_evt = FSM_BASE_NO_EVENT;
    ux_fsm.state = &ux_idle_state;

    ext_interrupts_set_cb(BUTTON_CW_EXTI_LINE, button_cw_callback);
    ext_interrupts_set_cb(BUTTON_CCW_EXTI_LINE, button_ccw_callback);
    ext_interrupts_set_cb(BUTTON_PUSH_EXTI_LINE, button_push_callback);
    ext_interrupts_enable(BUTTON_CW_EXTI_LINE);
    ext_interrupts_enable(BUTTON_CCW_EXTI_LINE);
    ext_interrupts_enable(BUTTON_PUSH_EXTI_LINE);
    
    topics_subscribe(PWR_MGR_TOPIC_NAME, &pwr_topic, on_pwr_cb);
    topics_subscribe(MEASUREMENT_TOPIC_RESULT_NAME, &calibration_result_subscription, on_calibration_result);


    for(size_t i = 0; i < CONTROL_BLOCK_MENU_ITEMS_NUM; i++) {
        struct control_block_menu_item_s *p;
        p = &control_block_menu_items[i];
        p->cmd_sender(p->p_lut[p->index]);
    }

    while(1) {
        xQueueReceive(calibration_result_queue, &latest_measurement.data, 0);
        if(xQueueReceive(buttons_queue, &button_code, 0)) {
            vTaskDelay(BUTTON_DEBOUNCE_TIME_TICKS);

            ux_fsm.pending_evt = FSM_BASE_NO_EVENT;

            if(button_code == BUTTON_CW && GPIO_is_cw_pressed()) {
                LOG("Button CW");
                ux_fsm.pending_evt = UX_FSM_EVT_BUTTON_CW;
            }

            if(button_code == BUTTON_CCW && GPIO_is_ccw_pressed()) {
                LOG("Button CCW");
                ux_fsm.pending_evt = UX_FSM_EVT_BUTTON_CCW;
            }

            if(button_code == BUTTON_PUSH && GPIO_is_push_pressed()) {
                LOG("Button PUSH");
                {
                    int32_t push_timer = BUTTON_LONG_PRESS_TICKS;

                    // Wait if there is a long press
                    while(GPIO_is_push_pressed() && --push_timer) {
                        vTaskDelay(LONG_PRESS_COUNT_PERIOD_TICK);
                    }

                    if(push_timer)
                        ux_fsm.pending_evt = UX_FSM_EVT_BUTTON_SHORT_PUSH;
                    else
                        ux_fsm.pending_evt = UX_FSM_EVT_BUTTON_LONG_PUSH;
                }
            }

            // Clean queue from possible after bouncing events
            while (xQueueReceive(buttons_queue, &button_code, BUTTON_DEBOUNCE_TIME_TICKS) == pdTRUE);
        }

        // Power message has higher priority than buttons, it can rewrite FSM EVENT.
        struct power_manager_data_topic_s pwr;
        if(xQueueReceive(pwr_queue, &pwr, 0)) {
            if(pwr.data.cmd_code == PWR_MGR_TOPIC_BATTERY_CHARGING ||
               pwr.data.cmd_code == PWR_MGR_TOPIC_BATTERY_CHARGED) {
                if (ux_fsm.state != &ux_calibration_state) ux_fsm.pending_evt = UX_FSM_EVT_SELECT_EXIT;
            }
        }

        if(is_buttons_timeout) {
            is_buttons_timeout = false;
            ux_fsm.pending_evt = UX_FSM_EVT_SELECT_EXIT;
        }

        if(ux_fsm.pending_evt != FSM_BASE_NO_EVENT) {
            fsm_base_execute(&ux_fsm);
        }

        vTaskDelay(1);
    }
}

int control_thread_create(void)
{
    int ret = 0;

    control_task_handle = xTaskCreateStatic(control_thread_func, "CTL", CONTROL_TASK_STACK_SIZE, NULL, CONTROL_TASK_PRIORITY,
        control_task_stack, &control_task_h);

    pwr_queue = xQueueCreate(PWR_QUEUE_SIZE, PWR_MGR_TOPIC_SIZE);
    calibration_result_queue = xQueueCreate(1, MEASUREMENT_TOPIC_RESULT_SIZE);
    button_timer = xTimerCreate("BTNTIM", NO_ACTION_TIMEOUT_TICKS, pdFALSE, NULL, no_action_timer_cb);

    if (control_task_handle == NULL ||
        pwr_queue == NULL ||
        calibration_result_queue == NULL ||
        button_timer == NULL) {
        ret = -1;
    }

    return ret;
}

