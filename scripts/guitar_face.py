#!/usr/bin/env python3
"""guitar's page (engine/guitar-page.svg.make and engine/guitar_face.h): put together on the unit from its own pictures.

  python3 -I guitar/scripts/guitar_face.py make [display]           writes the two files
  python3 -I guitar/scripts/guitar_face.py made OUT.svg [display]   the picture the unit makes, into a file (never a repository)

`display` is a copy of the unit's own content/display (default: the folder in the environment's UNIT_DISPLAY, else
unit/display in a folder above this one). The page's instructions are a set of the second kind (open-field's
docs/base.md, "The second kind"): the pack carries numbers and bytes of ours, and the unit puts the picture together
from its own inputsynth.svg, micline.svg, tuner.svg, in.svg and presetbrowser.svg each time the page is made. This
script reads those files to find its stretches by their elements' ids and places; nothing of them is written anywhere
but the made picture of `made`, which belongs outside any repository. Without the display
folder `make` keeps the two files as they are. `make` checks the layout first (every word the code can set, at its
widest: wholly on the screen, wholly under markers' notice box or clear of it, clear of the other words and of the mics,
the meter and the input tile) and parses the picture made; it writes nothing when either fails.

One picture holds both pages, each a group the code shows or hides:
  g1  the main page (TE's engine-page pattern, as pd.svg and st.svg lay out theirs): the guitar over the whole screen
      (our drawing in the plum line TE draws its amp and tuner pedal in), TE's coiled cable into its end pin and TE's
      input icon (inputsynth.svg `cable`, `inputs`/line), TE's handheld mic where the MODEL puts it (micline.svg `mic`,
      its enabled drawing; a ribbon mic of ours for "ribbon"), the MODE's space drawn around it; a name and its value
      in each corner, in the knob's colour (text placeholders: the unit's own letters);
  g2  the second page (T1 again): TRIM and INPUT (in.svg `line`), the input's meter (painted by the code), TE's tuner
      (tuner.svg: the arc, flat, sharp, the sweet spot and the dot; its parked sharp sign beside the note), the four
      learned slots, the presets as TE's preset browser lists its own (presetbrowser.svg `presetcursor`,
      `presetslider`, `presetbar`), LOW CUT, QUACK (LEVEL with shift).
Every id of the unit's pictures is left out: the parts the code finds are ours alone.
"""
import json, math, os, re, sys, zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent              # this repository
PACKS = HERE.parent
OPEN_FIELD = Path(os.environ.get('OPEN_FIELD') or PACKS.parent)
sys.path.insert(0, str(OPEN_FIELD / 'tools'))
sys.path.insert(0, str(Path(__file__).resolve().parent))     # tefont.py, beside this file

OUT_MAKE = HERE / 'engine' / 'guitar-page.svg.make'
OUT_H = HERE / 'engine' / 'guitar_face.h'

# The unit's own pictures the page is made from: name, bytes, CRC-32 (OS 1.7.3's own files).
STOCK = [('inputsynth.svg', 45600, 'd7a5906a'), ('micline.svg', 48711, '27d5c7b5'), ('tuner.svg', 20696, '7d12aeb1'),
         ('in.svg', 9181, 'ab0d2b21'), ('presetbrowser.svg', 27205, 'dc050516')]
AMP, MIC, TUN, INP, PRB = range(5)

# Colours: the palette's (palette.svg) and TE's input pictures'
BLACK, LIGHT, GREY, DIM, FAINT = '#000005', '#CDD0C2', '#A2A4A6', '#5B6670', '#373D42'
OFFGREY, PLUM, OFFRED, BROWN = '#1E252B', '#562F49', '#331C29', '#8A653C'
# each knob's name: the amp page's knob fills (inputsynth.svg `knobs`) for the blue, tan and grey knobs; the engine
# pages' red for the orange knob's name (cls.svg, pd.svg, st.svg write it #E52817)
NAME = ['#3C6087', '#8A653C', '#A2A4A6', '#E52817']
RED = '#E52817'

MARKERS = (296, 0, 471, 31)                                # markers' notice box, drawn over the top right by another pack


def f1(v):
    s = ('%.1f' % v).rstrip('0').rstrip('.')
    return '0' if s == '-0' else s


def pt(x, y):
    return '%s,%s' % (f1(x), f1(y))


# ---------------------------------------------------------------- the unit's pictures, by structure

TAG = re.compile(r'<(/?)([A-Za-z_][\w:.-]*)((?:\s+[^\s=>/]+\s*=\s*"[^"]*")*)\s*(/?)>', re.S)


class Node:
    def __init__(self, tag, attrs, start, open_end, parent):
        self.tag, self.attrs, self.start, self.open_end, self.parent = tag, attrs, start, open_end, parent
        self.end, self.children = None, []

    @property
    def id(self):
        return self.attrs.get('id')


class Pic:
    def __init__(self, text):
        self.text = text
        self.root, stack = None, []
        for m in TAG.finditer(text):
            close, tag, attrs, selfclose = m.group(1), m.group(2), m.group(3), m.group(4)
            if close:
                n = stack.pop()
                n.end = m.end()
                continue
            n = Node(tag, dict(re.findall(r'([\w:.-]+)\s*=\s*"([^"]*)"', attrs)), m.start(), m.end(), stack[-1] if stack else None)
            if stack:
                stack[-1].children.append(n)
            else:
                self.root = n
            if selfclose:
                n.end = m.end()
            else:
                stack.append(n)

    def walk(self, n=None):
        n = n or self.root
        yield n
        for c in n.children:
            yield from self.walk(c)

    def find(self, gid):
        """The element whose id is gid, or gid with the drawing tool's suffix (_1_, _000..._)."""
        pat = re.compile(r'%s(?:_\d+_|_0{4,}\d+_)?$' % re.escape(gid))
        for n in self.walk():
            if n.id and pat.match(n.id):
                return n
        raise KeyError('no element %s' % gid)


def find_display(arg=None):
    for c in ([arg] if arg else []) + ([os.environ['UNIT_DISPLAY']] if os.environ.get('UNIT_DISPLAY') else []) + \
            [str(p / 'unit' / 'display') for p in Path(__file__).resolve().parents]:
        if c and Path(c, STOCK[0][0]).is_file():
            return Path(c)
    return None


