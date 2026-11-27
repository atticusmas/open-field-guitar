// The guitar engine's coefficients, worked out on the unit by the frame function (the display thread), in whole
// numbers: RBJ's cookbook peak and shelves, whose cos w and alpha are constants (gtr_consts.h) and whose gain a knob
// moves. 10^(g/40) and its square root come from the engine's exp2 table; the one division of the cookbook, by a0, is a
// reciprocal by Newton's method. No floating point, no division by a variable, no 64-bit multiply: the pack links no
// runtime. engine/test/ holds the coefficients to the float formulas over every value.
#ifndef GTR_DESIGN_H
#define GTR_DESIGN_H
#include "gtr_engine.h"

// The values as the page and the knob words give them.
struct GtrValues { int body, model, tone, air, squeeze, warm, space, mode, lowcut_hz, quack, trim_db, level_db, input; };

static const i32 Q28_ONE = 1 << 28;
static inline i32 mq28(i32 a, i32 b) { return sshl(mul31(a, b), 3); }       // Q28 x Q28 -> Q28
static inline i32 gain_q28(Gain g) { return sshl(g.m, g.e - 2); }            // (m / 2^30) 2^e in Q28

// 1 / a0 for a0 in Q28 (1 <= a0 < 8): r in Q29 and the shift k with 1 / a0 = r 2^(k - 3).
static inline i32 recip_q29(i32 a0, int* k) {
    int t = top_bit((u32)a0);
    *k = 30 - t;
    i32 n = (i32)((u32)a0 << *k);                       // a0 2^(k - 3), in [0.5, 1) as Q31
    i32 r = 1515870810 - mul31(n, 1010580540);          // 48/17 - 32/17 n, Q29
    for (int i = 0; i < 3; ++i) { i32 e = mul31(n, r); r = sshl(mul31(r, (1 << 30) - e), 2); }
    return r;
}
// out = b0 b1 b2 a1 a2 in Q30 from the five sums in Q28 (b1, a1 given as half their value) and a0
static void rbj_out(i32* out, i32 b0, i32 b1h, i32 b2, i32 a0, i32 a1h, i32 a2) {
    int k;
    i32 r = recip_q29(a0, &k);
    out[0] = sshl(mul31(b0, r), k + 1);
    out[1] = sshl(mul31(b1h, r), k + 2);
    out[2] = sshl(mul31(b2, r), k + 1);
    out[3] = sshl(mul31(a1h, r), k + 2);
    out[4] = sshl(mul31(a2, r), k + 1);
}
// a peaking filter: c = cos w and al = sin w / (2 Q) in Q30, the gain in dB Q16
static void rbj_peak(i32* out, i32 c30, i32 al30, i32 g_q16) {
    const i32 c = c30 >> 2, al = al30 >> 2;
    const i32 l2 = mul31(g_q16, 178347887);             // log2 A = g log2(10) / 40
    const i32 A = gain_q28(ex2(l2)), iA = gain_q28(ex2(-l2));
    const i32 alA = mq28(al, A), alI = mq28(al, iA);
    rbj_out(out, Q28_ONE + alA, -c, Q28_ONE - alA, Q28_ONE + alI, -c, Q28_ONE - alI);
}
// a shelf, low or high, Q 0.7071 (al from it)
static void rbj_shelf(i32* out, i32 c30, i32 al30, i32 g_q16, int high) {
    const i32 c = c30 >> 2, al = al30 >> 2;
    const i32 l2 = mul31(g_q16, 178347887);
    const i32 A = gain_q28(ex2(l2)), sq = gain_q28(ex2(l2 >> 1));
    const i32 sa = mq28(sq, al) << 1;                    // 2 sqrt(A) alpha
    const i32 ap = A + Q28_ONE, am = A - Q28_ONE, amc = mq28(am, c), apc = mq28(ap, c);
    if (high)
        rbj_out(out, mq28(A, ap + amc + sa), -mq28(A, am + apc), mq28(A, ap + amc - sa),
                ap - amc + sa, am - apc, ap - amc - sa);
    else
        rbj_out(out, mq28(A, ap - amc + sa), mq28(A, am - apc), mq28(A, ap - amc - sa),
                ap + amc + sa, -(am + apc), ap + amc - sa);
}
static inline void bq_unity(i32* out) { out[0] = 1 << 30; out[1] = out[2] = out[3] = out[4] = 0; }
static inline void copy5(i32* out, const int* in) { for (int i = 0; i < 5; ++i) out[i] = in[i]; }

