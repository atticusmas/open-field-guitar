// guitar (OS 1.7.3+0): an acoustic guitar engine on TE's amp engine's path. The guitar's pickup (a Taylor ES2) on the
// line input, made to sound mic'd: body, quack, tone and air, squeeze, warm, space (research/guitar-engine/design.md).
//
// Where it runs. TE's amp engine (InputSynth) is the Field's only engine that plays the live input: on an amp sound the
// synth stage calls TE's AMP path once a block, which hands voice 0's render the input block itself (64 frames of left
// and right in turn, Q1.31, 44.1 kHz, in place) and the sound's eight knob words with the LFO in them, then plays the
// block through the sound's effect (T3). One place, G1 (0x8d504b78, common/gtr_g1.s), hands the AMP path our voice
// object instead of TE's when the synth slot that plays is switched over: then this render runs in TE's.
//
// Switching. T1 on TE's amp page (screen 25: TE does nothing with T1 there; the GUITAR key pill at its bottom left,
// which this pack adds to TE's own picture, says so) switches that synth sound to the engine with the preset butter,
// and our page stands in for TE's amp page. The presets' last entry, te amp, switches it back to TE's amp engine and
// gives TE's own knob values back. The switch, the engine's values and the second page's go with the sound itself
// (level 7: the member guitar_engine, gtr_values.h), so a preset saved from it plays the engine again when loaded, a
// restart keeps it, and a sound loaded without it (TE's own amp sounds) plays TE's amp engine.
//
// Values. The engine reads the sound's eight knob words, which the LFOs move: 0 BODY, 1 TONE, 2 SQUEEZE, 3 SPACE,
// 4 MODEL, 5 AIR, 6 WARM, 7 MODE (the four knobs, shift for the second row). TE fills them from its own document of
// the sound at every load and never saves what a pack writes there, so the engine's values are kept in the member (k)
// and written into the knob words at each load and at the start (gtr_values.h says why). The second page's: INPUT,
// TRIM, LOW CUT, QUACK, LEVEL, kept per slot. What moves coefficients (model, tone, air, warm's colour, pair, low cut)
// the frame function works out (gtr_design.h) and hands over as a whole set; body, squeeze, warm and space the render
// reads from the knob words itself, once a block.
//
// Learned bodies. user/pf/guitar/mine1.gir .. mine4.gir (research/guitar-engine/proto/learn_ir.py writes them; the owner
// copies them in the bootloader's drive mode) are read at the start and after the disk mode: MODEL mine 1..4.
//
// Threads. The render runs on the audio thread: no log, no file, no call of the firmware's, nothing that waits; its
// work arrays and lines are in working memory, it shares single words with the frame. The input function runs on the
// key thread: it notes keys and turns in words. The frame function (the display thread) logs, reads and writes the
// files, works out the coefficients, draws the page, and switches the engine off if the render costs too much.
#include "build_r6e_card.h"
#include "gtr_design.h"
#include "gtr_values.h"

#ifndef GTR_CAPTURE
#define GTR_CAPTURE 0                                     // the test build captures the render's in and out (engine/test)
#endif

static const int VERSION = 6;
static const char* const LOG_FILE = "op1f/guitar.cpp";
extern "C" const Op1fCard op1f_card_guitar OP1F_NAMED("op1f_card_guitar");

// ------------------------------------------------------------------------------------------------ the firmware's words
static inline u32 playing_slot() { return *(volatile u32*)0x84a01524u; }          // the synth slot the audio plays
static inline u32 shown_slot() { return *(volatile u32*)0x11904704u; }            // the synth slot the screen shows
static inline u32 slot_engine(u32 s) { return s < 8 ? ((volatile u32*)0x11904714u)[s] : 0; }   // 14: TE's amp engine
static inline volatile u32* knob_words(u32 s) { return (volatile u32*)(0x119035e0u + 32u * s); } // value << 16
static const u32 ENGINE_AMP = 14, AMP_SCREEN = 25;
// Slot s holds a sound of TE's amp engine. The only sounds whose knob words the pack writes (guitar 5): another
// engine reads its own meanings into the same eight words, and the engine's values there can take it out of its range
// (TE's cluster asserts on a note, `Cls.cpp:223 oscs <= kClsOscillatorCount`: guitar 2 to 4 wrote them into a slot the
// engine list had just turned into a cluster sound, as the base keeps a slot's values when only its engine changes).
// TE sets the word in the same load as the knob words, before the base tells the pack (seen in the emulator).
static inline int amp_sound(u32 s) { return s < 8 && slot_engine(s) == ENGINE_AMP; }

