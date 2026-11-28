// The guitar engine's chain in whole numbers: what runs on the unit, in TE's AMP path, once a block. It is
// research/guitar-engine/c/gtr_dsp.h (the prototype held bit for bit to the Blackfin simulator) with three changes:
//   - what a knob moves through coefficients comes in a GtrSet the frame function works out (gtr_design.h), not from
//     a preset's table; the render copies a new set's coefficients into its filters at the start of a block;
//   - the work arrays live in the state (working memory), not on the audio thread's small stack;
//   - the learned model comes from a file (GtrLearned, read by the frame function), with its gain.
// Compiled for the unit and, with -DON_MAC, for the Mac (engine/test/), where the same steps run exactly.
//
// The unit's rules hold: no floating point, no division, no 64-bit multiply, no library. Products are the processor's
// fractional 32 x 32 multiply; sums that may pass full scale on their way to a result that does not are unsigned.
//
// A block: 64 frames of the input block as TE hands it (left, right in turn, Q1.31), in place: what is left in it is
// the engine's stereo out. Stages: input pick, trim, low cut, body (the voicing's biquads, or the learned FIR and its
// biquads), quack, tone and air, squeeze, warm, space, level and ceiling (research/guitar-engine/proto/chain.py says
// what each does). Dynamics at a control rate of 16 frames.
#ifndef GTR_ENGINE_H
#define GTR_ENGINE_H

typedef int i32;
typedef unsigned int u32;
typedef short i16;
#ifdef ON_MAC
typedef long long i64;
#endif

#include "gtr_consts.h"

enum { GTR_FRAMES = 64, GTR_CTRL = 16, GTR_FIR_MOST = 1024, GTR_WIDE_LEN = 512, GTR_DBL_LEN = 1024, GTR_ROOM_LEN = 2048 };

