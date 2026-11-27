// The biquad at full scale: a hot input must never leave a filter ringing on its own. Each preset's low cut (40 Hz, the
// lowest, and 160 Hz) and every model's body sections get a full-scale square wave for a second (its edges jump by twice
// full scale, so a high-pass's output passes full scale), then two seconds of silence. After the silence the output
// must be quiet: under -90 dBFS in the last 0.1 s. A doubling that wraps instead of saturating feeds the wrapped value
// back and the section oscillates at full scale for ever (the owner's unit, 2026-11-27: out stuck at -6 dBFS).
//   clang++ -std=c++11 -O1 -DON_MAC -I .. overflow_test.cpp -o /tmp/ot && /tmp/ot
#include <cstdio>
#include <cstring>
#include "gtr_design.h"

static int run(const char* what, const i32* c) {
    Bq q;
    memset(&q, 0, sizeof q);
    for (int i = 0; i < 5; ++i) q.c[i] = c[i];
    static i32 v[48000 * 3];
    for (int i = 0; i < 48000; ++i) v[i] = ((i / 240) & 1) ? 0x7fffffff : (i32)0x80000000;   // 100 Hz square
    memset(v + 48000, 0, sizeof(i32) * 48000 * 2);
    for (int i = 0; i < 48000 * 3; i += 64) bq_block(&q, v + i, 64);
    i64 most = 0;
    for (int i = 48000 * 3 - 4800; i < 48000 * 3; ++i) { i64 a = v[i] < 0 ? -(i64)v[i] : v[i]; if (a > most) most = a; }
    const bool ok = most < 67913;                     // -90 dBFS of 2^31
    printf("%-28s %s  the last 0.1 s at most %lld\n", what, ok ? "ok  " : "FAIL", (long long)most);
    return ok ? 0 : 1;
}

int main() {
    int bad = 0;
    char name[64];
    for (int lc = 40; lc <= 160; lc += 120) {
        GtrValues gv = {75, 0, 50, 0, 0, 0, 0, 0, lc, 0, 0, 0, 0};
        GtrSet t;
        gtr_design(&t, &gv, 0);
        snprintf(name, sizeof name, "low cut %d Hz", lc);
        bad += run(name, t.lowcut);
    }
    for (int m = 0; m < GTR_MODELS; ++m) {
        GtrValues gv = {100, m, 50, 0, 0, 0, 0, 0, 40, 0, 0, 0, 0};
        GtrSet t;
        gtr_design(&t, &gv, 0);
        for (int b = 0; b < t.n_body; ++b) {
            snprintf(name, sizeof name, "model %d body %d", m, b);
            bad += run(name, t.body[b]);
        }
    }
    printf("%s: %d section(s) ring on after a full-scale input\n", bad ? "FAIL" : "OK", bad);
    return bad ? 1 : 0;
}
