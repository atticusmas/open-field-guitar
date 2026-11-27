// The guitar page's tuner: the pitch of what comes in, for the frame function (the display thread), in whole numbers.
// YIN (de Cheveigné and Kawahara 2002: the difference function, its cumulative mean normalisation, an absolute
// threshold, a parabola through the minimum) on the render's ring of the input at 11,025 frames a second (every 4th
// frame of the block). Lags 10..150: 73.5 Hz (below a low D) to 1.1 kHz. A window of 512 frames (46 ms).
// No division by a variable: one long division of our own (the pack links no runtime).
#ifndef GTR_TUNER_H
#define GTR_TUNER_H
#include "gtr_engine.h"

enum { TUNE_RING = 4096, TUNE_RATE = 11025, TUNE_W = 512, TUNE_LO = 10, TUNE_HI = 150 };

static inline u32 tune_udiv(u32 a, u32 b) {
    if (!b) return 0xffffffffu;
    u32 q = 0, r = 0;
    for (int i = 31; i >= 0; --i) { r = (r << 1) | ((a >> i) & 1); if (r >= b) { r -= b; q |= 1u << i; } }
    return q;
}
static inline u32 tune_div_q16(u32 a, u32 b) {                        // (a << 16) / b, for a / b under 2^16
    if (!b) return 0xffffffffu;
    u32 q = 0, r = 0;
    for (int i = 47; i >= 0; --i) { r = (r << 1) | (i >= 16 ? (a >> (i - 16)) & 1 : 0); if (r >= b) { r -= b; if (i < 32) q |= 1u << i; } }
    return q;
}

struct Tuning { int ok; int note; int cents; i32 hz_q8; };   // note: MIDI number (69 = A4); cents -50..50

// The reading in three steps, so that the page can spread the work over frames (the difference function is most of it:
// at once, about 1.9 million cycles on the unit's core, measured in the emulator, 2026-11-24): tune_take copies the
// window out of the ring (each sample >> 5, as the difference function takes them) and says whether there is enough
// sound; tune_lags works out d(tau) for the lags lo..hi; tune_end the rest. tune() does all three at once.
enum { TUNE_SPAN = TUNE_W + TUNE_HI + 2 };                 // the samples one reading takes
// `ring` the input (16 bits), `w` the render's write count (the newest is ring[(w - 1) & 4095]); x: TUNE_SPAN samples
static inline int tune_take(const i16* ring, u32 w, i16* x) {
    const u32 start = w - TUNE_SPAN;
    // enough sound? the window's mean square
    u32 e = 0;
    for (int i = 0; i < TUNE_W; ++i) { i32 v = ring[(start + i) & (TUNE_RING - 1)] >> 4; e += (u32)(v * v) >> 4; }
    if (e < (u32)TUNE_W * 4) return 0;                          // under about -48 dBFS rms: no reading
    for (int i = 0; i < TUNE_SPAN; ++i) x[i] = (i16)(ring[(start + i) & (TUNE_RING - 1)] >> 5);
    return 1;
}
// the difference function for the lags lo..hi (within TUNE_LO - 1 .. TUNE_HI + 1)
static inline void tune_lags(const i16* x, u32* d, int lo, int hi) {
    for (int tau = lo; tau <= hi; ++tau) {
        u32 s = 0;
        const i16* q = x + tau;
        for (int i = 0; i < TUNE_W; ++i) { const i32 df = (i32)x[i] - (i32)q[i]; s += (u32)(df * df); }
        d[tau] = s;
    }
}
static inline Tuning tune_end(const u32* d) {
    Tuning t; t.ok = 0; t.note = 0; t.cents = 0; t.hz_q8 = 0;
    // the cumulative mean normalised difference, d'(tau) = d(tau) tau / sum(d(1..tau)), in Q16; d(1..LO-2) counted as
    // d(LO-1) each (the lags below the range are not computed: a guitar's pitch never needs them)
    static u32 dn[TUNE_HI + 2];
    u32 cum = (d[TUNE_LO - 1] >> 8) * (u32)(TUNE_LO - 1);
    for (int tau = TUNE_LO; tau <= TUNE_HI + 1; ++tau) {
        cum += d[tau] >> 8;                                    // d < 2^31: d >> 8 times 151 lags fits
        const u32 num = (d[tau] >> 8) * (u32)tau;
        dn[tau] = cum ? tune_div_q16(num, cum) : 65536;
    }
    int best = 0;
    for (int tau = TUNE_LO; tau <= TUNE_HI; ++tau) {
        if (dn[tau] < 9830) {                                  // under 0.15: then the minimum that follows
            while (tau < TUNE_HI && dn[tau + 1] < dn[tau]) ++tau;
            best = tau; break;
        }
    }
    if (!best) return t;
    // a parabola through the three: tau' = tau + (a - c) / (2 (a - 2 b + c)), in Q8
    const i32 a = (i32)dn[best - 1], b = (i32)dn[best], c = (i32)dn[best + 1];
    const i32 den = 2 * (a - 2 * b + c);
    i32 frac = 0;
    if (den > 0) { i32 n = (a - c) * 256; frac = n >= 0 ? (i32)tune_udiv((u32)n, (u32)den) : -(i32)tune_udiv((u32)-n, (u32)den); }
    if (frac > 128) frac = 128;
    if (frac < -128) frac = -128;
    const i32 tq8 = best * 256 + frac;
    // semitones above A4 (Q16): 12 (log2(11025 / tau) - log2(440)); log2(11025) - log2(440) = 4.64716
    const i32 lt = lg2((u32)tq8) - (8 << 16);                  // log2(tau), Q16
    const i32 semis = 12 * (304556 - lt);                      // 4.64716 in Q16 = 304556
    const i32 n = (semis + 32768) >> 16;                       // nearest
    t.note = 69 + n;
    t.cents = (int)(((i32)(semis - (n << 16)) * 100) >> 16);
    t.hz_q8 = (i32)tune_udiv((u32)TUNE_RATE << 16, (u32)tq8);  // Hz in Q8
    t.ok = 1;
    return t;
}
static inline Tuning tune(const i16* ring, u32 w) {
    static i16 x[TUNE_SPAN];
    static u32 d[TUNE_HI + 2];
    if (!tune_take(ring, w, x)) { Tuning t; t.ok = 0; t.note = 0; t.cents = 0; t.hz_q8 = 0; return t; }
    tune_lags(x, d, TUNE_LO - 1, TUNE_HI + 1);
    return tune_end(d);
}

#endif
