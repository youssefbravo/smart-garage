#include "auth.h"
#include <string.h>

void auth_init(auth_t *a)
{
    memset(a, 0, sizeof *a);
}

/* Runs over the whole longer string whatever the content, so the time taken says nothing
 * about how many characters matched. */
bool auth_equal(const char *a, const char *b)
{
    if (!a || !b) return false;
    const size_t la = strlen(a), lb = strlen(b);
    const size_t n = la > lb ? la : lb;
    unsigned diff = (unsigned)(la ^ lb);
    for (size_t i = 0; i < n; i++) {
        const unsigned char ca = i < la ? (unsigned char)a[i] : 0;
        const unsigned char cb = i < lb ? (unsigned char)b[i] : 0;
        diff |= (unsigned)(ca ^ cb);
    }
    return diff == 0;
}

static bool lock_active(auth_t *a, uint32_t now_ms)
{
    if (a->locked && (int32_t)(now_ms - a->locked_until_ms) >= 0) {
        a->locked = false;
        a->fails = 0;
    }
    return a->locked;
}

auth_result_t auth_login(auth_t *a, const char *pin, const char *real_pin, const uint8_t random16[16],
                         uint32_t now_ms)
{
    if (lock_active(a, now_ms)) return AUTH_LOCKED;
    if (!real_pin || !*real_pin || !auth_equal(pin, real_pin)) {
        if (++a->fails >= AUTH_MAX_FAILS) {
            a->locked = true;
            a->locked_until_ms = now_ms + AUTH_LOCK_MS;
        }
        return AUTH_WRONG_PIN;
    }
    static const char HEX[] = "0123456789abcdef";
    for (int i = 0; i < 16; i++) {
        a->token[2 * i] = HEX[random16[i] >> 4];
        a->token[2 * i + 1] = HEX[random16[i] & 0x0F];
    }
    a->token[AUTH_TOKEN_LEN] = '\0';
    a->fails = 0;
    a->last_use_ms = now_ms;
    return AUTH_OK;
}

bool auth_check(auth_t *a, const char *token, uint32_t now_ms)
{
    if (!a->token[0]) return false;
    if (now_ms - a->last_use_ms >= AUTH_IDLE_MS) {
        auth_logout(a);
        return false;
    }
    if (!token || !auth_equal(token, a->token)) return false;
    a->last_use_ms = now_ms;
    return true;
}

void auth_logout(auth_t *a)
{
    memset(a->token, 0, sizeof a->token);
}

uint32_t auth_lock_left_s(const auth_t *a, uint32_t now_ms)
{
    if (!a->locked || (int32_t)(now_ms - a->locked_until_ms) >= 0) return 0;
    return (a->locked_until_ms - now_ms + 999u) / 1000u;
}
