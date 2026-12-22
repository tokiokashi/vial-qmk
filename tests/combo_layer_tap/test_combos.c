// SPDX-License-Identifier: GPL-2.0-or-later
#include "quantum.h"

enum combos { kt, dt };

uint16_t const kt_combo[] = {KC_K, KC_T, COMBO_END};
uint16_t const dt_combo[] = {RSFT_T(KC_D), KC_T, COMBO_END};

// clang-format off
combo_t key_combos[] = {
    [kt] = COMBO(kt_combo, KC_Z),
    [dt] = COMBO(dt_combo, KC_X),
};
// clang-format on

#include "../../users/tokioka/combo_layer_tap.h"

bool pre_process_record_user(uint16_t keycode, keyrecord_t *record) {
    combo_layer_tap_pre_process(keycode, record);
    return true;
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    return combo_layer_tap_process(record);
}
