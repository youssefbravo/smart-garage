/* Unity tests for the sensor decisions (beam, swing zone, car). Run on the PC: pio test -e native */
#include <unity.h>
#include "sensors.h"

void setUp(void) {}
void tearDown(void) {}

/* Feed the same beam reading for `ms`, in 10 ms steps (like the loop does). */
static uint32_t t;
static void beam_feed(beam_t *b, uint32_t mv, uint32_t ms)
{
    for (uint32_t end = t + ms; t < end; t += 10) beam_update(b, mv, t);
}

/* ---------- Beam ---------- */

static void test_beam_boot_clear(void)
{
    beam_t b;
    beam_init(&b, 1650, 0);
    TEST_ASSERT_FALSE(b.blocked);
    TEST_ASSERT_FALSE(b.fault);
}

static void test_beam_boot_dark_is_blocked(void)
{
    beam_t b;
    beam_init(&b, 70, 0);
    TEST_ASSERT_TRUE(b.blocked);
}

static void test_beam_boot_full_scale_is_fault_and_blocked(void)
{
    beam_t b;
    beam_init(&b, 3162, 0);
    TEST_ASSERT_TRUE(b.fault);
    TEST_ASSERT_TRUE(b.blocked);
}

static void test_beam_block_with_strip_off(void)
{
    beam_t b;
    t = 0;
    beam_init(&b, 1650, t);
    beam_feed(&b, 1650, 1000);
    beam_feed(&b, 70, 100);
    TEST_ASSERT_TRUE(b.blocked);
}

/* The bug this fixes: with the strip on a hand only drops the reading to ~820 mV. */
static void test_beam_block_with_strip_on(void)
{
    beam_t b;
    t = 0;
    beam_init(&b, 2040, t);
    beam_feed(&b, 2040, 3000);
    beam_feed(&b, 820, 100);
    TEST_ASSERT_TRUE(b.blocked);
}

static void test_beam_strip_switching_on_is_not_a_block(void)
{
    beam_t b;
    t = 0;
    beam_init(&b, 1650, t);
    beam_feed(&b, 1650, 3000);
    beam_feed(&b, 2040, 100);
    TEST_ASSERT_FALSE(b.blocked);
}

static void test_beam_strip_switching_off_is_not_a_block(void)
{
    beam_t b;
    t = 0;
    beam_init(&b, 2040, t);
    beam_feed(&b, 2040, 5000);
    beam_feed(&b, 1650, 3000);
    TEST_ASSERT_FALSE(b.blocked);
}

static void test_beam_learned_level_follows_strip(void)
{
    beam_t b;
    t = 0;
    beam_init(&b, 1650, t);
    beam_feed(&b, 2040, 10000);
    TEST_ASSERT_FLOAT_WITHIN(30, 2040, b.clear_level);
}

static void test_beam_short_flicker_is_ignored(void)
{
    beam_t b;
    t = 0;
    beam_init(&b, 1650, t);
    beam_feed(&b, 1650, 1000);
    beam_feed(&b, 70, 30); /* shorter than the 50 ms debounce */
    beam_feed(&b, 1650, 100);
    TEST_ASSERT_FALSE(b.blocked);
}

static void test_beam_clears_again(void)
{
    beam_t b;
    t = 0;
    beam_init(&b, 2040, t);
    beam_feed(&b, 2040, 1000);
    beam_feed(&b, 820, 100);
    beam_feed(&b, 2030, 100);
    TEST_ASSERT_FALSE(b.blocked);
}

static void test_beam_hand_held_slowly_does_not_drag_level_down(void)
{
    beam_t b;
    t = 0;
    beam_init(&b, 2040, t);
    beam_feed(&b, 2040, 3000);
    beam_feed(&b, 820, 10000); /* held for 10 s */
    TEST_ASSERT_TRUE(b.blocked);
    TEST_ASSERT_FLOAT_WITHIN(30, 2040, b.clear_level);
}

static void test_beam_stuck_full_scale_becomes_fault(void)
{
    beam_t b;
    t = 0;
    beam_init(&b, 1650, t);
    beam_feed(&b, 1650, 500);
    beam_feed(&b, 3162, 500);
    TEST_ASSERT_FALSE(b.fault); /* not yet: needs 1 s */
    beam_feed(&b, 3162, 600);
    TEST_ASSERT_TRUE(b.fault);
    TEST_ASSERT_TRUE(b.blocked);
}

static void test_beam_fault_clears_with_sane_reading(void)
{
    beam_t b;
    t = 0;
    beam_init(&b, 3162, t);
    beam_feed(&b, 1650, 200);
    TEST_ASSERT_FALSE(b.fault);
    TEST_ASSERT_FALSE(b.blocked);
}

/* ---------- Swing zone ---------- */

static void test_zone_empty_zone_at_30cm_is_clear(void)
{
    zone_t z;
    zone_init(&z, 0);
    for (uint32_t i = 1; i <= 20; i++) zone_update(&z, (i % 2) ? 30.0f : 29.0f, i * 70);
    TEST_ASSERT_FALSE(z.blocked);
}

static void test_zone_hand_blocks_after_three_readings(void)
{
    zone_t z;
    zone_init(&z, 0);
    zone_update(&z, 17.0f, 70);
    zone_update(&z, 17.0f, 140);
    TEST_ASSERT_FALSE(z.blocked);  /* first median below the limit: one hit */
    zone_update(&z, 17.0f, 210);
    TEST_ASSERT_TRUE(z.blocked);   /* second one: blocked, about 0.2 s after the hand came */
}

