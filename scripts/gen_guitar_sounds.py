#!/usr/bin/env python3
"""The twelve presets as synth sounds of TE's amp engine (sounds/<name>.json), each with the member guitar_engine
(version 2, engine/gtr_values.h) that switches the guitar engine on when the sound is loaded and carries the preset's
eight values (`k`), which the pack writes into the knob words at the load. The sound's own `knobs` are TE's amp at
rest (VOL 75 %, TONE half, COMP and DRIVE 0; `te` the same): a unit without the pack, or "te amp", plays those. Optional:
the pack's page holds the same presets without the files. For the unit's sound list: copy the folder sounds/ to
user/synth_presets/guitar/ in the bootloader's drive mode (the owner's step); the folder `guitar` then shows in the
sound list with the twelve sounds.

  python3 -I scripts/gen_guitar_sounds.py

The sound's members are the ones the base writes for an engine's own sounds; the envelope, effect and LFO numbers are
neutral ones of ours (the effect and the LFO off): the amp engine plays no envelope.
"""
import json, os, sys
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(HERE, "scripts"))
import gen_guitar_tables as G

w100 = lambda v: (v * 21474836) >> 16
wl = lambda i, n: (2 * i + 1) * (32768 // (2 * n)) + 1
out = os.path.join(HERE, "sounds")
os.makedirs(out, exist_ok=True)
TE_AT_REST = [24575, 0, 16384, 0, 0, 0, 0, 0]                 # TE's amp engine's VOL, COMP, TONE, DRIVE (decided by us)
for i, p in enumerate(G.PRESETS):
    name, body, model, tone, air, squeeze, warm, space, mode, lowcut, quack = p
    k = [w100(body), w100(tone), w100(squeeze), w100(space), wl(model, 12), w100(air), w100(warm), wl(mode, 5)]
    sound = {
        "guitar_engine": {"cut": lowcut, "in": 0, "k": k, "level": 0, "on": 1, "p": i, "quack": quack, "te": TE_AT_REST, "trim": 0, "v": 2},
        "adsr": [64, 64, 32767, 64, 2048, 64, 18432, 16384],
        "fx_active": False,
        "fx_params": [16384, 16384, 16384, 16384, 0, 0, 0, 0],
        "fx_type": "spring",
        "knobs": TE_AT_REST,
        "lfo_active": False,
        "lfo_params": [16384, 16384, 16384, 16384, 0, 0, 0, 0],
        "lfo_type": "value",
        "name": name,
        "octave": 0,
        "synth_version": 3,
        "type": "amp",
    }
    json.dump(sound, open(os.path.join(out, name + ".json"), "w"), indent=1)
print("wrote", len(G.PRESETS), "sounds into", out)
