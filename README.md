# guitar

An acoustic guitar engine for the OP-1 Field, as an [open-field](https://github.com/LaP0573/open-field) pack. Plug the guitar's pickup into the line input, and the engine makes it sound as if a microphone had recorded it: the body of the guitar, the air around it, a room.

It runs on TE's own amp engine. On an amp sound, T1 switches that sound over to the guitar engine. TE's other amp sounds stay as they are.

- For OS 1.7.3 (`1.7.3+0`) with open-field. Tried on base 42 and base 43 (open-field 0.24 and 0.25).
- One file, `guitar.pack`, version 6: 62,071 bytes, about 49 KB of the room for packs.

## Pictures

The unit's screen with guitar 3 (taken in an emulator running the unit's own firmware and pictures).

| | |
| --- | --- |
| ![TE's amp page with the GUITAR pill over T1](docs/shots/amp-page-guitar-pill.png) | ![guitar's page: BODY, SQUEEZE, TONE, SPACE](docs/shots/guitar-page.png) |
| TE's amp page: the blue GUITAR pill over T1 switches the sound over. | guitar's page, playing: BODY, TONE, SQUEEZE, SPACE. |
| ![the same page with shift: MODEL, AIR, WARM, MODE](docs/shots/guitar-page-shift.png) | ![the second page: TRIM, the tuner, the presets](docs/shots/second-page.png) |
| With shift: MODEL, AIR, WARM, MODE. | The second page: TRIM and INPUT, the tuner, the presets, LOW CUT, QUACK. |
| ![the presets: one a detent](docs/shots/second-page-presets.png) | ![NO INPUT, with no cable in](docs/shots/no-input.png) |
| The orange knob loads the presets, one a detent. | NO INPUT, with no cable in. |

## Install

With the open-field install page: tick **guitar** in the list of packs and send it to your OP-1.

By hand: open the disk mode and copy `guitar.pack` into the `packs` folder. Switch the unit off and on.

## Use

