/* M13 EV charging, decision logic in plain C (unit-tested on the PC).
 *
 * Car present + tap the allowed tag -> charging (load on), a simulated battery fills to 100 % in 60 s,
 * then FULL. Tap again = stop and reset to 0 %. The car leaving stops it; 120 s is the hard limit.
 * A wrong tag (or the right one with no car) blinks red for 3 s and never touches a running session.
 * Power is estimated from the load: 12 V across 47 ohm = 255 mA, 3.06 W. */
#ifndef CHARGE_LOGIC_H
#define CHARGE_LOGIC_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CHARGE_FILL_MS 60000u
#define CHARGE_MAX_SESSION_MS 120000u  /* safety: the load is never on longer than this */
#define CHARGE_REFUSED_MS 3000u
#define CHARGE_BLINK_HALF_MS 250u
#define CHARGE_SAME_TAG_MS 2000u      /* the same tag read again within 2 s is one bounced tap */
#define CHARGE_SUPPLY_V 12.0f
#define CHARGE_LOAD_OHMS 47.0f

typedef enum { CHG_NO_CAR, CHG_IDLE, CHG_CHARGING, CHG_FULL } charge_state_t;
typedef enum { LED_OFF, LED_RED, LED_GREEN, LED_BLUE, LED_YELLOW } charge_led_t;

typedef struct {
    charge_state_t state;
    const char *reason;
    float battery_pct;
    float energy_wh;
    uint32_t session_start_ms, session_ms, last_tick_ms;
    bool refused;
    uint32_t refused_until_ms;
    uint8_t last_uid[4];
    uint32_t last_tap_ms;
    bool has_last_tap;
} charge_t;

void charge_init(charge_t *c, uint32_t now_ms);
/* A card/tag was read. Returns false if it was ignored (same tag bounced within 2 s). */
bool charge_tap(charge_t *c, const uint8_t uid[4], bool allowed, bool car_present, uint32_t now_ms);
/* Stop (web page / serial) and reset the battery. Returns true if a session was running or full. */
bool charge_stop(charge_t *c, const char *why, bool car_present, uint32_t now_ms);
/* Every loop: car arriving/leaving, battery, energy, limits. */
void charge_tick(charge_t *c, bool car_present, uint32_t now_ms);

bool charge_load_on(const charge_t *c);
charge_led_t charge_led(const charge_t *c, uint32_t now_ms);
bool charge_is_refused(const charge_t *c, uint32_t now_ms);
uint32_t charge_session_s(const charge_t *c, uint32_t now_ms);
uint32_t charge_eta_s(const charge_t *c, uint32_t now_ms);
float charge_volts(const charge_t *c);
float charge_milliamps(const charge_t *c);
float charge_watts(const charge_t *c);
const char *charge_state_name(charge_state_t s);

#ifdef __cplusplus
}
#endif
#endif
