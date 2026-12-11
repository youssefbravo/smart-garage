#include "charge_logic.h"
#include <string.h>

void charge_init(charge_t *c, uint32_t now_ms)
{
    memset(c, 0, sizeof *c);
    c->state = CHG_NO_CAR;
    c->reason = "";
    c->last_tick_ms = now_ms;
}

static void end_session(charge_t *c, charge_state_t next, const char *why, uint32_t now_ms)
{
    c->session_ms = now_ms - c->session_start_ms;
    c->state = next;
    c->reason = why;
}

static void refuse(charge_t *c, const char *why, uint32_t now_ms)
{
    c->refused = true;
    c->refused_until_ms = now_ms + CHARGE_REFUSED_MS;
    c->reason = why;
}

bool charge_tap(charge_t *c, const uint8_t uid[4], bool allowed, bool car_present, uint32_t now_ms)
{
    if (c->has_last_tap && memcmp(uid, c->last_uid, 4) == 0 && now_ms - c->last_tap_ms < CHARGE_SAME_TAG_MS)
        return false;
    memcpy(c->last_uid, uid, 4);
    c->last_tap_ms = now_ms;
    c->has_last_tap = true;

    if (!allowed) {
        refuse(c, "unknown card", now_ms);
        return true;
    }
    switch (c->state) {
    case CHG_CHARGING:
        end_session(c, CHG_IDLE, "stopped by tag", now_ms);
        c->battery_pct = 0;
        break;
    case CHG_FULL:
        c->state = CHG_IDLE;
        c->reason = "reset by tag";
        c->battery_pct = 0;
        break;
    case CHG_IDLE:
        if (!car_present) {  /* the car left in this very loop */
            refuse(c, "no car", now_ms);
            break;
        }
        c->state = CHG_CHARGING;
        c->reason = "tag tapped";
        c->session_start_ms = now_ms;
        c->session_ms = 0;
        c->battery_pct = 0;
        c->energy_wh = 0;
        c->last_tick_ms = now_ms;
        break;
    case CHG_NO_CAR:
        refuse(c, "no car", now_ms);
        break;
    }
    return true;
}

bool charge_stop(charge_t *c, const char *why, bool car_present, uint32_t now_ms)
{
    const bool was = c->state == CHG_CHARGING || c->state == CHG_FULL;
    if (c->state == CHG_CHARGING) end_session(c, car_present ? CHG_IDLE : CHG_NO_CAR, why, now_ms);
    else if (c->state == CHG_FULL) {
        c->state = car_present ? CHG_IDLE : CHG_NO_CAR;
        c->reason = why;
    }
    c->battery_pct = 0;
    return was;
}

void charge_tick(charge_t *c, bool car_present, uint32_t now_ms)
{
    const uint32_t dt = now_ms - c->last_tick_ms;
    c->last_tick_ms = now_ms;
    if (c->refused && (int32_t)(now_ms - c->refused_until_ms) >= 0) c->refused = false;

    switch (c->state) {
    case CHG_NO_CAR:
        if (car_present) {
            c->state = CHG_IDLE;
            c->reason = "car arrived";
        }
        break;
    case CHG_IDLE:
    case CHG_FULL:
        if (!car_present) {
            c->state = CHG_NO_CAR;
            c->reason = "car left";
        }
        break;
    case CHG_CHARGING: {
        const uint32_t on_ms = now_ms - c->session_start_ms;
        c->energy_wh += charge_watts(c) * (float)dt / 3600000.0f;
        c->battery_pct = on_ms >= CHARGE_FILL_MS ? 100.0f : (float)on_ms * 100.0f / (float)CHARGE_FILL_MS;
        if (!car_present) end_session(c, CHG_NO_CAR, "car left", now_ms);
        else if (c->battery_pct >= 100.0f) end_session(c, CHG_FULL, "battery full", now_ms);
        else if (on_ms >= CHARGE_MAX_SESSION_MS) end_session(c, CHG_IDLE, "120 s limit", now_ms);
        break;
    }
    }
}

bool charge_load_on(const charge_t *c) { return c->state == CHG_CHARGING; }

bool charge_is_refused(const charge_t *c, uint32_t now_ms)
{
    return c->refused && (int32_t)(now_ms - c->refused_until_ms) < 0;
}

charge_led_t charge_led(const charge_t *c, uint32_t now_ms)
{
    if (charge_is_refused(c, now_ms)) return ((now_ms / CHARGE_BLINK_HALF_MS) % 2) ? LED_OFF : LED_RED;
    switch (c->state) {
    case CHG_IDLE: return LED_YELLOW;
    case CHG_CHARGING: return LED_GREEN;
    case CHG_FULL: return LED_BLUE;
    default: return LED_OFF;
    }
}

uint32_t charge_session_s(const charge_t *c, uint32_t now_ms)
{
    return (c->state == CHG_CHARGING ? now_ms - c->session_start_ms : c->session_ms) / 1000u;
}

uint32_t charge_eta_s(const charge_t *c, uint32_t now_ms)
{
    if (c->state != CHG_CHARGING) return 0;
    const uint32_t done = now_ms - c->session_start_ms;
    return done >= CHARGE_FILL_MS ? 0 : (CHARGE_FILL_MS - done + 999u) / 1000u;
}

float charge_volts(const charge_t *c)
{
    (void)c;
    return CHARGE_SUPPLY_V;
}
float charge_milliamps(const charge_t *c)
{
    return charge_load_on(c) ? CHARGE_SUPPLY_V / CHARGE_LOAD_OHMS * 1000.0f : 0.0f;
}
float charge_watts(const charge_t *c)
{
    return charge_load_on(c) ? CHARGE_SUPPLY_V * CHARGE_SUPPLY_V / CHARGE_LOAD_OHMS : 0.0f;
}

const char *charge_state_name(charge_state_t s)
{
    switch (s) {
    case CHG_NO_CAR: return "NO_CAR";
    case CHG_IDLE: return "IDLE";
    case CHG_CHARGING: return "CHARGING";
    case CHG_FULL: return "FULL";
    }
    return "?";
}
