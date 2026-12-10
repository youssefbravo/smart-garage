/*
 * door.h - the garage door's rules as a pure-C state machine.
 * No Arduino code in here: it runs on the ESP32 and in the PC unit tests (pio test -e native).
 * Started from the door-fsm repo (WSL ~/door-fsm), extended for the full garage.
 */
#ifndef DOOR_H
#define DOOR_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DOOR_UNKNOWN,   /* after boot or reset: position not known yet */
    DOOR_CLOSED,
    DOOR_OPENING,
    DOOR_OPEN,
    DOOR_CLOSING,
    DOOR_STOPPED,   /* stopped half way (button, web, or an obstacle) */
    DOOR_FAULT      /* sticky: only a reset (BTN_2 held 2 s) leaves it */
} door_state_t;

typedef enum {
    EV_BOOT_NO_SWITCH,   /* at boot (or after reset) neither end switch is pressed */
    EV_BUTTON,           /* BTN_1 click: closed->open, open->close, moving->stop, stopped->other way */
    EV_CMD_OPEN,         /* web / serial commands */
    EV_CMD_CLOSE,
    EV_CMD_STOP,
    EV_SWITCH_OPEN,      /* SW_OPEN just got pressed */
    EV_SWITCH_CLOSED,    /* SW_CLOSED just got pressed */
    EV_BOTH_SWITCHES,    /* both end switches pressed at once: impossible, so a wiring fault */
    EV_BEAM_BLOCKED,     /* laser beam in the doorway just got broken */
    EV_OUTSIDE_BLOCKED,  /* outside sensor just saw something closer than 15 cm (the door swings out) */
    EV_TIMEOUT,          /* moving too long without reaching the end switch */
    EV_RESET             /* BTN_2 held 2 s */
} door_event_t;

typedef enum {
    REASON_NONE,
    REASON_HOMING,           /* closing slowly to find out where the door is */
    REASON_BUTTON,           /* stopped by a button or the web page */
    REASON_OUTSIDE_BLOCKED,  /* something in front of the door */
    REASON_BEAM_BLOCKED,     /* something in the doorway */
    REASON_TIMEOUT,          /* end switch never reached */
    REASON_BOTH_SWITCHES,    /* both end switches pressed */
    REASON_WRONG_SWITCH      /* moving one way pressed the other end's switch */
} door_reason_t;

/* What the motor should do. The hardware layer adds the pause between direction changes. */
typedef enum { MOTOR_STOP, MOTOR_OPEN, MOTOR_CLOSE, MOTOR_CLOSE_SLOW } door_motor_t;

/* Safety inputs, read just before every event. */
typedef struct {
    bool outside_clear;   /* nothing within 15 cm of the outside sensor */
    bool beam_clear;      /* laser beam reaches its LDR */
} door_inputs_t;

typedef struct {
    door_state_t  state;
    door_reason_t reason;   /* why the last change (or refusal) happened, for the screen and web page */
    int           last_dir; /* +1 = last move was opening, -1 = closing, 0 = none yet */
    bool          homing;   /* the current CLOSING is the slow homing run */
} door_t;

void door_init(door_t *d);                                     /* -> UNKNOWN */
void door_event(door_t *d, door_event_t ev, door_inputs_t in);  /* apply one event */
door_motor_t door_motor(const door_t *d);                      /* what the motor must do now */
bool door_is_moving(const door_t *d);

const char *door_state_name(door_state_t state);
const char *door_reason_name(door_reason_t reason);

#ifdef __cplusplus
}
#endif

#endif
