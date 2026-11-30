// Kana engine for Tsukuyomi (月夜見), a sequential layout. Each kana is one
// key, or a prefix key and then a key:
// - D or K and then a key of the other hand gives the kana on its back face.
//   Followed by a key of the same hand, it gives っ and that key as usual.
//   Pressed twice, it gives the back face of a key of the same hand, or っ
//   and the back face of a key of the other hand.
// - L and then a key gives the dakuten of whichever kana on the key can take one.
// - P and then a key gives the half dakuten. P and then one or two consonant
//   keys held and a vowel chord give the gairaion spelt by their letters in
//   TK on-choku, as ふぁ for f and a. The vowel chord is any vowel chord of
//   TK on-choku, so i and e give ye, as in じぇ, and i, a, o and x give yeku,
//   as in じぇく. It is decided when a key of the vowel chord is released, a
//   key outside it goes down, or ng_mark_gap_ms passes after its last key. A
//   romaji whose first kana is a plain one, such as ka, is no gairaion.
//   The consonant keys may also be typed one by one before the vowel chord,
//   as P, J, ; and S for てぃ. H gives ぴ, so a gairaion of k is not typed so,
//   but H and U pressed within ng_mark_gap_ms are k and w even when let go
//   before the vowel, as are any two keys of a cluster.
//   Consonants and then a key that spells no gairaion give nothing, and the
//   key is taken as usual. The letter l spells the small kana as the IME
//   does, as P, W and D for ぁ and P, W, H and D for ヵ.
// - D and then P is the toku key: then H, J, K or L gives an arrow, T and Y
//   the leaders, and [ or ] from another layer z[ or z]. L and then P makes
//   [ and ] s[ and s]. The back faces of T, Y and B are !, ? and ・, and D
//   and then N gives っ alone.
// - や, ゆ and よ pressed within ng_youon_gap_ms of a kana of the i row, before
//   or after it, are small, and う and お are ゅう and ょう. Each key has at
//   most one kana of the i row, so a key with it on the back face gives it
//   in the chord with no D or K, as H and Z together for ひゃ. A prefix
//   before the two keys goes to the kana of the i row, as L, then H and Z,
//   for びゃ. L before them keeps them as they are.
// - L twice and then a key gives the small form of whichever face of the key
//   has one, the front first, as ぅ for U and ヶ for K. D in between gives
//   the back face's, as ゎ for L, L, D and U.
// - Q is Esc.
// - Del right after a prefix key drops the prefix, and so does a pause of
//   ng_prefix_timeout_ms with no key down. The pause also drops the [ and ]
//   of the toku key and of L and then P.
// - A kana typed with n keys is sent as n parts of its romaji, ng_stroke_gap_ms
//   apart, so a typing tester that counts signals 10 ms apart counts the keys.
//   Keys left over by a short romaji, as あ typed with K and V, are added to
//   the parts of the kana sent next.
// - The romaji is the one typed by hand, so a typing game counts no more
//   letters: a youon chord goes out as kya, kyuu or ja, and っ is held until
//   the next kana and doubles its consonant, as kka, or goes out as ltu
//   before a kana of the n row, a vowel or the end. Other small kana use l.
//   A key with a kana of the i row waits up to ng_youon_gap_ms for its youon.
//
// Keys are taken in the order they went down. A key is decided as it goes
// down, with the keys before it, unless it is a prefix key or a tap-hold key,
// a tap-hold key is down or waiting, or P waits for a gairaion chord. Then
// it is decided when it or a key pressed after it is released. A tap-hold
// key held as a modifier is dropped from the queue by kana_mode.c before that.

#include "naginata.h"
#include "seqkana.h"
#include <stddef.h>
#include <string.h>

enum {
    P_Q, P_W, P_E, P_R, P_T, P_Y, P_U, P_I, P_O, P_P,
    P_A, P_S, P_D, P_F, P_G, P_H, P_J, P_K, P_L, P_SC,
    P_Z, P_X, P_C, P_V, P_B, P_N, P_M, P_CM, P_DT, P_SL,
};

// The faces in romaji. D, K, L and P are prefix keys and have no front face,
// and Q is Esc.
static const char *const front_face[NG_KEYS] = {
    NULL, "ko", "no", "o",  ",",  ".",  "u",  "si", "ri", NULL,
    "to", "i",  NULL, "ka", "-",  "na", "nn", NULL, NULL, "ni",
    "ya", "ku", "yo", "ta", "yu", "tu", "te", "su", "ru", "ki",
};
static const char *const back_face[NG_KEYS] = {
    NULL, "mi", "ho", "se", "!",  "?",  "wa", "ro", "me", NULL,
    "mu", "hu", "ha", "mo", "he", "hi", "sa", "ke", "ra", "so",
    "ne", "e",  "re", "a",  "/",  "ltu", "ma", "wo", "ti", "nu",
};

typedef struct {
    const char *plain, *voiced;
} pair_t;

static const pair_t dakuten[] = {
    {"ka", "ga"}, {"ki", "gi"}, {"ku", "gu"}, {"ke", "ge"}, {"ko", "go"},
    {"sa", "za"}, {"si", "zi"}, {"su", "zu"}, {"se", "ze"}, {"so", "zo"},
    {"ta", "da"}, {"ti", "di"}, {"tu", "du"}, {"te", "de"}, {"to", "do"},
    {"ha", "ba"}, {"hi", "bi"}, {"hu", "bu"}, {"he", "be"}, {"ho", "bo"},
    {"u", "vu"},
};
static const pair_t handakuten[] = {
    {"ha", "pa"}, {"hi", "pi"}, {"hu", "pu"}, {"he", "pe"}, {"ho", "po"},
};