// ------------------------------------------------------------------------------------------------ the budget
// What one render takes at most, declared (as a base stage declares its cost) and held to as the base holds a stage:
// switched off until the next start when eight renders in one second take more than twice this and more than this plus
// 20,000, or when one takes more than 290,000 (half a block). Measured in the emulator (one cycle an instruction):
// research/guitar-engine/design.md, section 9.
static const u32 BUDGET = 110000, OVER = 2 * BUDGET > BUDGET + 20000 ? 2 * BUDGET : BUDGET + 20000, ONE_MOST = 290000;

// ------------------------------------------------------------------------------------------------ shared words
extern "C" volatile u32 gtr_slots OP1F_NAMED("gtr_slots");                        // bit n: synth slot n plays the engine
volatile u32 gtr_slots = 0;

struct Mem {                                              // the working memory (the card's ask, MEM_ASK bytes)
    GtrState st;
    GtrSet set[2];
    GtrLearned learned[GTR_LEARNED];
    i16 tune[4096];                                       // the input, every 4th frame (11,025 a second), for the tuner
    unsigned char file[16 + 20 * 4 + 2 * GTR_FIR_MOST];   // a learned file as read
#if GTR_CAPTURE
    i32 cap[3 * 64 * 10240];                              // 10240 blocks (14.9 s): the input's left, the out's left and right
#endif
};
#if GTR_CAPTURE
static const unsigned MEM_ASK = 40960 + 7864320;
#else
static const unsigned MEM_ASK = 40960;
#endif
static_assert(sizeof(Mem) <= MEM_ASK, "the working memory the card asks for is too small");
static Mem* volatile mem;                                 // set by the frame function once the base handed it over

static volatile u32 g_pub, g_ack, g_cur = 0xffffffffu;     // the set to take, the one taken (the render)
static volatile i32 g_kseen[8];                           // the knob words the render was handed last (the LFO in them)
static volatile u32 r_calls, r_cyc_most, r_cyc_sum, r_over, r_one_most, r_peak_in, r_peak_out, r_slot, r_tune_w;
static volatile u32 r_meter_in;                           // the input's peak since the page last read it (the page resets it)
static volatile u32 r_zero_run;                           // blocks in a row whose input was digital silence (all 128 words 0)
static int no_input;                                      // the page's NO INPUT: the engine plays and its input is silent
#if GTR_CAPTURE
static volatile u32 r_cap_blocks;
#endif

static inline u32 cycles() { u32 c; asm volatile("%0 = CYCLES;" : "=d"(c)); return c; }
static inline u32 mag(i32 v) { return v < 0 ? (v == (i32)0x80000000 ? 0x7fffffffu : (u32)-v) : (u32)v; }

// ------------------------------------------------------------------------------------------------ the render
extern "C" void gtr_render(void* te_voice, i32* io, const i32* knobs) {
    const u32 c0 = cycles();
    Mem* m = mem;
    if (!m) return;                                       // never: no slot is switched before the memory is here
    for (int k = 0; k < 8; ++k) g_kseen[k] = knobs[k];
    const u32 p = g_pub & 1;
    if (p != g_cur) { gtr_take(&m->st, &m->set[p]); g_cur = p; g_ack = p; }
    if (m->set[p].fresh != m->st.fresh_seen) {
        gtr_clear(&m->st); m->st.fresh_seen = m->set[p].fresh;
#if GTR_CAPTURE
        if (r_cap_blocks < 10240) r_cap_blocks = 0;       // the test build: the capture starts where the engine starts clean
#endif
    }
    if (m->set[p].slot != playing_slot()) {               // a sound just switched to: no set of its own yet (at most a
        for (int i = 0; i < 128; ++i) io[i] = 0;          // frame): silence, never another sound's values
        return;
    }
    u32 pin = 0;
    for (int i = 0; i < 128; ++i) { const u32 a = mag(io[i]); if (a > pin) pin = a; }
    {   // the tuner's ring: the louder side as the engine picks it, every 4th frame, 16 bits
        u32 w = r_tune_w;
        const u32 sel = m->set[p].input ? (u32)m->set[p].input : (m->st.in_sel ? m->st.in_sel : 1u);
        for (int i = 0; i < 64; i += 4) {
            const i32 l = io[2 * i], r = io[2 * i + 1];
            const i32 x = sel == 1 ? l : sel == 2 ? r : (l >> 1) + (r >> 1);
            m->tune[w & 4095] = (i16)(x >> 16); ++w;
        }
        r_tune_w = w;
    }
#if GTR_CAPTURE
    const u32 cb = r_cap_blocks;
    if (cb < 10240) for (int i = 0; i < 64; ++i) m->cap[3 * (64 * cb + i)] = io[2 * i];
#endif
    GtrLive lv;
    lv.body = v100(knobs[0]); lv.squeeze = v100(knobs[2]); lv.space = v100(knobs[3]); lv.warm = v100(knobs[6]);
    gtr_block(&m->st, &m->set[p], &lv, io);
    u32 pout = 0;
    for (int i = 0; i < 128; ++i) { const u32 a = mag(io[i]); if (a > pout) pout = a; }
#if GTR_CAPTURE
    if (cb < 10240) { for (int i = 0; i < 64; ++i) { m->cap[3 * (64 * cb + i) + 1] = io[2 * i]; m->cap[3 * (64 * cb + i) + 2] = io[2 * i + 1]; } r_cap_blocks = cb + 1; }
#endif
    if (pin) r_zero_run = 0; else r_zero_run = r_zero_run + 1;
    if (pin > r_peak_in) r_peak_in = pin;
    if (pin > r_meter_in) r_meter_in = pin;
    if (pout > r_peak_out) r_peak_out = pout;
    r_slot = playing_slot();
    const u32 used = cycles() - c0;
    if (used > r_cyc_most) r_cyc_most = used;
    if (used > r_one_most) r_one_most = used;
    if (used > OVER) ++r_over;
    r_cyc_sum += used;
    ++r_calls;
    (void)te_voice;
}

