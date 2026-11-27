#!/usr/bin/env python3
"""A scratch disk for one emulator run of the engine on one preset: synth slot 3's knob words (user/synth_slots.json)
set to the preset's, and user/pf/guitar/slots.bin saying slot 3 plays the engine with the preset's second page. The disk
is a copy of the owner's (never the owner's own): pass its path.

  python3 -I preset_disk.py DISK PRESET_INDEX [model]     (model: override, e.g. 8 for mine 1)
"""
import json, os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "scripts"))
import gen_guitar_tables as G

disk, which = sys.argv[1], int(sys.argv[2])
p = list(G.PRESETS[which])
if len(sys.argv) > 3: p[2] = int(sys.argv[3])
name, body, model, tone, air, squeeze, warm, space, mode, lowcut, quack = p
w100 = lambda v: (v * 21474836) >> 16
wl = lambda i, n: (2 * i + 1) * (32768 // (2 * n)) + 1
knobs = [w100(body), w100(tone), w100(squeeze), w100(space), wl(model, 12), w100(air), w100(warm), wl(mode, 5)]
path = os.path.join(disk, "user", "synth_slots.json")
slots = json.load(open(path))
te = list(slots[2]["knobs"])
slots[2]["knobs"] = knobs
slots[2]["fx_active"] = False
slots[2]["lfo_active"] = False
json.dump(slots, open(path, "w"), indent=1)
b = b"GTS1"
for s in range(8):
    on = 1 if s == 2 else 0
    b += struct.pack("<8B2b2x8I", on, 0, lowcut // 5, quack, which, 0, 0, 0, 0, 0, *[(t & 0x7fff) << 16 for t in te])
os.makedirs(os.path.join(disk, "user", "pf", "guitar"), exist_ok=True)
open(os.path.join(disk, "user", "pf", "guitar", "slots.bin"), "wb").write(b)
print("body=%d model=%d tone=%d air=%d squeeze=%d warm=%d space=%d mode=%d lowcut=%d quack=%d" % (body, model, tone, air, squeeze, warm, space, mode, lowcut, quack))
