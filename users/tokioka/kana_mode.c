// hj (KC_LNG1) turns the IME on and goes to the kana layout chosen by NG_SW:
// TK on-choku or a layout of the engine in naginata.c, which is f1898 or
// Tsukuyomi in seqkana.c by NG_TKY_SW. fg (KC_LNG2) turns it off.
// In f1898 mode the alpha keys of layer 0 are read by position, and a
// tap-hold key on the bottom row still gives its modifier when held.

#include "kana_mode.h"
#include "naginata.h"
#include "keymap_introspection.h"
#include "combo_layer_tap.h"

#define NG_POS_V 23
#define NG_POS_M 26

typedef union {
    uint32_t raw;
    struct {
        bool naginata : 1;
        bool prefix_only : 1;
        bool sequential : 1; // the engine runs Tsukuyomi, not f1898
        bool right_swap : 1; // the right hand of TK on-choku has the new layout
    };
} user_config_t;

static user_config_t cfg;
static bool          ime_on = true;

static bool naginata_on(void) { return ime_on && cfg.naginata; }

static bool on_kana_layer(void) { return get_highest_layer(layer_state | default_layer_state) == 0; }

// Shift and a letter in a word being typed put the IME in English for the
// rest of it, as in Tokyo, and the kana and corner brackets after it would come
// out as letters, as in Tokyo]. The IME on key before them brings it back to
// kana within the same word. Sent when not needed, it does nothing.
static bool ime_eng;

// The cursor in the English part, counted from its first letter, and the
// length of the part. The IME, Mozc and Mozkey alike, takes the input mode
// from the character left of the cursor, so it is back in kana once the
// cursor reaches the left edge of the part by Backspace or Left.
static int16_t ime_eng_pos, ime_eng_len;

static void ime_eng_start(int16_t letters) {
    ime_eng     = true;
    ime_eng_pos = letters;
    ime_eng_len = letters;
}

// Follows a key typed in English, as the IME does. Converting with Space or
// Tab, a conversion key from F6 to F10, Home, End and Down put the IME back
// in kana.
static void ime_eng_follow(uint16_t k) {
    switch (k) {
        case KC_SPC: case KC_TAB: case KC_HOME: case KC_END: case KC_DOWN:
        case KC_F6: case KC_F7: case KC_F8: case KC_F9: case KC_F10:
            ime_eng = false;
            return;
        case KC_BSPC:
            if (ime_eng_pos > 0) {
                ime_eng_pos--;
                ime_eng_len--;
            }
            break;
        case KC_LEFT:
            if (ime_eng_pos > 0) ime_eng_pos--;
            break;
        case KC_RIGHT:
            if (ime_eng_pos < ime_eng_len) ime_eng_pos++;
            break;
        case KC_DEL:
            if (ime_eng_pos < ime_eng_len) ime_eng_len--;
            break;
        case KC_UP:
            // The IME does nothing with Up in the word being typed.
            break;
        default:
            if (IS_BASIC_KEYCODE(k) && !IS_MODIFIER_KEYCODE(k)) {
                ime_eng_pos++;
                ime_eng_len++;
            }
    }
    if (ime_eng_pos <= 0) ime_eng = false;
}

// Shift pressed and let go with no key typed in it puts the IME back in kana.
static bool shift_held, shift_used;

static void shift_alone_task(void) {
    bool held = (get_mods() | get_oneshot_mods()) & MOD_MASK_SHIFT;
    if (shift_held && !held) {
        if (!shift_used) ime_eng = false;
        shift_used = false;
    }
    shift_held = held;
}

// Capitals just typed, as in IS or OK, with no other key since. A capital
// typed with the other Shift then goes on with them, not as a word like Tokyo.
static bool caps_run;

// Capitals typed in a row in on-choku, as QR in QRコード. Two or more are not
// an English word: once Shift is let go, the on-choku chords come back, and
// the IME goes back to kana before the next key, as the kana layouts do
// before their next kana. A capital typed then with the other Shift goes on
// with them, as in ABC typed across both Shifts.
static uint8_t oc_caps;
static bool    oc_caps_done; // Shift let go after them

// The IME state is to be sent again before the next key, as after a click
// (see ime_resync_track below).
static bool ime_resync, ime_settling;

static void ime_back_to_kana(void) {
    if (!ime_eng || !ime_on) return;
    // Sent without the Shift held for ( and ), so the IME sees the plain key.
    uint8_t mods = get_mods();
    if (mods) {
        clear_mods();
        send_keyboard_report();
    }
    tap_code(KC_LNG1);
    if (mods) {
        set_mods(mods);
        send_keyboard_report();
    }
    ime_eng = false;
    // The IME on key just sent is the state, and the IME has the focus, as it
    // took the English before. Sent again before the next key, it would cut
    // the romaji typed now, as d of de.
    ime_resync   = false;
    ime_settling = false;
}

static void ime_char_sent(void);

void ng_send_romaji(const char *romaji) {
    caps_run = false;
    ime_back_to_kana();
    for (const char *c = romaji; *c; c++) {
        const char s[2] = {*c, 0};
        send_string(s);
        ime_char_sent();
    }
}

void ng_ime(bool on) {
    tap_code(on ? KC_LNG1 : KC_LNG2);
    ime_on = on;
}

void ng_tap_esc(void) { tap_code(KC_ESC); }

void ng_wait_ms(uint16_t ms) { wait_ms(ms); }



