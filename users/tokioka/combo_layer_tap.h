// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "quantum.h"

#ifdef COMBO_ENABLE
void combo_layer_tap_pre_process(uint16_t keycode, keyrecord_t *record);
bool combo_layer_tap_process(keyrecord_t *record);
#endif