def read_stock(display):
    out = []
    for name, size, crc in STOCK:
        data = Path(display, name).read_bytes()
        got = '%08x' % (zlib.crc32(data) & 0xffffffff)
        if len(data) != size or got != crc:
            sys.exit('%s is not OS 1.7.3\'s own (%d bytes, CRC-32 %s; the page is made for %d, %s)' % (name, len(data), got, size, crc))
        out.append(data.decode('latin-1'))
    return out


# ---------------------------------------------------------------- the instructions

GEOMETRY = re.compile(r'(?<![\w-])(x|y|x1|y1|x2|y2|cx|cy|r|rx|ry|width|height|d|points|transform)="')
DROP = ('id', 'display')                                   # the unit's ids, and the display the code takes over


class Page:
    """A set of instructions in the making: ('a', text), ('c', s, offset, length), ('m', s, offset, length, scale, dx, dy);
    next stretches of one picture with only white space between joined (an `m` with the same move)."""

    def __init__(self, stock):
        self.stock = stock
        self.pieces = []
        self.texts = []                                      # (gid, x, y, height, colour, align, words for the checks)
        self.solids = []                                     # boxes no word may cross: (name, box, page)
        self.page = 1

    def a(self, text):
        if not text:
            return
        if self.pieces and self.pieces[-1][0] == 'a':
            self.pieces[-1] = ('a', self.pieces[-1][1] + text)
        else:
            self.pieces.append(('a', text))

    def _join(self, kind, s, first, end, at):
        last = self.pieces[-1] if self.pieces else None
        if last and last[0] == kind and last[1] == s and (kind == 'c' or last[4:] == at) and last[2] + last[3] <= first \
                and not self.stock[s][last[2] + last[3]:first].strip():
            self.pieces[-1] = (kind, s, last[2], end - last[2]) + (() if kind == 'c' else last[4:])
            return True
        return False

    def stretch(self, s, first, end, at=None):
        if end <= first:
            return
        if at and GEOMETRY.search(self.stock[s][first:end]):
            if not self._join('m', s, first, end, at):
                self.pieces.append(('m', s, first, end - first) + tuple(at))
        elif not self._join('c', s, first, end, None):
            self.pieces.append(('c', s, first, end - first))

    def tag(self, s, a, b, at=None, colours=None, values=None):
        """One tag of picture s (a shape, or a group's opening tag): its id and display left out, its colours
        {attribute: hex} and other values {attribute: value} ours; with `at` (scale, dx, dy) in thousandths its
        geometry moved."""
        text = self.stock[s]
        tag = text[a:b]
        cuts = []
        for name in DROP:
            m = re.search(r'\s%s="[^"]*"' % name, tag)
            if m:
                cuts.append((a + m.start(), a + m.end(), ''))
        for name, hexv in (colours or {}).items():
            m = re.search(r'(?<![\w-])%s="#([0-9A-Fa-f]{6})"' % name, tag)
            if m:
                cuts.append((a + m.start(1), a + m.end(1), hexv.lstrip('#')))
        for name, value in (values or {}).items():
            m = re.search(r'(?<![\w-])%s="([^"]*)"' % name, tag)
            if m:
                cuts.append((a + m.start(1), a + m.end(1), value))
        here = a
        for first, end, put in sorted(cuts) + [(b, b, '')]:
            self.stretch(s, here, first, at if at and GEOMETRY.search(text[here:first]) else None)
            self.a(put)
            here = end

    def part(self, s, node, at=None, colours=None):
        """An element of picture s with all inside it, the unit's ids and displays left out, moved with `at`."""
        text = self.stock[s]
        span = text[node.start:node.end]
        if not colours and not re.search(r'\s(?:%s)="' % '|'.join(DROP), span):
            self.stretch(s, node.start, node.end, at)
            return
        if not node.children:
            self.tag(s, node.start, node.end, at, colours)
            return
        self.tag(s, node.start, node.open_end, at, colours)
        for c in node.children:
            self.part(s, c, at, colours)
        close = text.rindex('</', node.start, node.end)
        self.stretch(s, close, node.end)

    def inner(self, s, node, at=None):
        """What an element holds, without its own tags."""
        for c in node.children:
            self.part(s, c, at)

    def group(self, gid, body=''):
        self.a('<g id="%s">%s' % (gid, body))

    def end(self):
        self.a('</g>')

    def holder(self, gid, x, y, colour, h=15, align='left', words=(), sw=None):
        """A text's place: a group holding one upright stroke, its top-left at (x, y), `h` px tall (the letters' size:
        the firmware's label maker takes the placeholder's height), in the letters' colour."""
        sw = sw or ('2' if h > 20 else '1.3')
        self.a('<g id="%s"><path fill="none" stroke="%s" stroke-width="%s" stroke-linecap="square" d="M%s,%sV%s"/></g>'
               % (gid, colour, sw, f1(x), f1(y + h), f1(y)))
        self.texts.append((gid, x, y, h, colour, align, tuple(words), self.page))

    def solid(self, name, box):
        self.solids.append((name, box, self.page))

    def instructions(self):
        import picture_map
        made, lines = 0, []
        for p in self.pieces:
            if p[0] == 'a':
                b = p[1].encode()
                made += len(b)
                lines.append(b'a %d\n' % len(b) + b + b'\n')
            elif p[0] == 'c':
                made += p[3]
                lines.append(b'c %d %d %d\n' % p[1:])
            else:
                s, off, n, scale, dx, dy = p[1:]
                made += len(picture_map.map_range(self.stock[s][off:off + n].encode('latin-1'), scale, dx, dy))
                lines.append(b'm %d %d %d %d %d %d\n' % p[1:])
        head = b'op1f picture 2\nsize %d\n' % made + b''.join(b'from %s %d %s\n' % (n.encode(), size, crc.encode()) for n, size, crc in STOCK)
        return head + b''.join(lines)


def at_move(scale, sx, sy, x, y):
    """(scale, dx, dy) in thousandths that puts the point (sx, sy) of the unit's picture at (x, y)."""
    return (int(round(scale * 1000)), int(round((x - scale * sx) * 1000)), int(round((y - scale * sy) * 1000)))