// Our voice object: its first word points at a table whose word +8 is the render, as the AMP path reads a voice.
static void* const gtr_table[3] = { 0, 0, (void*)gtr_render };
extern "C" void* const gtr_object[1] OP1F_NAMED("gtr_object");
void* const gtr_object[1] = { (void*)gtr_table };

// ------------------------------------------------------------------------------------------------ slots and presets
// What a synth sound keeps of the engine: the member `guitar_engine` of the sound (level 7 of the base; its form and
// why the engine's values are in it: gtr_values.h). It goes with the sound into a preset and comes back with it; a
// sound loaded without it plays TE's amp engine.
static Slot slots[8];                                     // the frame function's
static u32 slots_dirty;                                   // bit n: slot n's member to be set
static u32 slot_set_at[8];                                // the frame of slot n's last member set (one each 6 frames at most)
static volatile u32 k_told;                               // bit n: the base told something of slot n (guitar_changed)
static volatile unsigned char k_how[8];                   // what the base told of slot n last (OP1F_KEPT_*)
static const char* const KEY = "guitar_engine";
static int presets_said;                                  // lines said of presets loaded (at most 240 a start)
static int switched_off;                                  // the budget switched the engine off until the next start

// The engine's values of slot n into its knob words, and back. Every write of the pack's into the knob words is held
// to an amp sound here and in preset_apply and the page's turn_main (amp_sound).
GTR_SMALL static void words_put(u32 n, const u32* k) { if (!amp_sound(n)) return; volatile u32* w = knob_words(n); for (int i = 0; i < 8; ++i) w[i] = (k[i] & 0x7fffu) << 16; }
GTR_SMALL static void words_now(u32 n, u32* out) { volatile u32* w = knob_words(n); for (int i = 0; i < 8; ++i) out[i] = w[i]; }
// After the page wrote slot n's knob words: the member takes them (only our own writes are taken: a load of TE's
// rewrites the knob words before the base tells it, and is never taken for the engine's).
GTR_SMALL static void k_take(u32 n) {
    if (!amp_sound(n)) return;                            // another engine's words are never the engine's values
    volatile u32* w = knob_words(n);
    for (int i = 0; i < 8; ++i) slots[n].k[i] = (w[i] >> 16) & 0x7fffu;
    slots[n].has_k = 1;
    slots_dirty |= 1u << n;
}
GTR_SMALL static int preset_here(u32 n) { u32 w[8]; words_now(n, w); return preset_of(w, slots[n].lowcut, slots[n].quack); }

// A preset onto slot n: its eight values (into the knob words, where the engine and the page read them, and into the
// member) and its low cut and quack. TRIM, INPUT and LEVEL stay: they belong to the guitar and its cable.
GTR_SMALL static void preset_apply(u32 n, int which) {
    if (!amp_sound(n)) return;
    u32 w[8];
    preset_words(which, w);
    volatile u32* kw = knob_words(n);
    for (int i = 0; i < 8; ++i) kw[i] = w[i];
    slots[n].lowcut = GTR_PRESET[which].v[8]; slots[n].quack = GTR_PRESET[which].v[9];
    slots[n].p = which;
    k_take(n);
}

