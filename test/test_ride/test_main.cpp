// Host unit tests for the simulation mode's ride model (pio test -e native). Expected powers are worked out by hand
// from the formula P = (m g (sin a + crr cos a) + cw (v + w)|v + w|) v.

#include <unity.h>

#include <cmath>

#include "RideSimulator.h"
#include "RiderSettings.h"

using namespace ride;

void setUp() {}
void tearDown() {}

void test_gear_table_matches_ergowattcontrol_mtb() {
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 2.0, metersPerRevolution(1));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 7.4, metersPerRevolution(28));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 2.2, metersPerRevolution(2));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 2.0, metersPerRevolution(0));  // limited
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 7.4, metersPerRevolution(40)); // limited
}

void test_power_on_the_flat_and_uphill() {
    // Flat, no wind, 5 m/s, 100 kg, crr 0.004, cw 0.51: 100*9.81*0.004*5 = 19.62 + 0.51*125 = 63.75 -> 83.37 W
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 83.37, powerFor(0, 5, 100, 0.004, 0.51, 0));
    // 5 %, 3 m/s, 140 kg: angle = atan(0.05); 140*9.81*(sin + 0.004 cos)*3 + 0.51*27
    const double a = std::atan(0.05);
    const double expected = (140 * 9.81 * (std::sin(a) + 0.004 * std::cos(a)) + 0.51 * 9) * 3;
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, expected, powerFor(0.05, 3, 140, 0.004, 0.51, 0));
    TEST_ASSERT_TRUE(expected > 230 && expected < 240); // about 236 W
}

void test_head_wind_costs_tail_wind_helps() {
    const double still = powerFor(0, 5, 100, 0.004, 0.51, 0);
    TEST_ASSERT_TRUE(powerFor(0, 5, 100, 0.004, 0.51, 3) > still);
    TEST_ASSERT_TRUE(powerFor(0, 5, 100, 0.004, 0.51, -3) < still);
    // Tail wind faster than the rider pushes: the air term turns negative.
    TEST_ASSERT_FLOAT_WITHIN(0.01f, (100 * 9.81 * 0.004 - 0.51 * 4) * 5, powerFor(0, 5, 100, 0.004, 0.51, -7));
}

void test_first_update_sends_at_once_and_rounds_to_5_w() {
    RideSimulator sim;
    sim.setMassKg(100);
    sim.setGear(1); // 2 m per revolution
    Conditions c;
    c.grade = 0.05;
    // 90 rpm in gear 1 = 3 m/s
    const double raw = powerFor(0.05, 3, 100, c.crr, c.cw, 0);
    const int w = sim.update(c, 90, 0, 25, 800);
    TEST_ASSERT_EQUAL(static_cast<int>(std::lround(raw / 5)) * 5, w);
    TEST_ASSERT_EQUAL(w, sim.targetWatt());
}

void test_sends_at_most_every_response_time_as_average() {
    RideSimulator sim;
    sim.setMassKg(100);
    sim.setGear(1);
    Conditions flat;
    Conditions steep;
    steep.grade = 0.10;
    TEST_ASSERT_TRUE(sim.update(flat, 90, 0, 25, 800) > 0);
    TEST_ASSERT_EQUAL(-1, sim.update(steep, 90, 500, 25, 800));
    TEST_ASSERT_EQUAL(-1, sim.update(steep, 90, 1999, 25, 800));
    // Window since the last send: two steep samples and this one, all steep.
    const int w = sim.update(steep, 90, 2000, 25, 800);
    const double raw = powerFor(0.10, 3, 100, steep.crr, steep.cw, 0);
    TEST_ASSERT_EQUAL(static_cast<int>(std::lround(raw / 5)) * 5, w);
}

void test_small_changes_are_held_back() {
    RideSimulator sim;
    sim.setMassKg(100);
    sim.setGear(1);
    Conditions c;
    c.grade = 0.05;
    const int first = sim.update(c, 90, 0, 25, 800);
    c.grade = 0.0501; // a few hundredths of a watt more
    TEST_ASSERT_EQUAL(-1, sim.update(c, 90, 2000, 25, 800));
    TEST_ASSERT_EQUAL(first, sim.targetWatt());
}

void test_downhill_and_limits() {
    RideSimulator sim;
    sim.setMassKg(100);
    Conditions down;
    down.grade = -0.08;
    TEST_ASSERT_EQUAL(25, sim.update(down, 90, 0, 25, 800)); // the cockpit's minimum
    RideSimulator wall;
    wall.setMassKg(200);
    wall.setGear(28);
    Conditions up;
    up.grade = 0.20;
    TEST_ASSERT_EQUAL(400, wall.update(up, 100, 0, 25, 400)); // the cockpit's maximum
}

void test_standing_still_prepares_for_setting_off() {
    RideSimulator a;
    RideSimulator b;
    a.setMassKg(100);
    b.setMassKg(100);
    Conditions c;
    c.grade = 0.04;
    TEST_ASSERT_EQUAL(b.update(c, RideSimulator::StandingRpm, 0, 25, 800), a.update(c, 0, 0, 25, 800));
}

