// SPDX-License-Identifier: GPL-2.0-or-later
// Builds users/tokioka/kana_mode.c for the tests. The test fixture has its own
// keymap_key_to_keycode, so the one in kana_mode.c is renamed here.
#include "quantum.h"

#define QMK_KEYBOARD_H "quantum.h"
#define keymap_key_to_keycode kana_mode_keymap_key_to_keycode
#include "../../users/tokioka/kana_mode.c"
#undef keymap_key_to_keycode

uint16_t keymap_key_to_keycode(uint8_t layer, keypos_t key);

// The keys of the tests are not kana keys of the engine.
int8_t ng_pos(keypos_t k) { return -1; }

uint16_t keycode_at_keymap_location(uint8_t layer, uint8_t row, uint8_t col) { return keymap_key_to_keycode(layer, (keypos_t){.row = row, .col = col}); }

void keyboard_post_init_user(void) { kana_mode_init(); }

// QK_MACRO_0 stands for the Vial macro of あん, which taps a, n and n, and
// QK_MACRO_1 for a stroke of the kana engine typing あん.
bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    if (!kana_mode_process_record(keycode, record, ng_pos(record->event.key))) return false;
    if (keycode == QK_MACRO_1) {
        if (record->event.pressed) ng_send_romaji("ann");
        return false;
    }
    if (keycode != QK_MACRO_0) return true;
    if (record->event.pressed) {
        static const uint8_t keys[] = {KC_A, KC_N, KC_N};
        for (uint8_t i = 0; i < sizeof(keys); i++) {
            tap_code(keys[i]);
            dynamic_keymap_macro_key_sent_user();
        }
    }
    return false;
}