static void test_zone_door_itself_at_23_to_27cm_is_clear(void)
{
    /* Real readings while the door swung open and stood open (2026-12-12 log). */
    const float door[] = {25, 24, 25, 23, 26, 27, 24, 25, 25, 24, 23, 25, 26, 24};
    zone_t z;
    zone_init(&z, 0);
    for (uint32_t i = 0; i < sizeof door / sizeof door[0]; i++) {
        zone_update(&z, door[i], (i + 1) * 70);
        TEST_ASSERT_FALSE(z.blocked);
    }
}

static void test_zone_single_stray_echo_is_ignored(void)
{
    zone_t z;
    zone_init(&z, 0);
    const float v[] = {31, 31, 8, 31, 31, 9, 31};
    for (uint32_t i = 0; i < sizeof v / sizeof v[0]; i++) zone_update(&z, v[i], (i + 1) * 70);
    TEST_ASSERT_FALSE(z.blocked);
}

static void test_zone_hysteresis_21cm_stays_blocked(void)
{
    zone_t z;
    zone_init(&z, 0);
    for (uint32_t i = 1; i <= 3; i++) zone_update(&z, 15.0f, i * 70);
    TEST_ASSERT_TRUE(z.blocked);
    for (uint32_t i = 4; i <= 8; i++) zone_update(&z, 21.0f, i * 70);
    TEST_ASSERT_TRUE(z.blocked);
    for (uint32_t i = 9; i <= 11; i++) zone_update(&z, 30.0f, i * 70);
    TEST_ASSERT_FALSE(z.blocked);
}

static void test_zone_no_echo_for_1s_is_fault_and_blocked(void)
{
    zone_t z;
    zone_init(&z, 0);
    for (uint32_t i = 1; i <= 16; i++) zone_update(&z, 0.0f, i * 70);
    TEST_ASSERT_TRUE(z.fault);
    TEST_ASSERT_TRUE(z.blocked);
}

static void test_zone_single_lost_echo_is_fine(void)
{
    zone_t z;
    zone_init(&z, 0);
    zone_update(&z, 30.0f, 70);
    zone_update(&z, 0.0f, 140);
    zone_update(&z, 30.0f, 210);
    TEST_ASSERT_FALSE(z.fault);
    TEST_ASSERT_FALSE(z.blocked);
}

/* ---------- Car presence ---------- */

static void car_feed(presence_t *p, float cm, uint32_t from, uint32_t to)
{
    for (uint32_t x = from; x < to; x += 10) {
        if (x % 70 == 0) presence_sample(p, cm, x);
        presence_tick(p, x);
    }
}

static void test_car_detected_within_half_a_second(void)
{
    presence_t p;
    presence_init(&p, 0);
    car_feed(&p, 5.0f, 0, 500);
    TEST_ASSERT_TRUE(p.present);
}

static void test_car_empty_bay_17cm_is_no_car(void)
{
    presence_t p;
    presence_init(&p, 0);
    car_feed(&p, 17.0f, 0, 5000);
    TEST_ASSERT_FALSE(p.present);
}

static void test_car_right_at_sensor_counts(void)
{
    presence_t p;
    presence_init(&p, 0);
    car_feed(&p, 2.0f, 0, 600);
    TEST_ASSERT_TRUE(p.present);
}

static void test_car_bad_echo_does_not_end_presence(void)
{
    presence_t p;
    presence_init(&p, 0);
    car_feed(&p, 5.0f, 0, 600);
    car_feed(&p, 0.0f, 600, 1000); /* 0.4 s of lost echoes */
    car_feed(&p, 5.0f, 1000, 1500);
    TEST_ASSERT_TRUE(p.present);
}

static void test_car_leaves_after_1_5s(void)
{
    presence_t p;
    presence_init(&p, 0);
    car_feed(&p, 5.0f, 0, 600);
    car_feed(&p, 20.0f, 600, 1800);
    TEST_ASSERT_TRUE(p.present);
    car_feed(&p, 20.0f, 1800, 2400);
    TEST_ASSERT_FALSE(p.present);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_beam_boot_clear);
    RUN_TEST(test_beam_boot_dark_is_blocked);
    RUN_TEST(test_beam_boot_full_scale_is_fault_and_blocked);
    RUN_TEST(test_beam_block_with_strip_off);
    RUN_TEST(test_beam_block_with_strip_on);
    RUN_TEST(test_beam_strip_switching_on_is_not_a_block);
    RUN_TEST(test_beam_strip_switching_off_is_not_a_block);
    RUN_TEST(test_beam_learned_level_follows_strip);
    RUN_TEST(test_beam_short_flicker_is_ignored);
    RUN_TEST(test_beam_clears_again);
    RUN_TEST(test_beam_hand_held_slowly_does_not_drag_level_down);
    RUN_TEST(test_beam_stuck_full_scale_becomes_fault);
    RUN_TEST(test_beam_fault_clears_with_sane_reading);
    RUN_TEST(test_zone_empty_zone_at_30cm_is_clear);
    RUN_TEST(test_zone_hand_blocks_after_three_readings);
    RUN_TEST(test_zone_door_itself_at_23_to_27cm_is_clear);
    RUN_TEST(test_zone_single_stray_echo_is_ignored);
    RUN_TEST(test_zone_hysteresis_21cm_stays_blocked);
    RUN_TEST(test_zone_no_echo_for_1s_is_fault_and_blocked);
    RUN_TEST(test_zone_single_lost_echo_is_fine);
    RUN_TEST(test_car_detected_within_half_a_second);
    RUN_TEST(test_car_empty_bay_17cm_is_no_car);
    RUN_TEST(test_car_right_at_sensor_counts);
    RUN_TEST(test_car_bad_echo_does_not_end_presence);
    RUN_TEST(test_car_leaves_after_1_5s);
    return UNITY_END();
}