// The letters of TK on-choku by key position. They differ from the Onishi
// layout on Z, X and the full stop key.
static const char onchoku_letter[NG_KEYS + 1] = "qlu,.fwryp" "eiao-ktnsh" "xjcv/gdmzb";
static char letter(uint8_t p) {
    char c = onchoku_letter[p];
    return c >= 'a' && c <= 'z' ? c : 0;
}

static bool is_vowel(char c) { return c == 'a' || c == 'i' || c == 'u' || c == 'e' || c == 'o'; }

// Consonants of two letters, as the IME spells them, by their letters in
// alphabetical order.
static const char *const clusters[][2] = {
    {"ht", "th"}, {"dh", "dh"}, {"st", "ts"}, {"hw", "wh"}, {"kw", "kw"}, {"gw", "gw"}, {"sw", "sw"},
    {"wz", "zw"}, {"ch", "ch"}, {"hs", "sh"}, {"tw", "tw"}, {"dw", "dw"}, {"fy", "fy"}, {"vy", "vy"},
    {"kl", "lk"}, {"lw", "lw"}, {"lt", "lt"}, {"ly", "ly"},
};

// Gairaion with no y before the vowel. Any one consonant, y and a vowel, as
// zye for じぇ, is one too.
static bool is_cluster(char a, char b) {
    char k[3] = {a < b ? a : b, a < b ? b : a, 0};
    for (size_t i = 0; i < sizeof(clusters) / sizeof(clusters[0]); i++) {
        if (!strcmp(clusters[i][0], k)) return true;
    }
    return false;
}

static const char *const gairai[] = {
    "fa",  "fi",  "fe",  "fo",  "va",  "vi",  "vu",  "ve",  "vo",  "thi", "thu", "dhi", "dhu",
    "twu", "dwu", "wi",  "we",  "who", "tsa", "tsi", "tse", "tso", "che", "she", "je",  "ja",
    "ju",  "jo",  "ye",  "qa",  "qi",  "qe",  "qo",  "kwa", "gwa", "swi", "zwi", "fyu", "vyu",
    // The small kana, spelt as the IME spells them.
    "la",  "li",  "lu",  "le",  "lo",  "lka", "lke", "lwa", "ltu", "lya", "lyu", "lyo",
};

// The kana of the i row, after which や, ゆ, よ, う and お change.
static const char *const i_row[] = {"ki", "si", "ti", "ni", "hi", "mi", "ri", "gi", "zi", "di", "bi", "pi"};

typedef enum { PRE_NONE, PRE_D, PRE_K, PRE_DD, PRE_KK, PRE_L, PRE_LL, PRE_P, PRE_PC, PRE_TOKU } prefix_t;

// The consonants typed one by one after P, while prefix is PRE_PC.
static char    pcons[3];
static uint8_t npcons;

// The letter to put before [ or ] typed next: z after the toku key, s after
// L and then P, or 0.
static char bracket_prefix;

// The romaji that tokioka's own romaji table turns into the arrows and the
// leaders, for the key after the toku key.
static const char *toku_romaji(uint8_t p) {
    switch (p) {
        case P_H: return "xk"; // left arrow
        case P_J: return "xt"; // down arrow
        case P_K: return "xn"; // up arrow
        case P_L: return "xs"; // right arrow
        case P_T: return "z,"; // two-dot leader
        case P_Y: return "z."; // three-dot leader
        default: return NULL;
    }
}

typedef struct {
    uint16_t t_down;
    uint16_t t_up;
    bool     down;
    bool     live; // in the queue, not decided yet
    bool     used; // still down, but spent on a gairaion, so no modifier
} sqkey_t;

static sqkey_t  keys[NG_KEYS];
static uint8_t  queue[NG_KEYS];
static uint8_t  qlen;
static prefix_t prefix;
// The kana sent last, or NULL after a key outside the engine.
static const char *last;

uint8_t ng_stroke_gap_ms = 15;
// A prefix left with no key down for this long is dropped.
uint16_t        ng_prefix_timeout_ms = 1000;
static uint16_t last_event;
// Keys typed for the kana not sent yet, and whether this call sent anything.
static uint8_t strokes;
// Keys typed for kana sent already that their romaji was too short to show.
static uint8_t carry;
#define CARRY_MAX 8
static bool    sent_in_call;

static bool is_left(uint8_t p) { return p % 10 < 5; }

static const char *find_pair(const pair_t *t, size_t n, const char *k) {
    if (!k) return NULL;
    for (size_t i = 0; i < n; i++) {
        if (!strcmp(t[i].plain, k)) return t[i].voiced;
    }
    return NULL;
}
static const char *voiced(const char *k) { return find_pair(dakuten, sizeof(dakuten) / sizeof(dakuten[0]), k); }
static const char *half_voiced(const char *k) { return find_pair(handakuten, sizeof(handakuten) / sizeof(handakuten[0]), k); }

// や, ゆ, よ, う and お are small only when their key goes down within
// ng_youon_gap_ms of the key of the kana of the i row, before or after it,
// like a chord. Times are those of the key presses.
uint16_t        ng_youon_gap_ms = 50;
static uint16_t now, last_at;