void eeconfig_init_user(void) {
    cfg.raw = 0;
    eeconfig_update_user(cfg.raw);
}

void kana_mode_init(void) {
    cfg.raw       = eeconfig_read_user();
    ng_post_shift = !cfg.prefix_only;
    ng_sequential = cfg.sequential;
}

// Tap-hold keys held as kana when a key outside the engine comes, such as Tab
// for Ctrl+Shift+Tab with hi and ko held, turn into their modifiers. Kana are
// decided on release around them, so Space or Enter after a roll does not
// meet a held key.
static keypos_t key_at[NG_KEYS];
static uint8_t  retro_mods[NG_KEYS];

bool ng_is_tap_hold(uint8_t pos) { return pos < NG_KEYS && IS_QK_MOD_TAP(keycode_at_keymap_location(0, key_at[pos].row, key_at[pos].col)); }

#define TAKE_MODS_WAIT_MS 1

static uint8_t mod_tap_mods(uint16_t keycode) {
    uint8_t m = QK_MOD_TAP_GET_MODS(keycode);
    return (m & 0x10) ? (uint8_t)((m & 0x0F) << 4) : (m & 0x0F);
}

static void take_held_mods(uint16_t time) {
    uint8_t mods = 0;
    for (uint8_t p = 0; p < NG_KEYS; p++) {
        if (retro_mods[p] || !ng_down(p) || ng_used(p)) continue;
        uint16_t kc = keycode_at_keymap_location(0, key_at[p].row, key_at[p].col);
        if (!IS_QK_MOD_TAP(kc)) continue;
        ng_cancel(p);
        retro_mods[p] = mod_tap_mods(kc);
        mods |= retro_mods[p];
    }
    // Kana typed before are sent first, without the modifiers.
    if (ng_pending()) ng_flush(time);
    if (mods) {
        register_mods(mods);
        // The modifier goes out in its own report a moment before the key, as
        // if held all along; Alt+Tab over a remote desktop dropped it otherwise.
        send_keyboard_report();
        wait_ms(TAKE_MODS_WAIT_MS);
    }
}

// A kana key released inside a held tap-hold key, such as yo inside hi, waits
// this long. If the tap-hold key is still held then, it becomes its modifier
// and the inner key is typed with it (Ctrl+I, or Shift+A for a capital with V
// or M); otherwise they make kana (hyo). Held with a holder, V and M become
// Shift along with it (Ctrl+Shift+T). Another kana key pressed or let go
// before then decides it at once while the tap-hold key is held.
// The . and / pair for ? is left out, as . and / are tap-hold keys.
#define INNER_WAIT_MS 60

static int8_t   inner_pos = -1, inner_holder = -1;
static uint16_t inner_time;

static bool is_vm(int8_t p) { return p == NG_POS_V || p == NG_POS_M; }

// A held tap-hold key pressed before p, or -1.
static int8_t held_tap_hold_before(uint8_t p, uint16_t time) {
    for (uint8_t h = 0; h < NG_KEYS; h++) {
        if (h == p || retro_mods[h] || !ng_down(h) || ng_used(h)) continue;
        // The ? pair is a kana chord however it is released.
        if (ng_mark_chord(h, p, time)) continue;
        if (ng_down_ms(h, time) <= ng_down_ms(p, time)) continue;
        if (IS_QK_MOD_TAP(keycode_at_keymap_location(0, key_at[h].row, key_at[h].col))) return h;
    }
    return -1;
}

// Give the waiting release to the engine as it happened.
static void inner_settle(void) {
    if (inner_pos < 0) return;
    int8_t p  = inner_pos;
    inner_pos = -1;
    ng_release(p, inner_time);
}

// V or M held alone for VM_WORD_MS gives no kana and is Shift until released,
// for capitals. The other one of V and M is a letter then. Another key pressed
// before that follows the inner-key rule above, as with Ctrl and Alt.
// The hold time follows the tapping term set in Vial, so a V or M hold matches
// the other tap-hold keys. The lone shift hold below uses it too.
#ifdef QMK_SETTINGS
#    include "qmk_settings.h"
#    define VM_WORD_MS (QS.tapping_term)
#else
#    define VM_WORD_MS TAPPING_TERM
#endif

static bool     passed[NG_KEYS];
static int8_t   vm_hold = -1, vm_word = -1;
static uint16_t vm_time;

// One letter typed in that Shift and the key let go: the word goes on in
// English, as in Tokyo, the keys passing as they are until Enter, Esc, an IME
// key (hj, fg), Tab or a shortcut, or until the cursor is left of the capital.
// Two or more letters, as in USB, go back to kana at once, and so do
// capitals typed across both Shifts, as in OK or IS and then T.
static uint8_t vm_word_letters;
static bool    eng_word;
static int16_t eng_len, eng_pos;

static bool any_kana_key_down(void) {
    for (uint8_t p = 0; p < NG_KEYS; p++) {
        if (ng_down(p)) return true;
    }
    return false;
}

// Runs from the housekeeping task, so Shift is on while the key is still held
// alone. The engine has sent nothing for the key yet, so nothing is erased.
static void vm_word_task(void) {
    if (vm_hold < 0 || timer_elapsed(vm_time) < VM_WORD_MS) return;
    int8_t p = vm_hold;
    vm_hold  = -1;
    uint16_t kc = keycode_at_keymap_location(0, key_at[p].row, key_at[p].col);
    if (!ng_down(p) || ng_used(p) || !IS_QK_MOD_TAP(kc) || !naginata_on()) return;
    ng_cancel(p);
    vm_word         = p;
    vm_word_letters = 0;
    retro_mods[p] = mod_tap_mods(kc);
    register_mods(retro_mods[p]);
}

