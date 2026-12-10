/* Unity tests for the door state machine. Run on the PC: pio test -e native */
#include <unity.h>
#include "door.h"

static door_t d;
static const door_inputs_t CLEAR = {true, true};             /* outside clear, beam clear */
static const door_inputs_t OUTSIDE_BLOCKED = {false, true};
static const door_inputs_t BEAM_BLOCKED = {true, false};
static const door_inputs_t BOTH_BLOCKED = {false, false};

void setUp(void) { door_init(&d); }
void tearDown(void) {}

/* Put the door straight into a state (for tests that start mid-way). */
static void at(door_state_t s, int last_dir)
{
    door_init(&d);
    d.state = s;
    d.last_dir = last_dir;
}

/* ---- Boot: trust only real evidence ---- */

static void test_boot_closed_switch_means_closed(void)
{
    door_event(&d, EV_SWITCH_CLOSED, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_CLOSED, d.state);
}

static void test_boot_open_switch_means_open(void)
{
    door_event(&d, EV_SWITCH_OPEN, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_OPEN, d.state);
}

static void test_boot_no_switch_homes_slowly_to_closed(void)
{
    door_event(&d, EV_BOOT_NO_SWITCH, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_CLOSING, d.state);
    TEST_ASSERT_EQUAL(REASON_HOMING, d.reason);
    TEST_ASSERT_EQUAL(MOTOR_CLOSE_SLOW, door_motor(&d));
    door_event(&d, EV_SWITCH_CLOSED, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_CLOSED, d.state);
    TEST_ASSERT_EQUAL(MOTOR_STOP, door_motor(&d));
}

static void test_homing_waits_while_beam_blocked(void)
{
    door_event(&d, EV_BOOT_NO_SWITCH, BEAM_BLOCKED);
    TEST_ASSERT_EQUAL(DOOR_UNKNOWN, d.state);
    TEST_ASSERT_EQUAL(REASON_BEAM_BLOCKED, d.reason);
}

static void test_unknown_ignores_button(void)
{
    door_event(&d, EV_BUTTON, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_UNKNOWN, d.state);
}

/* ---- BTN_1: one button does everything ---- */

static void test_button_opens_closed_door(void)
{
    at(DOOR_CLOSED, 0);
    door_event(&d, EV_BUTTON, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_OPENING, d.state);
    TEST_ASSERT_EQUAL(MOTOR_OPEN, door_motor(&d));
}

static void test_button_closes_open_door(void)
{
    at(DOOR_OPEN, +1);
    door_event(&d, EV_BUTTON, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_CLOSING, d.state);
    TEST_ASSERT_EQUAL(MOTOR_CLOSE, door_motor(&d));
}

static void test_button_stops_moving_door(void)
{
    at(DOOR_OPENING, +1);
    door_event(&d, EV_BUTTON, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_STOPPED, d.state);
    TEST_ASSERT_EQUAL(MOTOR_STOP, door_motor(&d));
}

static void test_next_press_after_stop_goes_other_way(void)
{
    at(DOOR_CLOSED, 0);
    door_event(&d, EV_BUTTON, CLEAR);  /* opening */
    door_event(&d, EV_BUTTON, CLEAR);  /* stopped */
    door_event(&d, EV_BUTTON, CLEAR);  /* other way: closing */
    TEST_ASSERT_EQUAL(DOOR_CLOSING, d.state);
    door_event(&d, EV_BUTTON, CLEAR);  /* stopped */
    door_event(&d, EV_BUTTON, CLEAR);  /* other way: opening */
    TEST_ASSERT_EQUAL(DOOR_OPENING, d.state);
}

/* ---- End switches ---- */

static void test_open_switch_ends_opening(void)
{
    at(DOOR_OPENING, +1);
    door_event(&d, EV_SWITCH_OPEN, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_OPEN, d.state);
}

static void test_closed_switch_ends_closing(void)
{
    at(DOOR_CLOSING, -1);
    door_event(&d, EV_SWITCH_CLOSED, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_CLOSED, d.state);
}

static void test_both_switches_is_fault(void)
{
    at(DOOR_OPEN, +1);
    door_event(&d, EV_BOTH_SWITCHES, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_FAULT, d.state);
    TEST_ASSERT_EQUAL(REASON_BOTH_SWITCHES, d.reason);
}

static void test_wrong_switch_while_opening_is_fault(void)
{
    at(DOOR_OPENING, +1);
    door_event(&d, EV_SWITCH_CLOSED, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_FAULT, d.state);
    TEST_ASSERT_EQUAL(REASON_WRONG_SWITCH, d.reason);
}

/* ---- Timeouts and sticky FAULT ---- */

static void test_timeout_while_opening_is_fault(void)
{
    at(DOOR_OPENING, +1);
    door_event(&d, EV_TIMEOUT, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_FAULT, d.state);
    TEST_ASSERT_EQUAL(REASON_TIMEOUT, d.reason);
}

static void test_timeout_while_closing_is_fault(void)
{
    at(DOOR_CLOSING, -1);
    door_event(&d, EV_TIMEOUT, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_FAULT, d.state);
}

static void test_fault_is_sticky(void)
{
    at(DOOR_FAULT, 0);
    door_event(&d, EV_BUTTON, CLEAR);
    door_event(&d, EV_CMD_OPEN, CLEAR);
    door_event(&d, EV_SWITCH_CLOSED, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_FAULT, d.state);
    TEST_ASSERT_EQUAL(MOTOR_STOP, door_motor(&d));
}

