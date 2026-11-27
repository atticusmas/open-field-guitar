#!/usr/bin/env python3
"""The guitar engine's constant tables (engine/gtr_consts.h), with the standard library alone (the build has no numpy).

  python3 -I scripts/gen_guitar_tables.py

What is constant is computed here; what follows a knob is worked out on the unit by the frame function (engine/
gtr_design.h) from the constants below:
  - the eight voicings (MODEL 0..7): their biquads in Q30 and the level each takes back (Q24), from the acoustics in
    research/guitar-engine/design.md section 4 (the same numbers as proto/chain.py's MODELS);
  - the low cut: a second-order high-pass, Q 0.7071, 40..160 Hz in 5 Hz steps (25 sets, Q30);
  - for each filter whose gain a knob moves (tone, air, warm, pair): cos w and alpha = sin w / (2 Q) in Q30;
  - the fixed filters (quack's band, wide's high-pass), the dynamics' one-pole steps, the tables by value 0..100
    (squeeze, warm, double), sine, log2, exp2: as research/guitar-engine/proto/gen_tables.py makes them;
  - the twelve presets of design.md section 6 (values 0..100; model and mode by index; low cut in Hz).
All filters are RBJ's cookbook at 44.1 kHz, as proto/dsp.py.
"""
import math, os
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(HERE, "engine", "gtr_consts.h")
FS = 44100.0

# the voicings: (name as the page shows it, biquads). Kinds: ("peak", f, q, gain dB), ("highshelf", f, gain dB)
MODELS = [
    ("grand", [("peak", 100, 4.0, 6.0), ("peak", 195, 3.0, 6.0), ("peak", 290, 4.0, 2.0), ("peak", 700, 1.2, -4.0),
               ("peak", 1800, 1.0, -3.0), ("peak", 3200, 1.5, 1.5), ("highshelf", 9500, -3.0)]),
    ("dread", [("peak", 98, 4.0, 8.0), ("peak", 185, 3.0, 5.0), ("peak", 450, 1.5, -2.0), ("peak", 720, 1.2, -4.0),
               ("peak", 1800, 1.0, -3.0), ("highshelf", 9000, -3.0)]),
    ("parlor", [("peak", 125, 4.0, 4.0), ("peak", 225, 3.0, 5.0), ("peak", 600, 1.5, -1.0), ("peak", 1500, 1.0, -2.0),
                ("peak", 3500, 1.5, 2.0), ("highshelf", 10000, -2.0)]),
    ("jumbo", [("peak", 92, 3.5, 8.0), ("peak", 175, 3.0, 6.0), ("peak", 320, 2.0, 2.0), ("peak", 750, 1.0, -5.0),
               ("peak", 2000, 1.0, -3.0), ("highshelf", 9000, -4.0)]),
    ("lower bout", [("peak", 100, 3.0, 9.0), ("peak", 200, 2.5, 6.0), ("peak", 800, 1.0, -4.0), ("peak", 2500, 1.0, -3.0),
                    ("highshelf", 7000, -5.0)]),
    ("14th fret", [("peak", 105, 4.0, 3.0), ("peak", 200, 3.0, 4.0), ("peak", 700, 1.2, -3.0), ("peak", 1800, 1.0, -2.0),
                   ("peak", 5000, 1.2, 2.0), ("highshelf", 12000, 1.0)]),
    ("ribbon", [("peak", 100, 3.0, 6.0), ("peak", 200, 2.5, 5.0), ("peak", 1200, 0.8, -2.0), ("highshelf", 5000, -8.0)]),
    ("far", [("peak", 110, 3.0, 2.0), ("peak", 220, 2.0, 3.0), ("peak", 700, 1.2, -2.0), ("highshelf", 8000, -4.0)]),
]
MODES = ["mono", "wide", "double", "room", "pair"]
# design.md section 6: body model tone air squeeze warm space mode lowcut quack (trim, level, input are 0)
PRESETS = [
    ("butter", 75, 0, 47, 30, 45, 25, 30, 1, 70, 55),
    ("studio-pair", 85, 5, 50, 35, 30, 10, 70, 4, 60, 50),
    ("fingerstyle", 85, 4, 45, 30, 30, 15, 35, 3, 55, 35),
    ("strum", 65, 0, 56, 40, 65, 20, 60, 2, 95, 75),
    ("porch", 70, 1, 45, 20, 40, 35, 60, 3, 70, 55),
    ("bedroom", 60, 7, 38, 0, 75, 70, 15, 0, 140, 60),
    ("emma", 55, 2, 42, 10, 70, 55, 55, 3, 110, 50),
    ("underwater", 60, 6, 30, 0, 80, 80, 85, 2, 120, 40),
    ("absolutely", 70, 7, 48, 20, 70, 60, 70, 3, 80, 50),
    ("close", 90, 5, 50, 25, 20, 10, 10, 1, 60, 45),
    ("double-track", 75, 0, 48, 20, 55, 35, 80, 2, 90, 55),
    ("raw", 0, 0, 50, 0, 0, 0, 0, 0, 40, 0),
]