// D, K, F, J, R and U held alone for the tapping term and let go give nothing,
// so a shift key pressed by mistake can be dropped by holding it a while.
#define LONE_SHIFT_MS VM_WORD_MS

static int8_t   lone_pos = -1;
static uint16_t lone_time;

// In Tsukuyomi these are the prefix keys D, K, L and P.
static bool is_lone_shift(int8_t p) {
    if (cfg.sequential) return p == 9 || p == 12 || p == 17 || p == 18;
    return p == 3 || p == 6 || p == 12 || p == 13 || p == 16 || p == 17;
}

static void lone_track(int8_t pos, bool pressed, uint16_t time) {
    if (pressed) {
        lone_pos  = is_lone_shift(pos) && naginata_on() && on_kana_layer() && !any_kana_key_down() ? pos : -1;
        lone_time = time;
        return;
    }
    if (pos >= 0 && pos == lone_pos && TIMER_DIFF_16(time, lone_time) >= LONE_SHIFT_MS) ng_cancel(pos);
    if (pos == lone_pos) lone_pos = -1;
}

// Called for every key event before the engine sees it.
static void vm_track(int8_t pos, bool pressed, uint16_t time) {
    if (!pressed) {
        if (pos == vm_hold) vm_hold = -1;
        if (pos >= 0 && pos == vm_word) {
            vm_word  = -1;
            if (vm_word_letters && !ime_eng) ime_eng_start(vm_word_letters);
            eng_word = vm_word_letters == 1 && !caps_run;
            caps_run = vm_word_letters > 0 && !eng_word;
            eng_len  = 1;
            eng_pos  = 1;
        }
        return;
    }
    if (vm_word >= 0 && pos >= 0) vm_word_letters++;
    bool alone = !eng_word && is_vm(pos) && naginata_on() && on_kana_layer() && !(get_mods() | get_oneshot_mods()) && !any_kana_key_down() && !ng_chord_pending();
    vm_hold    = alone ? pos : -1;
    vm_time    = time;
}

// The holder of the waiting release stays held: it becomes its modifier,
// and the inner key and the kana keys pressed after the holder and still held
// are typed with it in press order, as in PR. Kana keys pressed before the
// holder are sent first as kana. When cur is let go now, its release is
// typed here too; returns whether it was.
static bool inner_to_mods(uint16_t time, int8_t cur) {
    int8_t   p = inner_pos, h = inner_holder;
    uint16_t hd = ng_down_ms(h, time);
    int8_t   ord[NG_KEYS];
    uint8_t  n = 0;
    inner_pos  = -1;
    for (uint8_t q = 0; q < NG_KEYS; q++) {
        if (q != p) {
            if (q == h || retro_mods[q] || !ng_down(q) || ng_used(q) || ng_down_ms(q, time) >= hd) continue;
            // A held tap-hold key becomes its modifier along with the holder.
            if (IS_QK_MOD_TAP(keycode_at_keymap_location(0, key_at[q].row, key_at[q].col))) continue;
        }
        uint8_t i = n++;
        for (; i > 0 && ng_down_ms(ord[i - 1], time) < ng_down_ms(q, time); i--) ord[i] = ord[i - 1];
        ord[i] = q;
    }
    for (uint8_t i = 0; i < n; i++) ng_forget(ord[i]);
    // The holder and any other held tap-hold key, V and M among them for
    // Ctrl+Shift, become their modifiers.
    take_held_mods(timer_read());
    // V or M as Shift alone starts the capital as the lone hold does, so one
    // letter typed in it goes on as an English word after the key is let go.
    if (is_vm(h) && !(get_mods() & MOD_MASK_CAG)) {
        vm_word         = h;
        vm_word_letters = 0;
    }
    // Type the keys again through the keymap, so key overrides apply.
    bool took = false;
    for (uint8_t i = 0; i < n; i++) {
        int8_t q = ord[i];
        action_exec(MAKE_KEYEVENT(key_at[q].row, key_at[q].col, true));
        if (q == p || q == cur) action_exec(MAKE_KEYEVENT(key_at[q].row, key_at[q].col, false));
        took = took || q == cur;
    }
    return took;
}

void housekeeping_task_user(void) {
    vm_word_task();
    shift_alone_task();
    if (oc_caps >= 2 && !((get_mods() | get_oneshot_mods()) & MOD_MASK_SHIFT)) oc_caps_done = true;
    if (naginata_on()) ng_tick(timer_read());
    if (inner_pos < 0 || timer_elapsed(inner_time) < INNER_WAIT_MS) return;
    if (!ng_down(inner_holder)) {
        int8_t p  = inner_pos;
        inner_pos = -1;
        ng_release(p, inner_time);
        return;
    }
    inner_to_mods(timer_read(), -1);
}

// The keyboard cannot see the IME, and another window may have it in the
// other state, so the kana layouts would not match it: on-choku combos off
// with the IME on, or romaji typed as letters with it off. After a shortcut
// with Alt or GUI or a mouse button, which may switch windows, or after a
// pause long enough to click elsewhere with the mouse, the next typed key
// first sends the state the keyboard has.
#define IME_RESYNC_IDLE_MS 10000