static u32 fresh_count = 1;
#if GTR_CAPTURE
static int test_preset = 0, test_model = -1;             // the test build: which preset T1 switches to (test.bin)
#endif
// The line for a sound given back to TE's amp engine, with the words it got back.
GTR_SMALL static void te_said(u32 n, const char* by) {
    volatile u32* w = knob_words(n);
    op1f_log(3, LOG_FILE, 8, "guitar: synth %u plays TE's amp engine again (%s; TE's own values back: %u %u %u %u %u %u %u %u)", n + 1, by,
             w[0] >> 16, w[1] >> 16, w[2] >> 16, w[3] >> 16, w[4] >> 16, w[5] >> 16, w[6] >> 16, w[7] >> 16);
}
GTR_SMALL static void slot_switch(u32 n, int on) {
    if (n >= 8) return;
    volatile u32* w = knob_words(n);
    if (on) {
        if (!amp_sound(n)) return;                                           // only an amp sound is switched on
        for (int k = 0; k < 8; ++k) slots[n].te[k] = (w[k] >> 16) & 0x7fffu;   // TE's own values, to give back
        slots[n].has_te = 1;
        slots[n].on = 1;
#if GTR_CAPTURE
        preset_apply(n, test_preset);                                        // the test build: user/pf/guitar/test.bin
        if (test_model >= 0) { knob_words(n)[4] = wlist(test_model, GTR_MODEL_COUNT); k_take(n); }
#else
        preset_apply(n, 0);                                                  // butter
#endif
        ++fresh_count;
        gtr_slots = gtr_slots | (1u << n);
    } else {
        gtr_slots = gtr_slots & ~(1u << n);
        if (slots[n].has_te) words_put(n, slots[n].te);
        slots[n].on = 0;
    }
    slots_dirty |= 1u << n;
}

// The base tells: a sound loaded onto a slot, the slot's engine changed, the values saved, the start, the values let go.
// It only notes; the frame function reads the value.
extern "C" void guitar_changed(unsigned where, unsigned which, unsigned how) OP1F_NAMED("guitar_changed");
extern "C" void guitar_changed(unsigned where, unsigned which, unsigned how) {
    if (where != (unsigned)OP1F_KEEP_SYNTH || which > 7 || how == (unsigned)OP1F_KEPT_SAVED) return;
    k_how[which] = (unsigned char)how;                    // the last word told, for the log line
    k_told = k_told | (1u << which);
}
GTR_SMALL static const char* told_text(u32 n) {
    const u32 h = k_how[n];
    return h == (u32)OP1F_KEPT_LOADED ? "a load" : h == (u32)OP1F_KEPT_ENGINE ? "the slot's engine changed"
         : h == (u32)OP1F_KEPT_START ? "the start" : h == (u32)OP1F_KEPT_DROPPED ? "the start, its values let go" : "told";
}

// Slot n plays the engine: its values into the knob words and the render takes the slot. Only for an amp sound whose
// member says on (slot_loaded, slots_frame). TE has just put its own document's words there; the engine's are the
// member's `k`. A member of guitar 1 has none: a sound whose words are one of the presets exactly (guitar 1's sound
// files) keeps them; any other (TE's words, as a restart under guitar 1 left the owner's sound) gets butter, as
// switching on gives.
GTR_SMALL static const char* slot_claim(u32 n) {
    const char* how;
    if (slots[n].has_k) {
        words_put(n, slots[n].k);
        if (slots[n].p < 0) slots[n].p = preset_here(n);
        how = "its values put back from its sound";
    } else {
        const int m = preset_here(n);
        if (m >= 0) { slots[n].p = m; k_take(n); how = "the preset its knobs are"; }
        else { preset_apply(n, 0); how = "no values of its own (guitar 1's): butter"; }
    }
    gtr_slots = gtr_slots | (1u << n);
    ++fresh_count;
    return how;
}

// A sound's member read (r > 0: its text; else none), at a load, a change of the slot's engine or the start: the
// engine plays the sound when the member says on and the sound is an amp sound. The base keeps a slot's values when
// only its engine changes (the engine list), so a member that says on can stand on another engine's sound: then the
// engine leaves the sound as it is (nothing written, the member kept as it is) and plays again if the slot turns back
// into an amp sound (slots_frame).
GTR_SMALL static const char* slot_loaded(u32 n, int r, const char* text) {
    if (r > 0) slot_parse(&slots[n], text); else slot_defaults(&slots[n]);
    gtr_slots = gtr_slots & ~(1u << n);
    ++fresh_count;
    if (!slots[n].on || !amp_sound(n) || switched_off) return "";
    return slot_claim(n);
}