static bool is_i_row(const char *k) {
    for (size_t i = 0; k && i < sizeof(i_row) / sizeof(i_row[0]); i++) {
        if (!strcmp(i_row[i], k)) return true;
    }
    return false;
}

static bool after_i_row(void) {
    if (!ng_youon_gap_ms || !is_i_row(last)) return false;
    int16_t d = (int16_t)(uint16_t)(now - last_at);
    return (uint16_t)(d < 0 ? -d : d) <= ng_youon_gap_ms;
}

static bool is_y(const char *k) { return k && k[0] == 'y'; }
static bool is_uo(const char *k) { return k && (!strcmp(k, "u") || !strcmp(k, "o")); }

// The romaji goes out in as many parts as the keys typed for it and those
// carried over: one letter each, and the rest with the last part.
static void emit(const char *r, const char *kana) {
    size_t len = strlen(r), want = (strokes ? strokes : 1) + carry, parts = want < len ? want : len;
    carry      = want - parts > CARRY_MAX ? CARRY_MAX : (uint8_t)(want - parts);
    for (size_t i = 0; i < parts; i++) {
        char   buf[8];
        size_t n = i + 1 < parts ? 1 : len - i;
        if (n > sizeof(buf) - 1) n = sizeof(buf) - 1;
        memcpy(buf, r + i, n);
        buf[n] = 0;
        if (sent_in_call && ng_stroke_gap_ms) ng_wait_ms(ng_stroke_gap_ms);
        ng_send_romaji(buf);
        sent_in_call = true;
    }
    strokes = 0;
    last    = kana;
    last_at = now;
}

// っ is held until the next kana, which then goes out with its consonant
// doubled, as kka for っか, the way it is typed in romaji. Before a kana that
// cannot be doubled, as one of the n row or a vowel, it goes out as ltu.
static bool    ltu;
static uint8_t ltu_strokes;

// The kana of the i row is held while a youon may follow, so that both go
// out as one romaji, as kya for きゃ.
static const char *pend_i;
static uint8_t     pend_i_strokes;
static bool        capture;

static void put(const char *r, const char *kana) {
    if (ltu) {
        ltu = false;
        char c = r[0];
        if (c >= 'a' && c <= 'z' && !strchr("aiueonlx", c)) {
            char b[12] = {c};
            strncpy(b + 1, r, sizeof(b) - 2);
            strokes += ltu_strokes;
            emit(b, kana);
            return;
        }
        uint8_t s = strokes;
        strokes   = ltu_strokes;
        emit("ltu", NULL);
        strokes = s;
    }
    emit(r, kana);
}

static void flush_ltu(void) {
    if (!ltu) return;
    ltu       = false;
    uint8_t s = strokes;
    strokes   = ltu_strokes;
    emit("ltu", NULL);
    strokes = s;
}

static void flush_pend(void) {
    if (!pend_i) return;
    const char *k = pend_i;
    pend_i        = NULL;
    uint8_t s     = strokes;
    strokes       = pend_i_strokes;
    put(k, k);
    strokes = s;
}

static void send(const char *r, const char *kana) {
    if (!strcmp(r, "ltu")) {
        flush_pend();
        flush_ltu();
        ltu         = true;
        ltu_strokes = strokes;
        strokes     = 0;
        last        = NULL;
        last_at     = now;
        return;
    }
    if (capture && is_i_row(kana)) {
        capture        = false;
        pend_i         = kana;
        pend_i_strokes = strokes;
        strokes        = 0;
        last           = kana;
        last_at        = now;
        return;
    }
    flush_pend();
    put(r, kana);
}

// や, ゆ, よ, う or お after the kana of the i row: with the kana held, both
// as one romaji, as kya, kyuu or ja; else small with l, as lya.
static void send_youon(const char *k) {
    char tail[4];
    if (is_y(k)) {
        strcpy(tail, k);
    } else {
        strcpy(tail, k[0] == 'u' ? "yuu" : "you");
    }
    char r[12];
    if (pend_i) {
        size_t n = strlen(pend_i) - 1;
        if (n == 1 && pend_i[0] == 'z') {
            strcpy(r, "j");
            strcat(r, tail + 1);
        } else {
            memcpy(r, pend_i, n);
            r[n] = 0;
            strcat(r, tail);
        }
        strokes += pend_i_strokes;
        pend_i = NULL;
    } else {
        strcpy(r, "l");
        strcat(r, tail);
    }
    put(r, NULL);
}

// っ before the kana of the key k, each with its own key: the prefix keys
// before k go with っ.
static void send_ltu(void) {
    strokes--;
    send("ltu", NULL);
    strokes = 1;
}

static void send_small_y(const char *y) { send_youon(y); }

// A kana from a face, changed by the kana before it as the rules above say.
static void send_kana(const char *k) {
    if (!k) return;
    if (after_i_row()) {
        if (is_y(k)) {
            send_small_y(k);
            return;
        }
        if (is_uo(k)) {
            send_youon(k);
            return;
        }
    }
    send(k, k);
}

// The kana with a small form, which l before them spells.
static bool has_small(const char *k) {
    static const char *const small[] = {"a", "i", "u", "e", "o", "ka", "ke", "wa", "tu", "ya", "yu", "yo"};
    for (size_t i = 0; k && i < sizeof(small) / sizeof(small[0]); i++) {
        if (!strcmp(small[i], k)) return true;
    }
    return false;
}

static void send_small(const char *k) {
    char r[4] = "l";
    strcat(r, k);
    send(r, NULL);
}

// L twice and then D: the back face is made small.
static bool small_back;

