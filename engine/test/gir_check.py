#!/usr/bin/env python3
"""gir_test's reading of a .gir against the file read by the format's own words (learn_ir.py's docstring)."""
import struct, subprocess, sys
exe, path = sys.argv[1], sys.argv[2]
raw = open(path, "rb").read()
ver, n, k, shift, gain = struct.unpack_from("<HHHHi", raw, 4)
bq = [list(struct.unpack_from("<5i", raw, 16 + 20 * i)) for i in range(k)]
taps = list(struct.unpack_from("<%dh" % n, raw, 16 + 20 * k))
out = subprocess.run([exe, path], capture_output=True, text=True).stdout.split("\n")
head = out[0].split()
ok = int(head[1]) == n and int(head[3]) == shift and int(head[5]) == k and (int(head[7]) == 1) == (gain == 1 << 24)
ok &= all(list(map(int, out[1 + i].split()[1:])) == bq[i] for i in range(k))
ok &= list(map(int, out[1 + k].split()[1:])) == taps
ok &= out[2 + k].startswith("broken copies taken: 0")
print("%s: %d taps, shift %d, %d biquads, gain %.3f: %s" % (path, n, shift, k, gain / 2 ** 24, "the loader reads it exactly" if ok else "MISMATCH"))
sys.exit(0 if ok else 1)