// The window clicked may set its IME a moment after the key typed next, and
// a page such as a chat may move the focus to its input box only on that key,
// dropping the IME key sent before it. So the first IME_RESYNC_SETTLE_KEYS
// keys after the click, and any typed within IME_RESYNC_SETTLE_MS of it,
// send the state again.
// The IME on key is sent again only once, right after the first character.
// Once two kana are typed, the IME converts them live, and an IME on key then
// picks the conversion, which the next key commits. So a key typing two kana,
// as ann, gets it after its first character (ime_char_sent).
// The IME may also take the key after the IME key before it applies that,
// so the key waits IME_RESYNC_WAIT_MS after it.
#define IME_RESYNC_SETTLE_MS 500
#define IME_RESYNC_SETTLE_KEYS 2
#define IME_RESYNC_WAIT_MS 20
// A page that moves the focus on the first key takes a moment to do it, and
// drops an IME key sent before then. Between the keys of one press, the IME
// on key waits IME_RESYNC_FOCUS_MS after the first character.
#define IME_RESYNC_FOCUS_MS 50

static uint8_t  ime_settle_keys;
static uint32_t ime_last_press, ime_switch_time;

// A key the computer never sees: a modifier, a layer key, or a tap-hold key held.
static bool sends_no_key(uint16_t k) {
    if (k == KC_NO || IS_MODIFIER_KEYCODE(k)) return true;
    return IS_QK_MOMENTARY(k) || IS_QK_TO(k) || IS_QK_TOGGLE_LAYER(k) || IS_QK_ONE_SHOT_LAYER(k) || IS_QK_ONE_SHOT_MOD(k);
}

static bool resync_skips(uint16_t k) {
    if (sends_no_key(k)) return true;
    switch (k) {
        case KC_ENT: case KC_ESC: case KC_BSPC: case KC_TAB: case KC_DEL:
        case KC_LEFT: case KC_RIGHT: case KC_UP: case KC_DOWN:
        case KC_HOME: case KC_END: case KC_PGUP: case KC_PGDN: case KC_INS:
            return true;
    }
    return k >= KC_F1 && k <= KC_F12;
}

static void send_ime_state(void) {
    // The IME key sent below ends English as well.
    ime_eng = false;
    // Typed without the Shift held for a capital, so the IME sees the plain key.
    uint8_t mods = get_mods();
    if (mods) {
        clear_mods();
        send_keyboard_report();
    }
    tap_code(ime_on ? KC_LNG1 : KC_LNG2);
    wait_ms(IME_RESYNC_WAIT_MS);
    if (mods) {
        set_mods(mods);
        send_keyboard_report();
    }
}

static void ime_resync_track(uint16_t keycode, keyrecord_t *record) {
    if (!record->event.pressed) return;
    uint32_t now = timer_read32();
    if (TIMER_DIFF_32(now, ime_last_press) >= IME_RESYNC_IDLE_MS) ime_resync = true;
    ime_last_press = now;

    uint16_t k = keycode;
    if (IS_QK_LAYER_TAP(k)) k = record->tap.count ? QK_LAYER_TAP_GET_TAP_KEYCODE(k) : KC_NO;
    if (IS_QK_MOD_TAP(k)) k = record->tap.count ? QK_MOD_TAP_GET_TAP_KEYCODE(k) : KC_NO;
    uint8_t m = get_mods() | get_oneshot_mods();
    if ((m & MOD_MASK_SHIFT) && !sends_no_key(k)) shift_used = true;
    // A mouse button from the mouse layer may click another window too.
    bool click = k >= QK_MOUSE_BUTTON_1 && k <= QK_MOUSE_BUTTON_8;
    if (click || k == KC_LGUI || k == KC_RGUI || ((m & (MOD_MASK_ALT | MOD_MASK_GUI)) && !IS_MODIFIER_KEYCODE(k) && k != KC_NO)) {
        ime_resync      = true;
        ime_settling    = true;
        ime_settle_keys = 0;
        ime_switch_time = now;
        // The word being typed is committed when the focus moves, and the IME
        // key sent before the next key ends English anyway.
        eng_word     = false;
        caps_run     = false;
        ime_eng      = false;
        oc_caps      = 0;
        oc_caps_done = false;
        return;
    }
    if (!ime_resync || (m & MOD_MASK_CTRL) || resync_skips(k)) return;
    // The IME on key would end English in the IME, as after a capital typed
    // first after the click. The state is sent by the first key after English
    // instead, and the IME has the focus by then, so only once.
    if (ime_on && ime_eng) {
        ime_settling = false;
        return;
    }
    if (ime_settle_keys < 255) ime_settle_keys++;
    if (ime_settling && ime_settle_keys >= IME_RESYNC_SETTLE_KEYS && (ime_on || TIMER_DIFF_32(now, ime_switch_time) >= IME_RESYNC_SETTLE_MS)) ime_settling = false;
    ime_resync = ime_settling;
    send_ime_state();
}

// The IME on key after the first character typed by the first key, as a of
// ann, whether a Vial macro or the kana engine typed it.
static void ime_char_sent(void) {
    if (!ime_resync || !ime_on || ime_settle_keys != 1) return;
    ime_resync   = false;
    ime_settling = false;
    wait_ms(IME_RESYNC_FOCUS_MS);
    send_ime_state();
}

