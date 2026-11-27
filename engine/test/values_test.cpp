// The guitar engine's values on the Mac: gtr_values.h as the pack compiles it (knob words, presets, the orange knob's
// walk, the member's text and its reading back, guitar 1's member).
//
//   cd engine/test && clang++ -std=c++11 -O1 -I .. values_test.cpp -o /tmp/vt && /tmp/vt
//
// Prints each group's checks and failures; answers 1 when any check failed. A mutation (engine/test/README: a broken
// copy of gtr_values.h in a folder of its own, -I that folder first) must make it fail.
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <initializer_list>
#include "gtr_values.h"

static long checks, failed;
static void ok(bool c, const char* what, int a = 0, int b = 0, int c2 = 0) {
    ++checks;
    if (!c) { ++failed; if (failed < 40) printf("FAIL %s (%d %d %d)\n", what, a, b, c2); }
}

// An independent reading of the walk, by its rules: one preset a detent; at the top (butter) further back stays; a spin
// (several detents in one frame) stops at raw; te amp only by one detent from raw; from none the first detent is butter.
static int walk_rule(int from, int steps) {
    if (steps == 0) return -1;
    if (from < 0) {
        int to = steps > 0 ? steps - 1 : 0;
        if (to > 11) to = 11;
        return to;
    }
    if (from == 11 && steps > 0) return 12;                 // raw: any detent on is te amp
    int to = from + steps;
    if (to < 0) to = 0;
    if (to > 11) to = 11;
    return to == from ? -1 : to;
}

static unsigned rnd_state = 12345;
static unsigned rnd() { rnd_state = rnd_state * 1103515245u + 12345u; return rnd_state >> 8; }

static bool same_slot(const Slot& a, const Slot& b) {
    if (a.on != b.on || a.input != b.input || a.lowcut != b.lowcut || a.quack != b.quack || a.trim != b.trim ||
        a.level != b.level || a.has_te != b.has_te || a.has_k != b.has_k || a.p != b.p) return false;
    for (int i = 0; i < 8; ++i) {
        if (a.has_te && (a.te[i] & 0x7fff) != (b.te[i] & 0x7fff)) return false;
        if (a.has_k && (a.k[i] & 0x7fff) != (b.k[i] & 0x7fff)) return false;
    }
    return true;
}

// The text as another writer might give it back: spaces after ':' and ',', and the members in another order.
static void respace(const char* in, char* out) {
    while (*in) { *out++ = *in; if (*in == ':' || *in == ',') *out++ = ' '; ++in; }
    *out = 0;
}

