// guitar's page (phase 3): it stands in for TE's amp page (screen 25) while the synth sound shown plays the engine.
//
// The picture (guitar-page.svg, made by scripts/guitar_face.py from the unit's own inputsynth.svg, micline.svg,
// tuner.svg, in.svg and presetbrowser.svg) holds both pages, each a group shown or hidden here:
//   the main page: the guitar, TE's cable into its end pin and TE's input icon, TE's mic where the MODEL puts it (our
//     ribbon for "ribbon"), the MODE's space around it; a name and its value in each corner, in the knob's colour:
//     BODY, TONE, SQUEEZE, SPACE, and with shift held MODEL, AIR, WARM, MODE (knob words 0..7 of the slot shown, as
//     the sound plays them when it is the slot playing: the LFO in them);
//   the second page (T1 on the main page; T1 again for the main page): TRIM (blue; its click steps INPUT: auto, left,
//     right, sum), the input's meter (painted here, after the trim, -12 dBFS marked), TE's tuner (the note, the dot
//     by the cents), the learned slots MINE 1..4, the presets as TE's browser lists its own (orange: each loaded as
//     it comes; the 13th, "te amp", gives the sound back to TE's amp engine; TE's cursor stands on the preset loaded
//     last, its name lit while the values are the preset's and in the list's own colour once one is turned), LOW CUT
//     (tan), QUACK (grey; LEVEL with shift);
//   NO INPUT, bottom centre on both pages, in red, while the engine plays and its input is digital silence (no cable);
//     empty while shift is held, whose words (MODE, LEVEL) take its room.
// T2..T4 close the page and go on to TE (or the pack that takes them). The page is shown with op1f_page_show when the
// unit is on screen 25 of a slot playing the engine, and closed when the slot shown stops playing it.
//
// Threads: page_input and page_t1_back run on the key thread and only count, in single words; page_frame does the rest.
#ifndef GUITAR_PAGE_H
#define GUITAR_PAGE_H
#include "guitar_face.h"

// ------------------------------------------------------------------------------------------------ the key thread's words
// One structure for all the page keeps, so that the code finds it by one address (each address costs the pack room in
// its lists); the key thread's words in it are single words, as before.
#define GP_SMALL __attribute__((optimize("Os"), noinline))
enum { T_PARTS_ = 21, N_NODES_ = 27 };
static struct Gp {
    // the key thread's words
    volatile u32 t1_off;          // T1 on TE's amp page of a slot playing the engine, with no page to show: TE's engine back
    volatile u32 t1;              // T1 on our page: the other page
    volatile u32 again;           // T1 on TE's amp page of a slot playing the engine, our page down: ours again
    volatile u32 left;            // T2..T4 on our page: it closed, and the key went on
    volatile u32 click;           // the blue knob's click on our page
    volatile i32 turn[8];         // each knob's turns summed (1024 a step): [k] alone, [4 + k] with shift held
    volatile u32 frame, quiet;    // the frame's count; until which frame turns are kept from TE (after "te amp")
    void* volatile doc;           // the page's document (0 until made, or when it could not be)
    // the frame function's
    void* pn[N_NODES_];
    void* tn[T_PARTS_];
    char txt[T_PARTS_][24];
    int mtx[9];
    i32 done[8];
    int no, shown_no, disarmed, up, tried, refused, model, mode, learned, first, sel;
    u32 seen_t1, seen_again, seen_left, seen_click, asked, said, slot;
    u32 raw_at;                   // the frame the orange knob last stood on raw by a spin: te amp only after a pause
    int m_lvl, m_pk; u32 m_pk_at;
    u32 t_w_seen, t_ok_at; int t_note, t_cents, t_shown_note, t_shown_cents, t_phase;
    i16 tx[TUNE_SPAN];            // the tuner's window, taken out of the ring
    u32 td[TUNE_HI + 2];          // its difference function, worked out over four frames
} gp;
#define i_t1_off gp.t1_off