void dynamic_keymap_macro_key_sent_user(void) { ime_char_sent(); }

static void decide_letter(keypos_t key);

// The z or s typed just before in on-choku with the IME in kana, which
// makes a [ typed next the double corner or lenticular bracket, or 0.
static char oc_bracket_prefix;

// The opening bracket after its z or s, then the closing one, committed with
// Enter, and the cursor put back between the two.
static void send_bracket_pair(char c) {
    tap_code(KC_LBRC);
    const char s[2] = {c, 0};
    send_string(s);
    tap_code(KC_RBRC);
    tap_code(KC_ENT);
    tap_code(KC_LEFT);
}

bool kana_mode_process_record(uint16_t keycode, keyrecord_t *record, int8_t pos) {
#ifdef COMBO_ENABLE
    // A combo typed inside a layer-tap key that turned out to be held types
    // the keys of the layer instead.
    if (!combo_layer_tap_process(record)) return false;
#endif
    uint16_t time    = record->event.time;
    bool     pressed = record->event.pressed;

    // A key pressed while a mod-tap is still deciding reaches here after the
    // mod-tap is held, as for Ctrl+/ with the Ctrl on the bottom row. The
    // Ctrl is down only now, and the action of the key is looked up after
    // this, so the letter for shortcuts is decided again here.
    if (pressed) decide_letter(record->event.key);

    // The chords of Tsukuyomi, for gairaion and for the youon, follow the
    // combo term set in Vial, and its prefix timeout the Auto Shift timeout,
    // as Auto Shift is not used.
#ifdef QMK_SETTINGS
    ng_mark_gap_ms       = QS.combo_term;
    ng_youon_gap_ms      = QS.combo_term;
    ng_prefix_timeout_ms = QS.auto_shift_timeout;
#elif defined(COMBO_TERM)
    ng_mark_gap_ms  = COMBO_TERM;
    ng_youon_gap_ms = COMBO_TERM;
#endif

    switch (keycode) {
        case KC_LNG1:
        case KC_LNG2:
            if (pressed) {
                eng_word   = false;
                caps_run   = false;
                ime_eng    = false;
                ime_resync   = false;
                ime_settling = false;
                ng_flush(time);
                ime_on = keycode == KC_LNG1;
            }
            return true;
        case NG_SW:
        case NG_ONCHOKU:
        case NG_NAGINATA:
        case NG_TKY_SW:
        case NG_TSUKUYOMI:
            if (pressed) {
                ng_flush(time);
                if (keycode == NG_SW) {
                    cfg.naginata = !cfg.naginata;
                } else if (keycode == NG_ONCHOKU) {
                    cfg.naginata = false;
                } else {
                    cfg.naginata   = true;
                    cfg.sequential = keycode == NG_TKY_SW ? !cfg.sequential : keycode == NG_TSUKUYOMI;
                }
                ng_sequential = cfg.sequential;
                eeconfig_update_user(cfg.raw);
            }
            return false;
        case OC_RIGHT_SW:
        case OC_RIGHT_OLD:
        case OC_RIGHT_NEW:
            if (pressed) {
                cfg.right_swap = keycode == OC_RIGHT_SW ? !cfg.right_swap : keycode == OC_RIGHT_NEW;
                eeconfig_update_user(cfg.raw);
            }
            return false;
        case NG_POST:
            if (pressed) {
                cfg.prefix_only = !cfg.prefix_only;
                ng_post_shift   = !cfg.prefix_only;
                eeconfig_update_user(cfg.raw);
            }
            return false;
    }

    ime_resync_track(keycode, record);

    if (pressed && eng_word) {
        uint16_t k = keycode;
        if (IS_QK_LAYER_TAP(k)) k = record->tap.count ? QK_LAYER_TAP_GET_TAP_KEYCODE(k) : KC_NO;
        if (IS_QK_MOD_TAP(k)) k = record->tap.count ? QK_MOD_TAP_GET_TAP_KEYCODE(k) : KC_NO;
        // Enter and Esc end the word. Tab and shortcuts may move the focus
        // away from it, so they end it too. The cursor is followed in the word
        // as the IME does: back to kana once it is left of the capital, by
        // Backspace, Left or Home.
        if (k == KC_ENT || k == KC_ESC || k == KC_TAB || ((get_mods() | get_oneshot_mods()) & MOD_MASK_CAG)) {
            eng_word = false;
            ime_eng  = false;
        } else if (k == KC_BSPC) {
            if (eng_pos > 0) {
                eng_pos--;
                eng_len--;
            }
        } else if (k == KC_DEL) {
            if (eng_pos < eng_len) eng_len--;
        } else if (k == KC_LEFT) {
            if (eng_pos > 0) eng_pos--;
        } else if (k == KC_RIGHT) {
            if (eng_pos < eng_len) eng_pos++;
        } else if (k == KC_HOME) {
            eng_pos = 0;
        } else if (k == KC_END) {
            eng_pos = eng_len;
        } else if (IS_BASIC_KEYCODE(k) && !IS_MODIFIER_KEYCODE(k) && k != KC_UP && k != KC_DOWN) {
            // A second capital right after the first, typed with the other
            // Shift as in OK, makes the word capitals, so kana follow it.
            uint8_t m = get_mods() | get_oneshot_mods();
            if (k >= KC_A && k <= KC_Z && (m & MOD_MASK_SHIFT) && eng_len == 1 && eng_pos == 1) {
                eng_word = false;
                caps_run = true;
            }
            eng_pos++;
            eng_len++;
        }
        if (eng_pos <= 0) {
            eng_word = false;
            ime_eng  = false;
        }
    }

    // A letter typed with Shift, in either kana layout, may start English in
    // the IME. Enter and Esc end the word being typed and English with it.
    if (pressed && ime_on) {
        uint16_t k = keycode;
        if (IS_QK_LAYER_TAP(k)) k = record->tap.count ? QK_LAYER_TAP_GET_TAP_KEYCODE(k) : KC_NO;
        if (IS_QK_MOD_TAP(k)) k = record->tap.count ? QK_MOD_TAP_GET_TAP_KEYCODE(k) : KC_NO;
        uint8_t m       = get_mods() | get_oneshot_mods();
        bool    bracket = ((k == KC_LBRC || k == KC_RBRC) && !(get_mods() & MOD_MASK_SHIFT)) || k == KC_LPRN || k == KC_RPRN || ((k == KC_9 || k == KC_0) && (get_mods() & MOD_MASK_SHIFT));
        if (k == KC_ENT || k == KC_ESC) {
            ime_eng = false;
        } else if (bracket) {
            // The corner brackets and the parentheses end the English word:
            // the IME is back in kana for them and for what follows.
            eng_word = false;
            ime_back_to_kana();
        } else if (!(m & MOD_MASK_CAG)) {
            if (k >= KC_A && k <= KC_Z && (m & MOD_MASK_SHIFT) && !ime_eng) ime_eng_start(0);
            if (ime_eng) ime_eng_follow(k);
        }
    }

    if (pressed && !naginata_on()) {
        uint16_t k = keycode;
        if (IS_QK_MOD_TAP(k)) k = record->tap.count ? QK_MOD_TAP_GET_TAP_KEYCODE(k) : KC_NO;
        uint8_t m = get_mods() | get_oneshot_mods();
        if (k >= KC_A && k <= KC_Z && (m & MOD_MASK_SHIFT) && !(m & MOD_MASK_CAG)) {
            if (oc_caps < 255) oc_caps++;
            oc_caps_done = false;
        } else if (!sends_no_key(k)) {
            if (oc_caps_done) ime_back_to_kana();
            oc_caps      = 0;
            oc_caps_done = false;
        }
    }

    // Another kana key pressed or let go while the holder is still held, as
    // in a quick PR, decides the waiting release at once: the holder becomes
    // its modifier, unless it makes kana with the inner key, as hi does with
    // yo. Any other event settles the waiting release as kana.
    if (inner_pos >= 0) {
        int8_t h = inner_holder;
        if (pos >= 0 && pos != h && ng_down(h) && !ng_can_chord(h, inner_pos)) {
            if (inner_to_mods(time, pressed ? -1 : pos)) {
                lone_track(pos, pressed, time);
                vm_track(pos, pressed, time);
                return false;
            }
        } else {
            inner_settle();
        }
    }

    // In Tsukuyomi, Del right after a prefix key drops the prefix
    // and is not sent.
    static bool del_dropped;
    if (keycode == KC_DEL) {
        if (pressed && naginata_on() && on_kana_layer() && ng_drop_prefix(time)) {
            del_dropped = true;
            return false;
        }
        if (!pressed && del_dropped) {
            del_dropped = false;
            return false;
        }
    }

    lone_track(pos, pressed, time);
    vm_track(pos, pressed, time);

    // A key turned into its modifier lets the modifier go first, so a mark
    // left from an earlier press cannot keep Alt or Ctrl held.
    if (pos >= 0 && !pressed && retro_mods[pos]) {
        unregister_mods(retro_mods[pos]);
        retro_mods[pos] = 0;
        passed[pos]     = false;
        ng_release(pos, time);
        return false;
    }
    // A key sent as it is, such as a letter typed with Shift, is released the
    // same way even if the Shift is gone by then.
    if (pos >= 0 && !pressed && passed[pos]) {
        passed[pos] = false;
        return true;
    }
    // A key the engine took stays with it until released, even if a modifier came on.
    if (pos >= 0 && !pressed && ng_down(pos)) {
        int8_t h = held_tap_hold_before(pos, time);
        if (h >= 0 && naginata_on()) {
            inner_pos    = pos;
            inner_holder = h;
            inner_time   = time;
            return false;
        }
        ng_release(pos, time);
        return false;
    }

    if (pos >= 0 && naginata_on() && on_kana_layer() && vm_word < 0 && !eng_word && !(get_mods() | get_oneshot_mods())) {
        bool hold = IS_QK_MOD_TAP(keycode) && record->tap.count == 0;
        if (!hold) {
            if (pressed) {
                key_at[pos] = record->event.key;
                passed[pos] = false;
                ng_press(pos, time);
            } else {
                ng_release(pos, time);
            }
            return false;
        }
    }
    if (pressed && naginata_on() && vm_word < 0 && !eng_word) {
        take_held_mods(time);
    } else if (pressed && ng_pending()) {
        ng_flush(time);
    }
    // Entries of the romaji table for keys from other layers:
    // - the toku key (the middle-finger shift + T) and then [ or ] give z[ and
    //   z], the double corner brackets, and both shifts + Z gives s[ and s],
    //   the lenticular ones
    // - the toku key and then a digit gives m and the digit, the circled number
    // Another typed key ends the prefix; a layer key pressed to reach them does not.
    // In on-choku the z or s is typed as a letter just before the [.
    // The opening bracket of either kind comes with its closing one.
    static bool lbrc_paired;
    if (!pressed && keycode == KC_LBRC && lbrc_paired) {
        lbrc_paired = false;
        return false;
    }
    if (pressed) {
        char oc           = oc_bracket_prefix;
        oc_bracket_prefix = 0;
        bool plain        = !(get_mods() & MOD_MASK_SHIFT);
        bool oc_kana      = ime_on && !cfg.naginata && !ime_eng && !eng_word && plain;
        uint16_t k = keycode;
        if (IS_QK_LAYER_TAP(k)) k = record->tap.count ? QK_LAYER_TAP_GET_TAP_KEYCODE(k) : KC_NO;
        if (IS_QK_MOD_TAP(k)) k = record->tap.count ? QK_MOD_TAP_GET_TAP_KEYCODE(k) : KC_NO;
        if (sends_no_key(k)) {
            oc_bracket_prefix = oc;
        } else if ((k == KC_Z || k == KC_S) && oc_kana && !get_oneshot_mods() && !(get_mods() & MOD_MASK_CAG)) {
            oc_bracket_prefix = k == KC_Z ? 'z' : 's';
        }
        if (IS_BASIC_KEYCODE(keycode) && !IS_MODIFIER_KEYCODE(keycode)) {
            char c = ng_take_bracket_prefix();
            if (c == 'z' && keycode >= KC_1 && keycode <= KC_0) c = 'm';
            else if (keycode != KC_LBRC && keycode != KC_RBRC) c = 0;
            if (!naginata_on() || !plain) c = 0;
            if (c) {
                const char s[2] = {c, 0};
                send_string(s);
            }
            if (keycode == KC_LBRC && !c && oc_kana) c = oc;
            if (keycode == KC_LBRC && c) {
                send_bracket_pair(c);
                lbrc_paired = true;
                if (pos >= 0) passed[pos] = false;
                return false;
            }
        }
    }
    // A key sent as it is without Shift ends the capitals. V and M do not,
    // as they may be the next Shift.
    if (pressed && !is_vm(pos) && !((get_mods() | get_oneshot_mods()) & MOD_MASK_SHIFT)) caps_run = false;
    if (pos >= 0 && pressed) passed[pos] = true;
    return true;
}