// ------------------------------------------------------------------------------------------------ arithmetic
#ifdef ON_MAC
static inline i32 sat32_64(i64 v) { return v > 0x7fffffffLL ? 0x7fffffff : v < -0x80000000LL ? (i32)0x80000000 : (i32)v; }
// The steps the compiler makes of __builtin_bfin_mult_fr1x32x32 for the bf707, modelled exactly (gtr_dsp.h).
static inline i32 mul31(i32 a, i32 b) {
    i64 ah = a >> 16, bh = b >> 16, al = (u32)a & 0xffffu, bl = (u32)b & 0xffffu;
    i64 a0 = (ah == -32768 && bh == -32768) ? 0x7fffffffLL : (ah * bh) * 2;
    i64 a1 = (i64)(((u32)(al * bl)) >> 16);
    a1 += ah * bl;
    a1 += bh * al;
    a1 >>= 15;
    return sat32_64(a0 + a1);
}
#else
static inline i32 mul31(i32 a, i32 b) { return __builtin_bfin_mult_fr1x32x32(a, b); }
#endif
#ifdef ON_MAC
static inline i32 sadd(i32 a, i32 b) { u32 s = (u32)a + (u32)b; i32 r = (i32)s; if ((a ^ b) >= 0 && (r ^ a) < 0) r = a < 0 ? (i32)0x80000000 : 0x7fffffff; return r; }
static inline i32 ssub(i32 a, i32 b) { u32 s = (u32)a - (u32)b; i32 r = (i32)s; if ((a ^ b) < 0 && (r ^ a) < 0) r = a < 0 ? (i32)0x80000000 : 0x7fffffff; return r; }
static inline i32 sshl(i32 v, int n) {                   // v << n held at full scale
    if (n <= 0) return v >> -n;
    i32 lim = 0x7fffffff >> n;
    return v > lim ? 0x7fffffff : v < -lim - 1 ? (i32)0x80000000 : (i32)((u32)v << n);
}
static inline i32 sabs(i32 a) { return a < 0 ? (a == (i32)0x80000000 ? 0x7fffffff : -a) : a; }
#else
// The processor's own saturating forms (guitar 4): one instruction each where the C above takes five to eight and two
// branches, the same results for every input and every count -31..31 (the engine's are -30..15). engine/test/sat_equiv.cpp holds
// them to the C in the Blackfin simulator, engine/test/sim_engine.cpp the whole render to the Mac build bit for bit.
static inline i32 sadd(i32 a, i32 b) { return __builtin_bfin_add_fr1x32(a, b); }        // R = R + R (S)
static inline i32 ssub(i32 a, i32 b) { return __builtin_bfin_sub_fr1x32(a, b); }        // R = R - R (S)
static inline i32 sshl(i32 v, int n) { return __builtin_bfin_shl_fr1x32(v, (short)n); } // R = ASHIFT R BY R.L (S)
static inline i32 sabs(i32 a) { return __builtin_bfin_abs_fr1x32(a); }                   // R = ABS R
#endif
static inline int top_bit(u32 v) { int n = 0; if (v >> 16) { v >>= 16; n += 16; } if (v >> 8) { v >>= 8; n += 8; } if (v >> 4) { v >>= 4; n += 4; } if (v >> 2) { v >>= 2; n += 2; } if (v >> 1) n += 1; return n; }
static inline i32 lg2(u32 v) {                            // log2 of v (v > 0) in Q16; 0 gives -40 octaves
    if (!v) return -40 * 65536;
    int n = top_bit(v);
    u32 m = n >= 31 ? v : v << (31 - n);
    u32 i = (m >> 26) & 31u, f = (m >> 10) & 0xffffu;
    return (n << 16) + GTR_LOG2[i] + (i32)((((u32)(GTR_LOG2[i + 1] - GTR_LOG2[i])) * f) >> 16);
}
// 2^(v / 65536) as a gain: a mantissa in Q30 (1.0 .. 2.0) and a shift. g(x) = x * m * 2^(e + 1) / 2^31.
struct Gain { i32 m; int e; };
static inline Gain ex2(i32 v) {
    int n = v >> 16;
    u32 f = (u32)v & 0xffffu, i = f >> 11, r = f & 2047u;
    Gain g;
    // (the prototype's >> 4 then >> 7 passed 32 bits for the upper part of each octave: 2^0.6245 came out 2.2% low)
    g.m = GTR_EXP2[i] + (i32)((((u32)(GTR_EXP2[i + 1] - GTR_EXP2[i]) >> 5) * r) >> 6);
    g.e = n < -31 ? -31 : n > 6 ? 6 : n;
    return g;
}
static inline i32 gain_apply(i32 x, Gain g) { return sshl(mul31(x, g.m), g.e + 1); }
// 0 dB (the mantissa 2^30, no shift): mul31 halves x (rounding down: (x >> 16) 2^15 + (x & 0xffff) / 2), sshl doubles it
// back without saturating, so gain_apply gives x with its last bit cleared, for every x (guitar 5; test/unity_test.cpp checks it).
static inline int gain_unity(Gain g) { return g.m == (1 << 30) && g.e == 0; }
static inline i32 db_to_log2(i32 db_q16) { return mul31(db_q16, 356642102); }      // x / 6.0206: 0.16610 in Q31
static inline i32 log2ms_to_db(i32 l) { return l * 3 + mul31(l, 22119519); }       // x 3.0103 (10 log10 2)
static inline i32 follow(i32 y, i32 x, i32 k) { return y + mul31(x - y, k); }
static inline Gain gain_db(int db) { return ex2(db_to_log2(db * 65536)); }