static void test_reset_leaves_fault_to_unknown(void)
{
    at(DOOR_FAULT, 0);
    door_event(&d, EV_RESET, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_UNKNOWN, d.state);
}

/* ---- Light beam (doorway) ---- */

static void test_beam_reverses_closing_door(void)
{
    at(DOOR_CLOSING, -1);
    door_event(&d, EV_BEAM_BLOCKED, BEAM_BLOCKED);
    TEST_ASSERT_EQUAL(DOOR_OPENING, d.state);
    TEST_ASSERT_EQUAL(REASON_BEAM_BLOCKED, d.reason);
}

static void test_beam_stops_closing_door_if_outside_blocked_too(void)
{
    at(DOOR_CLOSING, -1);
    door_event(&d, EV_BEAM_BLOCKED, BOTH_BLOCKED);
    TEST_ASSERT_EQUAL(DOOR_STOPPED, d.state);
}

static void test_refuses_to_close_while_beam_blocked(void)
{
    at(DOOR_OPEN, +1);
    door_event(&d, EV_BUTTON, BEAM_BLOCKED);
    TEST_ASSERT_EQUAL(DOOR_OPEN, d.state);
    TEST_ASSERT_EQUAL(REASON_BEAM_BLOCKED, d.reason);
}

static void test_beam_does_not_stop_opening_door(void)
{
    at(DOOR_OPENING, +1);
    door_event(&d, EV_BEAM_BLOCKED, BEAM_BLOCKED);
    TEST_ASSERT_EQUAL(DOOR_OPENING, d.state);
}

/* ---- Outside sensor (the door swings outward) ---- */

static void test_outside_stops_opening_door(void)
{
    at(DOOR_OPENING, +1);
    door_event(&d, EV_OUTSIDE_BLOCKED, OUTSIDE_BLOCKED);
    TEST_ASSERT_EQUAL(DOOR_STOPPED, d.state);
    TEST_ASSERT_EQUAL(REASON_OUTSIDE_BLOCKED, d.reason);
}

static void test_closed_door_refuses_to_open_when_outside_blocked(void)
{
    at(DOOR_CLOSED, 0);
    door_event(&d, EV_BUTTON, OUTSIDE_BLOCKED);
    TEST_ASSERT_EQUAL(DOOR_CLOSED, d.state);
    TEST_ASSERT_EQUAL(REASON_OUTSIDE_BLOCKED, d.reason);
    TEST_ASSERT_EQUAL_STRING("Outside blocked", door_reason_name(d.reason));
}

static void test_stopped_door_refuses_to_open_when_outside_blocked(void)
{
    at(DOOR_STOPPED, -1);
    door_event(&d, EV_BUTTON, OUTSIDE_BLOCKED);
    TEST_ASSERT_EQUAL(DOOR_STOPPED, d.state);
    TEST_ASSERT_EQUAL(REASON_OUTSIDE_BLOCKED, d.reason);
}

static void test_outside_does_not_stop_closing_door(void)
{
    at(DOOR_CLOSING, -1);
    door_event(&d, EV_OUTSIDE_BLOCKED, OUTSIDE_BLOCKED);
    TEST_ASSERT_EQUAL(DOOR_CLOSING, d.state);
}

/* ---- Web commands ---- */

static void test_stop_command_stops_closing(void)
{
    at(DOOR_CLOSING, -1);
    door_event(&d, EV_CMD_STOP, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_STOPPED, d.state);
}

static void test_stopped_door_resumes_on_close_command(void)
{
    at(DOOR_STOPPED, +1);
    door_event(&d, EV_CMD_CLOSE, CLEAR);
    TEST_ASSERT_EQUAL(DOOR_CLOSING, d.state);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_boot_closed_switch_means_closed);
    RUN_TEST(test_boot_open_switch_means_open);
    RUN_TEST(test_boot_no_switch_homes_slowly_to_closed);
    RUN_TEST(test_homing_waits_while_beam_blocked);
    RUN_TEST(test_unknown_ignores_button);
    RUN_TEST(test_button_opens_closed_door);
    RUN_TEST(test_button_closes_open_door);
    RUN_TEST(test_button_stops_moving_door);
    RUN_TEST(test_next_press_after_stop_goes_other_way);
    RUN_TEST(test_open_switch_ends_opening);
    RUN_TEST(test_closed_switch_ends_closing);
    RUN_TEST(test_both_switches_is_fault);
    RUN_TEST(test_wrong_switch_while_opening_is_fault);
    RUN_TEST(test_timeout_while_opening_is_fault);
    RUN_TEST(test_timeout_while_closing_is_fault);
    RUN_TEST(test_fault_is_sticky);
    RUN_TEST(test_reset_leaves_fault_to_unknown);
    RUN_TEST(test_beam_reverses_closing_door);
    RUN_TEST(test_beam_stops_closing_door_if_outside_blocked_too);
    RUN_TEST(test_refuses_to_close_while_beam_blocked);
    RUN_TEST(test_beam_does_not_stop_opening_door);
    RUN_TEST(test_outside_stops_opening_door);
    RUN_TEST(test_closed_door_refuses_to_open_when_outside_blocked);
    RUN_TEST(test_stopped_door_refuses_to_open_when_outside_blocked);
    RUN_TEST(test_outside_does_not_stop_closing_door);
    RUN_TEST(test_stop_command_stops_closing);
    RUN_TEST(test_stopped_door_resumes_on_close_command);
    return UNITY_END();
}
