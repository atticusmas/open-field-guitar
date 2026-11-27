#!/usr/bin/env python3
"""Compares engine/test/coefs.csv (gtr_design.h's coefficients) with RBJ's cookbook in float (gen_guitar_tables.py's
own formulas): the largest coefficient error, and the largest difference of the response in dB, 20 Hz..20 kHz.
  python3 -I design_check.py coefs.csv"""
import math, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "scripts"))
import gen_guitar_tables as G

def resp(c, f):
    z = complex(math.cos(2 * math.pi * f / 44100), -math.sin(2 * math.pi * f / 44100))
    b = [c[0], c[1], c[2]]; a = [1.0, c[3], c[4]]
    return abs((b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z))

FR = [20 * (1000 ** (i / 199)) for i in range(200)]
worst_c = worst_db = 0.0
where = ""
for line in open(sys.argv[1]):
    p = line.strip().split(",")
    kind, v = p[0], int(p[1])
    if kind == "tone":
        n = int(p[2]); got = [int(x) / 2**30 for x in p[3:]]
        want = []
        if v != 50:
            want += [G.shelf(250, -(v - 50) * 0.1, False)]
            want += [G.shelf(2500, (v - 50) * 0.05, True)] * 2 if v > 75 else [G.shelf(2500, (v - 50) * 0.1, True)]
        if v > 0:
            want += [G.shelf(10000, v * 0.08, True)]
        if n != len(want): print("tone", v, "count", n, len(want)); sys.exit(1)
    elif kind == "warm":
        got = [int(x) / 2**30 for x in p[2:]]
        want = [G.shelf(200, v * 0.015, False), G.shelf(8000, -v * 0.01, True)]
    else:
        got = [int(x) / 2**30 for x in p[2:]]
        g = 4.0 * v / 100
        want = [G.shelf(250, -g, False), G.shelf(3000, g / 2, True), G.peak(1200, 1.0, g / 4),
                G.shelf(250, g, False), G.shelf(3000, -g / 2, True), G.peak(1200, 1.0, -g / 4)]
    for i, (b, a) in enumerate(want):
        c = got[5 * i: 5 * i + 5]
        w = [b[0], b[1], b[2], a[1], a[2]]
        e = max(abs(x - y) for x, y in zip(c, w))
        d = max(abs(20 * math.log10(resp(c, f)) - 20 * math.log10(resp(w, f))) for f in FR)
        if e > worst_c: worst_c = e
        if d > worst_db: worst_db, where = d, "%s %d filter %d" % (kind, v, i)
print("largest coefficient error %.3g; largest response difference %.5f dB (%s)" % (worst_c, worst_db, where))
sys.exit(0 if worst_db < 0.01 else 1)