// ------------------------------------------------------------------------------------------------ filters
struct Bq { i32 c[5]; i32 x1, x2, y1, y2; };              // as gtr_bq.s takes it: b0 b1 b2 a1 a2 (Q30), then the state
static inline void bq_coefs(Bq* q, const i32* c) { for (int i = 0; i < 5; ++i) q->c[i] = c[i]; }
static inline void bq_clear(Bq* q) { q->x1 = q->x2 = q->y1 = q->y2 = 0; }
#ifdef ON_MAC
// The block biquad of gtr_bq.s: the products' high halves in one accumulator, their cross products in the other from
// the low products' mean, cut once (gtr_dsp.h). The same sum exactly.
static inline void bq_block(Bq* q, i32* v, int n) {
    i32 k[5] = {q->c[0], q->c[1], q->c[2], -q->c[3], -q->c[4]};
    for (int i = 0; i < n; ++i) {
        i32 d[5] = {v[i], q->x1, q->x2, q->y1, q->y2};
        i64 a0 = 0, a1 = 0x18000;
        for (int j = 0; j < 5; ++j) {
            i64 dh = d[j] >> 16, kh = k[j] >> 16, dl = (u32)d[j] & 0xffffu, kl = (u32)k[j] & 0xffffu;
            a0 += (dh == -32768 && kh == -32768) ? 0x7fffffffLL : dh * kh * 2;
            a1 += dh * kl + kh * dl;
        }
        // doubled with saturation, as gtr_bq.s's (S) shift: a doubling that wrapped fed the wrapped value back and left
        // the section oscillating at full scale for good after a full-scale input (guitar 2 on the owner's unit)
        const i32 s = sat32_64(a0 + (a1 >> 15));
        i32 y = s > 0x3fffffff ? 0x7fffffff : s < -0x40000000 ? (i32)0x80000000 : s * 2;
        q->x2 = q->x1; q->x1 = v[i]; q->y2 = q->y1; q->y1 = y; v[i] = y;
    }
}
static inline i32 frac16(i32 a, i32 b) { return (a == -32768 && b == -32768) ? 0x7fffffff : (a * b) * 2; }
static inline void fir_pairs(const i16* x, const i16* hr, int taps, i32* y, int n) {
    for (int i = 0; i < n; i += 2) {
        i64 a0 = 0, a1 = 0;
        for (int j = 0; j < taps; ++j) { a0 += frac16(x[i + j], hr[j]); a1 += frac16(x[i + 1 + j], hr[j]); }
        y[i] = sat32_64(a0); y[i + 1] = sat32_64(a1);
    }
}
#else
extern "C" void gtr_bq_block_asm(Bq* q, i32* v, int n);
extern "C" void gtr_fir_pairs(const i16* x, const i16* hr, int taps, i32* y, int n);
static inline void bq_block(Bq* q, i32* v, int n) { gtr_bq_block_asm(q, v, n); }
static inline void fir_pairs(const i16* x, const i16* hr, int taps, i32* y, int n) { gtr_fir_pairs(x, hr, taps, y, n); }
#endif

// ------------------------------------------------------------------------------------------------ what the frame makes
// A learned model ("mine N"), from user/pf/guitar/mineN.gir: up to 1024 taps (reversed, Q15 / 2^shift), 4 biquads.
struct GtrLearned {
    int taps, shift, n_bq, unity;                        // unity: the file's gain is 1.0 (nothing to apply)
    Gain gain;
    i32 bq[4][5];
    i16 hr[GTR_FIR_MOST + 2];                            // hr[j] = h[taps - 1 - j]; two zeros after
};

// One set of what the knobs and the second page make: the render takes it whole at the start of a block.
struct GtrSet {
    i32 lowcut[5];
    int n_body; i32 body[7][5]; i32 body_gain_m; int body_gain_e;
    const GtrLearned* fir;                               // the learned model when MODEL is mine N and its file is in
    int n_tone; i32 tone[4][5];                          // tilt (2 or 3: a high shelf past +2.5 dB is two halves) and air
    i32 warm[2][5];
    i32 pair_l[3][5], pair_r[3][5];
    Gain trim, level;
    int input, quack, model, mode;
    u32 fresh;                                           // changed: the render clears its filters and lines
    u32 slot;                                            // the synth slot it was made for
};

// The values the render reads from the knob words itself, once a block (so an LFO moves them at the block's rate).
struct GtrLive { int body, squeeze, warm, space; };

struct GtrState {
    Bq lowcut, body[7], fir_bq[4], quack_bp, tone[4], warm[2], wide_hp, pair_l[3], pair_r[3];
    i16 fir_hist[GTR_FIR_MOST + GTR_FRAMES + 4];
    i32 q_eb, q_ef, q_usual, q_gm1;
    i32 c_ms, c_lvl, c_gr, c_mem, c_g28;
    i32 wide[GTR_WIDE_LEN]; u32 wide_w;
    i32 dbl[GTR_DBL_LEN]; u32 dbl_w, lfo1, lfo2; i32 dbl_lp1, dbl_lp2;
    i32 room[GTR_ROOM_LEN]; u32 room_w; i32 room_lpl, room_lpr;
    u32 in_sel; i32 in_el, in_er;
    i32 x[GTR_FRAMES], band[GTR_FRAMES], y[GTR_FRAMES], aux_l[GTR_FRAMES], aux_r[GTR_FRAMES];   // work arrays
    u32 fresh_seen;
};

