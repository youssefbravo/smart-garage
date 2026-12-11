/* Unity tests for the light, charging and web-login logic. Run on the PC: pio test -e native */
#include <string.h>
#include <unity.h>
#include "auth.h"
#include "charge_logic.h"
#include "light_logic.h"

void setUp(void) {}
void tearDown(void) {}

static const uint8_t TAG[4] = {0xB3, 0x29, 0x51, 0xE6};
static const uint8_t CARD[4] = {0x10, 0x08, 0x37, 0x56};

/* ---------- Light ---------- */

static void test_light_on_when_car_arrives(void)
{
    light_t l;
    light_init(&l, 0);
    TEST_ASSERT_TRUE(light_update(&l, true, 100));
    TEST_ASSERT_TRUE(l.on);
}

static void test_light_stays_on_9s_after_car_leaves_then_off(void)
{
    light_t l;
    light_init(&l, 0);
    light_update(&l, true, 1000);
    light_update(&l, false, 10000);
    TEST_ASSERT_TRUE(l.on);
    light_update(&l, false, 11000);
    TEST_ASSERT_FALSE(l.on);
}

static void test_light_manual_off_wins_over_car(void)
{
    light_t l;
    light_init(&l, 0);
    light_set_mode(&l, LIGHT_MANUAL_OFF, 0);
    light_update(&l, true, 100);
    TEST_ASSERT_FALSE(l.on);
}

static void test_light_manual_on_without_car(void)
{
    light_t l;
    light_init(&l, 0);
    light_set_mode(&l, LIGHT_MANUAL_ON, 0);
    light_update(&l, false, 60000);
    TEST_ASSERT_TRUE(l.on);
}

static void test_light_back_to_auto_keeps_on_10s(void)
{
    light_t l;
    light_init(&l, 0);
    light_set_mode(&l, LIGHT_MANUAL_ON, 0);
    light_update(&l, false, 1000);
    light_set_mode(&l, LIGHT_AUTO, 50000);
    light_update(&l, false, 55000);
    TEST_ASSERT_TRUE(l.on);
    light_update(&l, false, 60000);
    TEST_ASSERT_FALSE(l.on);
}

/* ---------- Charging ---------- */

static charge_t c;

static void car_parked(void)
{
    charge_init(&c, 0);
    charge_tick(&c, true, 10);
}

static void test_charge_car_arrives_idle(void)
{
    car_parked();
    TEST_ASSERT_EQUAL(CHG_IDLE, c.state);
    TEST_ASSERT_EQUAL(LED_YELLOW, charge_led(&c, 10));
}

static void test_charge_tag_starts_and_load_on(void)
{
    car_parked();
    charge_tap(&c, TAG, true, true, 100);
    TEST_ASSERT_EQUAL(CHG_CHARGING, c.state);
    TEST_ASSERT_TRUE(charge_load_on(&c));
    TEST_ASSERT_EQUAL(LED_GREEN, charge_led(&c, 100));
}

static void test_charge_tag_again_stops_and_resets(void)
{
    car_parked();
    charge_tap(&c, TAG, true, true, 100);
    charge_tick(&c, true, 20000);
    TEST_ASSERT_TRUE(c.battery_pct > 30);
    charge_tap(&c, TAG, true, true, 20100);
    TEST_ASSERT_EQUAL(CHG_IDLE, c.state);
    TEST_ASSERT_FALSE(charge_load_on(&c));
    TEST_ASSERT_EQUAL_FLOAT(0, c.battery_pct);
}

static void test_charge_bounced_tap_ignored(void)
{
    car_parked();
    TEST_ASSERT_TRUE(charge_tap(&c, TAG, true, true, 100));
    TEST_ASSERT_FALSE(charge_tap(&c, TAG, true, true, 1400));
    TEST_ASSERT_EQUAL(CHG_CHARGING, c.state);
}