# ---------------------------------------------------------------- our drawing

def tenths(v):
    return int(round(v * 10))


def num(t):
    """A number of tenths as the unit's pictures write it (0.5, never .5)."""
    s = '%d' % (abs(t) // 10) + ('.%d' % (abs(t) % 10) if abs(t) % 10 else '')
    return ('-' + s) if t < 0 else s


def joined(ts):
    out = ''
    for i, t in enumerate(ts):
        n = num(t)
        out += n if (i == 0 or n.startswith('-')) else ',' + n
    return out


def compact(d):
    """Path data written short: the first move absolute, the rest relative, in tenths of a pixel, a minus sign as
    the separator where it can be (as the unit's pictures write theirs). Takes M L H V C Z, absolute."""
    toks = re.findall(r'[MLHVCZ]|-?\d*\.?\d+', d)
    out, i, cmd = '', 0, None
    x = y = sx = sy = 0
    first = True
    while i < len(toks):
        if toks[i] in 'MLHVCZ':
            cmd = toks[i]
            i += 1
            if cmd == 'Z':
                out += 'z'
                x, y = sx, sy
                continue
        k = {'M': 2, 'L': 2, 'H': 1, 'V': 1, 'C': 6}[cmd]
        v = [tenths(float(t)) for t in toks[i:i + k]]
        i += k
        if cmd == 'M':
            if first:
                out += 'M' + joined(v)
                first = False
            else:
                out += 'm' + joined([v[0] - x, v[1] - y])
            x, y = v
            sx, sy = x, y
            cmd = 'L'
        elif cmd == 'L':
            out += 'l' + joined([v[0] - x, v[1] - y])
            x, y = v
        elif cmd == 'H':
            out += 'h' + joined([v[0] - x])
            x = v[0]
        elif cmd == 'V':
            out += 'v' + joined([v[0] - y])
            y = v[0]
        else:
            out += 'c' + joined([v[0] - x, v[1] - y, v[2] - x, v[3] - y, v[4] - x, v[5] - y])
            x, y = v[4], v[5]
    return out


def path(d, c, w=1.3, cap=None, fill=None):
    """A path of ours: open ones unfilled, a cap only where asked (the default butt otherwise)."""
    capa = ' stroke-linecap="%s"' % cap if cap else ''
    return '<path fill="%s" stroke="%s" stroke-width="%s"%s d="%s"/>' % (fill or 'none', c, f1(w), capa, compact(d))


def circle(cx, cy, r, c=None, w=1.3, fill=None):
    if fill and not c:
        return '<circle fill="%s" cx="%s" cy="%s" r="%s"/>' % (fill, f1(cx), f1(cy), f1(r))
    return '<circle fill="%s" stroke="%s" stroke-width="%s" cx="%s" cy="%s" r="%s"/>' % (fill or 'none', c, f1(w), f1(cx), f1(cy), f1(r))


def line(x1, y1, x2, y2, c, w=1.3, cap=None):
    """A line of ours; a cap only where asked (the unit's pictures know round and square, and butt as the default)."""
    capa = ' stroke-linecap="%s"' % cap if cap else ''
    return '<line fill="none" stroke="%s" stroke-width="%s"%s x1="%s" y1="%s" x2="%s" y2="%s"/>' % (
        c, f1(w), capa, f1(x1), f1(y1), f1(x2), f1(y2))


def rect(x, y, w, h, c, sw=1.3):
    return '<rect fill="none" stroke="%s" stroke-width="%s" x="%s" y="%s" width="%s" height="%s"/>' % (c, f1(sw), f1(x), f1(y), f1(w), f1(h))


def rounded(x0, y0, x1, y1, r):
    """A rounded rectangle as M/H/V/C (the unit's pictures write theirs so: no arcs)."""
    k = r * 0.4477
    return ('M%sH%sC%s %s %sV%sC%s %s %sH%sC%s %s %sV%sC%s %s %sZ'
            % (pt(x0 + r, y0), f1(x1 - r), pt(x1 - r + k, y0), pt(x1, y0 + r - k), pt(x1, y0 + r), f1(y1 - r),
               pt(x1, y1 - r + k), pt(x1 - r + k, y1), pt(x1 - r, y1), f1(x0 + r), pt(x0 + r - k, y1), pt(x0, y1 - r + k),
               pt(x0, y1 - r), f1(y0 + r), pt(x0, y0 + r - k), pt(x0 + r - k, y0), pt(x0 + r, y0)))


def arc_d(cx, cy, r, a0, a1):
    """An arc as cubic pieces (degrees, 0 = right, clockwise on the screen), no SVG arc command."""
    n = max(1, int(abs(a1 - a0) / 45 + 0.999))
    d = ''
    for i in range(n):
        t0 = math.radians(a0 + (a1 - a0) * i / n)
        t1 = math.radians(a0 + (a1 - a0) * (i + 1) / n)
        k = 4 / 3 * math.tan((t1 - t0) / 4) * r
        p0 = (cx + r * math.cos(t0), cy + r * math.sin(t0))
        p3 = (cx + r * math.cos(t1), cy + r * math.sin(t1))
        c1 = (p0[0] - k * math.sin(t0), p0[1] + k * math.cos(t0))
        c2 = (p3[0] + k * math.sin(t1), p3[1] - k * math.cos(t1))
        if i == 0:
            d += 'M' + pt(*p0)
        d += 'C%s %s %s' % (pt(*c1), pt(*c2), pt(*p3))
    return d


# The guitar (research/guitar-engine/mockups/guitar_art.py, ours): on its side, the end pin on the left, the neck to
# the right. The bodies: half widths of the lower bout, the waist and the upper bout as shares of the body's length,
# where along it they stand; k and q round the end pin and the shoulder. Our own shapes, after the four bodies' usual
# sizes (grand auditorium, dreadnought with square shoulders, parlor, jumbo).
SHAPES = [
    ('grand', dict(L=1.00, lb=0.400, wa=0.265, ub=0.295, a=0.31, b=0.570, c=0.80, k=0.56, q=0.60)),
    ('dread', dict(L=1.00, lb=0.390, wa=0.310, ub=0.300, a=0.33, b=0.600, c=0.84, k=0.60, q=0.80)),
    ('parlor', dict(L=0.90, lb=0.370, wa=0.235, ub=0.265, a=0.29, b=0.550, c=0.79, k=0.56, q=0.55)),
    ('jumbo', dict(L=1.06, lb=0.430, wa=0.250, ub=0.300, a=0.33, b=0.585, c=0.80, k=0.52, q=0.52)),
]
X0, CY, L0 = 150.0, 112.0, 150.0                           # the end pin, the guitar's middle line, the grand's length


def body_d(x0, cy, L, s, nh):
    E = (x0, cy)
    LB = (x0 + s['a'] * L, cy - s['lb'] * L)
    WA = (x0 + s['b'] * L, cy - s['wa'] * L)
    UB = (x0 + s['c'] * L, cy - s['ub'] * L)
    S = (x0 + L, cy - nh)
    k, m, q = s['k'], 0.5, s['q']
    segs = [(E, (E[0], E[1] - k * (E[1] - LB[1])), (LB[0] - k * (LB[0] - E[0]), LB[1]), LB),
            (LB, (LB[0] + m * (WA[0] - LB[0]), LB[1]), (WA[0] - m * (WA[0] - LB[0]), WA[1]), WA),
            (WA, (WA[0] + m * (UB[0] - WA[0]), WA[1]), (UB[0] - m * (UB[0] - WA[0]), UB[1]), UB),
            (UB, (UB[0] + q * (S[0] - UB[0]), UB[1]), (S[0], S[1] - q * (S[1] - UB[1])), S)]
    mir = lambda p: (p[0], 2 * cy - p[1])
    d = 'M' + pt(*segs[0][0])
    for a, c1, c2, b in segs:
        d += 'C%s %s %s' % (pt(*c1), pt(*c2), pt(*b))
    d += 'L' + pt(*mir(segs[-1][3]))
    for a, c1, c2, b in reversed(segs):
        d += 'C%s %s %s' % (pt(*mir(c2)), pt(*mir(c1)), pt(*mir(a)))
    return d + 'Z'


class Guitar:
    def __init__(self, x0=X0, cy=CY, l0=L0):
        self.x0, self.cy, self.l0 = x0, cy, l0
        self.nh = 0.058 * l0
        self.nut_h = 0.047 * l0
        self.scale = 1.30 * l0
        self.saddle = x0 + 0.43 * l0
        self.nut = self.saddle + self.scale
        self.head = (self.nut, self.nut + 0.34 * l0)
        self.hole = (x0 + 0.715 * l0, cy, 0.105 * l0)
        self.board_end = self.hole[0] - self.hole[2] - 2

    def fret_x(self, n):
        return self.nut - self.scale * (1 - 2 ** (-n / 12.0))

    def spot(self, name):
        """Where a mic points for a MODEL (x, y on the guitar)."""
        if name == 'lower bout':
            return (self.x0 + 0.26 * self.l0, self.cy + 0.16 * self.l0)
        if name == '14th fret':
            return (self.fret_x(14), self.cy)
        return (self.fret_x(12), self.cy)

    def head_d(self, tuners=True, c=PLUM):
        cy = self.cy
        h0, h1 = self.head
        hw0, hw1 = self.nut_h + 1.5, self.nut_h + 4.5
        d = 'M%sL%sC%s %s %sL%sC%s %s %sL%sZ' % (
            pt(h0, cy - hw0), pt(h1 - 6, cy - hw1), pt(h1 - 2.5, cy - hw1), pt(h1, cy - hw1 + 2.5), pt(h1, cy - hw1 + 6),
            pt(h1, cy + hw1 - 6), pt(h1, cy + hw1 - 2.5), pt(h1 - 2.5, cy + hw1), pt(h1 - 6, cy + hw1), pt(h0, cy + hw0))
        out = path(d, c, 2, fill=BLACK)
        if tuners:
            stems, pegs = '', ''
            for i in range(3):
                tx = h0 + (h1 - h0) * (0.28 + 0.24 * i)
                for sgn in (-1, 1):
                    ey = cy + sgn * (hw0 + (hw1 - hw0) * (tx - h0) / (h1 - h0))
                    stems += 'M%sV%s' % (pt(tx, ey), f1(ey + sgn * 6))
                    pegs += circle(tx, ey + sgn * 6.5, 2.3, fill=c)
            out += path(stems, c, 1.3) + pegs
        return out

    def neck_d(self):
        cy = self.cy
        return 'M%sL%sL%sL%sZ' % (pt(self.board_end, cy - self.nh), pt(self.nut, cy - self.nut_h),
                                  pt(self.nut, cy + self.nut_h), pt(self.board_end, cy + self.nh))

    def body(self, shape, c=PLUM):
        s = dict(SHAPES)[shape]
        return path(body_d(self.x0, self.cy, self.l0 * s['L'], s, self.nh), c, 2, fill=BLACK)

    def top(self):
        """Everything the four bodies share over the body: the soundhole, the neck and its frets, the bridge, the
        strings, the nut, the end pin."""
        x0, cy, l0 = self.x0, self.cy, self.l0
        hx, hy, hr = self.hole
        out = circle(hx, hy, hr + 3.5, BROWN, 1.3) + circle(hx, hy, hr, PLUM, 1.3, fill=OFFGREY)
        out += path(self.neck_d(), PLUM, 2, fill=OFFGREY)
        d = ''
        for n in range(1, 20):
            fx = self.fret_x(n)
            if fx < self.board_end + 1:
                break
            t = (self.nut - fx) / (self.nut - self.board_end)
            hh = self.nut_h + (self.nh - self.nut_h) * t
            d += 'M%sV%s' % (pt(fx, cy - hh + 1), f1(cy + hh - 1))
        out += path(d, FAINT, 1)
        for n in (5, 7, 9):
            fx = (self.fret_x(n) + self.fret_x(n - 1)) / 2
            if fx > self.board_end:
                out += circle(fx, cy, 1.4, fill=DIM)
        fx = (self.fret_x(12) + self.fret_x(11)) / 2
        out += circle(fx, cy - self.nh * 0.45, 1.4, fill=DIM) + circle(fx, cy + self.nh * 0.45, 1.4, fill=DIM)
        bx0, bx1 = x0 + 0.39 * l0, x0 + 0.47 * l0
        bh = 0.16 * l0
        out += path(rounded(bx0, cy - bh, bx1, cy + bh, 3), BROWN, 1.3, fill=BLACK)
        sx = bx1 - 0.28 * (bx1 - bx0)
        out += path('M%sV%s' % (pt(sx, cy - bh + 3), f1(cy + bh - 3)), GREY, 1.3, 'round')
        d = ''
        for i in range(6):
            f = (i - 2.5) / 2.5
            d += 'M%sL%s' % (pt(sx, cy + f * 0.050 * l0), pt(self.nut, cy + f * (self.nut_h - 1.6)))
        out += path(d, DIM, 0.8)
        pin = bx0 + 0.3 * (bx1 - bx0)                      # the bridge pins: six short strokes
        out += path(''.join('M%sH%s' % (pt(pin - 1, cy + (i - 2.5) / 2.5 * 0.050 * l0), f1(pin + 1)) for i in range(6)), GREY, 2)
        out += path('M%sV%s' % (pt(self.nut, cy - self.nut_h), f1(cy + self.nut_h)), GREY, 1.5)
        out += '<rect fill="%s" x="%s" y="%s" width="4" height="6"/>' % (PLUM, f1(x0 - 3), f1(cy - 3))     # the end pin
        return out


# The mic places, as a matrix of ours set by the code (op1f_move) on a group holding TE's handheld mic as micline.svg
# draws it: turned -20 degrees about the head's top and moved there; "far" smaller and further off.
MIC_HEAD = (89.5, 109.6)                                   # the head's top in micline.svg (its `mic` drawing)
MIC_ANGLE = -20.0


def mic_matrix(tip, scale=1.0, angle=MIC_ANGLE):
    a = math.radians(angle)
    ca, sa = scale * math.cos(a), scale * math.sin(a)
    hx, hy = MIC_HEAD
    e = tip[0] - (ca * hx - sa * hy)
    f = tip[1] - (sa * hx + ca * hy)
    return [ca, sa, -sa, ca, e, f]


def mic_places(g):
    """The main mic's four places (0 the 12th fret, 1 the lower bout, 2 the 14th fret, 3 far) and the pair's second."""
    out = []
    for name in ('12th fret', 'lower bout', '14th fret'):
        sx, sy = g.spot(name)
        out.append(((sx + 6, sy + 0.115 * L0), 1.0))
    fx, fy = g.spot('grand')
    out.append(((fx + 0.2 * L0, CY + 0.26 * L0), 0.65))
    lx, ly = g.spot('lower bout')
    pair = ((lx + 6, CY + 0.42 * L0 - 4), 1.0)
    return out, pair


def mic_box(tip, scale):
    pts = []
    a = math.radians(MIC_ANGLE)
    for lx, ly in ((-9, 0), (9, 0), (-9, 45), (9, 45)):
        pts.append((tip[0] + scale * (lx * math.cos(a) - ly * math.sin(a)), tip[1] + scale * (lx * math.sin(a) + ly * math.cos(a))))
    return (min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts))