static const int GTR_ER_L[6] = {313, 498, 789, 1041, 1376, 1839};
static const int GTR_ER_R[6] = {366, 569, 856, 1151, 1535, 1954};
static const int GTR_ER_GL15[6] = {10486, 8192, 6554, 5243, 3932, 2949};
static const int GTR_ER_GR15[6] = {9830, 7864, 6226, 4915, 3604, 2621};

// A set's coefficients into the state's filters (the render, when a new set comes).
static void gtr_take(GtrState* s, const GtrSet* t) {
    bq_coefs(&s->lowcut, t->lowcut);
    for (int i = 0; i < t->n_body && i < 7; ++i) bq_coefs(&s->body[i], t->body[i]);
    if (t->fir) for (int i = 0; i < t->fir->n_bq && i < 4; ++i) bq_coefs(&s->fir_bq[i], t->fir->bq[i]);
    bq_coefs(&s->quack_bp, GTR_QUACK_BP);
    for (int i = 0; i < 4; ++i) bq_coefs(&s->tone[i], t->tone[i]);
    for (int i = 0; i < 2; ++i) bq_coefs(&s->warm[i], t->warm[i]);
    bq_coefs(&s->wide_hp, GTR_WIDE_HP);
    for (int i = 0; i < 3; ++i) { bq_coefs(&s->pair_l[i], t->pair_l[i]); bq_coefs(&s->pair_r[i], t->pair_r[i]); }
}

// Everything the engine remembers back to silence (a new set marked fresh: another slot, the start).
static void gtr_clear(GtrState* s) {
    Bq* all[] = {&s->lowcut, &s->quack_bp, &s->tone[0], &s->tone[1], &s->tone[2], &s->tone[3], &s->warm[0], &s->warm[1], &s->wide_hp,
                 &s->pair_l[0], &s->pair_l[1], &s->pair_l[2], &s->pair_r[0], &s->pair_r[1], &s->pair_r[2],
                 &s->fir_bq[0], &s->fir_bq[1], &s->fir_bq[2], &s->fir_bq[3]};
    for (unsigned i = 0; i < sizeof all / sizeof all[0]; ++i) bq_clear(all[i]);
    for (int i = 0; i < 7; ++i) bq_clear(&s->body[i]);
    for (int i = 0; i < GTR_FIR_MOST + GTR_FRAMES + 4; ++i) s->fir_hist[i] = 0;
    for (int i = 0; i < GTR_WIDE_LEN; ++i) s->wide[i] = 0;
    for (int i = 0; i < GTR_DBL_LEN; ++i) s->dbl[i] = 0;
    for (int i = 0; i < GTR_ROOM_LEN; ++i) s->room[i] = 0;
    s->wide_w = s->dbl_w = s->room_w = s->lfo1 = 0; s->lfo2 = 0x40000000u;
    s->dbl_lp1 = s->dbl_lp2 = s->room_lpl = s->room_lpr = 0;
    s->q_eb = s->q_ef = -60 * 65536; s->q_usual = -12 * 65536; s->q_gm1 = 0;
    s->c_ms = 0; s->c_lvl = -60 * 65536; s->c_gr = 0; s->c_mem = 0; s->c_g28 = 1 << 28;
    s->in_sel = 0; s->in_el = s->in_er = 0;
}

static inline u32 ms_lin(const i32* v) {                 // the mean square of 16 frames (full scale 2^28)
    u32 acc = 0;
    for (int i = 0; i < GTR_CTRL; ++i) { i32 a = v[i] >> 17; acc += (u32)(a * a) >> 4; }
    return acc;
}
static inline i32 ms_log2(const i32* v) { return lg2(ms_lin(v)) - (28 << 16); }
static inline i32 sine_q31(u32 ph) {
    u32 i = ph >> 24, f = (ph >> 8) & 0xffffu;
    i32 a = GTR_SINE[i], b = GTR_SINE[i + 1];
    return a * 65536 + (i32)((b - a) * (i32)f);
}

// The ceiling: soft past -3 dBFS, never past -0.9 dBFS.
static inline i32 gtr_ceiling(i32 a) {
    i32 m = sabs(a);
    const i32 knee = 1520301996;
    if (m > knee) {
        i32 n = sshl(mul31(m - knee, 1838300000), 2);
        i32 n3 = mul31(mul31(n, n), n);
        i32 soft = n - mul31(n3, 715827883);
        m = knee + mul31(soft, 627181651);
        a = a < 0 ? -m : m;
    }
    return a;
}

