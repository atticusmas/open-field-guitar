#!/bin/sh
# Builds guitar.pack into out/ with the tools, linker scripts, headers and toolchain of an open-field checkout
# (https://github.com/LaP0573/open-field, its docs/build.md), in a work folder made anew at every run.
#
#   OPEN_FIELD=/path/to/open-field ./build.sh
#
# GUITAR_DISPLAY (or UNIT_DISPLAY) names a copy of your own unit's pictures. With it, the page's picture, the GUITAR
# pill and the card are made again from them. Without it, the files kept in engine/ are used as they are, and the
# build gives the same guitar.pack.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
OF=${OPEN_FIELD:?"name your open-field checkout in OPEN_FIELD"}
PY=${PYTHON:-}
if [ -z "$PY" ]; then
  for c in python3.13 python3.12 python3.11 python3.10 python3; do
    if command -v "$c" >/dev/null && "$c" -c 'import sys; sys.exit(sys.version_info < (3, 10))'; then PY=$(command -v "$c"); break; fi
  done
fi
[ -n "$PY" ] || { echo "no Python 3.10 or later: name one in PYTHON"; exit 2; }
[ -d "$OF/open-xy/local/toolchain/bin" ] || { echo "no toolchain in $OF/open-xy (open-field docs/build.md)"; exit 2; }
DISPLAY_DIR=${GUITAR_DISPLAY:-${UNIT_DISPLAY:-}}
WORK=${GUITAR_WORK:-"$HERE/work"}
rm -rf "$WORK"
mkdir -p "$WORK" "$HERE/out"
for d in tools linker module profiles open-xy; do ln -s "$OF/$d" "$WORK/$d"; done
"$PY" -I "$HERE/scripts/gen_guitar_tables.py" >/dev/null
if [ -n "$DISPLAY_DIR" ] && [ -d "$DISPLAY_DIR" ]; then
  UNIT_DISPLAY=$DISPLAY_DIR TEFONT_DIR=$DISPLAY_DIR "$PY" -I "$HERE/scripts/guitar_face.py" make
  UNIT_DISPLAY=$DISPLAY_DIR "$PY" -I "$HERE/scripts/amp_hint.py" make
fi
cp -R "$HERE/common" "$HERE/engine" "$WORK/"
cd "$WORK"
"$PY" -I tools/pack_build.py pictures --recipe engine/recipe.json --out engine/guitar_pictures.s
cp engine/guitar_pictures.s "$HERE/engine/guitar_pictures.s"
if [ -n "$DISPLAY_DIR" ] && [ -d "$DISPLAY_DIR" ]; then
  "$PY" -I tools/pack_build.py card --recipe engine/recipe.json --out engine/guitar_card.s --display "$DISPLAY_DIR"
  cp engine/guitar_card.s "$HERE/engine/guitar_card.s"
fi
"$PY" -I tools/table_build.py --profile engine/profile.json --all
cp engine/guitar_table.s "$HERE/engine/guitar_table.s"
rm -f "$HERE/out/guitar.pack"
"$PY" -I tools/pack_build.py build3 --recipe engine/recipe.json --profile profiles/op1f-1.7.3.json --out "$HERE/out/guitar.pack"
"$PY" -I tools/pack_build.py check --pack "$HERE/out/guitar.pack" > "$WORK/check.txt"
head -40 "$WORK/check.txt"
# A name wanted that no pack offers (a compiler's helper such as __divsi3 or memcpy) would leave the pack out on the unit.
if grep '^wants:' "$WORK/check.txt" | tr ',' '\n' | sed 's/^wants: //; s/^ *//' | grep -v '^op1f_' | grep -q .; then
  echo "STOP: guitar.pack wants a name no pack offers:"; grep '^wants:' "$WORK/check.txt"; rm -f "$HERE/out/guitar.pack"; exit 1
fi
shasum -a 256 "$HERE/out/guitar.pack"
