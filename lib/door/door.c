#include "door.h"

static void set(door_t *d, door_state_t state, door_reason_t reason)
{
    d->state = state;
    d->reason = reason;
    if (state == DOOR_OPENING) d->last_dir = +1;
    if (state == DOOR_CLOSING) d->last_dir = -1;
    if (state != DOOR_CLOSING) d->homing = false;
}

/* Start opening, unless something is in front of the door: then stay and say why. */
static void try_open(door_t *d, door_inputs_t in)
{
    if (!in.outside_clear) { d->reason = REASON_OUTSIDE_BLOCKED; return; }
    set(d, DOOR_OPENING, REASON_NONE);
}

/* Start closing, unless something is in the doorway: then stay and say why. */
static void try_close(door_t *d, door_inputs_t in)
{
    if (!in.beam_clear) { d->reason = REASON_BEAM_BLOCKED; return; }
    set(d, DOOR_CLOSING, REASON_NONE);
}

void door_init(door_t *d)
{
    d->state = DOOR_UNKNOWN;
    d->reason = REASON_NONE;
    d->last_dir = 0;
    d->homing = false;
}

void door_event(door_t *d, door_event_t ev, door_inputs_t in)
{
    /* FAULT is sticky: only a reset leaves it, and then the position is unknown again. */
    if (d->state == DOOR_FAULT) {
        if (ev == EV_RESET) door_init(d);
        return;
    }
    /* Rules that apply in every other state. */
    if (ev == EV_BOTH_SWITCHES) { set(d, DOOR_FAULT, REASON_BOTH_SWITCHES); return; }
    if (ev == EV_TIMEOUT && door_is_moving(d)) { set(d, DOOR_FAULT, REASON_TIMEOUT); return; }
    if (ev == EV_RESET) { door_init(d); return; }

    switch (d->state) {

    case DOOR_UNKNOWN:
        if (ev == EV_SWITCH_CLOSED) set(d, DOOR_CLOSED, REASON_NONE);
        else if (ev == EV_SWITCH_OPEN) set(d, DOOR_OPEN, REASON_NONE);
        else if (ev == EV_BOOT_NO_SWITCH) {
            /* Neither end: close slowly until SW_CLOSED says where we are. */
            try_close(d, in);
            if (d->state == DOOR_CLOSING) { d->homing = true; d->reason = REASON_HOMING; }
        }
        break;

    case DOOR_CLOSED:
        if (ev == EV_BUTTON || ev == EV_CMD_OPEN) try_open(d, in);
        break;

    case DOOR_OPEN:
        if (ev == EV_BUTTON || ev == EV_CMD_CLOSE) try_close(d, in);
        break;

    case DOOR_OPENING:
        if (ev == EV_SWITCH_OPEN) set(d, DOOR_OPEN, REASON_NONE);
        else if (ev == EV_SWITCH_CLOSED) set(d, DOOR_FAULT, REASON_WRONG_SWITCH);
        else if (ev == EV_OUTSIDE_BLOCKED) set(d, DOOR_STOPPED, REASON_OUTSIDE_BLOCKED);
        else if (ev == EV_BUTTON || ev == EV_CMD_STOP) set(d, DOOR_STOPPED, REASON_BUTTON);
        else if (ev == EV_CMD_CLOSE) try_close(d, in);
        break;

    case DOOR_CLOSING:
        if (ev == EV_SWITCH_CLOSED) set(d, DOOR_CLOSED, REASON_NONE);
        else if (ev == EV_SWITCH_OPEN) set(d, DOOR_FAULT, REASON_WRONG_SWITCH);
        else if (ev == EV_BEAM_BLOCKED) {
            /* Something in the doorway: go back up, unless the outside is blocked too. */
            if (in.outside_clear) set(d, DOOR_OPENING, REASON_BEAM_BLOCKED);
            else set(d, DOOR_STOPPED, REASON_BEAM_BLOCKED);
        }
        else if (ev == EV_BUTTON || ev == EV_CMD_STOP) set(d, DOOR_STOPPED, REASON_BUTTON);
        else if (ev == EV_CMD_OPEN) try_open(d, in);
        break;

    case DOOR_STOPPED:
        if (ev == EV_CMD_OPEN) try_open(d, in);
        else if (ev == EV_CMD_CLOSE) try_close(d, in);
        else if (ev == EV_BUTTON) {
            /* The next press goes the other way. */
            if (d->last_dir > 0) try_close(d, in);
            else try_open(d, in);
        }
        break;

    case DOOR_FAULT:
        break;
    }
}

bool door_is_moving(const door_t *d)
{
    return d->state == DOOR_OPENING || d->state == DOOR_CLOSING;
}

door_motor_t door_motor(const door_t *d)
{
    if (d->state == DOOR_OPENING) return MOTOR_OPEN;
    if (d->state == DOOR_CLOSING) return d->homing ? MOTOR_CLOSE_SLOW : MOTOR_CLOSE;
    return MOTOR_STOP;
}

const char *door_state_name(door_state_t state)
{
    switch (state) {
    case DOOR_UNKNOWN: return "UNKNOWN";
    case DOOR_CLOSED:  return "CLOSED";
    case DOOR_OPENING: return "OPENING";
    case DOOR_OPEN:    return "OPEN";
    case DOOR_CLOSING: return "CLOSING";
    case DOOR_STOPPED: return "STOPPED";
    case DOOR_FAULT:   return "FAULT";
    }
    return "INVALID";
}

const char *door_reason_name(door_reason_t reason)
{
    switch (reason) {
    case REASON_NONE:            return "OK";
    case REASON_HOMING:          return "Homing";
    case REASON_BUTTON:          return "Stopped by user";
    case REASON_OUTSIDE_BLOCKED: return "Outside blocked";
    case REASON_BEAM_BLOCKED:    return "Doorway blocked";
    case REASON_TIMEOUT:         return "End switch timeout";
    case REASON_BOTH_SWITCHES:   return "Both switches";
    case REASON_WRONG_SWITCH:    return "Wrong switch";
    }
    return "INVALID";
}