static bool is_prefix(uint8_t p) { return p == P_D || p == P_K || p == P_L || p == P_P; }

static void dispatch(uint8_t k);

// Keys typed for nothing sent, and extra keys such as Del, go to the kana
// sent next.
static void drop_strokes(uint8_t extra) {
    uint16_t c = (uint16_t)carry + strokes + extra;
    carry      = c > CARRY_MAX ? CARRY_MAX : (uint8_t)c;
    strokes    = 0;
}

static void step(uint8_t k) {
    now = keys[k].t_down;
    strokes++;
    bracket_prefix = 0;
    dispatch(k);
    // A key that gave nothing, such as P and then a key with no half dakuten,
    // goes to the kana sent next.
    if (prefix == PRE_NONE) drop_strokes(0);
}

static void dispatch(uint8_t k) {
    prefix_t p  = prefix;
    bool     sb = small_back;
    prefix      = PRE_NONE;
    small_back  = false;
    switch (p) {
        case PRE_NONE:
            if (is_prefix(k)) {
                prefix = k == P_D ? PRE_D : k == P_K ? PRE_K : k == P_L ? PRE_L : PRE_P;
                return;
            }
            if (k == P_Q) {
                // Q is Esc, which is no kana and counts no key.
                ng_tap_esc();
                ltu     = false;
                pend_i  = NULL;
                strokes = 0;
                last    = NULL;
                return;
            }
            send_kana(front_face[k]);
            return;
        case PRE_D:
        case PRE_K: {
            uint8_t s = p == PRE_D ? P_D : P_K;
            if (k == s) {
                prefix = p == PRE_D ? PRE_DD : PRE_KK;
                return;
            }
            if (is_left(k) == is_left(s)) {
                send_ltu();
                dispatch(k);
                return;
            }
            if (k == P_P) {
                prefix         = PRE_TOKU;
                bracket_prefix = 'z';
                return;
            }
            if (sb && has_small(back_face[k])) {
                send_small(back_face[k]);
            } else {
                send_kana(back_face[k]);
            }
            return;
        }
        case PRE_LL: {
            // The small form of whichever face of the key has one, the
            // front first, as ヶ for K. D and then a key gives the back
            // face's, for ゎ on the back of U.
            const char *f = front_face[k], *b = back_face[k];
            if (k == P_D) {
                prefix     = PRE_D;
                small_back = true;
            } else if (has_small(f) || has_small(b)) {
                send_small(has_small(f) ? f : b);
            } else {
                dispatch(k);
            }
            return;
        }
        case PRE_TOKU: {
            const char *r = toku_romaji(k);
            if (r) {
                send(r, NULL);
            } else {
                dispatch(k);
            }
            return;
        }
        case PRE_DD:
        case PRE_KK:
            if (k == P_P) {
                dispatch(k);
                return;
            }
            if (is_left(k) != (p == PRE_DD)) send_ltu();
            send_kana(back_face[k]);
            return;
        case PRE_L: {
            const char *f = front_face[k], *b = back_face[k];
            if (k == P_P) {
                bracket_prefix = 's';
                return;
            }
            if (k == P_L) {
                prefix = PRE_LL;
                return;
            }
            if (after_i_row()) {
                const char *y = is_y(f) ? f : is_y(b) ? b : NULL;
                if (y) {
                    send(y, y);
                    return;
                }
                const char *uo = is_uo(f) ? f : is_uo(b) ? b : NULL;
                if (uo) {
                    send(uo, uo);
                    return;
                }
            }
            const char *v = voiced(f) ? f : voiced(b) ? b : NULL;
            if (v) {
                send(voiced(v), voiced(v));
            } else if (f) {
                send(f, f);
            }
            return;
        }
        case PRE_P: {
            const char *f = front_face[k], *b = back_face[k];
            const char *h = half_voiced(f) ? f : half_voiced(b) ? b : NULL;
            char        c = letter(k);
            if (h) {
                send(half_voiced(h), half_voiced(h));
            } else if (c && !is_vowel(c)) {
                // A consonant of a gairaion typed one key at a time.
                pcons[0] = c;
                npcons   = 1;
                prefix   = PRE_PC;
            }
            return;
        }
        case PRE_PC: {
            char c = letter(k);
            if (npcons == 1 && c && !is_vowel(c) && is_cluster(pcons[0], c)) {
                pcons[npcons++] = c;
                prefix          = PRE_PC;
                return;
            }
            // No gairaion: P and the consonants give nothing, and k is taken
            // as usual.
            npcons = 0;
            strokes--;
            drop_strokes(0);
            strokes = 1;
            dispatch(k);
            return;
        }
    }
}

static int8_t queue_index(uint8_t pos) {
    for (uint8_t i = 0; i < qlen; i++) {
        if (queue[i] == pos) return (int8_t)i;
    }
    return -1;
}

static void queue_drop(uint8_t i) {
    keys[queue[i]].live = false;
    memmove(&queue[i], &queue[i + 1], qlen - i - 1);
    qlen--;
}

static void run_queue(uint8_t pos);

static void sort_chars(char *s) {
    for (uint8_t i = 1; s[i]; i++) {
        char    c = s[i];
        uint8_t j = i;
        for (; j > 0 && s[j - 1] > c; j--) s[j] = s[j - 1];
        s[j] = c;
    }
}