def peak(f, q, g):
    a = 10 ** (g / 40.0); w = 2 * math.pi * f / FS; al = math.sin(w) / (2 * q)
    b = [1 + al * a, -2 * math.cos(w), 1 - al * a]; aa = [1 + al / a, -2 * math.cos(w), 1 - al / a]
    return [x / aa[0] for x in b], [x / aa[0] for x in aa]


def shelf(f, g, high, q=0.7071):
    a = 10 ** (g / 40.0); w = 2 * math.pi * f / FS; c, s = math.cos(w), math.sin(w); al = s / (2 * q)
    sa = 2 * math.sqrt(a) * al
    if high:
        b = [a * ((a + 1) + (a - 1) * c + sa), -2 * a * ((a - 1) + (a + 1) * c), a * ((a + 1) + (a - 1) * c - sa)]
        aa = [(a + 1) - (a - 1) * c + sa, 2 * ((a - 1) - (a + 1) * c), (a + 1) - (a - 1) * c - sa]
    else:
        b = [a * ((a + 1) - (a - 1) * c + sa), 2 * a * ((a - 1) - (a + 1) * c), a * ((a + 1) - (a - 1) * c - sa)]
        aa = [(a + 1) + (a - 1) * c + sa, -2 * ((a - 1) + (a + 1) * c), (a + 1) + (a - 1) * c - sa]
    return [x / aa[0] for x in b], [x / aa[0] for x in aa]


def hp2(f, q=0.7071):
    w = 2 * math.pi * f / FS; al = math.sin(w) / (2 * q); c = math.cos(w)
    b = [(1 + c) / 2, -(1 + c), (1 + c) / 2]; aa = [1 + al, -2 * c, 1 - al]
    return [x / aa[0] for x in b], [x / aa[0] for x in aa]


def bp(f, q):
    w = 2 * math.pi * f / FS; al = math.sin(w) / (2 * q)
    b = [al, 0, -al]; aa = [1 + al, -2 * math.cos(w), 1 - al]
    return [x / aa[0] for x in b], [x / aa[0] for x in aa]


def design(spec):
    out = []
    for s in spec:
        if s[0] == "peak": out.append(peak(s[1], s[2], s[3]))
        elif s[0] == "highshelf": out.append(shelf(s[1], s[2], True))
        elif s[0] == "lowshelf": out.append(shelf(s[1], s[2], False))
    return out


def response_db(bqs, f):
    z = complex(math.cos(2 * math.pi * f / FS), -math.sin(2 * math.pi * f / FS))
    h = 1.0
    for b, a in bqs:
        h *= (b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)
    return 20 * math.log10(abs(h))


def model_gain_db(spec):
    """The level a voicing adds to a pink spectrum 80 Hz..10 kHz (200 points, geometric), to be taken back: as
    proto/chain.py's model_gain_db."""
    bqs = design(spec)
    fs = [80.0 * (10000.0 / 80.0) ** (i / 199.0) for i in range(200)]
    num = sum((1.0 / f) * 10 ** (response_db(bqs, f) / 10) for f in fs)
    den = sum(1.0 / f for f in fs)
    return 10 * math.log10(num / den)


def q30(v):
    return max(-2**31, min(2**31 - 1, int(round(v * 2**30))))


def coefs(b, a):
    return [q30(b[0]), q30(b[1]), q30(b[2]), q30(a[1]), q30(a[2])]


def cq(lst):
    return "{%s}" % ", ".join(str(x) for x in lst)


