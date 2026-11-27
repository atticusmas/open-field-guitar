#!/usr/bin/env python3
"""The engine as it ran in the emulator (the test build's capture: the render's own input and output, int32 a frame:
in L, out L, out R, from user/pf/guitar/cap0.raw ..) against the float reference research/guitar-engine/proto/chain.py
on that same input. Says the sample-for-sample SNR of each side, the long-term spectra's difference in third octaves
(80 Hz..12 kHz, dB rms) and the level difference.

  scripts/.venv/bin/python -I compare_capture.py CAPTURE_DIR 'body=75 model=0 tone=47 air=30 squeeze=45 warm=25 space=30 mode=1 lowcut=70 quack=55' [skip_seconds]

Needs the research prototype (numpy, scipy) beside this checkout: research/guitar-engine/proto.
"""
import glob, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
PROTO = os.path.normpath(os.path.join(HERE, "..", "..", "..", "..", "research", "guitar-engine", "proto"))
sys.path.insert(0, PROTO)
import chain  # noqa: E402
from dsp import ltas_db  # noqa: E402


def main():
    d = sys.argv[1]
    vals = dict((k, float(v)) for k, v in (kv.split("=") for kv in sys.argv[2].split()))
    skip = float(sys.argv[3]) if len(sys.argv) > 3 else 1.0
    raw = b"".join(open(f, "rb").read() for f in sorted(glob.glob(os.path.join(d, "cap*.raw"))))
    a = np.frombuffer(raw, "<i4").reshape(-1, 3).astype(np.float64) / 2 ** 31
    x, ol, orr = a[:, 0], a[:, 1], a[:, 2]
    learned = [chain.load_gir(os.path.join(PROTO, "..", "irs", "guitarset.gir"))]   # mine 1, as the test disk has it
    rl, rr = chain.process(x, vals, learned)
    s = int(skip * 44100)
    out = []
    for name, o, r in (("left", ol, rl), ("right", orr, rr)):
        e = o[s:] - r[s:]
        snr = 10 * np.log10(np.sum(r[s:] ** 2) / max(np.sum(e ** 2), 1e-30))
        f, lo = ltas_db(o[s:]); _, lr = ltas_db(r[s:])
        cent = 1000.0 * 2 ** (np.arange(-11, 11) / 3.0)
        cent = cent[(cent >= 80) & (cent <= 12000)]
        bands = []
        for c in cent:
            m = (f >= c * 2 ** (-1 / 6)) & (f < c * 2 ** (1 / 6))
            if m.any():
                bands.append(10 * np.log10(np.mean(10 ** (lo[m] / 10))) - 10 * np.log10(np.mean(10 ** (lr[m] / 10))))
        bands = np.array(bands)
        lvl = 10 * np.log10(np.mean(o[s:] ** 2) / np.mean(r[s:] ** 2))
        out.append("%-5s SNR %5.1f dB; third octaves: %.2f dB rms, %.2f most; level %+.2f dB" % (name, snr, np.sqrt(np.mean(bands ** 2)), np.max(np.abs(bands)), lvl))
    print("%d frames (%.1f s), the first %.1f s left out; input peak %.1f dBFS" % (len(x), len(x) / 44100, skip, 20 * np.log10(np.max(np.abs(x)) + 1e-12)))
    print("\n".join(out))


if __name__ == "__main__":
    main()