// The vowel chords of TK on-choku: their keys by letter in any order, and the
// romaji they type after a consonant.
static const char *const vowel_chords[][2] = {
    {"a", "a"},       {"i", "i"},       {"u", "u"},       {"e", "e"},       {"o", "o"},
    {"ia", "ya"},     {"iu", "yu"},     {"ie", "ye"},     {"io", "yo"},     {"iue", "iu"},
    {"euo", "ie"},    {"ieuo", "io"},   {"aei", "ae"},    {"ia-", "yau"},   {"oae", "oo"},
    {"i-", "ii"},     {"eio", "oi"},    {"eo", "ei"},     {"eu", "ui"},     {"ea", "ai"},
    {"jo", "onn"},    {"iuo", "yuu"},   {"iao", "you"},   {"uo", "uu"},     {"oa", "ou"},
    {"a-", "au"},     {"av", "ann"},    {"iv", "inn"},    {"uv", "unn"},    {"ev", "enn"},
    {"ov", "onn"},    {"iav", "yann"},  {"iuv", "yunn"},  {"iev", "yenn"},  {"iov", "yonn"},
    {"ax", "aku"},    {"ix", "iku"},    {"ux", "uku"},    {"axo", "eku"},   {"ox", "oku"},
    {"iax", "yaku"},  {"iux", "yuku"},  {"iaox", "yeku"}, {"iox", "yoku"},  {"a,", "atu"},
    {"i,", "itu"},    {"u,", "utu"},    {"e,", "etu"},    {"o,", "otu"},    {"ia,", "yatu"},
    {"iu,", "yutu"},  {"ie,", "yetu"},  {"io,", "yotu"},  {"aj", "aki"},    {"ic", "iki"},
    {"uj", "uki"},    {"ec", "eki"},    {"oc", "oki"},    {"al", "ati"},    {"ioae", "iti"},
    {"ul", "uti"},    {"el", "eti"},    {"ol", "oti"},
};

// The romaji of the vowel chord whose keys spell s, sorted, or NULL.
static const char *vowel_chord(const char *s) {
    for (size_t i = 0; i < sizeof(vowel_chords) / sizeof(vowel_chords[0]); i++) {
        char k[8];
        strcpy(k, vowel_chords[i][0]);
        sort_chars(k);
        if (!strcmp(k, s)) return vowel_chords[i][1];
    }
    return NULL;
}

static bool in_vowel_chord(uint8_t p) {
    char c = onchoku_letter[p];
    return c && strchr("aiueo-,xjcvl", c);
}

// The gairaion spelt by the consonants typed after P and queue[from] to
// queue[end - 1], one or two consonants in all and then a vowel chord, written to out. False when they spell none,
// or a plain kana such as ka.
static bool gairai_of(uint8_t from, uint8_t end, char *out) {
    char    cons[3], vow[8];
    uint8_t nc = 0, nv = 0;
    if (prefix == PRE_PC) {
        memcpy(cons, pcons, npcons);
        nc = npcons;
    }
    for (uint8_t i = from; i < end; i++) {
        uint8_t p = queue[i];
        if (!nv && !is_vowel(onchoku_letter[p])) {
            if (!letter(p) || nc == 2) return false;
            cons[nc++] = letter(p);
            continue;
        }
        if (!in_vowel_chord(p) || nv == sizeof(vow) - 1) return false;
        vow[nv++] = onchoku_letter[p];
    }
    if (!nc || !nv) return false;
    cons[nc] = 0;
    vow[nv]  = 0;
    sort_chars(cons);
    sort_chars(vow);
    const char *cl = nc == 1 ? cons : NULL;
    for (size_t i = 0; nc == 2 && i < sizeof(clusters) / sizeof(clusters[0]); i++) {
        if (!strcmp(clusters[i][0], cons)) cl = clusters[i][1];
    }
    const char *v = vowel_chord(vow);
    if (!cl || !v) return false;
    // The first kana, as ふぁ in ふぁん, must be a gairaion.
    char   head[6];
    size_t hl = strlen(cl);
    strcpy(head, cl);
    head[hl]     = v[0];
    head[hl + 1] = v[0] == 'y' ? v[1] : 0;
    head[hl + 2] = 0;
    bool ok      = nc == 1 && v[0] == 'y';
    for (size_t g = 0; !ok && g < sizeof(gairai) / sizeof(gairai[0]); g++) ok = !strcmp(gairai[g], head);
    if (!ok) return false;
    strcpy(out, cl);
    strcat(out, v);
    return true;
}

// The chord after P is open from its first vowel until a key of its vowel
// chord is released, a key outside it goes down, or ng_mark_gap_ms passes
// after its last key. Its consonant keys may be let go before that.
static bool     grp;
static uint16_t grp_since;

// Where the keys after P start in the queue, or -1 when P is not the last
// prefix before them. P waiting in the queue counts when nothing before it
// is a prefix that would change it.
static int8_t after_p(void) {
    if (prefix == PRE_P || prefix == PRE_PC) return 0;
    int8_t ip = queue_index(P_P);
    if (ip < 0 || prefix != PRE_NONE) return -1;
    for (int8_t i = 0; i < ip; i++) {
        if (is_prefix(queue[i])) return -1;
    }
    return ip + 1;
}

uint16_t ng_mark_gap_ms = 50;