def ribbon():
    """A ribbon mic of ours (none among TE's pictures), in micline.svg's place of the handheld's head, its lines."""
    hx, hy = MIC_HEAD
    d = rounded(hx - 7, hy, hx + 7, hy + 22, 3)
    slats = ''.join('M%sH%s' % (pt(hx - 4, hy + 4 + 3.5 * i), f1(hx + 4)) for i in range(5))
    return (path(d, GREY, 1.3, fill=BLACK) + path(slats, DIM, 1) +
            path('M%sV%sM%sH%s' % (pt(hx, hy + 22), f1(hy + 44), pt(hx - 3, hy + 28), f1(hx + 3)), GREY, 1.3))


# ---------------------------------------------------------------- the page

# The main page's corners: (x, y, align) of the name and the value; a value stands 12 px after its name (left) or
# its name 12 px before its value (right), moved there by the code from the measured width.
CORNER = [(16, 8, 'left'), (16, 193, 'left'), (438, 8, 'right'), (464, 193, 'right')]
GAP = 12
ROW1 = ['body', 'tone', 'squeeze', 'space']
ROW2 = ['model', 'air', 'warm', 'mode']
MODELS = ['grand', 'dread', 'parlor', 'jumbo', 'lower bout', '14th fret', 'ribbon', 'far', 'mine 1', 'mine 2', 'mine 3', 'mine 4']
MODES = ['mono', 'wide', 'double', 'room', 'pair']
PRESETS = ['butter', 'studio-pair', 'fingerstyle', 'strum', 'porch', 'bedroom', 'emma', 'underwater', 'absolutely',
           'close', 'double-track', 'raw', 'te amp']