static void test_charge_full_after_60s_blue(void)
{
    car_parked();
    charge_tap(&c, TAG, true, true, 100);
    for (uint32_t x = 200; x <= 60200; x += 200) charge_tick(&c, true, x);
    TEST_ASSERT_EQUAL(CHG_FULL, c.state);
    TEST_ASSERT_FALSE(charge_load_on(&c));
    TEST_ASSERT_EQUAL(LED_BLUE, charge_led(&c, 60200));
    /* 3.06 W for 60 s = 0.051 Wh */
    TEST_ASSERT_FLOAT_WITHIN(0.002f, 0.051f, c.energy_wh);
}

static void test_charge_estimates_while_on(void)
{
    car_parked();
    TEST_ASSERT_EQUAL_FLOAT(0, charge_milliamps(&c));
    charge_tap(&c, TAG, true, true, 100);
    TEST_ASSERT_FLOAT_WITHIN(1, 255, charge_milliamps(&c));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 3.06f, charge_watts(&c));
}

static void test_charge_car_leaving_stops(void)
{
    car_parked();
    charge_tap(&c, TAG, true, true, 100);
    charge_tick(&c, false, 5000);
    TEST_ASSERT_EQUAL(CHG_NO_CAR, c.state);
    TEST_ASSERT_FALSE(charge_load_on(&c));
}

static void test_charge_wrong_card_blinks_red_and_does_not_start(void)
{
    car_parked();
    charge_tap(&c, CARD, false, true, 100);
    TEST_ASSERT_EQUAL(CHG_IDLE, c.state);
    TEST_ASSERT_TRUE(charge_is_refused(&c, 100));
    TEST_ASSERT_EQUAL(LED_RED, charge_led(&c, 100));
    TEST_ASSERT_EQUAL(LED_OFF, charge_led(&c, 350));
    charge_tick(&c, true, 3200);
    TEST_ASSERT_FALSE(charge_is_refused(&c, 3200));
}

static void test_charge_wrong_card_never_stops_a_session(void)
{
    car_parked();
    charge_tap(&c, TAG, true, true, 100);
    charge_tap(&c, CARD, false, true, 5000);
    TEST_ASSERT_EQUAL(CHG_CHARGING, c.state);
}

static void test_charge_tag_without_car_refused(void)
{
    charge_init(&c, 0);
    charge_tap(&c, TAG, true, false, 100);
    TEST_ASSERT_EQUAL(CHG_NO_CAR, c.state);
    TEST_ASSERT_TRUE(charge_is_refused(&c, 100));
}

static void test_charge_web_stop_resets(void)
{
    car_parked();
    charge_tap(&c, TAG, true, true, 100);
    charge_tick(&c, true, 10000);
    TEST_ASSERT_TRUE(charge_stop(&c, "web", true, 10000));
    TEST_ASSERT_EQUAL(CHG_IDLE, c.state);
    TEST_ASSERT_EQUAL_FLOAT(0, c.battery_pct);
    TEST_ASSERT_FALSE(charge_stop(&c, "web", true, 11000));
}

static void test_charge_eta_counts_down(void)
{
    car_parked();
    charge_tap(&c, TAG, true, true, 0);
    charge_tick(&c, true, 15000);
    TEST_ASSERT_EQUAL_UINT32(45, charge_eta_s(&c, 15000));
}

/* ---------- Web login ---------- */

static const uint8_t RND[16] = {0xde, 0xad, 0xbe, 0xef, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};

static void test_auth_right_pin_gives_token(void)
{
    auth_t a;
    auth_init(&a);
    TEST_ASSERT_EQUAL(AUTH_OK, auth_login(&a, "482913", "482913", RND, 0));
    TEST_ASSERT_EQUAL(32, strlen(a.token));
    TEST_ASSERT_EQUAL_STRING_LEN("deadbeef", a.token, 8);
    TEST_ASSERT_TRUE(auth_check(&a, a.token, 10));
}

