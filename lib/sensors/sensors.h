/* Sensor decisions in plain C (no Arduino): what a raw reading MEANS.
 * The Arduino code reads the pins and passes the numbers in; these functions decide
 * blocked / clear / fault / present. Unit-tested on the PC: pio test -e native
 *
 * Fail-safe rule: a sensor that looks broken counts as BLOCKED, never as clear. */
#ifndef SENSORS_H
#define SENSORS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---------- Light beam (laser -> LDR divider -> ADC, in mV) ----------
 * The LED strip also lights the LDR, so a fixed threshold misses blocks while it is on
 * (measured: strip on = 2040 mV clear / 820 mV blocked; strip off = 1650 / 70).
 * The beam therefore learns its normal "clear" level and a drop below 60 % of it is a block;
 * it is clear again above 80 %. A reading stuck at full scale is a wiring fault. */
#define BEAM_BLOCKED_MIN_MV 150u  /* never call a reading above this "blocked"... */
#define BEAM_CLEAR_MIN_MV 250u    /* ...or below this "clear", whatever was learned */
#define BEAM_FAULT_MV 3000u       /* at or above: GPIO1 tied to 3.3 V / 330 ohm missing */
#define BEAM_BLOCK_RATIO 0.6f
#define BEAM_CLEAR_RATIO 0.8f
#define BEAM_DEBOUNCE_MS 50u
#define BEAM_LEARN_MS 100u        /* the clear level follows every 100 ms (about 2 s time constant) */
#define SENSOR_FAULT_MS 1000u     /* no sane reading for this long -> fault */

typedef struct {
    uint32_t mv;          /* last reading */
    float clear_level;    /* learned clear reading (mV) */
    bool blocked;         /* debounced; also true while faulty */
    bool fault;
    uint32_t sane_ms, since_ms, learn_ms;
} beam_t;

typedef struct {
    bool blocked_changed;
    bool fault_changed;
} sensor_change_t;

void beam_init(beam_t *b, uint32_t mv, uint32_t now_ms);
sensor_change_t beam_update(beam_t *b, uint32_t mv, uint32_t now_ms);
float beam_block_at(const beam_t *b);  /* current "blocked below" threshold, mV */

/* ---------- Swing zone in front of the door (outside HC-SR04, in cm; <= 0 = no echo) ----------
 * Measured: the empty zone reads 29-33 cm, the door itself (open or moving) 23-27 cm, a hand 5-22 cm.
 * So it blocks below 20 cm and is clear again from 22 cm: the door can never block itself.
 * Each decision uses the median of the last 3 readings (one stray echo can't trip it), and two
 * such medians in a row are needed either way. No echo at all for 1 s = fault = blocked. */
#define ZONE_BLOCK_CM 20.0f
#define ZONE_CLEAR_CM 22.0f
#define ZONE_HITS 2
#define ZONE_MEDIAN_N 3       /* median3() in sensors.c is written for exactly 3 */
#define ZONE_FAR_CM 999.0f    /* a lost echo counts as "nothing near" for the median */

typedef struct {
    bool blocked;
    bool fault;
    int hits, clear_hits;
    uint32_t echo_ms;
    float last[ZONE_MEDIAN_N];  /* last readings, no echo stored as far away */
    int next;
} zone_t;

void zone_init(zone_t *z, uint32_t now_ms);
sensor_change_t zone_update(zone_t *z, float cm, uint32_t now_ms);  /* call once per new reading */

/* ---------- Car presence (inside HC-SR04, in cm; <= 0 = no echo) ----------
 * The empty bay reads 17-23 cm. In range (<= 14 cm, or <= 15.5 cm once present) for 0.4 s
 * = car; out of range for 1.5 s = gone (one bad echo can't end a charging session). */
#define CAR_IN_CM 14.0f
#define CAR_OUT_CM 15.5f
#define CAR_ARRIVE_MS 400u
#define CAR_LEAVE_MS 1500u

typedef struct {
    bool present;
    bool raw_in;
    uint32_t since_ms;
} presence_t;

void presence_init(presence_t *p, uint32_t now_ms);
void presence_sample(presence_t *p, float cm, uint32_t now_ms);  /* once per new reading */
bool presence_tick(presence_t *p, uint32_t now_ms);  /* every loop; true when `present` changed */

#ifdef __cplusplus
}
#endif
#endif
