#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../src/app/control_thread.c"

static uint32_t last_measurement_command, last_display_command;
static unsigned measurement_commands;

int topics_publish(const char* name, struct topic_message_s* msg)
{
    if (strcmp(name, MEASUREMENT_TOPIC_CMD_NAME) == 0) {
        const struct measurement_cmd_topic_s* command = msg->p_data;
        assert(msg->len == MEASUREMENT_TOPIC_CMD_SIZE &&
               command->data.parameter == 0);
        last_measurement_command = command->data.cmd_code;
        measurement_commands++;
    } else {
        assert(strcmp(name, DISP_CMD_TOPIC_NAME) == 0);
        last_display_command =
            ((const struct display_cmd_topic_s*)msg->p_data)->data.cmd_code;
    }
    return 0;
}
int xTimerStart(TimerHandle_t timer, unsigned ticks)
{
    (void)timer;
    (void)ticks;
    return 1;
}
int xTimerStop(TimerHandle_t timer, unsigned ticks)
{
    (void)timer;
    (void)ticks;
    return 1;
}
int xTimerReset(TimerHandle_t timer, unsigned ticks)
{
    (void)timer;
    (void)ticks;
    return 1;
}

static void event(struct fsm_base_s* fsm, uint32_t code)
{
    fsm->pending_evt = code;
    assert(fsm_base_execute(fsm) == FSM_BASE_OK);
}

int main(void)
{
    struct fsm_base_s fsm = {.state = &ux_idle_state};
    event(&fsm, UX_FSM_EVT_BUTTON_SHORT_PUSH);
    assert(fsm.state == &ux_control_block_select_state);
    event(&fsm, UX_FSM_EVT_BUTTON_LONG_PUSH);
    assert(fsm.state == &ux_idle_state);
    event(&fsm, UX_FSM_EVT_BUTTON_LONG_PUSH);
    assert(fsm.state == &ux_calibration_state &&
           last_display_command == DISP_CMD_CODE_CAL_MENU_OPEN);
    event(&fsm, UX_FSM_EVT_BUTTON_CW);
    assert(calibration_menu_selection == 1 &&
           last_display_command == DISP_CMD_CODE_CAL_MENU_CLOSED);
    event(&fsm, UX_FSM_EVT_BUTTON_SHORT_PUSH);
    assert(calibration_menu_running &&
           last_measurement_command == MEAS_CMD_CODE_CALIBRATE_CLOSED);
    assert(last_display_command == DISP_CMD_CODE_CAL_PROGRESS);
    event(&fsm, UX_FSM_EVT_BUTTON_CCW);
    assert(calibration_menu_selection ==
           1);  // Rotation is ignored during a run.
    event(&fsm, UX_FSM_EVT_BUTTON_SHORT_PUSH);
    assert(
        calibration_menu_running);  // Can't dismiss an unfinished calibration.
    latest_measurement.data.calibration.state = CALIBRATION_DONE;
    event(&fsm, UX_FSM_EVT_BUTTON_SHORT_PUSH);
    assert(!calibration_menu_running &&
           last_display_command == DISP_CMD_CODE_CAL_MENU_CLOSED);
    event(&fsm, UX_FSM_EVT_BUTTON_CCW);
    assert(calibration_menu_selection == 0);
    event(&fsm, UX_FSM_EVT_BUTTON_SHORT_PUSH);
    assert(last_measurement_command == MEAS_CMD_CODE_CALIBRATE_OPEN);
    event(&fsm, UX_FSM_EVT_BUTTON_LONG_PUSH);
    assert(last_measurement_command == MEAS_CMD_CODE_CALIBRATE_CANCEL);
    assert(last_display_command == DISP_CMD_CODE_CAL_CLOSE &&
           fsm.state == &ux_idle_state);
    assert(!calibration_menu_running);
    unsigned before = measurement_commands;
    event(&fsm, UX_FSM_EVT_BUTTON_LONG_PUSH);
    event(&fsm, UX_FSM_EVT_BUTTON_CCW);
    assert(calibration_menu_selection == 2);
    event(&fsm, UX_FSM_EVT_BUTTON_SHORT_PUSH);
    assert(is_buttons_timeout);
    event(&fsm, UX_FSM_EVT_SELECT_EXIT);
    assert(fsm.state == &ux_idle_state && measurement_commands == before);
    puts(
        "PASS: existing controls, long-press calibration menu, both rotation "
        "directions, open/closed selection, progress, cancel, completion, and "
        "back");
    return 0;
}