static int keeps_said, foreign_said, other_said;
static u32 foreign_seen;                                  // bit n: slot n's knob words were seen other than the member's
GTR_SMALL static void other_line(u32 n, const char* why, const char* text) {   // a member that says on, on no amp sound
    if (other_said >= 24) return;
    ++other_said;
    op1f_log(3, LOG_FILE, 16, "guitar: synth %u holds a sound of TE's engine %u, not an amp sound (%s): the guitar engine leaves it as it is, nothing written into it; it plays again if the sound turns back into an amp sound (its sound's value: %s)",
             n + 1, slot_engine(n), why, text);
}
GTR_SMALL static void slots_frame(u32 frame) {
    static char text[GTR_TEXT_ROOM];
    const u32 told = k_told;
    for (u32 n = 0; n < 8; ++n) {
        if ((told >> n) & 1) {
            const int r = op1f_value_get(&op1f_card_guitar, OP1F_KEEP_SYNTH, n, KEY, text, sizeof text);
            if (r == OP1F_NOT_NOW) continue;                                   // asked again at the next frame
            k_told = k_told & ~(1u << n);
            slots_dirty &= ~(1u << n);                                         // what was to be set was the sound before
            const int was = (gtr_slots >> n) & 1;
            const char* how = slot_loaded(n, r, text);
            const int now = (gtr_slots >> n) & 1;
            foreign_seen &= ~(1u << n);
            if (slots[n].on && !now && !switched_off) other_line(n, told_text(n), text);
            else if (was || now)
                op1f_log(3, LOG_FILE, 2, "guitar: synth %u %s (its sound's value: %s)%s%s", n + 1, now ? "plays the guitar engine" : amp_sound(n) ? "plays TE's amp engine" : "holds another engine's sound",
                         r > 0 ? text : "none", now ? "; " : "", how);
        }
        // between the base's words: the engine plays a slot only while its sound is an amp sound (TE sets a slot's
        // engine in the same load as its knob words, before the base tells; this holds a later change too)
        if (!((k_told >> n) & 1)) {
            const int want = slots[n].on && amp_sound(n) && !switched_off, has = (gtr_slots >> n) & 1;
            if (has && !want) {
                gtr_slots = gtr_slots & ~(1u << n);
                ++fresh_count;
                if (slots[n].on) { slot_text(&slots[n], text); other_line(n, "its engine changed", text); }
            } else if (want && !has) {
                const char* how = slot_claim(n);
                if (other_said < 24) { ++other_said; op1f_log(3, LOG_FILE, 17, "guitar: synth %u is an amp sound again: it plays the guitar engine; %s", n + 1, how); }
            }
        }
        // the knob words of a slot that plays the engine are the member's but while the page writes them: a change of
        // anyone else's is said once (the next load or start puts the member's back)
        if (((gtr_slots >> n) & 1) && slots[n].has_k && !((k_told >> n) & 1) && !((foreign_seen >> n) & 1) && amp_sound(n)) {
            volatile u32* w = knob_words(n);
            int i = 0;
            while (i < 8 && ((w[i] >> 16) & 0x7fffu) == slots[n].k[i]) ++i;
            if (i < 8) {
                foreign_seen |= 1u << n;
                if (foreign_said < 8) { ++foreign_said; op1f_log(2, LOG_FILE, 13, "guitar: synth %u's knob word %d is %u, the engine's value %u: written by TE or another pack", n + 1, i, (w[i] >> 16) & 0x7fffu, slots[n].k[i]); }
            }
        }
        if (((slots_dirty >> n) & 1) && frame - slot_set_at[n] >= 6) {
            slot_text(&slots[n], text);
            const int r = op1f_value_set(&op1f_card_guitar, OP1F_KEEP_SYNTH, n, KEY, text);
            if (r == OP1F_NOT_NOW) continue;
            slots_dirty &= ~(1u << n);
            slot_set_at[n] = frame;
            if (r != 0 && keeps_said < 8) { ++keeps_said; op1f_log(3, LOG_FILE, 3, "guitar: synth %u's value not kept with the sound (%d): %s", n + 1, r, text); }
        }
    }
}

// ------------------------------------------------------------------------------------------------ learned files
static unsigned char learned_on;                          // bit n: mine n + 1 is in
GTR_SMALL static void learned_load() {
    static const char* const names[4] = {"mine1.gir", "mine2.gir", "mine3.gir", "mine4.gir"};
    Mem* m = mem;
    unsigned char* buf = m->file;
    learned_on = 0;
    for (int i = 0; i < GTR_LEARNED; ++i) {
        const int n = op1f_read(&op1f_card_guitar, 0, names[i], buf, sizeof m->file);
        if (n > 0 && gtr_learned_load(&m->learned[i], buf, n)) learned_on |= 1u << i;
        if (n > 0) op1f_log(3, LOG_FILE, 4, "guitar: %s %s (%d bytes: %d taps, %d biquads)", names[i],
                            (learned_on >> i) & 1 ? "read: mine" : "is not a learned body", n, m->learned[i].taps, m->learned[i].n_bq);
    }
}