// Close the chord over the keys before queue index end: send the gairaion
// they spell, or leave them to be decided one by one.
static void close_group(uint8_t end) {
    grp         = false;
    int8_t from = after_p();
    if (from < 0 || from >= end) return;
    char r[12];
    if (!gairai_of((uint8_t)from, end, r)) return;
    if (prefix != PRE_P && prefix != PRE_PC) {
        // Send the keys before P and take P as the prefix.
        uint8_t before = qlen;
        run_queue(P_P);
        if (prefix != PRE_P) return;
        end -= before - qlen;
        from = 0;
    }
    for (uint8_t n = end - (uint8_t)from; n; n--) {
        keys[queue[from]].used = keys[queue[from]].down;
        queue_drop((uint8_t)from);
        strokes++;
    }
    prefix = PRE_NONE;
    npcons = 0;
    send(r, NULL);
}

// The key at the end of the queue went down: open the chord when it is a
// vowel after P and held consonant keys, or close it when the key is no part
// of it.
static void press_group(uint16_t time) {
    uint8_t p = queue[qlen - 1];
    if (grp) {
        if (in_vowel_chord(p)) {
            grp_since = time;
        } else {
            close_group(qlen - 1);
        }
        return;
    }
    if (!is_vowel(onchoku_letter[p])) return;
    int8_t from = after_p();
    uint8_t nc = qlen - 1 - (uint8_t)from + (prefix == PRE_PC ? npcons : 0);
    if (from < 0 || nc < 1 || nc > 2) return;
    for (uint8_t i = (uint8_t)from; i < qlen - 1; i++) {
        char c = letter(queue[i]);
        if (!c || is_vowel(c) || !keys[queue[i]].down) return;
    }
    grp       = true;
    grp_since = time;
}


// Keys a and b are consonants of a cluster, pressed within ng_mark_gap_ms.
static bool cluster_pair(uint8_t a, uint8_t b) {
    char x = letter(a), y = letter(b);
    if (!x || !y || is_vowel(x) || is_vowel(y) || !is_cluster(x, y)) return false;
    return (uint16_t)(keys[b].t_down - keys[a].t_down) <= ng_mark_gap_ms;
}

// Keys whose front face is や, ゆ, よ, う or お.
static bool is_youon_key(uint8_t k) {
    const char *f = front_face[k];
    return is_y(f) || is_uo(f);
}

// The kana key k gives after prefix p, as far as the i row goes.
static const char *kana_after(prefix_t p, uint8_t k) {
    const char *f = front_face[k], *b = back_face[k];
    switch (p) {
        case PRE_NONE: return is_i_row(f) ? f : is_i_row(b) ? b : f;
        case PRE_L: return voiced(f) ? voiced(f) : voiced(b) ? voiced(b) : f;
        case PRE_D:
        case PRE_K: return is_left(k) != (p == PRE_D) ? b : NULL;
        case PRE_DD:
        case PRE_KK: return b;
        case PRE_P: return half_voiced(f) ? half_voiced(f) : half_voiced(b) ? half_voiced(b) : NULL;
        default: return NULL;
    }
}

// Key k of や, ゆ, よ, う or お waits for a kana of the i row typed just after
// it: it is not small already, and nothing before it changes it.
static bool youon_waits(uint8_t k) {
    if (!ng_youon_gap_ms || !is_youon_key(k)) return false;
    if (prefix == PRE_LL || prefix == PRE_P || prefix == PRE_PC || prefix == PRE_TOKU) return false;
    if (is_i_row(last) && (uint16_t)(keys[k].t_down - last_at) <= ng_youon_gap_ms) return false;
    return true;
}

// A key with the kana of the i row only on its back face, with no prefix,
// waits for や, ゆ, よ, う or お typed just after it: then it gives that kana
// with no D or K, as H and Z together for ひゃ.
static bool i_back_waits(uint8_t k) {
    if (!ng_youon_gap_ms || is_prefix(k)) return false;
    if (prefix == PRE_LL || prefix == PRE_PC || prefix == PRE_TOKU) return false;
    for (uint8_t i = 0; i < qlen && queue[i] != k; i++) {
        if (is_prefix(queue[i])) return is_i_row(front_face[k]) || is_i_row(back_face[k]);
    }
    return is_i_row(kana_after(prefix, k));
}

// F and G together turn the IME off and H and J turn it on, like the fg and
// hj combos of TK on-choku. R and T together type ! and Y and U type ?, so
// that one hand types them. These keys wait up to ng_mark_gap_ms for each
// other, and a pair is a chord only when held together for ng_overlap_pct of
// the press of the second key, so that a roll as んな or なお、 stays kana.
static bool is_ime_key(uint8_t k) { return k == P_F || k == P_G || k == P_H || k == P_J || k == P_R || k == P_T || k == P_Y || k == P_U; }

static bool ime_waits(uint8_t k) {
    if (!ng_mark_gap_ms || prefix != PRE_NONE || !is_ime_key(k)) return false;
    for (uint8_t i = 0; i < qlen && queue[i] != k; i++) {
        if (is_prefix(queue[i])) return false;
    }
    return true;
}

static bool chord_waits(uint8_t k) { return youon_waits(k) || i_back_waits(k) || ime_waits(k); }

// The chord at the head of the queue: 1 for IME off, 2 for IME on, 3 for !,
// 4 for ?, else 0.
static uint8_t ime_pair(void) {
    if (qlen < 2 || prefix != PRE_NONE) return 0;
    uint8_t a = queue[0], b = queue[1];
    if ((uint16_t)(keys[b].t_down - keys[a].t_down) > ng_mark_gap_ms) return 0;
    if ((a == P_F && b == P_G) || (a == P_G && b == P_F)) return 1;
    if ((a == P_H && b == P_J) || (a == P_J && b == P_H)) return 2;
    if ((a == P_R && b == P_T) || (a == P_T && b == P_R)) return 3;
    if ((a == P_Y && b == P_U) || (a == P_U && b == P_Y)) return 4;
    return 0;
}

