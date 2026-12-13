#include "sensors.h"

static float maxf(float a, float b) { return a > b ? a : b; }

/* ---------- Light beam ---------- */

void beam_init(beam_t *b, uint32_t mv, uint32_t now_ms)
{
    b->mv = mv;
    b->fault = mv >= BEAM_FAULT_MV;  /* full scale at boot is already a fault: never home blind */
    b->blocked = b->fault || mv < BEAM_BLOCKED_MIN_MV;
    b->clear_level = b->blocked ? 400.0f : maxf(400.0f, (float)mv);
    b->sane_ms = b->since_ms = b->learn_ms = now_ms;
}

float beam_block_at(const beam_t *b)
{
    return maxf((float)BEAM_BLOCKED_MIN_MV, b->clear_level * BEAM_BLOCK_RATIO);
}

sensor_change_t beam_update(beam_t *b, uint32_t mv, uint32_t now_ms)
{
    sensor_change_t ch = {false, false};
    b->mv = mv;

    /* Fault: stuck at full scale. One found at boot stays until a sane reading comes in;
     * a new one needs 1 s of full scale (a flash of light must not count). */
    if (mv < BEAM_FAULT_MV) b->sane_ms = now_ms;
    const bool fault = (b->fault && mv >= BEAM_FAULT_MV) || now_ms - b->sane_ms >= SENSOR_FAULT_MS;
    if (fault != b->fault) {
        b->fault = fault;
        ch.fault_changed = true;
    }

    /* Learn the clear level slowly, and only while clear, so a hand moving in can't drag it down. */
    if (now_ms - b->learn_ms >= BEAM_LEARN_MS) {
        b->learn_ms = now_ms;
        if (!b->blocked && !b->fault && (float)mv > b->clear_level * 0.7f)
            b->clear_level = b->clear_level * 0.95f + (float)mv * 0.05f;
    }

    const float clear_at = maxf((float)BEAM_CLEAR_MIN_MV, b->clear_level * BEAM_CLEAR_RATIO);
    const bool raw_blocked = b->fault || (b->blocked ? ((float)mv < clear_at) : ((float)mv < beam_block_at(b)));
    if (raw_blocked == b->blocked) {
        b->since_ms = now_ms;
    } else if (b->fault || now_ms - b->since_ms >= BEAM_DEBOUNCE_MS) {
        b->blocked = raw_blocked;  /* a fault blocks at once, a real change needs 50 ms */
        b->since_ms = now_ms;
        ch.blocked_changed = true;
    }
    return ch;
}

/* ---------- Swing zone ---------- */

void zone_init(zone_t *z, uint32_t now_ms)
{
    z->blocked = false;
    z->fault = false;
    z->hits = z->clear_hits = 0;
    z->echo_ms = now_ms;  /* the sensor gets its first second to answer */
    for (int i = 0; i < ZONE_MEDIAN_N; i++) z->last[i] = ZONE_FAR_CM;
    z->next = 0;
}

static float median3(const float v[3])
{
    const float a = v[0], b = v[1], c = v[2];
    if ((a <= b && b <= c) || (c <= b && b <= a)) return b;
    if ((b <= a && a <= c) || (c <= a && a <= b)) return a;
    return c;
}

sensor_change_t zone_update(zone_t *z, float cm, uint32_t now_ms)
{
    sensor_change_t ch = {false, false};
    if (cm > 0) z->echo_ms = now_ms;
    const bool fault = now_ms - z->echo_ms >= SENSOR_FAULT_MS;
    if (fault != z->fault) {
        z->fault = fault;
        ch.fault_changed = true;
    }
    z->last[z->next] = cm > 0 ? cm : ZONE_FAR_CM;
    z->next = (z->next + 1) % ZONE_MEDIAN_N;
    const float limit = z->blocked ? ZONE_CLEAR_CM : ZONE_BLOCK_CM;
    const bool near = z->fault || median3(z->last) < limit;
    if (near) {
        z->clear_hits = 0;
        if (++z->hits >= ZONE_HITS && !z->blocked) {
            z->blocked = true;
            ch.blocked_changed = true;
        }
    } else {
        z->hits = 0;
        if (++z->clear_hits >= ZONE_HITS && z->blocked) {
            z->blocked = false;
            ch.blocked_changed = true;
        }
    }
    return ch;
}

/* ---------- Car presence ---------- */

void presence_init(presence_t *p, uint32_t now_ms)
{
    p->present = false;
    p->raw_in = false;
    p->since_ms = now_ms;
}

void presence_sample(presence_t *p, float cm, uint32_t now_ms)
{
    const bool in = cm > 0 && cm <= (p->present ? CAR_OUT_CM : CAR_IN_CM);
    if (in != p->raw_in) {
        p->raw_in = in;
        p->since_ms = now_ms;
    }
}

bool presence_tick(presence_t *p, uint32_t now_ms)
{
    if (p->raw_in == p->present) return false;
    if (now_ms - p->since_ms < (p->raw_in ? CAR_ARRIVE_MS : CAR_LEAVE_MS)) return false;
    p->present = p->raw_in;
    return true;
}
