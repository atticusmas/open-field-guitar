// guitar: the values of a sound that plays the engine, as words and as text. Pure functions, no firmware word: the
// pack (guitar.cpp, guitar_page.h) and the Mac's host test (engine/test/values_test.cpp) compile the same code.
//
// Where the engine's values live (v2). TE keeps a sound's eight knob values in its own document of the sound, and puts
// them into the knob words (0x119035e0 + 32 slot) when it loads the sound. TE writes its files (synth_slots.json, a
// saved preset) from that document, never from the knob words: values a pack writes into the knob words last until the
// next load (a restart, a preset loaded) and are then TE's again (seen in the emulator, 2026-11-26: research/guitar-
// engine/design.md, section 15). So the engine keeps its eight values in its own member of the sound, `k`, and puts
// them into the knob words itself at every load; TE's document keeps TE's own words throughout, which `te` remembers
// too, so "te amp" and a unit without the pack play TE's amp as it was.
//
// The member, guitar_engine, version 2 (the base keeps it in its own store for each slot and writes it into a saved
// preset; members in the order of their names):
//   {"cut":70,"in":0,"k":[8 values],"level":0,"on":1,"p":0,"quack":55,"te":[8 values],"trim":0,"v":2}
//   on     1: the engine plays this sound
//   k      the engine's eight values, 0..32767 (BODY, TONE, SQUEEZE, SPACE, MODEL, AIR, WARM, MODE)
//   p      the preset last loaded, 0..11, -1 for none: the list's place
//   te     TE's own eight values from before the switch, given back by "te amp"
//   cut, in, trim, level, quack: the second page (LOW CUT Hz, INPUT 0 auto 1 left 2 right 3 sum, dB, dB, 0..100)
// Version 1 (guitar 1) had no `k` and no `p`: read as on with no values of its own (guitar.cpp decides what plays).
#ifndef GTR_VALUES_H
#define GTR_VALUES_H
#include "gtr_consts.h"

#ifndef GTR_VALUES_TYPES
typedef unsigned int u32;
#endif
#ifdef __bfin__
#define GTR_SMALL __attribute__((optimize("Os"), noinline))      // the display thread's: compiled for size
#else
#define GTR_SMALL
#endif

// ------------------------------------------------------------------------------------------------ words and values
// A knob word holds its value (0..32767) in its high half. 0..100 and a list's index (n entries) as the page shows them.
static inline int v100(int w) { u32 k = (u32)w >> 16; if (k > 32767) k = w < 0 ? 0 : 32767; int v = (int)((k * 101) >> 15); return v > 100 ? 100 : v; }
static inline int vlist(int w, int n) { u32 k = (u32)w >> 16; if (k > 32767) k = w < 0 ? 0 : 32767; int v = (int)((k * (u32)n) >> 15); return v >= n ? n - 1 : v; }
static inline u32 w100(int v) { return (u32)((v * 21474836) >> 16) << 16; }                  // 0..100 -> a word
static inline u32 wlist(int i, int n) { return (u32)(((2 * i + 1) * (32768 / (2 * n))) + 1) << 16; }

enum { GTR_MODEL_COUNT = GTR_MODELS + GTR_LEARNED };

// A preset's eight knob words.
GTR_SMALL static void preset_words(int which, u32* w) {
    const GtrPreset* p = &GTR_PRESET[which];
    w[0] = w100(p->v[0]); w[1] = w100(p->v[2]); w[2] = w100(p->v[4]); w[3] = w100(p->v[6]);
    w[4] = wlist(p->v[1], GTR_MODEL_COUNT); w[5] = w100(p->v[3]); w[6] = w100(p->v[5]); w[7] = wlist(p->v[7], GTR_MODES);
}

// The preset the words and the second page's low cut and quack are, exactly as the page shows them, or -1.
GTR_SMALL static int preset_of(const u32* w, int lowcut, int quack) {
    int v[10];
    v[0] = v100((int)w[0]); v[1] = vlist((int)w[4], GTR_MODEL_COUNT); v[2] = v100((int)w[1]); v[3] = v100((int)w[5]);
    v[4] = v100((int)w[2]); v[5] = v100((int)w[6]); v[6] = v100((int)w[3]); v[7] = vlist((int)w[7], GTR_MODES);
    v[8] = lowcut; v[9] = quack;
    for (int i = 0; i < GTR_PRESETS; ++i) {
        int k = 0;
        while (k < 10 && GTR_PRESET[i].v[k] == v[k]) ++k;
        if (k == 10) return i;
    }
    return -1;
}

// The orange knob on the presets: where `steps` detents from `from` (a preset, or -1 for none) lead. Answers the preset
// to load (0..11), GTR_PRESETS for "te amp" (the list's last entry, one detent past raw: a spin stops at raw first), or
// -1 for no move (the list's top, or raw's end within one spin). From none, the first detent either way is butter.
static int preset_walk(int from, int steps) {
    if (!steps) return -1;
    int to;
    if (from < 0) to = steps > 0 ? steps - 1 : 0;
    else to = from + steps;
    if (to < 0) to = 0;
    if (to > GTR_PRESETS) to = GTR_PRESETS;
    if (to == GTR_PRESETS && from != GTR_PRESETS - 1) to = GTR_PRESETS - 1;
    return to == from ? -1 : to;
}

// ------------------------------------------------------------------------------------------------ the member
struct Slot { int on, input, lowcut, quack, trim, level, has_te, has_k, p, version; u32 te[8]; u32 k[8]; };

