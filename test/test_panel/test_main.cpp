// Host unit tests for the front panel logic: test button, modes, LED patterns, loopback check (pio test -e native).

#include <unity.h>

#include "Panel.h"

using namespace panel;

void setUp() {}
void tearDown() {}

// --- modes ---

void test_modes_cycle_and_return_to_normal() {
    TEST_ASSERT_TRUE(nextMode(Mode::Normal) == Mode::Simulated);
    TEST_ASSERT_TRUE(nextMode(Mode::Simulated) == Mode::SignalTest);
    TEST_ASSERT_TRUE(nextMode(Mode::SignalTest) == Mode::Normal);
}

// --- button ---

void test_button_reports_a_press_on_release() {
    Button b;
    TEST_ASSERT_FALSE(b.update(true, 0));
    TEST_ASSERT_FALSE(b.update(true, 50)); // held: pressed, nothing reported yet
    TEST_ASSERT_FALSE(b.update(false, 300));
    TEST_ASSERT_FALSE(b.update(false, 320)); // released, but not yet debounced
    TEST_ASSERT_TRUE(b.update(false, 340));
    TEST_ASSERT_FALSE(b.update(false, 400)); // only once
}

void test_button_ignores_bounce() {
    Button b;
    // Contact bounce shorter than the debounce time: no press at all.
    uint32_t t = 0;
    for (int i = 0; i < 5; i++) {
        TEST_ASSERT_FALSE(b.update(true, t += 5));
        TEST_ASSERT_FALSE(b.update(false, t += 5));
    }
    TEST_ASSERT_FALSE(b.update(false, t += 100));
}

void test_bouncy_press_counts_once() {
    Button b;
    int presses = 0;
    uint32_t t = 0;
    const bool levels[] = {true, false, true, false, true}; // bouncing in
    for (bool l : levels)
        presses += b.update(l, t += 3);
    for (int i = 0; i < 20; i++)
        presses += b.update(true, t += 10); // held
    const bool out[] = {false, true, false, true, false}; // bouncing out
    for (bool l : out)
        presses += b.update(l, t += 3);
    for (int i = 0; i < 20; i++)
        presses += b.update(false, t += 10);
    TEST_ASSERT_EQUAL(1, presses);
}

// --- shift buttons ---

void test_shift_button_steps_once_when_pressed() {
    RepeatButton b;
    TEST_ASSERT_FALSE(b.update(true, 0));
    TEST_ASSERT_FALSE(b.update(true, 20)); // not yet debounced
    TEST_ASSERT_TRUE(b.update(true, 30));  // pressed: one step at once
    TEST_ASSERT_FALSE(b.update(true, 200));
    TEST_ASSERT_FALSE(b.update(false, 300));
    TEST_ASSERT_FALSE(b.update(false, 400)); // released: nothing more
}

void test_shift_button_repeats_while_held() {
    RepeatButton b;
    int steps = 0;
    for (uint32_t t = 0; t <= 1730; t += 10) // pressed at 30, repeats at 530, 830, 1130, 1430, 1730
        steps += b.update(true, t);
    TEST_ASSERT_EQUAL(6, steps);
    for (uint32_t t = 1740; t <= 3000; t += 10)
        steps += b.update(false, t);
    TEST_ASSERT_EQUAL(6, steps);
}

void test_shift_button_ignores_bounce() {
    RepeatButton b;
    int steps = 0;
    uint32_t t = 0;
    for (int i = 0; i < 5; i++) { // short glitches, e.g. from a long cable
        steps += b.update(true, t += 5);
        steps += b.update(false, t += 5);
    }
    steps += b.update(false, t += 100);
    TEST_ASSERT_EQUAL(0, steps);
}

// --- echo check ---

void test_echo_ok_with_test_bytes_coming_back() {
    EchoCheck e;
    TEST_ASSERT_FALSE(e.ok(0));
    const uint8_t good[] = {0x55, 0x55, 0x55};
    e.received(good, sizeof good, 100);
    TEST_ASSERT_TRUE(e.ok(100));
    TEST_ASSERT_TRUE(e.ok(100 + EchoCheck::GoodForMs));
    TEST_ASSERT_FALSE(e.ok(101 + EchoCheck::GoodForMs)); // nothing comes back any more
}

void test_wrong_bytes_spoil_the_echo_for_a_while() {
    EchoCheck e;
    const uint8_t good[] = {0x55};
    const uint8_t bad[] = {0x00}; // e.g. a break: the pull-up holds pin 2 high without the jumper
    e.received(bad, 1, 0);
    e.received(good, 1, 10);
    TEST_ASSERT_FALSE(e.ok(10));
    e.received(good, 1, 990);
    TEST_ASSERT_FALSE(e.ok(990));
    e.received(good, 1, 1000);
    TEST_ASSERT_TRUE(e.ok(1000));
    TEST_ASSERT_EQUAL(3, e.goodBytes());
    TEST_ASSERT_EQUAL(1, e.badBytes());
    e.reset();
    TEST_ASSERT_FALSE(e.ok(1000));
    TEST_ASSERT_EQUAL(0, e.goodBytes());
}

// --- LED ---

void test_led_normal_steady_with_cockpit_short_flash_without() {
    for (uint32_t t = 0; t < 4000; t += 50)
        TEST_ASSERT_TRUE(ledOn(Mode::Normal, true, false, t));
    TEST_ASSERT_TRUE(ledOn(Mode::Normal, false, false, 2050));
    TEST_ASSERT_FALSE(ledOn(Mode::Normal, false, false, 2150));
    TEST_ASSERT_FALSE(ledOn(Mode::Normal, false, false, 3900));
}

void test_led_simulated_slow_blink_ignores_cockpit() {
    TEST_ASSERT_TRUE(ledOn(Mode::Simulated, false, false, 100));
    TEST_ASSERT_FALSE(ledOn(Mode::Simulated, true, false, 600));
    TEST_ASSERT_TRUE(ledOn(Mode::Simulated, true, false, 1100));
}

void test_led_signal_test_fast_blink_or_steady_with_echo() {
    TEST_ASSERT_TRUE(ledOn(Mode::SignalTest, true, false, 0));
    TEST_ASSERT_FALSE(ledOn(Mode::SignalTest, true, false, 130));
    TEST_ASSERT_TRUE(ledOn(Mode::SignalTest, false, false, 250));
    for (uint32_t t = 0; t < 1000; t += 25)
        TEST_ASSERT_TRUE(ledOn(Mode::SignalTest, false, true, t));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_modes_cycle_and_return_to_normal);
    RUN_TEST(test_button_reports_a_press_on_release);
    RUN_TEST(test_button_ignores_bounce);
    RUN_TEST(test_bouncy_press_counts_once);
    RUN_TEST(test_shift_button_steps_once_when_pressed);
    RUN_TEST(test_shift_button_repeats_while_held);
    RUN_TEST(test_shift_button_ignores_bounce);
    RUN_TEST(test_echo_ok_with_test_bytes_coming_back);
    RUN_TEST(test_wrong_bytes_spoil_the_echo_for_a_while);
    RUN_TEST(test_led_normal_steady_with_cockpit_short_flash_without);
    RUN_TEST(test_led_simulated_slow_blink_ignores_cockpit);
    RUN_TEST(test_led_signal_test_fast_blink_or_steady_with_echo);
    return UNITY_END();
}