GP_SMALL static int page_input(const Op1fInput* e) {                       // our page is up
    const u32 k = e->key;
    if (e->what == OP1F_TURN) {
        if (k < 4) { const u32 j = (e->shift ? 4u : 0u) + k; gp.turn[j] = gp.turn[j] + e->turn; }
        return 1;                                                 // all four: nothing moves unseen under the page
    }
    if (e->what == OP1F_UP) return 1;
    if (k == 6) { gp.t1 = gp.t1 + 1; return 1; }
    if (k >= 7 && k <= 9) { gp.left = gp.left + 1; op1f_page_close(&op1f_card_guitar); return 0; }
    if (k == 54) { gp.click = gp.click + 1; return 1; }
    if ((k >= 55 && k <= 57) || (k >= 61 && k <= 64)) return 1;
    return 0;
}

GP_SMALL static int page_t1_back(const Op1fInput* e) {                     // our page is not up, the synth mode
    if (e->what == OP1F_TURN) return gp.frame < gp.quiet ? 1 : 0;
    if (e->what != OP1F_DOWN || e->key != 6 || e->screen != AMP_SCREEN || !((gtr_slots >> shown_slot()) & 1)) return 0;
    if (gp.doc) gp.again = gp.again + 1; else gp.t1_off = gp.t1_off + 1;
    return 1;
}

// ------------------------------------------------------------------------------------------------ the picture's parts
// Groups, by their two-letter ids in the picture: the pages, the bodies, the space, the mics, the tuner, the slots,
// the browser's cursor and slider bar.
enum { N_G1, N_G2, N_B0, N_B1, N_B2, N_B3, N_DBL, N_ROOM, N_WIDE, N_MA, N_MB, N_MT, N_MU, N_MR, N_MV, N_DOT, N_SHARP,
       N_L0, N_L1, N_L2, N_L3, N_CURSOR, N_BAR, N_E0, N_E1, N_E2, N_E3, N_NODES };
static const char NODE_ID[] = "g1g2b0b1b2b3gdgrgwmambmtmumrmvtdthl0l1l2l3pcpbe0e1e2e3";
static_assert((int)N_NODES == (int)N_NODES_, "the nodes");

// Texts that change: placeholders by id, each with its alignment (as the picture places it).
enum { T_N0, T_N1, T_N2, T_N3, T_V0, T_V1, T_V2, T_V3, T_TRIM, T_INPUT, T_NOTE, T_R0, T_RL = T_R0 + 5, T_CUT, T_QN, T_QV, T_NI, T_PARTS };
static const char TEXT_ID[] = "n0n1n2n3v0v1v2v3s1s2s5r0r1r2r3r4rls9sasbni";
static const unsigned char TEXT_ALIGN[T_PARTS] = { OP1F_LEFT, OP1F_LEFT, OP1F_RIGHT, OP1F_RIGHT, OP1F_LEFT, OP1F_LEFT,
    OP1F_RIGHT, OP1F_RIGHT, OP1F_LEFT, OP1F_LEFT, OP1F_CENTRE, OP1F_LEFT, OP1F_LEFT, OP1F_LEFT, OP1F_LEFT, OP1F_LEFT,
    OP1F_LEFT, OP1F_LEFT, OP1F_RIGHT, OP1F_RIGHT, OP1F_CENTRE };
static_assert((int)T_PARTS == (int)T_PARTS_, "the texts");
// Texts that never change, set once: id, then the words, each ended by a 0
static const char FIXED[] = "s0trim\0s3" "0\0s4-12\0s6mine\0d01\0d12\0d23\0d34\0s7preset\0s8low cut\0";
static const unsigned char FIXED_ALIGN[] = { OP1F_LEFT, OP1F_LEFT, OP1F_LEFT, OP1F_LEFT, OP1F_CENTRE, OP1F_CENTRE,
    OP1F_CENTRE, OP1F_CENTRE, OP1F_RIGHT, OP1F_LEFT };
// The corners' names: shift's row behind the first
static const char KNOB_NAME[] = "body\0tone\0squeeze\0space\0model\0air\0warm\0mode";
GP_SMALL static const char* knob_name(int i) { const char* s = KNOB_NAME; while (i--) { while (*s) ++s; ++s; } return s; }
static const char INPUT_NAME[] = "auto\0left\0right\0sum";

