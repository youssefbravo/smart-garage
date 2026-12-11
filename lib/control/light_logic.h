/* E1 automatic light, decision logic in plain C (unit-tested on the PC).
 * AUTO: on while a car is present, off 10 s after it has gone. ON / OFF: manual. */
#ifndef LIGHT_LOGIC_H
#define LIGHT_LOGIC_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LIGHT_OFF_AFTER_MS 10000u

typedef enum { LIGHT_AUTO, LIGHT_MANUAL_ON, LIGHT_MANUAL_OFF } light_mode_t;

typedef struct {
    light_mode_t mode;
    bool on;
    const char *reason;
    uint32_t last_car_ms;
} light_t;

void light_init(light_t *l, uint32_t now_ms);
void light_set_mode(light_t *l, light_mode_t m, uint32_t now_ms);
bool light_update(light_t *l, bool car_present, uint32_t now_ms);  /* true when `on` changed */
const char *light_mode_name(light_mode_t m);

#ifdef __cplusplus
}
#endif
#endif