static void test_auth_wrong_pin_no_token(void)
{
    auth_t a;
    auth_init(&a);
    TEST_ASSERT_EQUAL(AUTH_WRONG_PIN, auth_login(&a, "000000", "482913", RND, 0));
    TEST_ASSERT_FALSE(auth_check(&a, "", 10));
    TEST_ASSERT_FALSE(auth_check(&a, NULL, 10));
}

static void test_auth_five_wrong_locks_60s_even_for_right_pin(void)
{
    auth_t a;
    auth_init(&a);
    for (int i = 0; i < 5; i++) auth_login(&a, "111111", "482913", RND, 100);
    TEST_ASSERT_EQUAL(AUTH_LOCKED, auth_login(&a, "482913", "482913", RND, 1000));
    TEST_ASSERT_EQUAL_UINT32(60, auth_lock_left_s(&a, 100));
    TEST_ASSERT_EQUAL(AUTH_OK, auth_login(&a, "482913", "482913", RND, 60200));
}

static void test_auth_wrong_token_rejected(void)
{
    auth_t a;
    auth_init(&a);
    auth_login(&a, "482913", "482913", RND, 0);
    TEST_ASSERT_FALSE(auth_check(&a, "deadbeef0102030405060708090a0b0X", 10));
    TEST_ASSERT_FALSE(auth_check(&a, "deadbeef", 10));
}

static void test_auth_token_expires_after_30min_idle(void)
{
    auth_t a;
    auth_init(&a);
    auth_login(&a, "482913", "482913", RND, 0);
    char tok[33];
    strcpy(tok, a.token);
    TEST_ASSERT_TRUE(auth_check(&a, tok, 29u * 60u * 1000u));
    TEST_ASSERT_TRUE(auth_check(&a, tok, 58u * 60u * 1000u)); /* used at 29 min: still fresh */
    TEST_ASSERT_FALSE(auth_check(&a, tok, 89u * 60u * 1000u));
}

static void test_auth_empty_pin_config_never_logs_in(void)
{
    auth_t a;
    auth_init(&a);
    TEST_ASSERT_EQUAL(AUTH_WRONG_PIN, auth_login(&a, "", "", RND, 0));
}

static void test_auth_equal_basic(void)
{
    TEST_ASSERT_TRUE(auth_equal("1234", "1234"));
    TEST_ASSERT_FALSE(auth_equal("1234", "12345"));
    TEST_ASSERT_FALSE(auth_equal("1234", "1235"));
    TEST_ASSERT_FALSE(auth_equal(NULL, "1"));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_light_on_when_car_arrives);
    RUN_TEST(test_light_stays_on_9s_after_car_leaves_then_off);
    RUN_TEST(test_light_manual_off_wins_over_car);
    RUN_TEST(test_light_manual_on_without_car);
    RUN_TEST(test_light_back_to_auto_keeps_on_10s);
    RUN_TEST(test_charge_car_arrives_idle);
    RUN_TEST(test_charge_tag_starts_and_load_on);
    RUN_TEST(test_charge_tag_again_stops_and_resets);
    RUN_TEST(test_charge_bounced_tap_ignored);
    RUN_TEST(test_charge_full_after_60s_blue);
    RUN_TEST(test_charge_estimates_while_on);
    RUN_TEST(test_charge_car_leaving_stops);
    RUN_TEST(test_charge_wrong_card_blinks_red_and_does_not_start);
    RUN_TEST(test_charge_wrong_card_never_stops_a_session);
    RUN_TEST(test_charge_tag_without_car_refused);
    RUN_TEST(test_charge_web_stop_resets);
    RUN_TEST(test_charge_eta_counts_down);
    RUN_TEST(test_auth_right_pin_gives_token);
    RUN_TEST(test_auth_wrong_pin_no_token);
    RUN_TEST(test_auth_five_wrong_locks_60s_even_for_right_pin);
    RUN_TEST(test_auth_wrong_token_rejected);
    RUN_TEST(test_auth_token_expires_after_30min_idle);
    RUN_TEST(test_auth_empty_pin_config_never_logs_in);
    RUN_TEST(test_auth_equal_basic);
    return UNITY_END();
}
