#!/usr/bin/env python3
"""The GUITAR key pill on TE's amp page (engine/inputsynth.svg.make): how the owner finds the engine.

  python3 -I guitar/scripts/amp_hint.py make [display]          writes engine/inputsynth.svg.make
  python3 -I guitar/scripts/amp_hint.py made OUT.svg [display]  the picture the unit makes, into a file (never a repository)

TE marks what a key under the screen does with a pill at the screen's bottom edge above that key, in the knob's colour
of its place, with the word in light letters (the preset browser's NAME over T1 and DEL over T4; the COM screen's pills,
com.svg). TE's amp page (screen 25, inputsynth.svg) has none: its T1 does nothing in stock, and guitar uses it to switch
an amp sound to the engine. So the pack takes the place of inputsynth.svg with TE's own picture whole and one group of
ours behind it, `gtr_hint`: TE's blue pill over T1 and the word GUITAR in TE's own pill letters, both taken from the
unit's com.svg (moved, never copied into the pack). The code hides the group when T1 there cannot switch (the budget
switched the engine off).

The set is of the second kind (open-field docs/base.md, "The second kind"): the unit's inputsynth.svg as it is, then
the group made of stretches of com.svg, then inputsynth.svg's closing tag. The parts of inputsynth.svg are all there,
untouched (tools/picture_make.py census holds that). `display` is a copy of the unit's own content/display (default: the
environment's UNIT_DISPLAY, else unit/display in a folder above this one); without it `make` keeps the file as it is.
"""
import os, re, sys, zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent              # this repository
PACKS = HERE.parent
OPEN_FIELD = Path(os.environ.get('OPEN_FIELD') or PACKS.parent)
sys.path.insert(0, str(OPEN_FIELD / 'tools'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import guitar_face as GF                                    # its reader of the unit's pictures

OUT = HERE / 'engine' / 'inputsynth.svg.make'
STOCK = [('inputsynth.svg', 45600, 'd7a5906a'), ('com.svg', 266440, 'cc2ef989')]
AMP, COM = 0, 1
LIGHT, BLUE = '#CDD0C2', '#2B4261'
WORD = 'guitar'
GAPS = [2.9, 3.7, 2.9, 0.5, 3.0]                            # TE's spacing in GUITAR (presetbrowser.svg, 15 px) at 10 px


def read(display):
    out = []
    for name, size, crc in STOCK:
        data = Path(display, name).read_bytes()
        got = '%08x' % (zlib.crc32(data) & 0xffffffff)
        if len(data) != size or got != crc:
            sys.exit('%s is not OS 1.7.3\'s own (%d bytes, CRC-32 %s; made for %d, %s)' % (name, len(data), got, size, crc))
        out.append(data.decode('latin-1'))
    return out


def xs_of(text):
    """The x of every point and control point of the shapes in `text` (a letter's outline lies inside them)."""
    xs = [float(m.group(2)) for m in re.finditer(r'(?<![\w-])(x1|x2|x|cx)="(-?[\d.]+)"', text)]
    for m in re.finditer(r'points="([^"]*)"', text):
        v = [float(x) for x in re.findall(r'-?\d*\.?\d+', m.group(1))]
        xs += v[0::2]
    for m in re.finditer(r'(?<![\w-])d="([^"]*)"', text):
        x = y = 0.0
        for cmd, args in re.findall(r'([MLHVCSZmlhvcsz])([^MLHVCSZmlhvcsz]*)', m.group(1)):
            v = [float(a) for a in re.findall(r'-?\d*\.?\d+', args)]
            if cmd in 'Zz':
                continue
            if cmd == 'H':
                for a in v: x = a; xs.append(x)
            elif cmd == 'h':
                for a in v: x += a; xs.append(x)
            elif cmd == 'V':
                for a in v: y = a; xs.append(x)
            elif cmd == 'v':
                for a in v: y += a; xs.append(x)
            else:
                step = {'M': 2, 'L': 2, 'C': 6, 'S': 4}[cmd.upper()]
                rel = cmd.islower()
                for i in range(0, len(v) - step + 1, step):
                    pts = v[i:i + step]
                    for j in range(0, step, 2):
                        xs.append((x if rel else 0) + pts[j])
                    if rel:
                        x, y = x + pts[-2], y + pts[-1]
                    else:
                        x, y = pts[-2], pts[-1]
    return xs


def letters(com):
    """For each letter of WORD: TE's pill letter over T1 in com.svg (light, 10 px, at the bottom edge, x < 75), as
    (offset, length, x0, x1): the first such letter in the file."""
    pic = GF.Pic(com)
    found = {}
    for n in pic.walk():
        if not n.id or not re.match(r'^[%s](_\d+_|_0{4,}\d+_)?$' % WORD, n.id):
            continue
        part = com[n.start:n.end]
        cols = set(re.findall(r'stroke="(#[0-9A-Fa-f]{6})"', part))
        ys = [float(m.group(2)) for m in re.finditer(r'(?<![\w-])(y1|y2|y)="(-?[\d.]+)"', part)]
        ys += [float(v) for pts in re.findall(r'points="([^"]*)"', part) for v in re.findall(r'-?\d*\.?\d+', pts)[1::2]]
        ys += [float(m.group(1)) for m in re.finditer(r'd="\s*M\s*-?[\d.]+[ ,]?(-?[\d.]+)', part)]
        xs = xs_of(part)
        if cols != {LIGHT} or not ys or min(ys) < 203 or max(ys) > 216 or not xs or max(xs) > 75:
            continue
        found.setdefault(n.id[0], (n.start, n.end - n.start, min(xs), max(xs)))
    missing = [c for c in WORD if c not in found]
    if missing:
        sys.exit('amp_hint: com.svg has no pill letter %s over T1: nothing written' % ', '.join(missing))
    return [found[c] for c in WORD]


def pill(com):
    """TE's blue pill over T1 in com.svg: a blue, round-capped, level line of width 20, low on the left of the screen.
    Found by those features, so no coordinate of the unit's picture is written here."""
    for m in re.finditer(r'<line\b[^>]*/>', com):
        a = dict(re.findall(r'([\w-]+)="([^"]*)"', m.group(0)))
        if a.get('stroke') != BLUE or a.get('stroke-width') != '20' or a.get('stroke-linecap') != 'round':
            continue
        try:
            x1, y1, x2, y2 = (float(a[k]) for k in ('x1', 'y1', 'x2', 'y2'))
        except (KeyError, ValueError):
            continue
        if y1 == y2 and 200 <= y1 <= 220 and max(x1, x2) <= 75:
            return m.start(), m.end() - m.start()
    sys.exit('amp_hint: com.svg has no blue pill over T1: nothing written')


def build(stock):
    import picture_map
    amp, com = stock
    close = amp.rindex('</svg')
    lines = [('c', AMP, 0, close)]
    head = '<g id="gtr_hint">'
    lines.append(('a', head))
    p_off, p_len = pill(com)
    lines.append(('c', COM, p_off, p_len))
    ls = letters(com)
    widths = [x1 - x0 for _, _, x0, x1 in ls]
    total = sum(widths) + sum(GAPS)
    x = 37.5 - total / 2                                    # centred in the pill (0..75)
    for (off, n, x0, x1), gap in zip(ls, GAPS + [0]):
        dx = int(round((x - x0) * 1000))
        lines.append(('m', COM, off, n, 1000, dx, 0))
        x += (x1 - x0) + gap
    lines.append(('a', '</g>'))
    lines.append(('c', AMP, close, len(amp) - close))
    made = 0
    out = []
    for l in lines:
        if l[0] == 'a':
            b = l[1].encode()
            made += len(b)
            out.append(b'a %d\n' % len(b) + b + b'\n')
        elif l[0] == 'c':
            made += l[3]
            out.append(b'c %d %d %d\n' % l[1:])
        else:
            s, off, n, scale, dx, dy = l[1:]
            made += len(picture_map.map_range(stock[s][off:off + n].encode('latin-1'), scale, dx, dy))
            out.append(b'm %d %d %d %d %d %d\n' % l[1:])
    head = b'op1f picture 2\nsize %d\n' % made + b''.join(b'from %s %d %s\n' % (nm.encode(), size, crc.encode()) for nm, size, crc in STOCK)
    return head + b''.join(out), (37.5 - total / 2, 37.5 + total / 2)


def made_picture(data, display):
    import picture_make
    import xml.etree.ElementTree as ET
    made = picture_make.make(data, picture_make.stock_reader(str(display)), most=8)
    try:
        ET.fromstring(made)
    except ET.ParseError as e:
        sys.exit('amp_hint: the picture made does not parse (%s): nothing written' % e)
    if b'id="gtr_hint"' not in made:
        sys.exit('amp_hint: the picture made has no gtr_hint: nothing written')
    return made


def make(display_arg=None):
    display = GF.find_display(display_arg)
    if display is None:
        print('amp_hint: no copy of the unit\'s pictures (unit/display, or UNIT_DISPLAY): inputsynth.svg.make kept as it is')
        return
    data, span = build(read(display))
    made = made_picture(data, display)
    OUT.write_bytes(data)
    print('inputsynth.svg.make: %d bytes of instructions; makes %d bytes (the unit\'s own %d and the GUITAR pill); the word from x %.1f to %.1f' % (
        len(data), len(made), STOCK[0][1], span[0], span[1]))


if __name__ == '__main__':
    if sys.argv[1:2] == ['make']:
        make(sys.argv[2] if len(sys.argv) > 2 else None)
    elif sys.argv[1:2] == ['made'] and len(sys.argv) > 2:
        d = GF.find_display(sys.argv[3] if len(sys.argv) > 3 else None)
        out = Path(sys.argv[2]).resolve()
        if PACKS in out.parents:
            sys.exit('the made picture holds the unit\'s own drawings: write it outside this folder')
        out.write_bytes(made_picture(build(read(d))[0], d))
        print(out)
    else:
        sys.exit(__doc__)