// Space, level, ceiling, out (left, right in turn), for one space mode M (0 dry or mono, 1 wide, 2 double, 3 room,
// 4 pair; the mode tested once a block, not at every frame). The lines' places and the followers are kept in locals for
// the block and put back after it, so a store into the output does not make the compiler read them again. The same
// steps as guitar 4's single loop, in the same order: the same output bit for bit.
template <int M, int U>
static inline void gtr_out(GtrState* s, const Gain level, const i32 w31, const int space, i32* io) {
    const i32* x = s->x; const i32* aux_l = s->aux_l; const i32* aux_r = s->aux_r;
    i32* wide = s->wide; i32* dbl = s->dbl; i32* room = s->room;
    u32 wide_w = s->wide_w, dbl_w = s->dbl_w, lfo1 = s->lfo1, lfo2 = s->lfo2, room_w = s->room_w;
    i32 dbl_lp1 = s->dbl_lp1, dbl_lp2 = s->dbl_lp2, room_lpl = s->room_lpl, room_lpr = s->room_lpr;
    const i32 k7 = M == 2 ? mul31(1503238554, w31) : 0, comp = M == 2 ? GTR_DBL_COMP[space] : 0;
    const i32 k8 = M == 3 ? mul31(1717986918, w31) : 0;
    for (int i = 0; i < GTR_FRAMES; ++i) {
        i32 y = x[i], l = y, r = y;
        if (M == 1) {                                    // wide
            wide[wide_w & (GTR_WIDE_LEN - 1)] = aux_l[i];
            i32 side = mul31(mul31(wide[(wide_w - 485u) & (GTR_WIDE_LEN - 1)], 1503238554), w31);
            ++wide_w;
            l = sadd(y, side); r = ssub(y, side);
        } else if (M == 2) {                             // double: two voices 3-5 cents apart
            dbl[dbl_w & (GTR_DBL_LEN - 1)] = y;
            lfo1 += 20453u; lfo2 += 26296u;
            i32 d1 = (573 << 16) + mul31(sine_q31(lfo1), 57 << 16);
            i32 d2 = (750 << 16) + mul31(sine_q31(lfo2), 71 << 16);
            const u32 p1 = (dbl_w << 16) - (u32)d1, p2 = (dbl_w << 16) - (u32)d2;   // the two reads, written out
            const u32 j1 = p1 >> 16, j2 = p2 >> 16;
            const i32 a1 = dbl[j1 & (GTR_DBL_LEN - 1)], b1 = dbl[(j1 + 1) & (GTR_DBL_LEN - 1)];
            const i32 a2 = dbl[j2 & (GTR_DBL_LEN - 1)], b2 = dbl[(j2 + 1) & (GTR_DBL_LEN - 1)];
            const i32 v1 = a1 + mul31(b1 - a1, (i32)((p1 & 0xffffu) << 15));
            const i32 v2 = a2 + mul31(b2 - a2, (i32)((p2 & 0xffffu) << 15));
            ++dbl_w;
            dbl_lp1 = follow(dbl_lp1, v1, 1233756398);
            dbl_lp2 = follow(dbl_lp2, v2, 1233756398);
            l = mul31(sadd(y, mul31(dbl_lp1, k7)), comp);
            r = mul31(sadd(y, mul31(dbl_lp2, k7)), comp);
        } else if (M == 3) {                             // room: early reflections (their sums made before)
            room[room_w & (GTR_ROOM_LEN - 1)] = y;
            const i32 el = aux_l[i], er = aux_r[i];
            ++room_w;
            room_lpl = follow(room_lpl, sshl(el, 1), 1098457268);
            room_lpr = follow(room_lpr, sshl(er, 1), 1098457268);
            l = sadd(y, mul31(room_lpl, k8)); r = sadd(y, mul31(room_lpr, k8));
        } else if (M == 4) {                             // pair: neck left, lower bout right
            l = aux_l[i]; r = aux_r[i];
        }
        if (U) { l &= ~1; r &= ~1; } else { l = gain_apply(l, level); r = gain_apply(r, level); }   // U: the level 0 dB
        io[2 * i] = gtr_ceiling(l); io[2 * i + 1] = gtr_ceiling(r);
    }
    if (M == 1) s->wide_w = wide_w;
    if (M == 2) { s->dbl_w = dbl_w; s->lfo1 = lfo1; s->lfo2 = lfo2; s->dbl_lp1 = dbl_lp1; s->dbl_lp2 = dbl_lp2; }
    if (M == 3) { s->room_w = room_w; s->room_lpl = room_lpl; s->room_lpr = room_lpr; }
}

