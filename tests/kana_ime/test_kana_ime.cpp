// SPDX-License-Identifier: GPL-2.0-or-later

#include <vector>
#include "keycode.h"
#include "test_common.hpp"
#include "test_driver.hpp"
#include "test_fixture.hpp"
#include "test_keymap_key.hpp"

using testing::_;
using testing::Invoke;

extern "C" bool kana_mode_combo_allowed(int c);
#define COMBO_ONCHOKU 2

// TK on-choku with the IME on, as after power on. The tests read the keys
// the computer gets, in the order they go down; a key held with Shift is
// written as the Shift and the key.
class KanaIme : public TestFixture {
   protected:
    TestDriver           driver;
    std::vector<uint8_t> typed;
    report_keyboard_t    last = {};

    KeymapKey key_shift{0, 0, 0, KC_LSFT};
    KeymapKey key_t{0, 1, 0, KC_T};
    KeymapKey key_o{0, 2, 0, KC_O};
    KeymapKey key_click{0, 3, 0, QK_MOUSE_BUTTON_1};
    KeymapKey key_enter{0, 4, 0, KC_ENT};
    KeymapKey key_bspc{0, 5, 0, KC_BSPC};
    KeymapKey key_space{0, 6, 0, KC_SPC};
    KeymapKey key_left{0, 7, 0, KC_LEFT};
    KeymapKey key_z{0, 8, 0, KC_Z};
    KeymapKey key_s{0, 9, 0, KC_S};
    KeymapKey key_lbrc{0, 0, 1, KC_LBRC};
    KeymapKey key_rbrc{0, 1, 1, KC_RBRC};
    KeymapKey key_ime_off{0, 2, 1, KC_LNG2};
    KeymapKey key_ime_on{0, 3, 1, KC_LNG1};
    KeymapKey key_ann{0, 4, 1, QK_MACRO_0};
    KeymapKey key_ng_ann{0, 5, 1, QK_MACRO_1};

    void SetUp() override {
        TestFixture::SetUp();
        set_keymap({key_shift, key_t, key_o, key_click, key_enter, key_bspc, key_space, key_left, key_z, key_s, key_lbrc, key_rbrc, key_ime_off, key_ime_on, key_ann, key_ng_ann});
        // The state of kana_mode.c stays from the test before: Enter ends
        // English, and two keys after a pause send any state left to send.
        EXPECT_CALL(driver, send_keyboard_mock(_)).WillRepeatedly(Invoke([this](report_keyboard_t &r) {
            if ((r.mods & MOD_BIT(KC_LSFT)) && !(last.mods & MOD_BIT(KC_LSFT))) typed.push_back(KC_LSFT);
            for (uint8_t k : r.keys) {
                if (!k) continue;
                bool was = false;
                for (uint8_t l : last.keys) was = was || l == k;
                if (!was) typed.push_back(k);
            }
            last = r;
        }));
        tap(key_enter);
        idle_for(11000);
        tap(key_o);
        tap(key_o);
        idle_for(1000);
        typed.clear();
    }

    void tap(KeymapKey &k) {
        k.press();
        run_one_scan_loop();
        k.release();
        run_one_scan_loop();
        idle_for(30);
    }

    void shifted(KeymapKey &k) {
        key_shift.press();
        run_one_scan_loop();
        tap(k);
        key_shift.release();
        run_one_scan_loop();
        idle_for(30);
    }

    // Capitals typed in one hold of Shift.
    void capitals(std::initializer_list<KeymapKey *> keys) {
        key_shift.press();
        run_one_scan_loop();
        for (KeymapKey *k : keys) tap(*k);
        key_shift.release();
        run_one_scan_loop();
        idle_for(30);
    }

    void click() {
        tap(key_click);
        idle_for(100);
        typed.clear();
    }
};

using Keys = std::vector<uint8_t>;

TEST_F(KanaIme, after_a_click_a_key_sends_the_ime_on_key_first) {
    click();
    tap(key_t);
    tap(key_o);
    EXPECT_EQ(typed, (Keys{KC_LNG1, KC_T, KC_LNG1, KC_O}));
}

TEST_F(KanaIme, keys_soon_after_a_click_send_the_ime_on_key_only_twice) {
    click();
    tap(key_t);
    tap(key_o);
    tap(key_t);
    EXPECT_EQ(typed, (Keys{KC_LNG1, KC_T, KC_LNG1, KC_O, KC_T}));
}

TEST_F(KanaIme, a_macro_of_two_kana_after_a_click_gets_the_ime_on_key_after_its_first_key) {
    click();
    tap(key_ann);
    tap(key_t);
    EXPECT_EQ(typed, (Keys{KC_LNG1, KC_A, KC_LNG1, KC_N, KC_N, KC_T}));
}

TEST_F(KanaIme, two_kana_of_the_engine_after_a_click_get_the_ime_on_key_after_the_first_letter) {
    click();
    tap(key_ng_ann);
    tap(key_t);
    EXPECT_EQ(typed, (Keys{KC_LNG1, KC_A, KC_LNG1, KC_N, KC_N, KC_T}));
}

TEST_F(KanaIme, keys_soon_after_a_click_send_the_ime_off_key_each_time) {
    tap(key_ime_off);
    click();
    tap(key_t);
    tap(key_o);
    tap(key_t);
    tap(key_ime_on);
    EXPECT_EQ(typed, (Keys{KC_LNG2, KC_T, KC_LNG2, KC_O, KC_LNG2, KC_T, KC_LNG1}));
}

