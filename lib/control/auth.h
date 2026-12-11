/* Web page login: PIN check with lock-out, and a session token. Plain C, unit-tested on the PC.
 *
 * - 5 wrong PINs in a row lock the login for 60 s (no guessing a 6-digit PIN by brute force).
 * - A correct PIN gives a random 128-bit token (32 hex chars); every command must carry it.
 *   Logging in again replaces it, so only the latest phone is logged in.
 * - The token expires after 30 min without use.
 * - PIN and token are compared in constant time (no timing hints). */
#ifndef AUTH_H
#define AUTH_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AUTH_MAX_FAILS 5
#define AUTH_LOCK_MS 60000u
#define AUTH_IDLE_MS (30u * 60u * 1000u)
#define AUTH_TOKEN_LEN 32

typedef enum { AUTH_OK, AUTH_WRONG_PIN, AUTH_LOCKED } auth_result_t;

typedef struct {
    int fails;
    uint32_t locked_until_ms;
    bool locked;
    char token[AUTH_TOKEN_LEN + 1];  /* "" = nobody logged in */
    uint32_t last_use_ms;
} auth_t;

void auth_init(auth_t *a);
/* random16: 16 random bytes for the new token (from the hardware RNG on the board). */
auth_result_t auth_login(auth_t *a, const char *pin, const char *real_pin, const uint8_t random16[16],
                         uint32_t now_ms);
bool auth_check(auth_t *a, const char *token, uint32_t now_ms);  /* valid token? refreshes its timer */
void auth_logout(auth_t *a);
uint32_t auth_lock_left_s(const auth_t *a, uint32_t now_ms);
bool auth_equal(const char *a, const char *b);  /* constant-time string compare */

#ifdef __cplusplus
}
#endif
#endif