GP_SMALL static void id2(char* n, const char* ids, int i) { n[0] = ids[2 * i]; n[1] = ids[2 * i + 1]; n[2] = 0; }
GP_SMALL static void* node(int i) { char n[3]; id2(n, NODE_ID, i); return op1f_node(gp.doc, n); }
GP_SMALL static void show(int i, int on) { if (gp.pn[i]) op1f_show(gp.pn[i], on); }
GP_SMALL static void move(void* part, int a, int b, int c, int d, int e, int f) {
    if (!part) return;
    gp.mtx[0] = a; gp.mtx[1] = b; gp.mtx[2] = 0; gp.mtx[3] = c; gp.mtx[4] = d; gp.mtx[5] = 0; gp.mtx[6] = e; gp.mtx[7] = f; gp.mtx[8] = 1024;
    op1f_move(part, gp.mtx);
}

// A text set when it changed (1 when it did).
GP_SMALL static int put(int p, const char* s) {
    char* c = gp.txt[p];
    int i = 0;
    while (i < 23 && c[i] == s[i] && s[i]) ++i;
    if (c[i] == s[i] || (i == 23 && !c[i])) return 0;
    char n[3]; id2(n, TEXT_ID, p);
    if (!op1f_text_set(gp.doc, n, s, 0, TEXT_ALIGN[p])) {
        if (!gp.refused) { gp.refused = 1; op1f_log(2, LOG_FILE, 20, "guitar: the base made no text of the page's place %s", n); }
        return 0;
    }
    for (i = 0; i < 23 && s[i]; ++i) c[i] = s[i];
    c[i] = 0;
    return 1;
}
GP_SMALL static int width(int p) { char n[3]; id2(n, TEXT_ID, p); const int w = op1f_text_width(gp.doc, n); return w > 0 ? w : 0; }
GP_SMALL static void shift_x(int p, int dx) {                                // a text moved dx px from where its place sets it
    if (!gp.tn[p]) { char n[3]; id2(n, TEXT_ID, p); gp.tn[p] = op1f_text_node(gp.doc, n); }
    move(gp.tn[p], 1024, 0, 0, 1024, dx << 10, 0);
}
GP_SMALL static void shift_y(int p, int dy_q) { if (!gp.tn[p]) { char n[3]; id2(n, TEXT_ID, p); gp.tn[p] = op1f_text_node(gp.doc, n); } move(gp.tn[p], 1024, 0, 0, 1024, 0, dy_q); }

GP_SMALL static char* put_db(char* o, int v) { if (v > 0) *o++ = '+'; o = put_int(o, v); *o++ = ' '; *o++ = 'd'; *o++ = 'b'; *o = 0; return o; }

// ------------------------------------------------------------------------------------------------ making the page
GP_SMALL static void make_page() {
    void* d = op1f_picture(&op1f_card_guitar, "guitar-page.svg");
    if (!d) { op1f_log(2, LOG_FILE, 21, "guitar: its page could not be made: T1 on TE's amp page gives the sound back to TE's engine"); return; }
    gp.doc = d;
    gp.shown_no = gp.model = gp.mode = gp.learned = gp.first = gp.t_note = -1;
    gp.sel = -9; gp.t_shown_note = -2; gp.t_shown_cents = 999; gp.slot = 0xffu; gp.m_lvl = gp.m_pk = -480;
    for (int i = 0; i < N_NODES; ++i) gp.pn[i] = node(i);
    for (int p = 0; p < T_PARTS; ++p) gp.txt[p][0] = 1;          // every place set once: none keeps its stroke
    const char* s = FIXED;
    for (int i = 0; *s; ++i) {
        char n[3]; n[0] = s[0]; n[1] = s[1]; n[2] = 0;
        op1f_text_set(d, n, s + 2, 0, FIXED_ALIGN[i]);
        s += 2; while (*s) ++s; ++s;
    }
    show(N_G2, 0);
}

// ------------------------------------------------------------------------------------------------ values
GP_SMALL static int shown_word(u32 n, int i) {                              // knob word i of slot n as the sound plays it
    const int live = n == playing_slot() && ((gtr_slots >> n) & 1) && r_calls;
    return live ? (int)g_kseen[i] : (int)knob_words(n)[i];
}
GP_SMALL static int clamp_add(int v, int d, int lo, int hi) { v += d; return v < lo ? lo : v > hi ? hi : v; }