// The bottom row has tap-hold keys in the .vil (Ctrl, Alt, Shift). While typing
// f1898 they are plain kana keys on layer 0, so a key pressed last in a
// chord, such as yo in kyo after ki, never waits out the tapping term and
// becomes its modifier, and . and / reach the engine at once for ?. Held,
// they still become modifiers through take_held_mods and the inner-key rule.
// With Ctrl, Alt or GUI already on when one goes down, it keeps its tap-hold
// for shortcuts, decided at the press so its release matches.
static bool is_plain_pos(int8_t p) { return p >= 20 && p < NG_KEYS; }
static bool keep_tap_hold[NG_KEYS];

// The new right hand of TK on-choku moves six letters of layer 0, so that
// only y, p and f are on the inner column:
//   F W R Y P      F W R H B
//   K T N S H  ->  Y T N S K
//   G D M Z B      P D M Z G
// The letters are swapped where the keymap is read, so a combo of letters
// such as desu (D+S) follows them. With Ctrl, Alt or GUI held a key keeps
// its letter of layer 0, which the key overrides turn into the QWERTY
// letter of its place. That is decided at the press so its release matches.
typedef struct {
    int8_t   pos;
    uint16_t from, to;
} right_swap_t;
static const right_swap_t right_swaps[] = {
    {8, KC_Y, KC_H}, {9, KC_P, KC_B}, {15, KC_K, KC_Y}, {19, KC_H, KC_K}, {25, KC_G, KC_P}, {29, KC_B, KC_G},
};
static bool swap_on_press[NG_KEYS];

