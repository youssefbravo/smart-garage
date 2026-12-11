#include "light_logic.h"

void light_init(light_t *l, uint32_t now_ms)
{
    l->mode = LIGHT_AUTO;
    l->on = false;
    l->reason = "waiting for a car";
    l->last_car_ms = now_ms;
}

void light_set_mode(light_t *l, light_mode_t m, uint32_t now_ms)
{
    l->mode = m;
    l->last_car_ms = now_ms;  /* back in AUTO, a light that is on stays on 10 s more */
    if (m == LIGHT_AUTO) l->reason = l->on ? "car left, off soon" : "waiting for a car";
}

static bool set(light_t *l, bool on, const char *why)
{
    const bool changed = on != l->on;
    l->on = on;
    l->reason = why;
    return changed;
}

bool light_update(light_t *l, bool car_present, uint32_t now_ms)
{
    if (l->mode == LIGHT_MANUAL_ON) return set(l, true, "manual");
    if (l->mode == LIGHT_MANUAL_OFF) return set(l, false, "manual");
    if (car_present) {
        l->last_car_ms = now_ms;
        return set(l, true, "car detected");
    }
    if (!l->on) return false;
    if (now_ms - l->last_car_ms >= LIGHT_OFF_AFTER_MS) return set(l, false, "no car for 10 s");
    l->reason = "car left, off soon";
    return false;
}

const char *light_mode_name(light_mode_t m)
{
    return m == LIGHT_AUTO ? "AUTO" : m == LIGHT_MANUAL_ON ? "ON" : "OFF";
}