int main() {
    long c0;
    // ---- words: 0..100 and lists survive a word
    c0 = checks;
    for (int v = 0; v <= 100; ++v) ok(v100((int)w100(v)) == v, "v100(w100(v)) == v", v);
    for (int n : {(int)GTR_MODES, (int)GTR_MODEL_COUNT}) for (int i = 0; i < n; ++i) ok(vlist((int)wlist(i, n), n) == i, "vlist(wlist(i)) == i", i, n);
    for (int v = 0; v <= 100; ++v) ok((w100(v) >> 16) <= 32767 && (w100(v) & 0xffff) == 0, "w100 in range", v);
    for (unsigned k = 0; k <= 32767; ++k) { const int w = (int)(k << 16); ok(v100(w) >= 0 && v100(w) <= 100, "v100 range", (int)k); ok(vlist(w, 12) >= 0 && vlist(w, 12) < 12, "vlist range", (int)k); }
    // a value the page's turn steps to (w100 of v100 + 1) is the next value
    for (int v = 0; v < 100; ++v) ok(v100((int)w100(v100((int)w100(v)) + 1)) == v + 1, "a step up is one", v);
    printf("words: %ld checks\n", checks - c0);

    // ---- presets: each one's words are that preset, and no other; a changed value is none
    c0 = checks;
    for (int i = 0; i < GTR_PRESETS; ++i) {
        u32 w[8]; preset_words(i, w);
        ok(preset_of(w, GTR_PRESET[i].v[8], GTR_PRESET[i].v[9]) == i, "preset_of(preset_words(i)) == i", i);
        for (int j = 0; j < GTR_PRESETS; ++j) if (j != i) {
            int same = 1; for (int k = 0; k < 10; ++k) same &= GTR_PRESET[i].v[k] == GTR_PRESET[j].v[k];
            ok(!same, "presets differ", i, j);
        }
        ok(preset_of(w, GTR_PRESET[i].v[8] + 5, GTR_PRESET[i].v[9]) == -1, "low cut moved: edited", i);
        ok(preset_of(w, GTR_PRESET[i].v[8], GTR_PRESET[i].v[9] + 1) == -1 || GTR_PRESET[i].v[9] == 100, "quack moved: edited", i);
        for (int k = 0; k < 8; ++k) {                       // each knob a step either way: edited
            for (int d : {-1, 1}) {
                u32 x[8]; memcpy(x, w, sizeof x);
                if (k == 4) { const int m = vlist((int)x[4], GTR_MODEL_COUNT) + d; if (m < 0 || m >= GTR_MODEL_COUNT) continue; x[4] = wlist(m, GTR_MODEL_COUNT); }
                else if (k == 7) { const int m = vlist((int)x[7], GTR_MODES) + d; if (m < 0 || m >= GTR_MODES) continue; x[7] = wlist(m, GTR_MODES); }
                else { const int v = v100((int)x[k]) + d; if (v < 0 || v > 100) continue; x[k] = w100(v); }
                ok(preset_of(x, GTR_PRESET[i].v[8], GTR_PRESET[i].v[9]) != i, "a knob moved: not the preset", i, k, d);
            }
        }
        // the preset's values as the page shows them (body model tone air squeeze warm space mode)
        ok(v100((int)w[0]) == GTR_PRESET[i].v[0] && vlist((int)w[4], GTR_MODEL_COUNT) == GTR_PRESET[i].v[1] && v100((int)w[1]) == GTR_PRESET[i].v[2] &&
           v100((int)w[5]) == GTR_PRESET[i].v[3] && v100((int)w[2]) == GTR_PRESET[i].v[4] && v100((int)w[6]) == GTR_PRESET[i].v[5] &&
           v100((int)w[3]) == GTR_PRESET[i].v[6] && vlist((int)w[7], GTR_MODES) == GTR_PRESET[i].v[7], "the words show the preset's values", i);
    }
    // TE's own amp words (the owner's sound of 2026-11-26) are no preset
    { const u32 te[8] = {28016u << 16, 16896u << 16, 16547u << 16, 0, 0, 0, 0, 0}; ok(preset_of(te, 40, 55) == -1 && preset_of(te, 70, 55) == -1, "TE's words are no preset"); }
    printf("presets: %ld checks\n", checks - c0);

    // ---- the walk: every place and every count of detents a frame can bring
    c0 = checks;
    for (int from = -1; from < GTR_PRESETS; ++from)
        for (int steps = -40; steps <= 40; ++steps) {
            const int to = preset_walk(from, steps), want = walk_rule(from, steps);
            ok(to == want, "preset_walk == the rules", from, steps, to);
            ok(to >= -1 && to <= GTR_PRESETS, "walk in range", from, steps, to);
        }
    // a slow turn, one detent at a time, from butter to te amp and back: every preset in order
    { int at = 0, n = 0; while (at < GTR_PRESETS) { const int to = preset_walk(at, 1); ok(to == at + 1, "one detent on", at, to); at = to; ++n; } ok(n == 12, "twelve detents from butter to te amp", n); }
    { int at = 11, n = 0; for (;;) { const int to = preset_walk(at, -1); if (to < 0) break; ok(to == at - 1, "one detent back", at, to); at = to; ++n; } ok(at == 0 && n == 11, "back to butter in eleven", at, n); }
    // a fast spin forward stops at raw; one detent more is te amp
    ok(preset_walk(0, 30) == 11 && preset_walk(5, 8) == 11 && preset_walk(11, 1) == 12 && preset_walk(11, 9) == 12, "a spin stops at raw");
    ok(preset_walk(0, -1) == -1 && preset_walk(0, -9) == -1 && preset_walk(-1, -1) == 0 && preset_walk(-1, 1) == 0, "the top and none");
    printf("walk: %ld checks\n", checks - c0);

    // ---- the member: text and back, as written and as another writer gives it
    c0 = checks;
    size_t longest = 0;
    for (int t = 0; t < 200000; ++t) {
        Slot s; slot_defaults(&s);
        s.on = rnd() & 1; s.input = rnd() % 4; s.lowcut = 40 + 5 * (int)(rnd() % 25); s.quack = rnd() % 101;
        s.trim = -12 + (int)(rnd() % 37); s.level = -12 + (int)(rnd() % 19); s.has_te = (rnd() & 3) != 0; s.has_k = (rnd() & 3) != 0;
        s.p = (int)(rnd() % 13) - 1;
        for (int i = 0; i < 8; ++i) { s.te[i] = t < 4 ? (t & 1 ? 32767 : 0) : rnd() % 32768; s.k[i] = t < 4 ? (t & 2 ? 32767 : 0) : rnd() % 32768; }
        char text[GTR_TEXT_ROOM + 64], spaced[2 * GTR_TEXT_ROOM];
        slot_text(&s, text);
        const size_t len = strlen(text);
        if (len > longest) longest = len;
        ok(len < GTR_TEXT_ROOM, "the text fits its room", (int)len);
        Slot r; slot_parse(&r, text);
        s.version = 2;
        ok(same_slot(s, r), "slot_parse(slot_text(s)) == s", t);
        respace(text, spaced);
        Slot r2; slot_parse(&r2, spaced);
        ok(same_slot(s, r2), "read back with spaces", t);
    }
    // members in another order (the base gives them in the order of their names, which slot_text writes; any order reads)
    {
        Slot r; slot_parse(&r, "{\"v\":2,\"trim\":3,\"te\":[1,2,3,4,5,6,7,8],\"quack\":40,\"p\":4,\"on\":1,\"level\":-2,\"k\":[9,10,11,12,13,14,15,16],\"in\":2,\"cut\":95}");
        ok(r.on == 1 && r.trim == 3 && r.quack == 40 && r.p == 4 && r.level == -2 && r.input == 2 && r.lowcut == 95 && r.has_k && r.has_te && r.k[7] == 16 && r.te[0] == 1, "members in any order");
    }
    // guitar 1's member (the owner's sound on 2026-11-26): on, no values of its own, no preset
    {
        Slot r; slot_parse(&r, "{\"cut\":40,\"in\":0,\"level\":0,\"on\":1,\"quack\":55,\"te\":[28016,16896,16547,0,0,0,0,0],\"trim\":0,\"v\":1}");
        ok(r.on == 1 && r.has_k == 0 && r.p == -1 && r.has_te == 1 && r.te[0] == 28016 && r.lowcut == 40 && r.version == 1, "guitar 1's member");
        Slot q; slot_parse(&q, "{\"cut\":70,\"in\":0,\"level\":0,\"on\":1,\"quack\":55,\"trim\":0,\"v\":1}");      // guitar 1's sound files
        ok(q.on == 1 && q.has_k == 0 && q.has_te == 0 && q.p == -1, "guitar 1's sound file");
        Slot z; slot_parse(&z, "{\"k\":[1,2,3,4,5,6,7,8],\"on\":1,\"p\":3,\"v\":1}");          // version 1 never carries values
        ok(z.on == 1 && z.has_k == 0 && z.p == -1, "a version 1 member's k and p are not taken");
    }
    // what is none of ours: another version, no version, not an object, a list cut short
    {
        Slot r; slot_parse(&r, "{\"on\":1,\"v\":3}"); ok(r.on == 0, "version 3: none of ours");
        slot_parse(&r, "{\"on\":1}"); ok(r.on == 0, "no version: none of ours");
        slot_parse(&r, ""); ok(r.on == 0, "empty: none");
        slot_parse(&r, "{\"on\":1,\"k\":[1,2,3],\"v\":2}"); ok(r.on == 1 && r.has_k == 0, "a list cut short is no values");
        slot_parse(&r, "{\"on\":1,\"cut\":999,\"quack\":-5,\"trim\":99,\"level\":-99,\"in\":7,\"p\":40,\"v\":2}");
        ok(r.lowcut == 160 && r.quack == 0 && r.trim == 24 && r.level == -12 && r.input == 3 && r.p == -1, "values held to their ranges");
        slot_parse(&r, "{\"on\":1,\"k\":[99999,-4,0,0,0,0,0,0],\"v\":2}"); ok(r.has_k && r.k[0] == 32767 && r.k[1] == 0, "list values held to 0..32767");
        slot_parse(&r, "{\"on\":1,\"v\":2"); ok(r.on == 1, "an unclosed object still reads");
        slot_parse(&r, "{\"on"); ok(r.on == 0, "a text cut in a name");
    }
    printf("member: %ld checks, the longest text %zu bytes (room %d)\n", checks - c0, longest, (int)GTR_TEXT_ROOM);

    printf("%ld checks, %ld failed\n", checks, failed);
    return failed ? 1 : 0;
}