INPUTS = ['auto', 'left', 'right', 'sum']

# The second page
TRIM_XY = (16, 8)
TILE = (16, 30, 20)                                          # in.svg's line tile: top-left, size
INPUT_XY = (44, 33)
METER_X, METER_Y0, METER_Y1 = 26, 64, 176                    # 0 dBFS at the top, -48 at the foot
TUNER_CX, TUNER_TOP, TUNER_SCALE = 196.0, 46.0, 0.6          # tuner.svg's arc, its top (240, 45) here, made smaller
NOTE_Y = 62
MINE_Y = 140
LIST_X, LIST_Y, LIST_DY, ROWS = 290, 40, 22.5, 5
SLIDER_X = 468
BOTTOM_R = 464
NO_INPUT_X = 272                                           # NO INPUT's centre, bottom row


def te_width(words, h=15):
    import tefont
    if not hasattr(te_width, 'fonts'):
        te_width.fonts = {}
    if h not in te_width.fonts:
        te_width.fonts[h] = tefont.font() if h == 15 else tefont.Font(stroke=(2.0 if h > 20 else 1.3) / (h / 20.0))
    return te_width.fonts[h].width(words, h / 20.0)


def build(stock):
    amp, mic, tun, inp, prb = (Pic(t) for t in stock)
    p = Page(stock)
    face = {}
    # the head of inputsynth.svg's picture: the prologue and the root's tag; its black ground
    root_end = stock[AMP].index('>', stock[AMP].index('<svg')) + 1
    p.stretch(AMP, 0, root_end)
    p.part(AMP, amp.find('bg'))
    g = Guitar()

    # ------------------------------------------------ the main page
    p.page = 1
    p.group('g1')
    p.part(AMP, amp.find('cable'), at_move(1, 166.8, 56.5, X0 - 3, CY))          # TE's cable, its plug's tip in the end pin
    # the MODE's space behind the guitar: a second take (dim, a little behind), a room's floor and walls
    dg = Guitar(X0 - 0.04 * L0, CY - 0.15 * L0, L0)
    p.group('gd', dg.head_d(False, FAINT))
    for i, (shape, _) in enumerate(SHAPES):                 # the second take has the MODEL's body too
        p.group('e%d' % i, dg.body(shape, FAINT))
        p.end()
    p.a(path(dg.neck_d(), FAINT, 2, fill=BLACK))
    p.end()
    bx0, by0, bx1, by1 = 120, 34, 470, 186
    room = 'M%sL%sL%sL%sM%sV%sM%sV%s' % (pt(bx0, by1), pt(bx0 + 0.12 * (bx1 - bx0), by1 - 0.22 * (by1 - by0)),
                                         pt(bx1 - 0.12 * (bx1 - bx0), by1 - 0.22 * (by1 - by0)), pt(bx1, by1),
                                         pt(bx0 + 0.12 * (bx1 - bx0), by1 - 0.22 * (by1 - by0)), f1(by0),
                                         pt(bx1 - 0.12 * (bx1 - bx0), by1 - 0.22 * (by1 - by0)), f1(by0))
    p.group('gr', path(room, FAINT, 1.3, 'round'))
    p.end()
    # the guitar: the head, the MODEL's body (one of four shown), what the bodies share
    p.a(g.head_d())
    for i, (shape, _) in enumerate(SHAPES):
        p.group('b%d' % i, g.body(shape))
        p.end()
    p.a(g.top())
    # wide: two arcs each side of the body
    hx = g.hole[0]
    arcs = ''
    for r in (0.62 * L0, 0.72 * L0):
        arcs += arc_d(hx - 0.25 * L0, CY, r, 200, 240) + arc_d(hx - 0.25 * L0, CY, r, 120, 160)
    p.group('gw', path(arcs, FAINT, 1.3, 'round'))
    p.end()
    # the mics: TE's handheld (micline.svg `mic`, its enabled drawing) or our ribbon, in a group the code places
    en = mic.find('mic').children[1]
    places, pair = mic_places(g)
    for gid, te_id, rib_id in (('ma', 'mt', 'mr'), ('mb', 'mu', 'mv')):
        p.group(gid)
        p.group(te_id)
        p.inner(MIC, en)
        p.end()
        p.group(rib_id, ribbon())
        p.end()
        p.end()
    for tip, sc in places + [pair]:
        p.solid('mic', mic_box(tip, sc))
    face['mic'] = [mic_matrix(tip, sc) for tip, sc in places]
    face['mic2'] = mic_matrix(*pair)
    # TE's input icon of the amp page, top right
    p.part(AMP, amp.find('inputs').children[1])
    # the corners: a name in its knob's colour and its value
    for k, (x, y, align) in enumerate(CORNER):
        names = (ROW1[k], ROW2[k])
        p.holder('n%d' % k, x, y, NAME[k], align=align, words=names)
        p.holder('v%d' % k, x, y, LIGHT, align=align)
    p.end()

    # ------------------------------------------------ the second page
    p.page = 2
    p.group('g2')
    x, y = TRIM_XY
    p.holder('s0', x, y, NAME[0], words=('trim',))
    face['trim_v'] = x + te_width('trim') + GAP
    p.holder('s1', face['trim_v'], y, LIGHT, words=['%+d db' % v if v else '0 db' for v in range(-12, 25)])
    tx, ty, ts = TILE
    p.part(INP, inp.find('line'), at_move(ts / 50.0, 215, 71, tx, ty))
    p.holder('s2', INPUT_XY[0], INPUT_XY[1], LIGHT, words=INPUTS)
    p.solid('tile', (tx, ty, tx + ts, ty + ts))
    # the meter's ground and marks (the level itself is painted by the code)
    mx, y0, y1 = METER_X, METER_Y0, METER_Y1
    t12 = y0 + 12 * (y1 - y0) / 48.0
    p.a(line(mx, y0, mx, y1, OFFRED, 2) + line(mx - 4, y0, mx + 4, y0, GREY, 1.3) + line(mx - 7, t12, mx + 7, t12, LIGHT, 1.3))
    p.holder('s3', mx + 12, y0 - 5, GREY, 10, words=('0',))
    p.holder('s4', mx + 12, t12 - 5, LIGHT, 10, words=('-12',))
    p.solid('meter', (mx - 8, y0 - 1, mx + 8, y1 + 1))
    face['meter'] = (mx, y0, y1)
    # TE's tuner: the arc, flat and sharp, the sweet spot, the dot (in a group the code turns about the arc's centre)
    at = at_move(TUNER_SCALE, 240, 45, TUNER_CX, TUNER_TOP)
    arcs = [c for c in tun.root.children if c.tag == 'g' and not c.id and any((ch.id or '').startswith('b_') for ch in c.children)][0]
    for c in arcs.children:
        if (c.id or '').startswith('b_') or (c.id or '').startswith('_x23_') or (c.tag == 'path' and not c.id):
            p.part(TUN, c, at)
    fine = tun.find('fine')
    p.part(TUN, fine.children[0], at)                       # sweet: the place the dot stands in tune
    p.group('td')
    p.part(TUN, fine.children[1], at)                       # dot
    p.end()
    face['tuner_c'] = (TUNER_CX, TUNER_TOP + TUNER_SCALE * (222.5 - 45))
    p.holder('s5', TUNER_CX, NOTE_Y, LIGHT, 35, align='centre', words=list('abcdefg'))
    # TE's tuner's own sharp sign (parked off its screen), shown after a sharp note; the code moves it beside the letter
    sharp = [c for c in tun.root.children if c.tag == 'g' and not c.id and any((ch.id or '').startswith('a_') for ch in c.children)][0]
    sh = [c for c in sharp.children if (c.id or '').startswith('_x23_')][0]
    p.group('th')
    p.inner(TUN, sh, at_move(1, 258.45, -114.5, TUNER_CX, NOTE_Y))
    p.end()
    face['sharp_x'] = TUNER_CX
    # the learned slots: MINE and four boxes, lit when a learned file is in
    w = te_width('mine', 10) + 10 + 4 * 26 - 6
    mx0 = TUNER_CX - w / 2
    p.holder('s6', mx0, MINE_Y, GREY, 10, words=('mine',))
    bx = mx0 + te_width('mine', 10) + 10
    for i in range(4):
        p.a(rect(bx + i * 26, MINE_Y - 4.5, 19.84, 19.84, DIM))
        p.group('l%d' % i, rect(bx + i * 26, MINE_Y - 4.5, 19.84, 19.84, LIGHT))
        p.end()
        p.holder('d%d' % i, bx + i * 26 + 9.92, MINE_Y, GREY, 10, align='centre', words=(str(i + 1),))
    # the presets, as TE's preset browser lists its own: the cursor bar (moved by the code), the names, the slider
    p.holder('s7', 456, 8, NAME[3], align='right', words=('preset',))
    p.group('pc')
    p.part(PRB, prb.find('presetcursor'), at_move(1, 297.8, -10, LIST_X - 6, LIST_Y - 2.5))
    p.end()
    for r in range(ROWS):
        p.holder('r%d' % r, LIST_X, LIST_Y + LIST_DY * r, BROWN, words=PRESETS)
    p.holder('rl', LIST_X, LIST_Y, LIGHT, words=PRESETS)
    top, h = LIST_Y - 2.5, LIST_DY * ROWS - 2.5
    sc = h / (199.5 - 2)
    p.part(PRB, prb.find('presetslider'), at_move(sc, 477.8, 2, SLIDER_X, top))
    p.group('pb')
    p.part(PRB, prb.find('presetbar'), at_move(sc, 477.8, 2, SLIDER_X, top))
    p.end()
    face['list'] = (top, h)
    # LOW CUT bottom left; QUACK bottom right (LEVEL in its place with shift)
    p.holder('s8', 16, 193, NAME[1], words=('low cut',))
    face['cut_v'] = 16 + te_width('low cut') + GAP
    p.holder('s9', face['cut_v'], 193, LIGHT, words=['%d hz' % v for v in range(40, 165, 5)])
    p.holder('sa', BOTTOM_R, 193, NAME[2], align='right', words=('quack', 'level'))
    p.holder('sb', BOTTOM_R, 193, LIGHT, align='right')
    p.end()
    # NO INPUT, on both pages (outside their groups), bottom centre, in red: the code sets it while the engine's input is
    # digital silence, and leaves it empty while shift is held (shift's words take its room: MODE, LEVEL)
    p.page = 0
    p.holder('ni', NO_INPUT_X, 193, RED, align='centre', words=('no input',))
    # the closing tag of inputsynth.svg's picture
    p.stretch(AMP, stock[AMP].rindex('</svg'), len(stock[AMP]))
    return p, face