GP_SMALL static void turn_main(u32 n, int j, int steps) {
    if (!amp_sound(n)) return;                                     // only an amp sound's knob words (guitar 5)
    volatile u32* w = knob_words(n);
    if (j < 4) { w[j] = w100(clamp_add(v100(w[j]), steps, 0, 100)); k_take(n); return; }
    const int i = j;                                               // shift: word 4 + knob
    if (i == 4) {                                                  // MODEL: one a detent, the learned slots without a file left out
        int m = vlist(w[4], GTR_MODEL_COUNT);
        const int dir = steps > 0 ? 1 : -1;
        for (int left = steps * dir; left > 0; --left) {
            int t = m + dir;
            while (t >= GTR_MODELS && t < GTR_MODEL_COUNT && !((learned_on >> (t - GTR_MODELS)) & 1)) t += dir;
            if (t < 0 || t >= GTR_MODEL_COUNT) break;
            m = t;
        }
        w[4] = wlist(m, GTR_MODEL_COUNT);
    } else if (i == 7) {
        w[7] = wlist(clamp_add(vlist(w[7], GTR_MODES), steps, 0, GTR_MODES - 1), GTR_MODES);
    } else {
        w[i] = w100(clamp_add(v100(w[i]), steps, 0, 100));
    }
    k_take(n);
}

GP_SMALL static void turn_second(u32 n, int j, int steps) {
    Slot* s = &slots[n];
    const int k = j & 3;
    if (k == 0) s->trim = clamp_add(s->trim, steps, -12, 24);
    else if (k == 1) s->lowcut = clamp_add(s->lowcut, 5 * steps, 40, 160);
    else if (k == 2) { if (j >= 4) s->level = clamp_add(s->level, steps, -12, 6); else s->quack = clamp_add(s->quack, steps, 0, 100); }
    else {                                                         // the presets: each loaded as it comes; the 13th is TE's engine
        const int from = s->p >= 0 ? s->p : preset_here(n);       // from the preset loaded last, edited or not
        const int to = preset_walk(from, steps);                  // a spin stops at raw: te amp is one detent more
        if (to < 0) { if (from == GTR_PRESETS - 1 && steps > 0) gp.raw_at = gp.frame; return; }
        // te amp is a detent of its own: turns that go on within 24 frames (0.4 s) of standing on raw are the same
        // spin, and keep it on raw, so a fast spin never switches the sound back to TE's amp by itself
        if (to == GTR_PRESETS && gp.frame - gp.raw_at < 24) { gp.raw_at = gp.frame; return; }
        if (to == GTR_PRESETS - 1) gp.raw_at = gp.frame;
        if (to < GTR_PRESETS) {
            preset_apply(n, to);
            if (presets_said < 240) { ++presets_said; op1f_log(3, LOG_FILE, 24, "guitar: synth %u loads the preset %s", n + 1, GTR_PRESET[to].name); }
            return;
        }
        slot_switch(n, 0);
        gp.quiet = gp.frame + 30;                                    // the knob's last turns kept from TE's DRIVE
        op1f_page_close(&op1f_card_guitar);
        te_said(n, "te amp");
        return;
    }
    slots_dirty |= 1u << n;
}

