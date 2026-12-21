// SPDX-License-Identifier: GPL-2.0-or-later
//
// Combos are matched before a layer-tap key is settled, so a chord typed
// right after Tab of the number layer is pressed is matched on layer 0 and
// types its combo even when Tab turns out to be held. Here the keys pressed
// while a layer-tap key is still deciding are kept, and a combo that reaches
// the keymap after the layer has come on types those keys on the layer
// instead. A layer-tap key that turns out to be a tap leaves the combo as it
// is, so a roll from Space or Enter into a chord still types the chord.
#include "combo_layer_tap.h"

#ifdef COMBO_ENABLE
#    include "keymap_introspection.h"

#define INSIDE_KEYS 4

static bool     lt_down;
static keypos_t lt_key;
static uint8_t  lt_layer;

typedef struct {
    keypos_t key;
    uint16_t keycode;
} inside_key_t;

static inside_key_t inside[INSIDE_KEYS];
static uint8_t      inside_count;
static bool         drop_combo_release;

void combo_layer_tap_pre_process(uint16_t keycode, keyrecord_t *record) {
    if (!IS_KEYEVENT(record->event)) return;
    keypos_t key = record->event.key;
    if (!record->event.pressed) {
        if (lt_down && KEYEQ(key, lt_key)) lt_down = false;
        return;
    }
    if (IS_QK_LAYER_TAP(keycode)) {
        if (lt_down) return;
        lt_down      = true;
        lt_key       = key;
        lt_layer     = QK_LAYER_TAP_GET_LAYER(keycode);
        inside_count = 0;
        return;
    }
    if (lt_down && !layer_state_is(lt_layer) && inside_count < INSIDE_KEYS) {
        inside[inside_count++] = (inside_key_t){.key = key, .keycode = keycode};
    }
}

static bool kept(uint16_t keycode) {
    for (uint8_t i = 0; i < inside_count; i++) {
        if (inside[i].keycode == keycode) return true;
    }
    return false;
}

// The combo with the most keys whose result is this keycode and whose keys
// were all pressed while the layer-tap key was deciding.
static combo_t *combo_of_kept_keys(uint16_t result) {
    combo_t *found = NULL;
    uint8_t  found_count = 0;
    for (uint16_t idx = 0; idx < combo_count(); idx++) {
        combo_t *combo = combo_get(idx);
        if (combo->keycode != result) continue;
        uint8_t count = 0;
        bool    all   = true;
        for (;; count++) {
            uint16_t k = pgm_read_word(&combo->keys[count]);
            if (k == COMBO_END) break;
            if (!kept(k)) all = false;
        }
        if (all && count > found_count) {
            found       = combo;
            found_count = count;
        }
    }
    return found;
}

static bool in_combo(combo_t *combo, uint16_t keycode) {
    for (uint8_t i = 0;; i++) {
        uint16_t k = pgm_read_word(&combo->keys[i]);
        if (k == COMBO_END) return false;
        if (k == keycode) return true;
    }
}

// The physical release of the key goes to the combo, which looks the key up
// in the layer kept for it at the press, so that layer is put back after.
static void tap_on_layer(keypos_t key) {
#if !defined(NO_ACTION_LAYER) && !defined(STRICT_LAYER_RELEASE)
    uint8_t pressed_layer = read_source_layers_cache(key);
#endif
    keyrecord_t record = {.event = MAKE_KEYEVENT(key.row, key.col, true)};
    record.event.time  = timer_read();
    process_record(&record);
    record.event.pressed = false;
    record.event.time    = timer_read();
    process_record(&record);
#if !defined(NO_ACTION_LAYER) && !defined(STRICT_LAYER_RELEASE)
    update_source_layers_cache(key, pressed_layer);
#endif
}

// Returns false when the combo event was replaced by the keys of the layer.
bool combo_layer_tap_process(keyrecord_t *record) {
    if (!IS_COMBOEVENT(record->event)) return true;
    if (!record->event.pressed) {
        if (!drop_combo_release) return true;
        drop_combo_release = false;
        return false;
    }
    if (inside_count == 0 || !layer_state_is(lt_layer)) return true;
    combo_t *combo = combo_of_kept_keys(record->keycode);
    if (!combo) return true;

    uint8_t rest = 0;
    for (uint8_t i = 0; i < inside_count; i++) {
        if (in_combo(combo, inside[i].keycode)) {
            tap_on_layer(inside[i].key);
        } else {
            inside[rest++] = inside[i];
        }
    }
    inside_count       = rest;
    drop_combo_release = true;
    return false;
}
#endif