// With Ctrl, Alt or GUI on, a letter key of layer 0 gives the QWERTY letter
// of its place, so shortcuts stay where they are whatever the layout. A
// tap-hold key keeps its hold. Esc with Ctrl stays Esc for Ctrl+Shift+Esc.
// The mods are read when the key is taken up, after a tap-hold key held
// for Ctrl has become Ctrl, and kept for its release.
static const uint8_t qwerty_at[NG_KEYS] = {
    KC_Q, KC_W, KC_E, KC_R, KC_T, KC_Y, KC_U, KC_I,    KC_O,   KC_P,
    KC_A, KC_S, KC_D, KC_F, KC_G, KC_H, KC_J, KC_K,    KC_L,   KC_SCLN,
    KC_Z, KC_X, KC_C, KC_V, KC_B, KC_N, KC_M, KC_COMM, KC_DOT, KC_SLSH,
};
static bool qwerty_on_press[NG_KEYS];

static bool takes_qwerty(uint16_t tap) {
    switch (tap) {
        case KC_A ... KC_Z:
        case KC_MINS:
        case KC_SCLN:
        case KC_COMM:
        case KC_DOT:
        case KC_SLSH:
        case KC_ESC:
            return true;
        default:
            return false;
    }
}

static uint16_t qwerty_shortcut(int8_t pos, uint16_t keycode) {
    if (IS_QK_MOD_TAP(keycode)) {
        uint16_t tap = QK_MOD_TAP_GET_TAP_KEYCODE(keycode);
        return takes_qwerty(tap) ? MT(QK_MOD_TAP_GET_MODS(keycode), qwerty_at[pos]) : keycode;
    }
    return takes_qwerty(keycode) ? qwerty_at[pos] : keycode;
}

