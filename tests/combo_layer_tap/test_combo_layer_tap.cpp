// SPDX-License-Identifier: GPL-2.0-or-later

#include "keyboard_report_util.hpp"
#include "keycode.h"
#include "test_common.hpp"
#include "action_tapping.h"
#include "test_driver.hpp"
#include "test_fixture.hpp"
#include "test_keymap_key.hpp"

using testing::_;
using testing::InSequence;

class ComboLayerTap : public TestFixture {
   protected:
    KeymapKey key_lt{0, 0, 0, LT(1, KC_TAB)};
    KeymapKey key_k{0, 1, 0, KC_K};
    KeymapKey key_t{0, 2, 0, KC_T};
    KeymapKey num_k{1, 1, 0, KC_4};
    KeymapKey num_t{1, 2, 0, KC_5};

    void tap_chord() {
        key_k.press();
        run_one_scan_loop();
        idle_for(10);
        key_t.press();
        run_one_scan_loop();
        idle_for(40);
        key_k.release();
        run_one_scan_loop();
        key_t.release();
        run_one_scan_loop();
    }
};

// Tab held for the number layer, then 4 and 5 pressed together soon after.
TEST_F(ComboLayerTap, number_keys_inside_a_pending_layer_tap) {
    TestDriver driver;
    set_keymap({key_lt, key_k, key_t, num_k, num_t});

    InSequence s;
    EXPECT_REPORT(driver, (KC_4));
    EXPECT_EMPTY_REPORT(driver);
    EXPECT_REPORT(driver, (KC_5));
    EXPECT_EMPTY_REPORT(driver);

    key_lt.press();
    run_one_scan_loop();
    idle_for(30);
    key_k.press();
    run_one_scan_loop();
    idle_for(10);
    key_t.press();
    run_one_scan_loop();
    idle_for(40);
    key_k.release();
    run_one_scan_loop();
    key_t.release();
    run_one_scan_loop();
    idle_for(30);
    key_lt.release();
    run_one_scan_loop();
    idle_for(300);
    VERIFY_AND_CLEAR(driver);
}

// Tab let go before the chord: Tab is a tap, and the chord stays a combo.
TEST_F(ComboLayerTap, chord_rolled_from_a_tapped_layer_tap) {
    TestDriver driver;
    set_keymap({key_lt, key_k, key_t, num_k, num_t});

    InSequence s;
    EXPECT_REPORT(driver, (KC_TAB));
    EXPECT_REPORT(driver, (KC_TAB, KC_Z));
    EXPECT_REPORT(driver, (KC_Z));
    EXPECT_EMPTY_REPORT(driver);

    key_lt.press();
    run_one_scan_loop();
    idle_for(30);
    key_k.press();
    run_one_scan_loop();
    idle_for(10);
    key_t.press();
    run_one_scan_loop();
    idle_for(20);
    key_lt.release();
    run_one_scan_loop();
    idle_for(20);
    key_k.release();
    run_one_scan_loop();
    key_t.release();
    run_one_scan_loop();
    idle_for(300);
    VERIFY_AND_CLEAR(driver);
}

// The chord held past the tapping term inside Tab types the numbers.
TEST_F(ComboLayerTap, chord_held_past_the_tapping_term) {
    TestDriver driver;
    set_keymap({key_lt, key_k, key_t, num_k, num_t});

    InSequence s;
    EXPECT_REPORT(driver, (KC_4));
    EXPECT_EMPTY_REPORT(driver);
    EXPECT_REPORT(driver, (KC_5));
    EXPECT_EMPTY_REPORT(driver);

    key_lt.press();
    run_one_scan_loop();
    idle_for(20);
    key_k.press();
    run_one_scan_loop();
    idle_for(10);
    key_t.press();
    run_one_scan_loop();
    idle_for(300);
    key_k.release();
    run_one_scan_loop();
    key_t.release();
    run_one_scan_loop();
    idle_for(20);
    key_lt.release();
    run_one_scan_loop();
    idle_for(300);
    VERIFY_AND_CLEAR(driver);

    // The chord let go after that is over, and the next ones work as before.
    EXPECT_REPORT(driver, (KC_4));
    EXPECT_EMPTY_REPORT(driver);
    EXPECT_REPORT(driver, (KC_5));
    EXPECT_EMPTY_REPORT(driver);
    EXPECT_REPORT(driver, (KC_Z));
    EXPECT_EMPTY_REPORT(driver);
    key_lt.press();
    run_one_scan_loop();
    idle_for(30);
    tap_chord();
    idle_for(30);
    key_lt.release();
    run_one_scan_loop();
    idle_for(300);
    tap_chord();
    idle_for(300);
    VERIFY_AND_CLEAR(driver);
}

// After the number layer is on, a second chord types numbers too, and a
// chord with no layer-tap key held is still a combo.
TEST_F(ComboLayerTap, chords_after_the_layer_is_on_and_without_it) {
    TestDriver driver;
    set_keymap({key_lt, key_k, key_t, num_k, num_t});

    InSequence s;
    EXPECT_REPORT(driver, (KC_4));
    EXPECT_EMPTY_REPORT(driver);
    EXPECT_REPORT(driver, (KC_5));
    EXPECT_EMPTY_REPORT(driver);
    EXPECT_REPORT(driver, (KC_4));
    EXPECT_REPORT(driver, (KC_4, KC_5));
    EXPECT_REPORT(driver, (KC_5));
    EXPECT_EMPTY_REPORT(driver);
    EXPECT_REPORT(driver, (KC_Z));
    EXPECT_EMPTY_REPORT(driver);

    key_lt.press();
    run_one_scan_loop();
    idle_for(30);
    tap_chord();
    idle_for(30);
    tap_chord();
    idle_for(30);
    key_lt.release();
    run_one_scan_loop();
    idle_for(300);
    tap_chord();
    idle_for(300);
    VERIFY_AND_CLEAR(driver);
}

// A mod-tap key in the chord, as D with Shift, types its number too.
TEST_F(ComboLayerTap, chord_with_a_mod_tap_key) {
    TestDriver driver;
    KeymapKey  key_d(0, 3, 0, RSFT_T(KC_D));
    KeymapKey  num_d(1, 3, 0, KC_1);
    set_keymap({key_lt, key_k, key_t, num_k, num_t, key_d, num_d});

    InSequence s;
    EXPECT_REPORT(driver, (KC_1));
    EXPECT_EMPTY_REPORT(driver);
    EXPECT_REPORT(driver, (KC_5));
    EXPECT_EMPTY_REPORT(driver);

    key_lt.press();
    run_one_scan_loop();
    idle_for(30);
    key_d.press();
    run_one_scan_loop();
    idle_for(10);
    key_t.press();
    run_one_scan_loop();
    idle_for(40);
    key_d.release();
    run_one_scan_loop();
    key_t.release();
    run_one_scan_loop();
    idle_for(30);
    key_lt.release();
    run_one_scan_loop();
    idle_for(300);
    VERIFY_AND_CLEAR(driver);
}