# ---------------------------------------------------------------- the layout checks

def text_box(x, top, h, words, align):
    w = te_width(words, h)
    if align == 'centre':
        x = x - w / 2
    elif align == 'right':
        x = x - w
    s = h / 20.0
    sw = 1.5 * h / 15.0
    return (x - sw / 2, top + s / 0.75 - sw / 2, x + w + sw / 2, top + s / 0.75 + 20 * s + sw / 2)


def words_on(page_no):
    """Every word each page can show, placed as the code places it: [(name, box)] for each combination that matters
    (the widest of each place; a name and its value in a corner together)."""
    out = []
    vals1 = [[str(v) for v in range(101)]] * 4
    vals2 = [MODELS, [str(v) for v in range(101)], [str(v) for v in range(101)], MODES]
    if page_no == 1:
        for k, (x, y, align) in enumerate(CORNER):
            for name, vals in ((ROW1[k], vals1[k]), (ROW2[k], vals2[k])):
                for v in vals:
                    nw, vw = te_width(name), te_width(v)
                    if align == 'left':
                        out.append(('corner %d' % k, '%s %s' % (name, v), (x - 0.75, y + 0.25, x + nw + GAP + vw + 0.75, y + 16.75)))
                    else:
                        out.append(('corner %d' % k, '%s %s' % (name, v), (x - vw - GAP - nw - 0.75, y + 0.25, x + 0.75, y + 16.75)))
    else:
        out.append(('trim value', text_box(16, 8, 15, 'trim', 'left')[:2] + (TRIM_XY[0] + te_width('trim') + GAP + max(te_width('%+d db' % v) for v in range(-12, 25)) + 0.75, 24.75)))
        out.append(('input', text_box(INPUT_XY[0], INPUT_XY[1], 15, max(INPUTS, key=te_width), 'left')))
        out.append(('0', text_box(METER_X + 12, METER_Y0 - 5, 10, '0', 'left')))
        t12 = METER_Y0 + 12 * (METER_Y1 - METER_Y0) / 48.0
        out.append(('-12', text_box(METER_X + 12, t12 - 5, 10, '-12', 'left')))
        widest = max('abcdefg', key=lambda c: te_width(c, 35))
        b = text_box(TUNER_CX, NOTE_Y, 35, widest, 'centre')
        out.append(('note', (b[0], b[1], b[2] + 18, b[3])))        # the sharp beside it
        w = te_width('mine', 10) + 10 + 4 * 26 - 6
        out.append(('mine', text_box(TUNER_CX - w / 2, MINE_Y, 10, 'mine', 'left')))
        out.append(('preset', text_box(456, 8, 15, 'preset', 'right')))
        for r in range(ROWS):
            out.append(('row %d' % r, text_box(LIST_X, LIST_Y + LIST_DY * r, 15, max(PRESETS, key=te_width), 'left')))
        out.append(('low cut 160 hz', text_box(16, 193, 15, 'low cut', 'left')[:2] + (16 + te_width('low cut') + GAP + te_width('160 hz') + 0.75, 209.75)))
        for name, vals in (('quack', [str(v) for v in range(101)]), ('level', ['%+d db' % v if v else '0 db' for v in range(-12, 7)])):
            vw = max(te_width(v) for v in vals)
            out.append(('bottom right', name, (BOTTOM_R - vw - GAP - te_width(name) - 0.75, 193.25, BOTTOM_R + 0.75, 209.75)))
    return [w if len(w) == 3 else (w[0],) + w for w in out]