// ------------------------------------------------------------------------------------------------ the values of a slot
GTR_SMALL static void values_of(u32 n, GtrValues* v) {
    i32 k[8];
    const int live = n == r_slot && ((gtr_slots >> n) & 1);
    for (int i = 0; i < 8; ++i) k[i] = live ? g_kseen[i] : (i32)knob_words(n)[i];
    v->body = v100(k[0]); v->tone = v100(k[1]); v->squeeze = v100(k[2]); v->space = v100(k[3]);
    v->model = vlist(k[4], GTR_MODEL_COUNT); v->air = v100(k[5]); v->warm = v100(k[6]); v->mode = vlist(k[7], GTR_MODES);
    const Slot* s = &slots[n];
    v->lowcut_hz = s->lowcut; v->quack = s->quack; v->trim_db = s->trim; v->level_db = s->level; v->input = s->input;
}
GTR_SMALL static int same_values(const GtrValues* a, const GtrValues* b) {
    return a->model == b->model && a->tone == b->tone && a->air == b->air && a->warm == b->warm && a->space == b->space &&
           a->mode == b->mode && a->lowcut_hz == b->lowcut_hz && a->quack == b->quack && a->trim_db == b->trim_db &&
           a->level_db == b->level_db && a->input == b->input;
}

// ------------------------------------------------------------------------------------------------ text
static inline u32 div10(u32 u) { return (u * 52429u) >> 19; }                       // exact below 81920
GTR_SMALL static int tenths_db(u32 p) {                                                      // a Q31 peak in tenths of a dBFS
    if (!p) return -1999;
    int n = 31; while (!(p >> n)) --n;
    const u32 mm = n >= 16 ? p >> (n - 16) : p << (16 - n);
    const u32 f = mm - 65536u, bow = (f * (65536u - f)) >> 16;
    const i32 l2 = (n - 31) * 65536 + (i32)f + (i32)((bow * 22713u) >> 16);
    return (l2 * 60 + ((l2 * 211) >> 10)) >> 16;
}
GTR_SMALL static const char* db_text(char* b, int t) {
    char* o = b;
    if (t < 0) { *o++ = '-'; t = -t; }
    if (t > 9999) t = 9999;
    const int w = (int)div10((u32)t), d = t - 10 * w, w1 = (int)div10((u32)w), w2 = (int)div10((u32)w1);
    if (w >= 100) *o++ = (char)('0' + w2);
    if (w >= 10) *o++ = (char)('0' + w1 - 10 * w2);
    *o++ = (char)('0' + w - 10 * w1); *o++ = '.'; *o++ = (char)('0' + d); *o = 0;
    return b;
}
GTR_SMALL static u32 udiv(u32 a, u32 b) {                                                    // no division by a variable: no runtime
    if (!b) return 0;
    u32 q = 0, r = 0;
    for (int i = 31; i >= 0; --i) { r = (r << 1) | ((a >> i) & 1); if (r >= b) { r -= b; q |= 1u << i; } }
    return q;
}

// The page (guitar_page.h) is handed what it may use: the words and helpers above (shown_slot, slot_engine, knob_words,
// gtr_slots, slots[] and slots_dirty, gtr_values.h's words, preset_apply, preset_here, k_take, slot_switch, GTR_* names,
// learned_on, g_kseen, r_meter_in, mem->tune and r_tune_w with gtr_tuner.h's tune, no_input). It defines page_frame (the
// end of every frame), page_input (an event while its page is up) and page_t1_back (any other event in the synth mode).
#include "gtr_tuner.h"
#include "guitar_page.h"

// ------------------------------------------------------------------------------------------------ keys
static volatile u32 i_t1_on;                              // T1 on TE's amp page (our page notes its own T1)
extern "C" int guitar_input(const Op1fInput* e) OP1F_NAMED("guitar_input");
extern "C" int guitar_input(const Op1fInput* e) {
    if (e->mode != 0) return 0;
    if (e->mine) return page_input(e);                    // our page is up: it takes what it uses
    if (page_t1_back(e)) return 1;
    if (e->what == OP1F_DOWN && e->key == 6 && e->screen == AMP_SCREEN && slot_engine(shown_slot()) == ENGINE_AMP &&
        !((gtr_slots >> shown_slot()) & 1) && mem) { ++i_t1_on; return 1; }
    return 0;
}

