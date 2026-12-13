/*
Copyright 2025 Salicylic_Acid

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include QMK_KEYBOARD_H
#include "kana_mode.h"

const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    [0] = LAYOUT(
        KC_TAB,  KC_Q,    KC_W,    KC_E,    KC_R,    KC_T, KC_LCBR,    KC_Y,    KC_U,    KC_I,    KC_O,    KC_P,  KC_DEL,
        KC_CAPS, KC_A,    KC_S,    KC_D,    KC_F,    KC_G, KC_SCLN,    KC_H,    KC_J,    KC_K,    KC_L, KC_SCLN,  KC_ENT,
        KC_LSFT, KC_Z,    KC_X,    KC_C,    KC_V,    KC_B, KC_MINS,    KC_N,    KC_M, KC_COMM,  KC_DOT,   KC_UP,   MO(1),
        KC_LCTL, KC_LGUI, KC_LALT,KC_LNG1,    KC_SPC,    KC_SPC,     KC_SPC,    KC_SPC, KC_LNG2, KC_LEFT, KC_DOWN, KC_RGHT
    ),
    [1] = LAYOUT(
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, 
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______,   _______,   _______, _______,   _______,    _______, _______, _______, _______
    ),
    [2] = LAYOUT(
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, 
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______,   _______,   _______, _______,   _______,    _______, _______, _______, _______
    ),
    [3] = LAYOUT(
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, 
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______,   _______,   _______, _______,   _______,    _______, _______, _______, _______
    ),
    [4] = LAYOUT(
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, 
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______,   _______,   _______, _______,   _______,    _______, _______, _______, _______
    ),
    [5] = LAYOUT(
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, 
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______,   _______,   _______, _______,   _______,    _______, _______, _______, _______
    ),
    [6] = LAYOUT(
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, 
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______,   _______,   _______, _______,   _______,    _______, _______, _______, _______
    )
};

// Caps Word: shift only letters; "-" stays "-" (symbols are typed on the symbol layer)
bool caps_word_press_user(uint16_t keycode) {
    switch (keycode) {
        case KC_A ... KC_Z:
            add_weak_mods(MOD_BIT(KC_LSFT));
            return true;
        case KC_1 ... KC_0:
        case KC_MINS:
        case KC_UNDS:
        case KC_BSPC:
        case KC_DEL:
            return true;
        default:
            return false;
    }
}

/* Kana mode (TK on-choku / Naginata trial) lives in users/tokioka. */

void keyboard_post_init_user(void) { kana_mode_init(); }

// Alpha keys of the GoForty matrix (GoForty_outer.vil) as positions
// Q..P = 0..9, A..; = 10..19, Z../ = 20..29.
int8_t ng_pos(keypos_t k) {
    if (k.row > 2) return -1;
    if (k.col <= 4) return k.row * 10 + k.col;
    if (k.col >= 8 && k.col <= 12) return k.row * 10 + 5 + k.col - 8;
    return -1;
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    return kana_mode_process_record(keycode, record, ng_pos(record->event.key));
}

/* Combo slots follow GoForty_outer.vil:
 * 0-1 fg/hj IME, 2-5 Caps Word, Caps Lock, ! and ? on the bottom row,
 * 6-7 thumb macros, 8-9 IME on the QWERTY layer, 10 Esc+L for q,
 * 11 volume, 12 Esc on the QWERTY layer, 13- TK on-choku.
 * 94-95 IME on and ? for the new right hand of TK on-choku.
 */
/* In Naginata mode the engine reads fg and hj itself, so that hj inside a
 * chord such as R+H+J (zya) is not taken as IME on. */
bool combo_should_trigger(uint16_t combo_index, combo_t *combo, uint16_t keycode, keyrecord_t *record) {
    switch (combo_index) {
        // IME on (T+K) and ? (Z+B) are set by place; the new right hand of
        // on-choku has them as Y+T and Z+G in slots 94 and 95.
        case 1:
        case 5:
            return !kana_mode_right_swapped() && kana_mode_combo_allowed(COMBO_NOT_NAGINATA);
        case 94 ... 95:
            return kana_mode_right_swapped() && kana_mode_combo_allowed(COMBO_NOT_NAGINATA);
        case 6 ... 7:
        case 11 ... 12:
            return kana_mode_combo_allowed(COMBO_ALWAYS);
        case 0:
        case 2 ... 4:
        case 8 ... 10:
            return kana_mode_combo_allowed(COMBO_NOT_NAGINATA);
        default:
            return kana_mode_combo_allowed(COMBO_ONCHOKU);
    }
}