bool kana_mode_right_swapped(void) { return cfg.right_swap; }

// Decides the letter that a key pressed now gives on layer 0. The key keeps
// it until released, so that the release finds the keycode of the press.
static void decide_letter(keypos_t key) {
    int8_t pos = ng_pos(key);
    if (pos < 0 || pos >= NG_KEYS) return;
    uint8_t  mods        = get_mods() | get_oneshot_mods();
    bool     cag         = mods & MOD_MASK_CAG;
    uint16_t raw         = keycode_at_keymap_location(0, key.row, key.col);
    qwerty_on_press[pos] = cag && !(raw == KC_ESC && (mods & MOD_MASK_CTRL));
    swap_on_press[pos]   = cfg.right_swap && !naginata_on() && !cag;
}

bool pre_process_record_user(uint16_t keycode, keyrecord_t *record) {
#ifdef COMBO_ENABLE
    combo_layer_tap_pre_process(keycode, record);
#endif
    if (record->event.pressed) {
        int8_t pos = ng_pos(record->event.key);
        if (is_plain_pos(pos)) keep_tap_hold[pos] = eng_word || (get_mods() & MOD_MASK_CAG);
        decide_letter(record->event.key);
    }
    return true;
}

static uint16_t right_swapped(int8_t pos, uint16_t keycode) {
    if (pos < 0 || pos >= NG_KEYS || !swap_on_press[pos]) return keycode;
    for (uint8_t i = 0; i < sizeof(right_swaps) / sizeof(right_swaps[0]); i++) {
        if (right_swaps[i].pos == pos && right_swaps[i].from == keycode) return right_swaps[i].to;
    }
    return keycode;
}

// The rest follows the default keymap_key_to_keycode; no board here has
// encoder or DIP switch maps.
uint16_t keymap_key_to_keycode(uint8_t layer, keypos_t key) {
#ifdef VIAL_ENABLE
    if (vial_unlock_in_progress) return KC_NO;
    if (key.row == VIAL_MATRIX_MAGIC && key.col == VIAL_MATRIX_MAGIC) return g_vial_magic_keycode_override;
#endif
    if (key.row >= MATRIX_ROWS || key.col >= MATRIX_COLS) return KC_NO;
    uint16_t keycode = keycode_at_keymap_location(layer, key.row, key.col);
    if (layer != 0) return keycode;
    int8_t pos = ng_pos(key);
    if (pos >= 0 && pos < NG_KEYS && qwerty_on_press[pos]) return qwerty_shortcut(pos, keycode);
    if (naginata_on() && IS_QK_MOD_TAP(keycode)) {
        if (is_plain_pos(pos) && !keep_tap_hold[pos]) return QK_MOD_TAP_GET_TAP_KEYCODE(keycode);
    }
    return right_swapped(pos, keycode);
}

// A tap-hold key and a key pressed during it that make kana together, such as
// hi and yo for hyo or ha and a dakuten key, are settled as a tap at once. Any
// other key leaves it to permissive hold, so Ctrl and the like work without
// waiting out the tapping term. In an English word the keys are letters, so
// V or M held with t, as in YouTube, is Shift by permissive hold too.
int8_t qs_chordal_hold_user(uint16_t tap_hold_keycode, keyrecord_t *tap_hold_record, uint16_t other_keycode, keyrecord_t *other_record) {
    if (eng_word || !(naginata_on() && on_kana_layer()) || (get_mods() | get_oneshot_mods())) return -1;
    int8_t a = ng_pos(tap_hold_record->event.key), b = ng_pos(other_record->event.key);
    if (a < 0 || b < 0 || !ng_can_chord(a, b)) return -1;
    return 0;
}

// Outside f1898, a mod-tap key on the right of the bottom row with a key
// typed inside it becomes its modifier only when still held INNER_WAIT_MS
// after that key is let go, as with the inner-key rule above. In on-choku
// these keys type consonants, and a roll whose mod-tap key is let go a
// moment later, as m before a vowel let go first, stays a tap. The left of
// the bottom row is used only for modifiers and chords there, so it and the
// layer-tap keys keep plain permissive hold, and Ctrl+C needs no wait.
uint16_t get_permissive_hold_delay(uint16_t keycode, keyrecord_t *record) {
    int8_t pos = ng_pos(record->event.key);
    return IS_QK_MOD_TAP(keycode) && pos >= 25 && pos < NG_KEYS ? INNER_WAIT_MS : 0;
}

bool kana_mode_combo_allowed(combo_class_t c) {
    switch (c) {
        case COMBO_ALWAYS:
            return true;
        case COMBO_NOT_NAGINATA:
            return eng_word || !(naginata_on() && on_kana_layer());
        case COMBO_ONCHOKU:
        default:
            // Off while the IME is in English after a letter typed with
            // Shift, or while Shift is on, so the vowels there are letters.
            // Capitals typed in a row are not English once Shift is let go.
            return ime_on && !cfg.naginata && (!ime_eng || oc_caps_done) && !((get_mods() | get_oneshot_mods()) & MOD_MASK_SHIFT);
    }
}