def check(p):
    bad = []

    def inter(a, b):
        return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]

    def inside(a, b):
        return a[0] >= b[0] and a[2] <= b[2] and a[1] >= b[1] and a[3] <= b[3]
    for page_no in (1, 2):
        words = words_on(page_no)
        # one box per place: the widest of each label for the overlap test
        places = {}
        for key, name, b in words:
            if key not in places or b[2] - b[0] > places[key][2] - places[key][0]:
                places[key] = b
        for key, name, b in words:
            if b[0] < 1 or b[1] < 0 or b[2] > 479 or b[3] > 216:
                bad.append('page %d: %s off the screen %s' % (page_no, name, tuple(round(v, 1) for v in b)))
            if inter(b, MARKERS) and not inside(b, MARKERS):
                bad.append('page %d: %s partly under markers\' box %s' % (page_no, name, tuple(round(v, 1) for v in b)))
            for sname, sb, sp in p.solids:
                if sp == page_no and inter(b, sb):
                    bad.append('page %d: %s crosses %s' % (page_no, name, sname))
        keys = list(places)
        for i, a in enumerate(keys):
            for b in keys[i + 1:]:
                if inter(places[a], places[b]):
                    bad.append('page %d: %s and %s overlap' % (page_no, a, b))
        # NO INPUT, on both pages: clear of every word (on the main page, of the first row's: it is empty while shift
        # shows the second), of the solid parts, of markers' box and on the screen
        ni = text_box(NO_INPUT_X, 193, 15, 'no input', 'centre')
        for key, name, b in words:
            if (page_no == 1 and name.split(' ')[0] in ROW2) or (page_no == 2 and name == 'level'):
                continue                                    # shift's words: NO INPUT is empty while shift is held
            if inter(ni, b):
                bad.append('page %d: no input and %s overlap' % (page_no, name))
        for sname, sb, sp in p.solids:
            if sp == page_no and inter(ni, sb):
                bad.append('page %d: no input crosses %s' % (page_no, sname))
        if ni[0] < 1 or ni[2] > 479 or ni[3] > 216 or (inter(ni, MARKERS) and not inside(ni, MARKERS)):
            bad.append('page %d: no input off the screen or partly under markers\' box' % page_no)
    return sorted(set(bad))