// ------------------------------------------------------------------------------------------------ dressing
GP_SMALL static void dress_main(u32 n, int shift) {
    char b[16];
    const int row = shift ? 4 : 0;
    for (int k = 0; k < 4; ++k) {
        const int i = row + k, w = shown_word(n, i);
        const char* v = b;
        if (i == 4) v = GTR_MODEL_NAME[vlist(w, GTR_MODELS + GTR_LEARNED)];
        else if (i == 7) v = GTR_MODE_NAME[vlist(w, GTR_MODES)];
        else { char* o = put_int(b, v100(w)); *o = 0; }
        const int a = put(T_N0 + k, knob_name(i)), c = put(T_V0 + k, v);
        if (a || c) {
            if (k < 2) shift_x(T_V0 + k, width(T_N0 + k) + GF_GAP);
            else shift_x(T_N0 + k, -(width(T_V0 + k) + GF_GAP));
        }
    }
    // the drawing: the MODEL's body and mic place, the MODE's space
    const int m = vlist(shown_word(n, 4), GTR_MODELS + GTR_LEARNED), md = vlist(shown_word(n, 7), GTR_MODES);
    if (m != gp.model) {
        gp.model = m;
        for (int i = 0; i < 4; ++i) { show(N_B0 + i, i == (m < 4 ? m : 0)); show(N_E0 + i, i == (m < 4 ? m : 0)); }
        const int place = m == 4 ? 1 : m == 5 ? 2 : m == 7 ? 3 : 0;
        const int* x = GF_MIC[place];
        move(gp.pn[N_MA], x[0], x[1], x[2], x[3], x[4], x[5]);
        x = m == 4 ? GF_MIC[0] : GF_MIC2;                          // pair's second mic: the lower bout, or the 12th fret
        move(gp.pn[N_MB], x[0], x[1], x[2], x[3], x[4], x[5]);
        show(N_MT, m != 6); show(N_MR, m == 6); show(N_MU, m != 6); show(N_MV, m == 6);
    }
    if (md != gp.mode) {
        gp.mode = md;
        show(N_WIDE, md == 1); show(N_DBL, md == 2); show(N_ROOM, md == 3); show(N_MB, md == 4);
    }
}

GP_SMALL static void dress_second(u32 n, const Op1fFrame* f) {
    char b[24];
    const Slot* s = &slots[n];
    put_db(b, s->trim); put(T_TRIM, b);
    { const char* t = INPUT_NAME; for (int i = s->input & 3; i; --i) { while (*t) ++t; ++t; } put(T_INPUT, t); }
    { char* o = put_int(b, s->lowcut); *o++ = ' '; *o++ = 'h'; *o++ = 'z'; *o = 0; put(T_CUT, b); }
    const int lv = f->shift != 0;
    int a = put(T_QN, lv ? "level" : "quack");
    if (lv) put_db(b, s->level); else { char* o = put_int(b, s->quack); *o = 0; }
    a |= put(T_QV, b);
    if (a) shift_x(T_QN, -(width(T_QV) + GF_GAP));
    // the learned slots
    if ((int)learned_on != gp.learned) { gp.learned = learned_on; for (int i = 0; i < 4; ++i) show(N_L0 + i, (learned_on >> i) & 1); }
    // the presets: the window of five around the preset loaded last, TE's cursor on it; its name lit while the values
    // are that preset's, in the list's own colour once a value was turned (edited)
    const int m = preset_here(n);
    const int at = s->p >= 0 ? s->p : m;
    const int lit = at >= 0 && m == at;
    int first = (at >= 0 ? at : 0) - 2;
    if (first > GTR_PRESETS + 1 - GF_ROWS) first = GTR_PRESETS + 1 - GF_ROWS;
    if (first < 0) first = 0;
    const int sel = at * 2 + lit;
    if (first != gp.first || sel != gp.sel) {
        gp.first = first; gp.sel = sel;
        for (int r = 0; r < GF_ROWS; ++r) {
            const int i = first + r;
            put(T_R0 + r, i == at && lit ? "" : i < GTR_PRESETS ? GTR_PRESET[i].name : "te amp");
        }
        const int r = at - first;
        put(T_RL, lit ? GTR_PRESET[at].name : "");
        if (at >= 0) { if (lit) shift_y(T_RL, r * GF_ROW_DY); move(gp.pn[N_CURSOR], 1024, 0, 0, 1024, 0, r * GF_ROW_DY); }
        show(N_CURSOR, at >= 0);
        move(gp.pn[N_BAR], 1024, 0, 0, GF_BAR[first][0], 0, GF_BAR[first][1]);
    }
}