enum { OV_WAIT, OV_CHORD, OV_ROLL };

// Whether keys a and b, b pressed second, were held together: decided when
// b is released, or when a is released after b went down.
static uint8_t overlap_of(uint8_t a, uint8_t b, bool force) {
    const sqkey_t *f = &keys[a], *s = &keys[b];
    if (!f->down && (int16_t)(f->t_up - s->t_down) <= 0) return OV_ROLL;
    if (!s->down && (f->down || (int16_t)(f->t_up - s->t_up) >= 0)) return OV_CHORD;
    if (s->down && !force) return OV_WAIT;
    if (f->down) return OV_CHORD;
    uint16_t ov = f->t_up - s->t_down, d2 = (s->down ? last_event : s->t_up) - s->t_down;
    return (uint32_t)ov * 100 >= (uint32_t)ng_overlap_pct * d2 ? OV_CHORD : OV_ROLL;
}

static bool ime_undecided(void) { return ime_pair() && overlap_of(queue[0], queue[1], false) == OV_WAIT; }

static bool within_gap(uint8_t a, uint8_t b) { return (uint16_t)(keys[b].t_down - keys[a].t_down) <= ng_youon_gap_ms; }

// The kana of the i row of key k, from its back face when only that is one.
static void step_i_row(uint8_t k) {
    if (prefix == PRE_NONE && !is_i_row(front_face[k]) && is_i_row(back_face[k])) prefix = is_left(k) ? PRE_K : PRE_D;
    step(k);
}

// The first two keys in the queue are a youon chord: 1 when や, ゆ, よ, う or
// お went down first, 2 when the kana of the i row did, else 0.
static uint8_t youon_pair(void) {
    if (qlen < 2) return 0;
    uint8_t a = queue[0], b = queue[1];
    if (!within_gap(a, b)) return 0;
    if (youon_waits(a) && !is_prefix(b) && is_i_row(kana_after(prefix, b))) return 1;
    if (i_back_waits(a) && is_youon_key(b)) return 2;
    return 0;
}

// Decide the queue up to and including pos, or all of it when pos is NG_KEYS.
static void run_queue(uint8_t pos) {
    while (qlen) {
        if (prefix == PRE_P && qlen >= 2 && cluster_pair(queue[0], queue[1])) {
            // Two consonant keys pressed together after P, as H and U for kw,
            // are the consonants of a gairaion even when the first has a half
            // dakuten.
            uint8_t a = queue[0], b = queue[1];
            pcons[0]  = letter(a);
            pcons[1]  = letter(b);
            keys[a].used = keys[a].down;
            keys[b].used = keys[b].down;
            npcons    = 2;
            prefix    = PRE_PC;
            queue_drop(0);
            queue_drop(0);
            strokes += 2;
            if (a == pos || b == pos) return;
            continue;
        }
        uint8_t ime = ime_pair();
        if (ime) {
            uint8_t st = overlap_of(queue[0], queue[1], pos != queue[0] && pos != queue[1]);
            if (st == OV_WAIT) return;
            if (st == OV_CHORD) {
                uint8_t a = queue[0], b = queue[1];
                keys[a].used = keys[a].down;
                keys[b].used = keys[b].down;
                queue_drop(0);
                queue_drop(0);
                if (ime >= 3) {
                    // The back faces of T and Y, as K→T and D→Y.
                    prefix = ime == 3 ? PRE_K : PRE_D;
                    step(ime == 3 ? P_T : P_Y);
                } else {
                    flush_pend();
                    flush_ltu();
                    ng_ime(ime == 2);
                    last = NULL;
                }
                if (a == pos || b == pos) return;
                continue;
            }
        }
        uint8_t pair = youon_pair();
        if (pair) {
            // The kana of the i row goes first, then や, ゆ, よ, う or お.
            uint8_t a = queue[0], b = queue[1];
            queue_drop(0);
            queue_drop(0);
            capture = true;
            step_i_row(pair == 1 ? b : a);
            capture = false;
            step(pair == 1 ? a : b);
            flush_pend();
            if (a == pos || b == pos) return;
            continue;
        }
        uint8_t k = queue[0];
        queue_drop(0);
        step(k);
        if (k == pos) return;
    }
}

static bool chord_pending(void);

// A tap-hold key is down or not decided yet, so keys after it may be typed
// with its modifier.
static bool tap_hold_pending(void) {
    for (uint8_t p = 0; p < NG_KEYS; p++) {
        if (((keys[p].down && !keys[p].used) || keys[p].live) && ng_is_tap_hold(p)) return true;
    }
    return false;
}

void sq_press(uint8_t pos, uint16_t time) {
    if (pos >= NG_KEYS) return;
    if (keys[pos].live) {
        int8_t i = queue_index(pos);
        if (i >= 0) queue_drop((uint8_t)i);
    }
    last_event       = time;
    keys[pos].down   = true;
    keys[pos].live   = true;
    keys[pos].used   = false;
    keys[pos].t_down = time;
    queue[qlen++]    = pos;
    sent_in_call     = false;
    press_group(time);
    // A key that is no prefix and no tap-hold key is decided as it goes
    // down, with the keys before it, unless a tap-hold key may make it a
    // shortcut or P waits for a gairaion chord.
    if (!grp && !is_prefix(pos) && !tap_hold_pending() && !chord_pending() && (!chord_waits(pos) || youon_pair() || (ime_pair() && !ime_undecided()))) run_queue(pos);
}