TEST_F(KanaIme, a_capital_first_after_a_click_keeps_english) {
    click();
    shifted(key_t);
    tap(key_o);
    tap(key_o);
    EXPECT_EQ(typed, (Keys{KC_LSFT, KC_LNG1, KC_LSFT, KC_T, KC_O, KC_O}));
}

TEST_F(KanaIme, the_key_after_english_sends_the_ime_on_key) {
    click();
    shifted(key_t);
    tap(key_o);
    tap(key_enter);
    tap(key_t);
    tap(key_o);
    EXPECT_EQ(typed, (Keys{KC_LSFT, KC_LNG1, KC_LSFT, KC_T, KC_O, KC_ENT, KC_LNG1, KC_T, KC_O}));
}

TEST_F(KanaIme, a_pause_in_english_sends_no_ime_key) {
    shifted(key_t);
    idle_for(11000);
    tap(key_o);
    EXPECT_EQ(typed, (Keys{KC_LSFT, KC_T, KC_O}));
}

TEST_F(KanaIme, space_ends_english) {
    shifted(key_t);
    tap(key_space);
    idle_for(11000);
    tap(key_o);
    EXPECT_EQ(typed, (Keys{KC_LSFT, KC_T, KC_SPC, KC_LNG1, KC_O}));
}

TEST_F(KanaIme, backspace_over_the_capital_ends_english) {
    shifted(key_t);
    tap(key_o);
    tap(key_bspc);
    idle_for(11000);
    tap(key_o);
    tap(key_bspc);
    tap(key_bspc);
    idle_for(11000);
    tap(key_o);
    EXPECT_EQ(typed, (Keys{KC_LSFT, KC_T, KC_O, KC_BSPC, KC_O, KC_BSPC, KC_BSPC, KC_LNG1, KC_O}));
}

TEST_F(KanaIme, left_to_the_capital_ends_english) {
    shifted(key_t);
    tap(key_o);
    tap(key_left);
    tap(key_left);
    idle_for(11000);
    tap(key_o);
    EXPECT_EQ(typed, (Keys{KC_LSFT, KC_T, KC_O, KC_LEFT, KC_LEFT, KC_LNG1, KC_O}));
}

TEST_F(KanaIme, shift_alone_ends_english) {
    shifted(key_t);
    key_shift.press();
    run_one_scan_loop();
    key_shift.release();
    run_one_scan_loop();
    idle_for(11000);
    tap(key_o);
    EXPECT_EQ(typed, (Keys{KC_LSFT, KC_T, KC_LSFT, KC_LNG1, KC_O}));
}

TEST_F(KanaIme, capitals_bring_the_chords_back_and_kana_before_the_next_key) {
    capitals({&key_t, &key_o});
    EXPECT_TRUE(kana_mode_combo_allowed(COMBO_ONCHOKU));
    tap(key_o);
    EXPECT_EQ(typed, (Keys{KC_LSFT, KC_T, KC_O, KC_LNG1, KC_O}));
}

TEST_F(KanaIme, a_capital_with_the_other_shift_goes_on_with_the_capitals) {
    capitals({&key_t, &key_o});
    shifted(key_t);
    EXPECT_TRUE(kana_mode_combo_allowed(COMBO_ONCHOKU));
    tap(key_o);
    EXPECT_EQ(typed, (Keys{KC_LSFT, KC_T, KC_O, KC_LSFT, KC_T, KC_LNG1, KC_O}));
}

TEST_F(KanaIme, one_capital_keeps_the_chords_off) {
    shifted(key_t);
    EXPECT_FALSE(kana_mode_combo_allowed(COMBO_ONCHOKU));
}

TEST_F(KanaIme, capitals_after_a_click_send_the_ime_on_key_once_before_kana) {
    click();
    capitals({&key_t, &key_o});
    tap(key_t);
    tap(key_o);
    EXPECT_EQ(typed, (Keys{KC_LSFT, KC_LNG1, KC_LSFT, KC_T, KC_O, KC_LNG1, KC_T, KC_O}));
}

TEST_F(KanaIme, z_and_the_opening_bracket_come_with_the_closing_one) {
    tap(key_z);
    tap(key_lbrc);
    EXPECT_EQ(typed, (Keys{KC_Z, KC_LBRC, KC_Z, KC_RBRC, KC_ENT, KC_LEFT}));
}

TEST_F(KanaIme, s_and_the_opening_bracket_come_with_the_closing_one) {
    tap(key_s);
    tap(key_lbrc);
    EXPECT_EQ(typed, (Keys{KC_S, KC_LBRC, KC_S, KC_RBRC, KC_ENT, KC_LEFT}));
}

TEST_F(KanaIme, the_corner_bracket_and_the_closing_ones_stay_alone) {
    tap(key_lbrc);
    tap(key_z);
    tap(key_rbrc);
    EXPECT_EQ(typed, (Keys{KC_LBRC, KC_Z, KC_RBRC}));
}

TEST_F(KanaIme, a_key_between_z_and_the_bracket_keeps_it_alone) {
    tap(key_z);
    tap(key_o);
    tap(key_lbrc);
    EXPECT_EQ(typed, (Keys{KC_Z, KC_O, KC_LBRC}));
}

TEST_F(KanaIme, no_pair_with_the_ime_off) {
    tap(key_ime_off);
    tap(key_z);
    tap(key_lbrc);
    tap(key_ime_on);
    EXPECT_EQ(typed, (Keys{KC_LNG2, KC_Z, KC_LBRC, KC_LNG1}));
}

TEST_F(KanaIme, no_pair_after_z_in_english) {
    shifted(key_t);
    tap(key_z);
    tap(key_lbrc);
    EXPECT_EQ(typed, (Keys{KC_LSFT, KC_T, KC_Z, KC_LNG1, KC_LBRC}));
}