// The tuner, a step a frame (gtr_tuner.h; at once it would take about 1.9 million cycles of one frame): the window
// taken out of the ring, the difference function in four parts, the rest; a reading every six frames. TE's dot is
// turned about its arc's centre by the cents (90 degrees for 100 cents).
GP_SMALL static int sine(int pos) {                                          // pos in 256ths of the table's step; Q15
    const int i = pos >> 8, fr = pos & 255, k = i & 255;
    return GTR_SINE[k] + (((GTR_SINE[k + 1] - GTR_SINE[k]) * fr) >> 8);
}
GP_SMALL static void tuner(u32 frame) {
    Mem* const m = mem;
    const int ph = gp.t_phase;
    if (ph == 0) {
        const u32 w = r_tune_w;
        if (w != gp.t_w_seen && w > TUNE_RING) { gp.t_w_seen = w; if (tune_take(m->tune, w, gp.tx)) gp.t_phase = 1; }
    } else if (ph <= 4) {
        const int lo = TUNE_LO - 1 + 36 * (ph - 1);
        tune_lags(gp.tx, gp.td, lo, ph == 4 ? TUNE_HI + 1 : lo + 35);
        gp.t_phase = ph + 1;
    } else {
        gp.t_phase = 0;
        const Tuning t = tune_end(gp.td);
        if (t.ok) { gp.t_cents = t.note == gp.t_note ? (3 * gp.t_cents + t.cents) >> 2 : t.cents; gp.t_note = t.note; gp.t_ok_at = frame; }
    }
    const int on = gp.t_note >= 0 && frame - gp.t_ok_at < 40;
    const int note = on ? gp.t_note : -1;
    if (note != gp.t_shown_note) {
        gp.t_shown_note = note;
        int pc = note;
        while (pc >= 12) pc -= 12;
        char b[2]; b[0] = note >= 0 ? "ccddeffggaab"[pc] : 0; b[1] = 0;
        put(T_NOTE, b);
        const int sharp = note >= 0 && ((0x54au >> pc) & 1);
        show(N_SHARP, sharp);
        if (sharp) move(gp.pn[N_SHARP], 1024, 0, 0, 1024, ((width(T_NOTE) + 1) >> 1) * 1024 + 4096, 0);
        show(N_DOT, note >= 0);
    }
    if (note >= 0 && gp.t_cents != gp.t_shown_cents) {
        gp.t_shown_cents = gp.t_cents;
        const int pos = gp.t_cents * 164;                             // 45 degrees (32 steps of the table) for 50 cents
        const int sn = sine(pos) >> 5, cs = sine(pos + 64 * 256) >> 5;
        move(gp.pn[N_DOT], cs, sn, -sn, cs, GF_DOT_CX - ((cs * GF_DOT_CX) >> 10) + ((sn * GF_DOT_CY) >> 10),
             GF_DOT_CY - ((sn * GF_DOT_CX) >> 10) - ((cs * GF_DOT_CY) >> 10));
    }
}

// The input's meter, painted at every frame: the peak since the last frame after the trim, falling 36 dB a second;
// the held peak a short bar for a second
GP_SMALL static void meter(const Op1fFrame* f, u32 n, u32 frame) {
    const u32 p = r_meter_in;
    r_meter_in = 0;
    int t = p ? tenths_db(p) + 10 * slots[n].trim : -480;
    if (t > 0) t = 0;
    if (t > gp.m_lvl) gp.m_lvl = t; else gp.m_lvl -= 6;
    if (gp.m_lvl < -480) gp.m_lvl = -480;
    if (t >= gp.m_pk) { gp.m_pk = t; gp.m_pk_at = frame; } else if (frame - gp.m_pk_at > 60) gp.m_pk -= 6;
    if (gp.m_pk < gp.m_lvl) gp.m_pk = gp.m_lvl;
    const unsigned red = OP1F_COLOUR(0xe5, 0x28, 0x17);
    if (gp.m_lvl > -480) {
        const int y = GF_METER_Y0 + (((-gp.m_lvl) * 239) >> 10);
        op1f_paint_box(f->canvas, GF_METER_X - 1, y, 2, GF_METER_Y1 - y, red);
    }
    if (gp.m_pk > -480) op1f_paint_box(f->canvas, GF_METER_X - 4, GF_METER_Y0 + (((-gp.m_pk) * 239) >> 10) - 1, 9, 2, red);
}