def main():
    L = ["// Made by scripts/gen_guitar_tables.py. Do not edit.", "#ifndef GTR_CONSTS_H", "#define GTR_CONSTS_H", ""]
    L.append("enum { GTR_MODELS = %d, GTR_MODES = %d, GTR_PRESETS = %d, GTR_LEARNED = 4 };" % (len(MODELS), len(MODES), len(PRESETS)))
    L.append("// the voicings: biquads b0 b1 b2 a1 a2 (Q30), unused ones unity; the level each takes back (Q24)")
    L.append("struct GtrModel { int n; int bq[7][5]; int gain_q24; };")
    L.append("static const GtrModel GTR_MODEL[%d] = {" % len(MODELS))
    for name, spec in MODELS:
        bqs = [coefs(b, a) for b, a in design(spec)]
        bqs += [[1 << 30, 0, 0, 0, 0]] * (7 - len(bqs))
        g = 10 ** (-model_gain_db(spec) / 20)
        L.append("  {%d, {%s}, %d},   // %s" % (len(spec), ", ".join(cq(x) for x in bqs), int(round(g * (1 << 24))), name))
    L.append("};")
    names = [m[0] for m in MODELS] + ["mine 1", "mine 2", "mine 3", "mine 4"]
    L.append("static const char* const GTR_MODEL_NAME[%d] = {%s};" % (len(names), ", ".join('"%s"' % n for n in names)))
    L.append("static const char* const GTR_MODE_NAME[%d] = {%s};" % (len(MODES), ", ".join('"%s"' % n for n in MODES)))
    L.append("// the low cut: 40..160 Hz in 5 Hz steps, Q 0.7071")
    L.append("static const int GTR_LOWCUT[25][5] = {%s};" % ", ".join(cq(coefs(*hp2(40 + 5 * i))) for i in range(25)))
    L.append("// cos w and sin w / (2 Q), Q30, of the filters a knob moves: tone 250 Hz low shelf and 2.5 kHz high shelf, air")
    L.append("// 10 kHz high shelf, warm 200 Hz low shelf and 8 kHz high shelf, pair 250 Hz low shelf, 3 kHz high shelf, 1.2 kHz peak (Q 1)")
    for nm, f, q in (("TONE_LO", 250, 0.7071), ("TONE_HI", 2500, 0.7071), ("AIR", 10000, 0.7071), ("WARM_LO", 200, 0.7071),
                     ("WARM_HI", 8000, 0.7071), ("PAIR_LO", 250, 0.7071), ("PAIR_HI", 3000, 0.7071), ("PAIR_PK", 1200, 1.0)):
        w = 2 * math.pi * f / FS
        L.append("#define GTR_C_%s %d\n#define GTR_AL_%s %d" % (nm, q30(math.cos(w)), nm, q30(math.sin(w) / (2 * q))))
    L.append("static const int GTR_QUACK_BP[5] = %s;" % cq(coefs(*bp(1700, 1.1))))
    L.append("static const int GTR_WIDE_HP[5] = %s;" % cq(coefs(*hp2(300))))

    def k31(tau):
        return int(round((1 - math.exp(-16.0 / (FS * tau))) * 2 ** 31))
    for nm, tau in (("K_1MS5", 0.0015), ("K_5MS", 0.005), ("K_10MS", 0.010), ("K_60MS", 0.060), ("K_80MS", 0.080),
                    ("K_1S26", 1.26), ("K_1S", 1.0), ("K_2S", 2.0), ("K_3S", 3.0)):
        L.append("#define GTR_%s %d" % (nm, k31(tau)))
    slope, makeup, thr = [], [], []
    for sq in range(101):
        r = 1.5 + 0.03 * sq; th = -22.0 - 0.26 * sq; o = -30.0 - th; knee = 8.0
        st = 0.0 if o <= -knee / 2 else (o * (1 - 1 / r) if o >= knee / 2 else (1 - 1 / r) * (o + knee / 2) ** 2 / (2 * knee))
        slope.append(int(round((1 - 1 / r) * 2 ** 31))); makeup.append(int(round(0.8 * st * 65536))); thr.append(int(round(th * 65536)))
    L.append("static const int GTR_SQ_SLOPE[101] = {%s};" % ", ".join(map(str, slope)))
    L.append("static const int GTR_SQ_MAKEUP[101] = {%s};  // dB Q16" % ", ".join(map(str, makeup)))
    L.append("static const int GTR_SQ_THR[101] = {%s};  // dB Q16" % ", ".join(map(str, thr)))
    dq, inv = [], []
    for w in range(101):
        d = 10 ** (w * 0.12 / 20)
        dq.append(min(int(round(2 * d / 8 * 2 ** 31)), 2**31 - 1) if w else 0); inv.append(int(round(1 / (2 * d) * 2 ** 31)))
    L.append("static const int GTR_WARM_DQ[101] = {%s};" % ", ".join(map(str, dq)))
    L.append("static const int GTR_WARM_INV[101] = {%s};" % ", ".join(map(str, inv)))
    curve = [int(round((math.tanh(-8 + 16 * i / 256 + 0.12) - math.tanh(0.12)) / 2 * 2 ** 31)) for i in range(258)]
    L.append("static const int GTR_WARM_CURVE[258] = {%s};  // (tanh(u + 0.12) - tanh(0.12)) / 2, u = -8..8" % ", ".join(map(str, curve)))
    comp = [int(round(1 / (1 + 0.35 * w / 100) * 2 ** 31 - 1)) for w in range(101)]
    L.append("static const int GTR_DBL_COMP[101] = {%s};" % ", ".join(map(str, comp)))
    L.append("static const short GTR_SINE[257] = {%s};" % ", ".join(str(int(round(math.sin(2 * math.pi * i / 256) * 32767))) for i in range(257)))
    L.append("static const int GTR_LOG2[33] = {%s};" % ", ".join(str(int(round(math.log2(1 + i / 32) * 65536))) for i in range(33)))
    L.append("static const int GTR_EXP2[33] = {%s};" % ", ".join(str(min(int(round(2 ** (i / 32) * 2 ** 30)), 2**31 - 1)) for i in range(33)))
    L.append("// the presets: body model tone air squeeze warm space mode lowcut(Hz) quack")
    L.append("struct GtrPreset { const char* name; unsigned char v[10]; };")
    L.append("static const GtrPreset GTR_PRESET[%d] = {%s};" % (len(PRESETS), ", ".join(
        '{"%s", {%s}}' % (p[0], ", ".join(str(x) for x in p[1:])) for p in PRESETS)))
    L += ["", "#endif", ""]
    open(OUT, "w").write("\n".join(L))
    print("wrote", OUT)


if __name__ == "__main__":
    main()