// ------------------------------------------------------------------------------------------------ the frame
static int frames_seen, memory_said, off_said;
static u32 last_ms, last_calls, last_over, over_window_ms, said_slots = 0xffffffffu, played_slot = 0xffffffffu;
static u32 said_on, said_off;
static GtrValues designed; static int designed_ok; static u32 designed_slot = 0xffffffffu, designed_fresh;
static int learned_read;
static int disk_was;
static int hint_state = -1, hint_misses;                  // the GUITAR pill on TE's amp page: shown (1), hidden (0), unknown
static u32 hint_tried;
#if GTR_CAPTURE
static u32 cap_files;
#endif

extern "C" void guitar_frame(const Op1fFrame* f) OP1F_NAMED("guitar_frame");
extern "C" void guitar_frame(const Op1fFrame* f) {
    if (!f) return;
    if (++frames_seen == 1)
        op1f_log(3, LOG_FILE, 1, "guitar: version %d runs: T1 on TE's amp page (the GUITAR pill) switches an amp sound to the guitar engine (te amp, the presets' last entry, switches it back); %u cycles a block declared", VERSION, BUDGET);
    // the working memory, then the files
    if (!mem) {
        Mem* m = (Mem*)op1f_memory(&op1f_card_guitar, 0);
        if (m) {
            gtr_clear(&m->st);
            m->set[0].slot = m->set[1].slot = 0xffffffffu;               // no set yet: the render keeps silent
            mem = m;
            op1f_log(3, LOG_FILE, 5, "guitar: working memory %u bytes at %08x", (u32)sizeof(Mem), (u32)m);
        } else if (frames_seen > 600 && !memory_said) {
            memory_said = 1;
            op1f_log(3, LOG_FILE, 6, "guitar: no working memory after 600 frames: the engine stays off");
        }
    }
    if (mem && !learned_read && !f->disk) {
        learned_read = 1; learned_load();
#if GTR_CAPTURE
        unsigned char tb[2];
        if (op1f_read(&op1f_card_guitar, 0, "test.bin", tb, 2) == 2) { test_preset = tb[0] < GTR_PRESETS ? tb[0] : 0; test_model = tb[1] < 12 ? tb[1] : -1; }
        op1f_log(3, LOG_FILE, 12, "guitar: the test build: T1 switches to preset %d, model %d", test_preset, test_model);
#endif
    }
    if (disk_was && !f->disk && mem) learned_load();                         // the computer may have brought files
    disk_was = f->disk;
    if (!mem) { page_frame(f); return; }
    // T1 on TE's amp page: the sound to the engine; on our page (the page notes it): back to TE's
    if (i_t1_on != said_on) { said_on = i_t1_on; const u32 n = shown_slot(); if (n < 8 && !switched_off && amp_sound(n)) { slot_switch(n, 1); op1f_log(3, LOG_FILE, 7, "guitar: synth %u plays the guitar engine (preset butter; TE's own values kept for te amp)", n + 1); } }
    if (i_t1_off != said_off) { said_off = i_t1_off; const u32 n = shown_slot(); if (n < 8 && ((gtr_slots >> n) & 1)) { slot_switch(n, 0); te_said(n, "T1"); } }
    // the sounds' values: what the base told, and the members to set
    slots_frame((u32)frames_seen);
    // the set: worked out when what it is made of changed, handed over when the render took the last one; only for a
    // slot that plays the engine
    const u32 n = playing_slot() < 8 ? playing_slot() : 0;
    if (n != played_slot) { played_slot = n; ++fresh_count; }
    GtrValues v;
    values_of(n, &v);
    if (((gtr_slots >> n) & 1) && (!designed_ok || !same_values(&v, &designed) || designed_slot != n || designed_fresh != fresh_count) && g_ack == g_pub) {
        const u32 k = (g_pub & 1) ^ 1;
        const GtrLearned* L[GTR_LEARNED];
        for (int i = 0; i < GTR_LEARNED; ++i) L[i] = (learned_on >> i) & 1 ? &mem->learned[i] : 0;
        gtr_design(&mem->set[k], &v, L);
        mem->set[k].fresh = fresh_count;
        mem->set[k].slot = n;
        g_pub = k;
        designed = v; designed_ok = 1; designed_slot = n; designed_fresh = fresh_count;
    }
    if (g_cur == 0xffffffffu) g_ack = g_pub;               // nothing taken yet: the render takes the set at its first block
    // the budget: off until the next start, as the base holds a stage
    if (!switched_off) {
        const u32 overs = r_over;
        if (f->ms - over_window_ms >= 1000) { over_window_ms = f->ms; last_over = overs; }
        if (overs - last_over >= 8 || r_one_most > ONE_MOST) {
            switched_off = 1;
            gtr_slots = 0;
            op1f_log(3, LOG_FILE, 9, "guitar: switched off until the next start: %u renders over %u cycles in a second, the most %u (declared %u); TE's amp engine plays", overs - last_over, OVER, r_one_most, BUDGET);
        }
    }
    if (gtr_slots != said_slots) { said_slots = gtr_slots; }
    // NO INPUT: the engine played in the last frames and its input was digital silence for 1.5 s (1034 blocks): nothing
    // comes in (no cable, or a source with nothing on it). Gone at the first block with anything in it.
    {
        static u32 calls_seen, calls_at;
        const u32 calls = r_calls;
        if (calls != calls_seen) { calls_seen = calls; calls_at = (u32)frames_seen; }
        no_input = (u32)frames_seen - calls_at < 30 && r_zero_run >= 1034;
    }
    // the GUITAR pill on TE's amp page (inputsynth.svg, the picture this pack puts together there): shown while T1 there
    // can switch a sound to the engine, hidden after the budget switched the engine off
    {
        const int want = !switched_off;
        if (want != hint_state && (u32)frames_seen - hint_tried >= 30 && hint_misses < 40) {
            hint_tried = (u32)frames_seen;
            void* d = op1f_screen((int)AMP_SCREEN);
            void* h = d ? op1f_node(d, "gtr_hint") : 0;
            if (h) {
                op1f_show(h, want);
                if (hint_state < 0) op1f_log(3, LOG_FILE, 14, "guitar: the GUITAR pill on TE's amp page is %s", want ? "shown: T1 there switches an amp sound to the engine" : "hidden");
                hint_state = want;
            } else if (++hint_misses == 40) {
                op1f_log(2, LOG_FILE, 15, "guitar: TE's amp page has no GUITAR pill (%s): T1 on it still switches an amp sound to the engine", d ? "another picture of it is shown" : "its screen was not found");
            }
        }
    }
    // once a second while the engine plays: what came in, what went out, what it cost
    if (f->ms - last_ms >= 1000) {
        const u32 calls = r_calls, blocks = calls - last_calls;
        if (blocks && designed_slot == r_slot && r_slot < 8) {
            char ti[8], to[8];
            const Slot* s = &slots[r_slot];
            const int at = preset_here(r_slot), on = (gtr_slots >> r_slot) & 1;   // switched off within the second: TE's now
            op1f_log(3, LOG_FILE, 10, "guitar: synth %u, %s%s, %u blocks; in %s out %s dBFS%s; body %d %s, tone %d air %d, squeeze %d warm %d, space %d %s; low cut %d, quack %d, trim %d, level %d; %u cycles at most, %u average",
                     r_slot + 1, !on ? "now TE's amp" : s->p >= 0 ? GTR_PRESET[s->p].name : "no preset", on && s->p >= 0 && at != s->p ? " edited" : "", blocks,
                     db_text(ti, tenths_db(r_peak_in)), db_text(to, tenths_db(r_peak_out)), no_input ? " (no input)" : "", v100(g_kseen[0]),
                     GTR_MODEL_NAME[designed.model], designed.tone, designed.air, v100(g_kseen[2]), v100(g_kseen[6]), v100(g_kseen[3]),
                     GTR_MODE_NAME[designed.mode], s->lowcut, s->quack, s->trim, s->level, r_cyc_most, udiv(r_cyc_sum, blocks));
        }
        r_peak_in = r_peak_out = 0; r_cyc_most = 0; r_cyc_sum = 0;
        last_calls = calls; last_ms = f->ms;
    }
#if GTR_CAPTURE
    // the test build: the render's first 10240 blocks, contiguous (int32 a frame: in L, out L, out R), written once
    // full to cap0.raw .. cap7.raw, a megabyte each (op1f_write's most), one file a frame
    if (r_cap_blocks >= 10240 && !f->disk && cap_files < 8) {
        char name[12] = {'c', 'a', 'p', (char)('0' + cap_files), '.', 'r', 'a', 'w', 0};
        const u32 at = cap_files * 1048576u, total = (u32)sizeof mem->cap, len = total - at > 1048576u ? 1048576u : total - at;
        const int r = op1f_write(&op1f_card_guitar, 0, name, (const unsigned char*)mem->cap + at, len);
        if (r != OP1F_NOT_NOW) { op1f_log(3, LOG_FILE, 11, "guitar: capture %s written (%d)", name, r); ++cap_files; }
    }
#endif
    (void)off_said;
    page_frame(f);
}