// ------------------------------------------------------------------------------------------------ the frame
GP_SMALL static void page_frame(const Op1fFrame* f) {
    const u32 frame = ++gp.frame;
    gp.frame = frame;
    if (!mem) return;
    if (!gp.doc) { if (!gp.tried && !f->disk) { gp.tried = 1; make_page(); } if (!gp.doc) return; }
    const u32 n = shown_slot();
    const int on = n < 8 && ((gtr_slots >> n) & 1) && slot_engine(n) == ENGINE_AMP;
    const int up = f->page == &op1f_card_guitar;
    if (gp.left != gp.seen_left) { gp.seen_left = gp.left; gp.disarmed = 1; }
    if (gp.again != gp.seen_again) { gp.seen_again = gp.again; gp.disarmed = 0; gp.asked = 0; }
    if (!up && f->screen != AMP_SCREEN) gp.disarmed = 0;
    if (up != gp.up) {
        gp.up = up;
        if (gp.said < 6) { ++gp.said; op1f_log(3, LOG_FILE, 23, "guitar: its page %s (the frame's screen %u, mode %u, synth %u)", up ? "is up" : "is down", f->screen, f->mode, n + 1); }
    }
    if (up && (!on || f->mode != 0)) { op1f_page_close(&op1f_card_guitar); return; }
    if (!up) {
        for (int j = 0; j < 8; ++j) gp.done[j] = gp.turn[j];       // turns while it is down are TE's
        gp.seen_t1 = gp.t1; gp.seen_click = gp.click;
        if (on && !gp.disarmed && f->mode == 0 && f->screen == AMP_SCREEN && !f->page && frame - gp.asked > 8) {
            gp.asked = frame;
            gp.no = 0;
            if (!op1f_page_show(&op1f_card_guitar, gp.doc, OP1F_PAGE_STAYS)) op1f_page_show(&op1f_card_guitar, gp.doc, 0);
        } else return;
    }
    // the slot shown: another one draws anew
    if (n != gp.slot) { gp.slot = n; gp.model = gp.mode = -1; gp.first = -1; gp.sel = -9; }
    if (gp.t1 != gp.seen_t1) { if ((gp.t1 - gp.seen_t1) & 1) gp.no ^= 1; gp.seen_t1 = gp.t1; }
    if (gp.click != gp.seen_click) {
        if (gp.no == 1) { slots[n].input = (slots[n].input + (int)(gp.click - gp.seen_click)) & 3; slots_dirty |= 1u << n; }
        gp.seen_click = gp.click;
    }
    for (int j = 0; j < 8; ++j) {
        const i32 d = gp.turn[j] - gp.done[j];
        const int steps = d >= 0 ? d >> 10 : -((-d) >> 10);
        if (!steps) continue;
        gp.done[j] += steps << 10;
        if (gp.no == 0) turn_main(n, j, steps); else turn_second(n, j, steps);
    }
    if (!((gtr_slots >> n) & 1)) return;                            // "te amp": the page closes
    if (gp.no != gp.shown_no) { gp.shown_no = gp.no; show(N_G1, gp.no == 0); show(N_G2, gp.no == 1); }
#ifdef GP_PROFILE
    static u32 pc[4], pm[4], pn_, pt;
    u32 c0 = cycles();
#define GP_T(i) { const u32 c1 = cycles(), d = c1 - c0; pc[i] += d; if (d > pm[i]) pm[i] = d; c0 = c1; }
#else
#define GP_T(i)
#endif
    put(T_NI, no_input && !f->shift ? "no input" : "");          // shift's words take its room
    if (gp.no == 0) { dress_main(n, f->shift != 0); GP_T(0) }
    else {
        dress_second(n, f);
        GP_T(1)
        tuner(frame);
        GP_T(2)
        if (up && f->canvas) meter(f, n, frame);
        GP_T(3)
    }
#ifdef GP_PROFILE
    if (++pn_ >= 120) { op1f_log(3, LOG_FILE, 30, "guitar: page costs over %u frames (cycles, mean/most): dress %u/%u tuner %u/%u meter %u/%u main %u/%u", pn_, udiv(pc[1], pn_), pm[1], udiv(pc[2], pn_), pm[2], udiv(pc[3], pn_), pm[3], udiv(pc[0], pn_), pm[0]); for (int i = 0; i < 4; ++i) pc[i] = pm[i] = 0; pn_ = 0; }
    (void)pt;
#endif
}

#endif