// One block in place: io = 64 frames, left and right in turn (TE's input block). `t` the set taken, `lv` the values
// read from the knob words for this block.
static void gtr_block(GtrState* s, const GtrSet* t, const GtrLive* lv, i32* io) {
    i32* x = s->x; i32* band = s->band;
    // input: left, right, their sum, or the louder (auto: a TS cable leaves the right side silent)
    if (t->input == 0) {
        i32 el = 0, er = 0;
        for (int i = 0; i < GTR_FRAMES; i += 4) { el = sadd(el, io[2 * i] >= 0 ? io[2 * i] >> 6 : -(io[2 * i] >> 6)); er = sadd(er, io[2 * i + 1] >= 0 ? io[2 * i + 1] >> 6 : -(io[2 * i + 1] >> 6)); }
        s->in_el += (el - s->in_el) >> 6; s->in_er += (er - s->in_er) >> 6;
        if (s->in_el > s->in_er + (s->in_er >> 1)) s->in_sel = 1; else if (s->in_er > s->in_el + (s->in_el >> 1)) s->in_sel = 2; else if (s->in_el > (s->in_er >> 1) && s->in_er > (s->in_el >> 1)) s->in_sel = 3;
    }
    u32 sel = t->input ? (u32)t->input : (s->in_sel ? s->in_sel : 3u);
    if (sel == 1) for (int i = 0; i < GTR_FRAMES; ++i) x[i] = io[2 * i];             // (guitar 5: the choice made once)
    else if (sel == 2) for (int i = 0; i < GTR_FRAMES; ++i) x[i] = io[2 * i + 1];
    else for (int i = 0; i < GTR_FRAMES; ++i) x[i] = (io[2 * i] >> 1) + (io[2 * i + 1] >> 1);
    // trim, low cut
    const Gain trim = t->trim;                          // (guitar 5: the set's words in locals, read once a block)
    if (gain_unity(trim)) for (int i = 0; i < GTR_FRAMES; ++i) x[i] &= ~1;
    else for (int i = 0; i < GTR_FRAMES; ++i) x[i] = gain_apply(x[i], trim);
    bq_block(&s->lowcut, x, GTR_FRAMES);
    // body: the voicing's biquads, or the learned FIR (dual MAC) and its biquads; blended with what came in
    const i32 body_mix = lv->body >= 100 ? 0x7fffffff : lv->body * 21474836;
    const int learned = t->model >= GTR_MODELS;
    if (body_mix && (!learned || t->fir)) {
        i32* y = s->y;
        if (learned) {
            const GtrLearned* f = t->fir;
            i16* h = s->fir_hist;
            int keep = f->taps - 1;
            for (int i = 0; i < GTR_FRAMES; ++i) { i32 tt = (x[i] >> 16) + ((x[i] >> 15) & 1); h[keep + i] = (i16)(tt > 32767 ? 32767 : tt); }
            h[keep + GTR_FRAMES] = h[keep + GTR_FRAMES + 1] = 0;
            fir_pairs(h, f->hr, f->taps, y, GTR_FRAMES);
            const int fsh = f->shift;
            for (int i = 0; i < GTR_FRAMES; ++i) y[i] = sshl(y[i], fsh);
            for (int i = 0; i < keep; ++i) h[i] = h[i + GTR_FRAMES];
            for (int b = 0; b < f->n_bq && b < 4; ++b) bq_block(&s->fir_bq[b], y, GTR_FRAMES);
            if (!f->unity) { const Gain fg = f->gain; for (int i = 0; i < GTR_FRAMES; ++i) y[i] = gain_apply(y[i], fg); }
        } else {
            for (int i = 0; i < GTR_FRAMES; ++i) y[i] = x[i];
            for (int b = 0; b < t->n_body; ++b) bq_block(&s->body[b], y, GTR_FRAMES);
            const i32 bgm = t->body_gain_m; const int bge = t->body_gain_e + 1;
            for (int i = 0; i < GTR_FRAMES; ++i) y[i] = sshl(mul31(y[i], bgm), bge);
        }
        for (int i = 0; i < GTR_FRAMES; ++i) x[i] = sadd(x[i], mul31(ssub(y[i], x[i]), body_mix));
    }
    // quack: the band around 1.7 kHz cut where its share of the whole rises over its usual
    if (t->quack) {
        for (int i = 0; i < GTR_FRAMES; ++i) band[i] = x[i];
        bq_block(&s->quack_bp, band, GTR_FRAMES);
        i32 most = t->quack * 7864;                      // quack x 0.12 dB, Q16
        for (int c = 0; c < GTR_FRAMES; c += GTR_CTRL) {
            i32 lb = log2ms_to_db(ms_log2(band + c)), lf = log2ms_to_db(ms_log2(x + c));
            s->q_eb = follow(s->q_eb, lb, lb > s->q_eb ? GTR_K_1MS5 : GTR_K_80MS);
            s->q_ef = follow(s->q_ef, lf, lf > s->q_ef ? GTR_K_1MS5 : GTR_K_80MS);
            i32 share = s->q_eb - s->q_ef;
            s->q_usual = follow(s->q_usual, share, GTR_K_2S);
            i32 ex = share - s->q_usual - (1 << 16);
            i32 cut = ex > 0 ? mul31(ex, 1431655765) : 0; // x 2/3 (3:1)
            if (cut > most - (most >> 2)) cut = most - (most >> 2);
            cut += most >> 2;
            Gain g = ex2(-db_to_log2(cut));
            i32 g31 = sshl(g.m, g.e + 1);
            i32 gm1 = g31 - 0x7fffffff;
            i32 step = (gm1 - s->q_gm1) >> 4;
            i32 qg = s->q_gm1;
            for (int i = 0; i < GTR_CTRL; ++i) { qg += step; x[c + i] = sadd(x[c + i], mul31(qg, band[c + i])); }
            s->q_gm1 = gm1;
        }
    }
    // tone, air
    for (int b = 0; b < t->n_tone; ++b) bq_block(&s->tone[b], x, GTR_FRAMES);
    // squeeze: opto-style
    if (lv->squeeze) {
        i32 thr = GTR_SQ_THR[lv->squeeze], slope = GTR_SQ_SLOPE[lv->squeeze], makeup = GTR_SQ_MAKEUP[lv->squeeze];
        for (int c = 0; c < GTR_FRAMES; c += GTR_CTRL) {
            s->c_ms = follow(s->c_ms, (i32)ms_lin(x + c), GTR_K_5MS);
            s->c_lvl = log2ms_to_db(lg2((u32)s->c_ms) - (28 << 16));
            i32 o = s->c_lvl - thr, want;
            if (o <= -(4 << 16)) want = 0;
            else if (o >= (4 << 16)) want = mul31(o, slope);
            else { i32 o8 = (o >> 8) + 1024; want = mul31((o8 * o8) >> 4, slope); }
            if (want > s->c_gr) s->c_gr = follow(s->c_gr, want, GTR_K_10MS);
            else s->c_gr = follow(s->c_gr, want, GTR_K_60MS + mul31(GTR_K_1S26 - GTR_K_60MS, s->c_mem >= 65536 ? 0x7fffffff : s->c_mem << 15));
            i32 tgt = s->c_gr >= (6 << 16) ? (1 << 16) : mul31(s->c_gr, 357913941);
            s->c_mem = follow(s->c_mem, tgt, tgt > s->c_mem ? GTR_K_1S : GTR_K_3S);
            Gain g = ex2(db_to_log2(makeup - s->c_gr));
            i32 g28 = sshl(g.m, g.e - 2);
            i32 step = (g28 - s->c_g28) >> 4, gm = s->c_g28;
            for (int i = 0; i < GTR_CTRL; ++i) { gm += step; x[c + i] = sshl(mul31(x[c + i], gm), 3); }
            s->c_g28 = g28;
        }
    } else s->c_g28 = 1 << 28;
    // warm: a slightly uneven soft curve, its level taken back, blended; then a little low-mid and a little less top
    if (lv->warm) {
        const i32 w_dq = GTR_WARM_DQ[lv->warm], w_inv = GTR_WARM_INV[lv->warm], w_mix = lv->warm >= 40 ? 0x7fffffff : lv->warm * 53687091;
        for (int i = 0; i < GTR_FRAMES; ++i) {
            i32 tt = mul31(x[i], w_dq);
            i32 idx = (tt >> 24) + 128;
            u32 f = ((u32)tt >> 8) & 0xffffu;
            i32 a = GTR_WARM_CURVE[idx], b = GTR_WARM_CURVE[idx + 1];
            i32 c = a + mul31(b - a, (i32)(f << 15));
            i32 sv = sshl(mul31(c, w_inv), 1);
            x[i] = sadd(x[i], mul31(ssub(sv, x[i]), w_mix));
        }
        bq_block(&s->warm[0], x, GTR_FRAMES);
        bq_block(&s->warm[1], x, GTR_FRAMES);
    }
    // space, level, ceiling, out (left, right in turn)
    const int space = lv->space, mode = t->mode;
    i32 w31 = space >= 100 ? 0x7fffffff : space * 21474836;
    i32* aux_l = s->aux_l; i32* aux_r = s->aux_r;
    if (space && mode == 1) { for (int i = 0; i < GTR_FRAMES; ++i) aux_l[i] = x[i]; bq_block(&s->wide_hp, aux_l, GTR_FRAMES); }
    if (space && mode == 4) {
        for (int i = 0; i < GTR_FRAMES; ++i) aux_l[i] = aux_r[i] = x[i];
        for (int k = 0; k < 3; ++k) { bq_block(&s->pair_l[k], aux_l, GTR_FRAMES); bq_block(&s->pair_r[k], aux_r, GTR_FRAMES); }
    }
    if (space && mode == 3) {
        // room: the twelve reflections' sums for the whole block first. Every reflection is 313 frames late or more, so
        // it reads only frames of earlier blocks: the sums are the frame-by-frame loop's exactly, in straight runs of
        // the line (one wrap at most a run) that the compiler turns into tight loops.
        for (int i = 0; i < GTR_FRAMES; ++i) aux_l[i] = aux_r[i] = 0;
        for (int side = 0; side < 2; ++side) {
            i32* acc = side ? aux_r : aux_l;
            const int* dl = side ? GTR_ER_R : GTR_ER_L;
            const int* gl = side ? GTR_ER_GR15 : GTR_ER_GL15;
            for (int k = 0; k < 6; ++k) {
                const i16 g16 = (i16)gl[k];                    // the gains are under 2^15 (GTR_ER_GL15, GTR_ER_GR15)
                u32 at = (s->room_w - (u32)dl[k]) & (GTR_ROOM_LEN - 1);
                int i = 0;
                while (i < GTR_FRAMES) {
                    int run = GTR_ROOM_LEN - (int)at; if (run > GTR_FRAMES - i) run = GTR_FRAMES - i;
                    const i32* src = s->room + at;
                    for (int j = 0; j < run; ++j) acc[i + j] += (i32)(i16)(src[j] >> 16) * g16;   // 16 x 16 bits: the same product
                    i += run; at = 0;
                }
            }
        }
    }
    const int m = space ? mode : 0;                     // guitar 5: one loop for each space mode and for a level of 0 dB
    if (gain_unity(t->level)) {
        switch (m) {
        case 1: gtr_out<1, 1>(s, t->level, w31, space, io); break;
        case 2: gtr_out<2, 1>(s, t->level, w31, space, io); break;
        case 3: gtr_out<3, 1>(s, t->level, w31, space, io); break;
        case 4: gtr_out<4, 1>(s, t->level, w31, space, io); break;
        default: gtr_out<0, 1>(s, t->level, w31, space, io); break;
        }
    } else {
        switch (m) {
        case 1: gtr_out<1, 0>(s, t->level, w31, space, io); break;
        case 2: gtr_out<2, 0>(s, t->level, w31, space, io); break;
        case 3: gtr_out<3, 0>(s, t->level, w31, space, io); break;
        case 4: gtr_out<4, 0>(s, t->level, w31, space, io); break;
        default: gtr_out<0, 0>(s, t->level, w31, space, io); break;
        }
    }
}

#endif