// Everything a set holds, from the values. `learned` the four learned slots (0 where no file is in).
static void gtr_design(GtrSet* t, const GtrValues* v, const GtrLearned* const* learned) {
    int lc = v->lowcut_hz < 40 ? 40 : v->lowcut_hz > 160 ? 160 : v->lowcut_hz;
    copy5(t->lowcut, GTR_LOWCUT[((lc - 40) * 13108) >> 16]);                 // 5 Hz steps
    const int m = v->model < 0 ? 0 : v->model > GTR_MODELS + GTR_LEARNED - 1 ? GTR_MODELS + GTR_LEARNED - 1 : v->model;
    t->model = m;
    t->fir = 0;
    if (m < GTR_MODELS) {
        const GtrModel* md = &GTR_MODEL[m];
        t->n_body = md->n;
        for (int i = 0; i < 7; ++i) copy5(t->body[i], md->bq[i]);
        i32 g = md->gain_q24; int e = 0;                // the voicing's level taken back: a mantissa and a shift
        while (g < (1 << 23)) { g <<= 1; --e; }
        while (g >= (1 << 24)) { g >>= 1; ++e; }
        t->body_gain_m = g << 6; t->body_gain_e = e;
    } else {
        t->n_body = 0;
        t->fir = learned ? learned[m - GTR_MODELS] : 0;
        t->body_gain_m = 1 << 30; t->body_gain_e = 0;
    }
    // tone (a tilt around 250 Hz and 2.5 kHz, +-5 dB) and air (a 10 kHz shelf, 0..+8 dB)
    int n = 0;
    if (v->tone != 50) {
        rbj_shelf(t->tone[n++], GTR_C_TONE_LO, GTR_AL_TONE_LO, -(v->tone - 50) * 6554, 0);
        // past +2.5 dB (tone over 75) the 2.5 kHz high shelf's coefficients pass 2, which Q30 cannot hold: two shelves
        // of half the gain each, within 0.02 dB of the one (gen_guitar_tables.py's formulas)
        if (v->tone > 75) {
            rbj_shelf(t->tone[n++], GTR_C_TONE_HI, GTR_AL_TONE_HI, (v->tone - 50) * 3277, 1);
            rbj_shelf(t->tone[n++], GTR_C_TONE_HI, GTR_AL_TONE_HI, (v->tone - 50) * 3277, 1);
        } else rbj_shelf(t->tone[n++], GTR_C_TONE_HI, GTR_AL_TONE_HI, (v->tone - 50) * 6554, 1);
    }
    if (v->air > 0) rbj_shelf(t->tone[n++], GTR_C_AIR, GTR_AL_AIR, v->air * 5243, 1);
    t->n_tone = n;
    for (; n < 4; ++n) bq_unity(t->tone[n]);
    // warm's colour: +1.5 dB at 200 Hz, -1 dB from 8 kHz at 100
    rbj_shelf(t->warm[0], GTR_C_WARM_LO, GTR_AL_WARM_LO, v->warm * 983, 0);
    rbj_shelf(t->warm[1], GTR_C_WARM_HI, GTR_AL_WARM_HI, -v->warm * 655, 1);
    // pair: the neck mic left, the lower bout right, 4 dB apart at the most
    rbj_shelf(t->pair_l[0], GTR_C_PAIR_LO, GTR_AL_PAIR_LO, -v->space * 2621, 0);
    rbj_shelf(t->pair_l[1], GTR_C_PAIR_HI, GTR_AL_PAIR_HI, v->space * 1311, 1);
    rbj_peak(t->pair_l[2], GTR_C_PAIR_PK, GTR_AL_PAIR_PK, v->space * 655);
    rbj_shelf(t->pair_r[0], GTR_C_PAIR_LO, GTR_AL_PAIR_LO, v->space * 2621, 0);
    rbj_shelf(t->pair_r[1], GTR_C_PAIR_HI, GTR_AL_PAIR_HI, -v->space * 1311, 1);
    rbj_peak(t->pair_r[2], GTR_C_PAIR_PK, GTR_AL_PAIR_PK, -v->space * 655);
    t->trim = gain_db(v->trim_db);
    t->level = gain_db(v->level_db);
    t->input = v->input < 0 || v->input > 3 ? 0 : v->input;
    t->quack = v->quack < 0 ? 0 : v->quack > 100 ? 100 : v->quack;
    t->mode = v->mode < 0 || v->mode >= GTR_MODES ? 0 : v->mode;
}

// A learned file (the .gir format of research/guitar-engine/proto/learn_ir.py) into a GtrLearned. Answers 0 when the
// file is not one: "GIR1", u16 version 1, u16 taps (2..1024, even), u16 biquads (0..4), u16 tap shift (0..15), i32 gain
// (Q24), the biquads (five i32 each, Q30), the taps (i16).
static inline u32 rd16(const unsigned char* p) { return p[0] | (p[1] << 8); }
static inline u32 rd32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24); }
static int gtr_learned_load(GtrLearned* l, const unsigned char* b, int bytes) {
    if (bytes < 16 || b[0] != 'G' || b[1] != 'I' || b[2] != 'R' || b[3] != '1' || rd16(b + 4) != 1) return 0;
    const int taps = (int)rd16(b + 6), k = (int)rd16(b + 8), shift = (int)rd16(b + 10);
    const i32 gain = (i32)rd32(b + 12);
    if (taps < 2 || taps > GTR_FIR_MOST || (taps & 1) || k > 4 || shift > 15 || gain <= 0) return 0;
    if (bytes < 16 + 20 * k + 2 * taps) return 0;
    l->taps = taps; l->n_bq = k; l->shift = shift;
    for (int i = 0; i < k; ++i) for (int j = 0; j < 5; ++j) l->bq[i][j] = (i32)rd32(b + 16 + 20 * i + 4 * j);
    for (int i = k; i < 4; ++i) bq_unity(l->bq[i]);
    const unsigned char* tp = b + 16 + 20 * k;
    for (int j = 0; j < taps; ++j) l->hr[j] = (i16)rd16(tp + 2 * (taps - 1 - j));
    l->hr[taps] = l->hr[taps + 1] = 0;
    l->unity = gain == (1 << 24);
    // the gain as a mantissa and a shift: Q24 -> m in Q30 (1..2) and e
    i32 g = gain; int e = 0;
    while (g < (1 << 24)) { g <<= 1; --e; }
    while (g >= (1 << 25)) { g >>= 1; ++e; }
    l->gain.m = g << 6; l->gain.e = e;
    return 1;
}

#endif