# ---------------------------------------------------------------- the files

def made_picture(instructions, display):
    import picture_make
    import xml.etree.ElementTree as ET
    made = picture_make.make(instructions, picture_make.stock_reader(str(display)), most=8)
    try:
        ET.fromstring(made)
    except ET.ParseError as e:
        sys.exit('guitar_face: the picture made does not parse (%s): nothing written' % e)
    return made


def q10(v):
    return int(round(v * 1024))


def header(face):
    mx, y0, y1 = face['meter']
    top, h = face['list']
    n, rows = len(PRESETS), ROWS
    bar = []
    for first in range(n - rows + 1):                       # the slider's bar: its length rows / n, its top by the first row
        s = rows / float(n)
        ty = top + h * first / float(n) - s * top
        bar.append((q10(s), q10(ty)))
    cx, cy = face['tuner_c']
    lines = ['// Made by guitar/scripts/guitar_face.py: do not edit.', '#pragma once',
             '// The main mic\'s places (12th fret, lower bout, 14th fret, far) and the pair\'s second mic: a, b, c, d, e, f',
             '// in 1024ths, as op1f_move takes them (micline.svg\'s mic, turned and moved).',
             'static const int GF_MIC[4][6] = { %s };' % ', '.join('{ %s }' % ', '.join(str(q10(v)) for v in m) for m in face['mic']),
             'static const int GF_MIC2[6] = { %s };' % ', '.join(str(q10(v)) for v in face['mic2']),
             '// The slider\'s bar for each first row shown: its scale and its move down, 1024ths.',
             'static const int GF_BAR[%d][2] = { %s };' % (len(bar), ', '.join('{ %d, %d }' % b for b in bar)),
             'enum { GF_PRESETS = %d, GF_ROWS = %d, GF_ROW_DY = %d, GF_GAP = %d,' % (n, rows, q10(LIST_DY), GAP),
             '       GF_METER_X = %d, GF_METER_Y0 = %d, GF_METER_Y1 = %d,' % (mx, y0, y1),
             '       GF_DOT_CX = %d, GF_DOT_CY = %d };                 // the tuner\'s centre, 1024ths' % (q10(cx), q10(cy))]
    return '\n'.join(lines) + '\n'


def make(display_arg=None):
    display = find_display(display_arg)
    if display is None:
        print('guitar_face: no copy of the unit\'s pictures (unit/display, or UNIT_DISPLAY): guitar-page.svg.make and guitar_face.h kept as they are')
        return
    p, face = build(read_stock(display))
    bad = check(p)
    if bad:
        for b in bad:
            print('guitar_face: layout:', b)
        sys.exit('guitar_face: the layout check fails: nothing written')
    data = p.instructions()
    made = made_picture(data, display)
    OUT_MAKE.write_bytes(data)
    OUT_H.write_text(header(face))
    ours = sum(len(x[1].encode()) for x in p.pieces if x[0] == 'a')
    print('guitar-page.svg.make: %d bytes of instructions (%d lines, %d stretches), %d of them ours; makes %d bytes; %d text places' % (
        len(data), data.count(b'\n'), sum(1 for x in p.pieces if x[0] != 'a'), ours, len(made), len(p.texts)))


if __name__ == '__main__':
    if sys.argv[1:2] == ['make']:
        make(sys.argv[2] if len(sys.argv) > 2 else None)
    elif sys.argv[1:2] == ['made'] and len(sys.argv) > 2:
        d = find_display(sys.argv[3] if len(sys.argv) > 3 else None)
        out = Path(sys.argv[2]).resolve()
        if PACKS in out.parents:
            sys.exit('the made picture holds the unit\'s own drawings: write it outside this folder')
        out.write_bytes(made_picture(build(read_stock(d))[0].instructions(), d))
        print(out)
    else:
        sys.exit(__doc__)