void test_higher_gear_means_more_power_and_speed() {
    RideSimulator sim;
    sim.setMassKg(100);
    Conditions c;
    c.grade = 0.03;
    sim.setGear(5);
    const int low = sim.update(c, 80, 0, 25, 800);
    const double lowKmh = sim.speedKmh(80);
    sim.shift(+5);
    TEST_ASSERT_EQUAL(10, sim.gear());
    const int high = sim.update(c, 80, 2000, 25, 800);
    TEST_ASSERT_TRUE(high > low);
    TEST_ASSERT_TRUE(sim.speedKmh(80) > lowKmh);
}

void test_shifting_counts_at_once() {
    RideSimulator sim;
    sim.setMassKg(100);
    sim.setGear(5);
    Conditions c;
    c.grade = 0.03;
    const int before = sim.update(c, 80, 0, 25, 800);
    TEST_ASSERT_EQUAL(-1, sim.update(c, 80, 500, 25, 800)); // nothing changed: waits for the window
    sim.shift(+1);
    const int after = sim.update(c, 80, 600, 25, 800); // no waiting after a shift
    TEST_ASSERT_TRUE(after > before);
    const double raw = powerFor(0.03, 80 / 60.0 * metersPerRevolution(6), 100, c.crr, c.cw, 0);
    TEST_ASSERT_EQUAL(static_cast<int>(std::lround(raw / 5)) * 5, after); // only the new gear's sample
    TEST_ASSERT_EQUAL(-1, sim.update(c, 80, 700, 25, 800));               // then the window again
}

void test_restart_sends_at_once() {
    RideSimulator sim;
    Conditions c;
    TEST_ASSERT_TRUE(sim.update(c, 80, 0, 25, 800) > 0);
    TEST_ASSERT_EQUAL(-1, sim.update(c, 80, 100, 25, 800));
    sim.restart();
    TEST_ASSERT_TRUE(sim.update(c, 80, 200, 25, 800) > 0);
}

void test_mass_and_gear_are_limited() {
    RideSimulator sim;
    sim.setMassKg(10);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, RideSimulator::MinMassKg, sim.massKg());
    sim.setMassKg(1000);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, RideSimulator::MaxMassKg, sim.massKg());
    sim.setMassKg(NAN);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, RideSimulator::MinMassKg, sim.massKg());
    sim.setGear(1);
    sim.shift(-1);
    TEST_ASSERT_EQUAL(MinGear, sim.gear());
    sim.setGear(99);
    TEST_ASSERT_EQUAL(MaxGear, sim.gear());
}

void test_rider_settings_round_trip() {
    RiderSettings s;
    s.riderKg = 130.4f;
    s.bikeKg = 12.5f;
    s.startGear = 3;
    uint8_t buf[RiderSettingsLength];
    TEST_ASSERT_EQUAL_size_t(6, encodeRiderSettings(s, buf));
    const uint8_t expected[] = {1, 0x18, 0x05, 0x7D, 0x00, 3}; // 1304, 125
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, buf, 6);
    RiderSettings back;
    TEST_ASSERT_TRUE(decodeRiderSettings(buf, 6, back));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 130.4f, back.riderKg);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 12.5f, back.bikeKg);
    TEST_ASSERT_EQUAL(3, back.startGear);
}

void test_rider_settings_reject_bad_input() {
    RiderSettings out;
    out.riderKg = 99;
    const uint8_t wrongVersion[] = {2, 0x18, 0x05, 0x7D, 0x00, 3};
    const uint8_t tooLight[] = {1, 100, 0, 0x7D, 0x00, 3};      // 10 kg rider
    const uint8_t heavyBike[] = {1, 0x18, 0x05, 0x2D, 0x01, 3}; // 30.1 kg bike
    const uint8_t gear0[] = {1, 0x18, 0x05, 0x7D, 0x00, 0};
    const uint8_t gear29[] = {1, 0x18, 0x05, 0x7D, 0x00, 29};
    TEST_ASSERT_FALSE(decodeRiderSettings(wrongVersion, 6, out));
    TEST_ASSERT_FALSE(decodeRiderSettings(tooLight, 6, out));
    TEST_ASSERT_FALSE(decodeRiderSettings(heavyBike, 6, out));
    TEST_ASSERT_FALSE(decodeRiderSettings(gear0, 6, out));
    TEST_ASSERT_FALSE(decodeRiderSettings(gear29, 6, out));
    TEST_ASSERT_FALSE(decodeRiderSettings(gear0, 5, out));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 99, out.riderKg); // untouched
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_gear_table_matches_ergowattcontrol_mtb);
    RUN_TEST(test_power_on_the_flat_and_uphill);
    RUN_TEST(test_head_wind_costs_tail_wind_helps);
    RUN_TEST(test_first_update_sends_at_once_and_rounds_to_5_w);
    RUN_TEST(test_sends_at_most_every_response_time_as_average);
    RUN_TEST(test_small_changes_are_held_back);
    RUN_TEST(test_downhill_and_limits);
    RUN_TEST(test_standing_still_prepares_for_setting_off);
    RUN_TEST(test_higher_gear_means_more_power_and_speed);
    RUN_TEST(test_shifting_counts_at_once);
    RUN_TEST(test_restart_sends_at_once);
    RUN_TEST(test_mass_and_gear_are_limited);
    RUN_TEST(test_rider_settings_round_trip);
    RUN_TEST(test_rider_settings_reject_bad_input);
    return UNITY_END();
}