1. In the synth mode, pick an amp sound (TE's combo amp).
2. TE's amp page shows a blue **GUITAR** pill over T1. Press T1. The sound now plays the guitar engine, on the line input.
3. Play. With no cable in, or no signal for a second and a half, the page says **NO INPUT** in red.

The four knobs, and with shift the second row:

| Knob | Turn | Shift + turn |
| --- | --- | --- |
| blue | BODY: from the pickup to the mic | MODEL: grand, dread, parlor, jumbo, lower bout, 14th fret, ribbon, far |
| tan | TONE | AIR |
| grey | SQUEEZE: a gentle compressor | WARM |
| orange | SPACE | MODE: mono, wide, double, room, pair |

The LFOs move these values as they move TE's.

**The second page.** Press T1 on the page for the second page, and T1 again for the first.

- blue: TRIM, the input level. Its click steps INPUT: auto, left, right, sum.
- the input meter and a tuner;
- tan: LOW CUT;
- grey: QUACK, which tames the pickup's nasal band around 1.7 kHz when it stands out; with shift, LEVEL;
- orange: **the presets**, one a detent. Each is loaded as you reach it. Its name is lit while the values are the preset's, and tan once you change one. A preset keeps TRIM, INPUT and LEVEL, because those belong to your guitar and its cable.

The twelve presets, in the list's order: butter, studio-pair, fingerstyle, strum, porch, bedroom, emma, underwater, absolutely, close, double-track, raw. From a sound switched on, the first detent is butter. A fast spin stops at **raw**. One detent past the end is **te amp**: it gives the sound back to TE's amp engine with TE's own values. T1 on the amp page switches the guitar on again.

**Kept with the sound.** The switch, the eight values and the second page are kept with the sound: through a restart, a snapshot, and a preset saved from it. The engine writes into a sound only while it is an amp sound. If the engine list (shift + T1 from the T2, T3 or T4 page) turns a guitar sound into another engine's sound, the engine leaves that sound alone; turned back into an amp sound with the list, it plays the guitar engine again with its values.

**Its cost.** The engine is declared at 110,000 cycles of each audio block. In a Blackfin simulator, version 6 takes about 24,000 to 41,000 on the presets (raw about 3,500), where version 3 took 49,000 to 70,000; on the unit, version 3's butter read about 60,000. Version 6's own figure on a unit is still to be read from its log. A short peak above 110,000 does no harm. If eight blocks in one second take more than 220,000 cycles, or one block more than 290,000, it switches off until the next start: TE's amp engine plays, the GUITAR pill goes away, and the log says so.

**MODEL's slots mine 1 to 4** read `mine1.gir` to `mine4.gir` in `user/pf/guitar/`: a body learned from a recording of your own guitar, pickup and mic at once. The tool that makes these files is not published yet. A slot with no file plays no body at all: the pickup as it is, through the rest of the chain.

## What it changes in the firmware

One place, in TE's amp path: `0x8d504b78`, 8 bytes, held by its checksum `0xb5a510c2`. There, the engine takes the sound's input in place of TE's amp, once a block. If the place is not what the checksum says, the loader leaves the pack out and nothing changes. The pack asks the base for 40,960 bytes of working memory, and keeps one value in synth sounds (`guitar_engine`).

The GUITAR pill is drawn by the unit itself, from its own pictures and a few lines of this pack. No picture of the device is carried.

## Build

You need a checkout of [open-field](https://github.com/LaP0573/open-field) with its toolchain ([docs/build.md](https://github.com/LaP0573/open-field/blob/main/docs/build.md)).

```bash
OPEN_FIELD=/path/to/open-field ./build.sh
```

It writes `out/guitar.pack`. Built against open-field's `main` of 2026-11-27, it is byte for byte the `guitar.pack` here (SHA-256 `8bdcc121a561ecae8f735b0b803643f9e2d1160c51790915e2fc36c134e544f6`). With `GUITAR_DISPLAY` naming a copy of your own unit's pictures, the build also makes the page's pictures again from them; the result is the same file.

The tests on a computer are in `engine/test/`, each with its command in its first lines. For example:

```bash
cd engine/test && clang++ -std=c++11 -O1 -I .. values_test.cpp -o /tmp/vt && /tmp/vt
```

Some comments in the sources name design notes and a prototype that are not in this repository.

## What was tried

- **Version 6 has not run on a unit yet.** In an emulator of the OP-1 Field running the unit's own firmware, with the same set of packs as the unit's (on base 43, and on base 44 with a fix for the base's memory pool): the steps that crashed versions 2 to 5 (a guitar sound turned into a cluster sound by the engine list, then a note) and a 30-minute run of random input that had hit the same crash, both with no fault; every engine of the list and every folder of the sound list onto the guitar's slot and onto three other slots, a note after each, with every write of the pack checked against the engine of the slot it went into: none into another engine's sound. The engine's output is version 5's and version 4's sample for sample.
- **On a unit** (OS 1.7.3+0, loader N2, base 43, with 22 other packs): version 3 played through the line input on 2026-11-27, including a full-scale input; the sound came back as it should. Version 2 had played on the same unit since 2026-11-26. The unit's log showed the engine at most 126,028 cycles in a block, and it never switched off.
- **In an emulator of the OP-1 Field** running the unit's own firmware, with the same 23 packs on base 43: version 3 through a 31-minute run of random key and knob input, the presets and effects changed on T3, with a guitar recording on the line input driven to full scale for a few seconds every minute. No fault, nothing left out, the output never stuck. On the preset raw after a full-scale burst, version 2's output stayed at about -4 dBFS whatever came in; version 3's followed the input. Before the fix, version 2 also ran the same 31 minutes and 10 minutes with the unit's timings.
- **On a computer:** the tests in `engine/test/`: the values and presets (668,359 checks), the tuner, and the filters at full scale.
- **Not tried:** the four learned-body slots with real files; every pack beside it.

## Versions

- **6**: a crash fixed. With a guitar sound on a slot, the engine list (shift + T1 from the T2, T3 or T4 page) could turn that slot into another engine's sound while the pack kept its values there, because a change of engine keeps a slot's pack values. Versions 2 to 5 then wrote the guitar's eight values into the new sound's knobs, and a note on a cluster sound stopped the unit with TE's own message `Cls.cpp:223 oscs <= kClsOscillatorCount`. Version 6 writes only into amp sounds. Found by an emulator run of random input (the hide engines pack's test, 2026-11-27).
- **5**: about a quarter less of the processor again, the same sound sample for sample: the filters take two frames a pass, the output loop is written out for each space mode, a gain of 0 dB costs one instruction.
- **4**: about 30% less of the processor, the same sound sample for sample: the engine's saturating sums and shifts as the processor's own instructions.
- **3**: the engine's filters saturate at full scale. In version 2, a full-scale input could push a filter past full scale; its doubling then wrapped round, the wrapped value went back into the filter, and the sound stayed a loud, wavy oscillation at -6 dBFS until a restart. `engine/test/overflow_test.cpp` shows it: every section must fall silent after a second of full-scale square wave.
- **2**: the engine's values kept with the sound through a restart; the GUITAR pill; NO INPUT; the presets' cursor.
- **1**: the first release on a unit.

## Licence

MIT. See [LICENSE](LICENSE).