void sq_tick(uint16_t time) {
    if ((prefix != PRE_NONE || bracket_prefix) && !qlen && ng_prefix_timeout_ms && (uint16_t)(time - last_event) > ng_prefix_timeout_ms) {
        bool down = false;
        for (uint8_t p = 0; p < NG_KEYS; p++) down |= keys[p].down;
        if (!down) {
            prefix         = PRE_NONE;
            npcons         = 0;
            bracket_prefix = 0;
            small_back     = false;
            drop_strokes(0);
        }
    }
    // や, ゆ, よ, う or お left waiting with no kana of the i row after it.
    if (qlen && !grp && !chord_pending() && !ime_undecided()) {
        uint8_t y = queue[qlen - 1];
        if (keys[y].live && chord_waits(y) && (uint16_t)(time - keys[y].t_down) > ng_youon_gap_ms) {
            bool hold = false;
            for (uint8_t p = 0; p < NG_KEYS; p++) {
                if (((keys[p].down && !keys[p].used) || (keys[p].live && p != y)) && ng_is_tap_hold(p)) hold = true;
            }
            if (!hold) {
                sent_in_call = false;
                run_queue(y);
            }
        }
    }
    if (!grp || (uint16_t)(time - grp_since) <= ng_mark_gap_ms) return;
    sent_in_call = false;
    close_group(qlen);
}

void sq_release(uint8_t pos, uint16_t time) {
    last_event = time;
    if (pos >= NG_KEYS) return;
    keys[pos].down = false;
    keys[pos].used = false;
    keys[pos].t_up = time;
    sent_in_call   = false;
    if (grp) {
        // A consonant key let go after the vowel leaves the gairaion open.
        int8_t from = after_p(), i = queue_index(pos);
        bool   held = from >= 0 && i >= from;
        bool   vowel = false;
        for (int8_t j = from; held && j < qlen; j++) {
            if (!is_vowel(onchoku_letter[queue[j]])) continue;
            vowel = true;
            if (j <= i) held = false;
            break;
        }
        if (held && vowel) return;
        close_group(qlen);
    }
    if (keys[pos].live && !(qlen == 1 && chord_waits(pos) && (uint16_t)(time - keys[pos].t_down) <= ng_youon_gap_ms)) run_queue(pos);
}

void sq_flush(uint16_t time) {
    (void)time;
    sent_in_call = false;
    if (grp) close_group(qlen);
    run_queue(NG_KEYS);
    flush_pend();
    flush_ltu();
    prefix = PRE_NONE;
    drop_strokes(0);
    last = NULL;
}

bool sq_drop_prefix(uint16_t time) {
    (void)time;
    sent_in_call = false;
    grp          = false;
    run_queue(NG_KEYS);
    flush_pend();
    flush_ltu();
    bool had = prefix != PRE_NONE;
    prefix   = PRE_NONE;
    // Del is not sent when it drops a prefix, so it counts with the next kana.
    drop_strokes(had ? 1 : 0);
    last = NULL;
    return had;
}

bool sq_pending(void) { return qlen || prefix != PRE_NONE || last; }

// A gairaion may be on its way: P is decided, or waits in the queue.
static bool chord_pending(void) { return prefix == PRE_P || prefix == PRE_PC || queue_index(P_P) >= 0; }

bool sq_chord_pending(void) { return chord_pending(); }

// Only keys from P on make the gairaion chord. A key held from before P, as V
// held for Shift, keeps its own tap-hold.
static bool from_p(uint8_t k) { return (int16_t)(keys[k].t_down - keys[P_P].t_down) >= 0; }

bool sq_can_chord(uint8_t a, uint8_t b) { return a < NG_KEYS && b < NG_KEYS && a != b && chord_pending() && from_p(a) && from_p(b); }

bool sq_mark_chord(uint8_t a, uint8_t b, uint16_t time) {
    (void)time;
    if (a >= NG_KEYS || b >= NG_KEYS || !keys[a].live || !keys[b].live) return false;
    return sq_can_chord(a, b);
}

bool sq_down(uint8_t pos) { return pos < NG_KEYS && keys[pos].down; }

bool sq_used(uint8_t pos) { return pos < NG_KEYS && keys[pos].used; }

uint16_t sq_down_ms(uint8_t pos, uint16_t time) { return pos < NG_KEYS ? (uint16_t)(time - keys[pos].t_down) : 0; }

void sq_cancel(uint8_t pos) {
    if (pos >= NG_KEYS || !keys[pos].live) return;
    queue_drop((uint8_t)queue_index(pos));
}

void sq_forget(uint8_t pos) {
    sq_cancel(pos);
    if (pos < NG_KEYS) keys[pos].down = false;
}

void sq_reset(void) {
    memset(keys, 0, sizeof(keys));
    qlen    = 0;
    prefix  = PRE_NONE;
    strokes = 0;
    carry   = 0;
    last    = NULL;
    bracket_prefix = 0;
    small_back     = false;
    grp            = false;
    ltu            = false;
    pend_i         = NULL;
    capture        = false;
}

char sq_take_bracket_prefix(void) {
    char c         = bracket_prefix;
    bracket_prefix = 0;
    if (prefix == PRE_TOKU) prefix = PRE_NONE;
    return c;
}