GTR_SMALL static void slot_defaults(Slot* s) {
    s->on = 0; s->input = 0; s->lowcut = 70; s->quack = 55; s->trim = 0; s->level = 0; s->has_te = 0; s->has_k = 0;
    s->p = -1; s->version = 0;
    for (int i = 0; i < 8; ++i) s->te[i] = s->k[i] = 0;
}

GTR_SMALL static char* put_int(char* o, int v) {
    char b[12]; int n = 0; u32 u = v < 0 ? (u32)-v : (u32)v;
    if (v < 0) *o++ = '-';
    do { const u32 q = (u * 52429u) >> 19; b[n++] = (char)('0' + (u - 10 * q)); u = q; } while (u && n < 11);   // u < 81920
    while (n) *o++ = b[--n];
    return o;
}
static char* put_key(char* o, const char* k) { *o++ = '"'; while (*k) *o++ = *k++; *o++ = '"'; *o++ = ':'; return o; }
GTR_SMALL static char* put_list(char* o, const u32* l) {
    *o++ = '[';
    for (int k = 0; k < 8; ++k) { o = put_int(o, (int)(l[k] & 0x7fffu)); *o++ = k < 7 ? ',' : ']'; }
    *o++ = ',';
    return o;
}
// The member's text (at most about 190 bytes; GTR_TEXT_ROOM is what the pack gives it).
enum { GTR_TEXT_ROOM = 320 };
GTR_SMALL static void slot_text(const Slot* s, char* o) {
    *o++ = '{';
    o = put_key(o, "cut"); o = put_int(o, s->lowcut); *o++ = ',';
    o = put_key(o, "in"); o = put_int(o, s->input); *o++ = ',';
    if (s->has_k) { o = put_key(o, "k"); o = put_list(o, s->k); }
    o = put_key(o, "level"); o = put_int(o, s->level); *o++ = ',';
    o = put_key(o, "on"); o = put_int(o, s->on); *o++ = ',';
    o = put_key(o, "p"); o = put_int(o, s->p); *o++ = ',';
    o = put_key(o, "quack"); o = put_int(o, s->quack); *o++ = ',';
    if (s->has_te) { o = put_key(o, "te"); o = put_list(o, s->te); }
    o = put_key(o, "trim"); o = put_int(o, s->trim); *o++ = ',';
    o = put_key(o, "v"); o = put_int(o, 2); *o++ = '}'; *o = 0;
}

GTR_SMALL static const char* get_int(const char* p, int* v) {
    while (*p == ' ') ++p;
    int neg = 0; if (*p == '-') { neg = 1; ++p; }
    int x = 0, any = 0; while (*p >= '0' && *p <= '9') { if (x < 100000000) x = x * 10 + (*p - '0'); ++p; any = 1; }
    *v = any ? (neg ? -x : x) : 0;
    return p;
}
static int key_is(const char* p, const char* k) { while (*k) if (*p++ != *k++) return 0; return *p == '"'; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
// A list of eight values; 1 when all eight were there.
GTR_SMALL static const char* get_list(const char* v, u32* out, int* whole) {
    int x, n = 0;
    ++v;                                                  // past '['
    for (int i = 0; i < 8; ++i) {
        while (*v == ' ') ++v;
        if (*v == ']' || !*v) break;
        v = get_int(v, &x); out[i] = (u32)clampi(x, 0, 32767); ++n;
        while (*v == ' ' || *v == ',') ++v;
    }
    *whole = n == 8;
    return v;
}
// The member read back: version 1 and 2 are ours; any other form is taken as none of ours (the sound plays TE's amp).
GTR_SMALL static void slot_parse(Slot* s, const char* t) {
    slot_defaults(s);
    int version = 0, has_p = 0;
    for (const char* p = t; *p; ++p) {
        if (*p != '"') continue;
        const char* k = p + 1;
        const char* e = k; while (*e && *e != '"') ++e;
        if (!*e) break;
        const char* v = e + 1; while (*v == ' ' || *v == ':') ++v;
        int x;
        if (key_is(k, "te") && *v == '[') { int whole; get_list(v, s->te, &whole); s->has_te = whole; }
        else if (key_is(k, "k") && *v == '[') { int whole; get_list(v, s->k, &whole); s->has_k = whole; }
        else if (key_is(k, "cut")) { get_int(v, &x); s->lowcut = clampi(x, 40, 160); }
        else if (key_is(k, "in")) { get_int(v, &x); s->input = clampi(x, 0, 3); }
        else if (key_is(k, "level")) { get_int(v, &x); s->level = clampi(x, -12, 6); }
        else if (key_is(k, "on")) { get_int(v, &x); s->on = x != 0; }
        else if (key_is(k, "p")) { get_int(v, &x); s->p = x >= 0 && x < GTR_PRESETS ? x : -1; has_p = 1; }
        else if (key_is(k, "quack")) { get_int(v, &x); s->quack = clampi(x, 0, 100); }
        else if (key_is(k, "trim")) { get_int(v, &x); s->trim = clampi(x, -12, 24); }
        else if (key_is(k, "v")) { get_int(v, &x); version = x; }
        p = e;
    }
    if (version != 1 && version != 2) { slot_defaults(s); return; }
    s->version = version;
    if (version == 1) { s->has_k = 0; s->p = -1; }        // guitar 1's member: no values of the engine's own
    else if (!has_p) s->p = -1;
}

#endif
