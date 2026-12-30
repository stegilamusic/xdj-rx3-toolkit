#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Derive the compact label faces from the shipped glyph atlas, at build time.

The pad row's atlas letters a 39 px button with 16 px capitals. A strip control
is 20 px tall, like the player's own HOT CUE cells, so its label needs capitals
of 11 px and its title of 9; a tile, 46 px tall, keeps the 16. All are the atlas's own white-on-black glyphs,
scaled down: no other font is involved, so a strip and a button never show two
typefaces. The atlas has capitals only. The small letters of a key name, as in
F#m or Bb, are drawn here, each as the few strokes a sans-serif letter is made of.
The title has fuller stems: the player letters HOT CUE and the other pad modes in
a heavier cut, and STEMS stands in the same place.

The result is a C header rather than a file on the drive. It is under 13 KB, it
holds 4-bit coverage instead of colours, and the strip blends it over whatever
it has already painted.

    python3 mod/modules/core/build_label_font.py          rewrite the header
    python3 mod/modules/core/build_label_font.py --check  compare only
"""

from __future__ import annotations

import argparse
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
HEADER = HERE / "ui/rx3_label_font.h"

ATLAS_CAPITALS = 16
ABOVE, BELOW = 1, 3
OVERSAMPLE = 16
# name, capital height, stroke weight, atlas pixels added to a stem, characters
# from the atlas, small letters
FACES = (
    ("label", 11, 1.0, 0, "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-.:/%()#~", "bm"),
    ("title", 9, 1.4, 1, "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-", ""),
    ("tile", 16, 1.0, 0, "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-#~", "bm"),
)
# The width of a stroke, in the units below: what the scaled capitals have.
SMALL_STROKE = 13

# Units: capitals stand 100 high on the line, small letters 73; y grows upwards.
# character: (advance, side bearing already inside the strokes, strokes)
STROKES = {
    "a": (77, "M12 53 C14 64 24 68 37 68 C53 68 60 61 60 50 L60 13 C60 6 63 5 70 6",
              "M60 42 C50 37 11 43 11 20 C11 9 20 5 30 5 C47 5 60 16 60 30"),
    "b": (77, "M12 0 L12 100", "M12 36 C12 16 23 5 39 5 C56 5 67 17 67 36 C67 56 56 68 39 68 C23 68 12 56 12 36"),
    "c": (69, "M61 48 C59 61 50 68 38 68 C20 68 10 56 10 36 C10 17 20 5 38 5 C50 5 60 12 61 25"),
    "d": (77, "M65 0 L65 100", "M65 36 C65 16 54 5 38 5 C21 5 10 17 10 36 C10 56 21 68 38 68 C54 68 65 56 65 36"),
    "e": (77, "M10 38 L66 38 C66 56 55 68 39 68 C21 68 10 56 10 36 C10 17 21 5 39 5 C52 5 62 11 65 23"),
    "g": (77, "M65 73 L65 -2 C65 -17 56 -24 38 -24 C24 -24 15 -19 13 -8",
              "M65 37 C65 18 54 7 38 7 C21 7 10 18 10 37 C10 56 21 68 38 68 C54 68 65 56 65 37"),
    "i": (31, "M15.5 0 L15.5 73", "M15.5 87 L15.5 100"),
    "k": (69, "M12 0 L12 100", "M61 73 L12 27", "M29 43 L63 0"),
    "l": (31, "M15.5 0 L15.5 100"),
    "m": (116, "M12 0 L12 73", "M12 44 C13 60 23 68 35 68 C49 68 58 62 58 48 L58 0",
               "M58 44 C59 60 69 68 81 68 C95 68 104 62 104 48 L104 0"),
    "n": (77, "M12 0 L12 73", "M12 42 C13 59 24 68 38 68 C55 68 64 60 64 46 L64 0"),
    "o": (77, "M10 36 C10 17 21 5 38.5 5 C56 5 67 17 67 36 C67 56 56 68 38.5 68 C21 68 10 56 10 36"),
    "p": (77, "M12 -27 L12 73", "M12 36 C12 16 23 5 39 5 C56 5 67 17 67 36 C67 56 56 68 39 68 C23 68 12 56 12 36"),
    "r": (46, "M12 0 L12 73", "M12 38 C13 58 24 69 44 66"),
    "s": (69, "M58 51 C57 63 48 68 35 68 C21 68 12 62 12 52 C12 41 23 40 35 37 C50 34 60 31 60 20 C60 10 50 5 36 5 C20 5 11 11 10 23"),
    "t": (39, "M18 92 L18 18 C18 7 24 5 36 6", "M2 68 L36 68"),
    "u": (77, "M64 0 L64 73", "M64 31 C63 14 52 5 38 5 C21 5 12 13 12 27 L12 73"),
    "v": (69, "M5 73 L34.5 3 L64 73"),
    "w": (100, "M5 73 L28 3 L50 70 L72 3 L95 73"),
    "x": (69, "M7 73 L62 0", "M62 73 L7 0"),
    "y": (69, "M5 73 L36 3", "M64 73 L35 -6 C29 -22 23 -25 10 -23"),
    "#": (77, "M20 -2 L32 102", "M45 -2 L57 102", "M6 67 L73 67", "M4 33 L71 33"),
    "[": (39, "M34 106 L15 106 L15 -22 L34 -22"),
    "]": (39, "M5 106 L24 106 L24 -22 L5 -22"),
    ".": (39, "M19 0 L19 13"),
    "-": (46, "M6 41 L40 41"),
}


def shipped_atlas():
    sys.path.insert(0, str(ROOT))
    from app.preview.atlas import Atlas

    return Atlas.load(HERE / "assets/glyph-atlas-dark.rgb565")


def coverage(atlas, character):
    """One atlas capital as an 8-bit mask."""
    from PIL import Image
    from app.preview.atlas import PRESSED

    key = ((atlas.colour_key >> 8) & 0xF8, (atlas.colour_key >> 3) & 0xFC,
           (atlas.colour_key << 3) & 0xF8)
    cell = atlas.cell(character, PRESSED)
    raw = cell.tobytes()
    pixels = [tuple(raw[i:i + 3]) for i in range(0, len(raw), 3)]
    values = [0 if pixel == key else pixel[1] for pixel in pixels]
    mask = Image.new("L", cell.size)
    mask.putdata([min(255, value * 255 // 252) for value in values])
    return mask


def quantise(glyph, weight):
    """4-bit rows of a mask, without the empty columns at its right."""
    width, rows = glyph.size
    values = [min(15, int(value * weight / 255 * 15 + 0.5)) for value in glyph.tobytes()]
    while width > 1 and not any(values[width - 1::width]):
        values = [value for index, value in enumerate(values) if index % width != width - 1]
        width -= 1
    return width, [values[row * width:(row + 1) * width] for row in range(rows)]


def capital(atlas, character, capitals, weight, below=BELOW, stem=0):
    """An atlas capital scaled to `capitals` pixels: (character, width, advance, rows)."""
    from PIL import Image, ImageChops

    scale = capitals / ATLAS_CAPITALS
    rows = ABOVE + capitals + below
    top = coverage(atlas, "H").getbbox()[1]
    source = coverage(atlas, character)
    # Room for the box below to reach outside the cell.
    padded = Image.new("L", (source.width + 16, source.height + 16), 0)
    padded.paste(source, (8, 8))
    for _ in range(stem):
        padded = ImageChops.lighter(padded, ImageChops.offset(padded, 1, 0))
    width = int((source.width + stem) * scale + 0.999) + 1
    left = 8 + atlas.ink_left + stem / 2 - 1 / scale
    above = 8 + top - ABOVE / scale
    glyph = padded.resize(
        (width, rows), Image.LANCZOS,
        box=(left, above, min(left + width / scale, padded.width),
             min(above + rows / scale, padded.height)))
    width, lines = quantise(glyph, weight)
    return character, width, round(atlas.advance(character) * scale * 16), lines


def flatten(path):
    """An SVG-like path (absolute M, L, C) as one polyline."""
    points, tokens = [], re.findall(r"[MLC]|-?[\d.]+", path)
    index = 0
    while index < len(tokens):
        command = tokens[index]
        count = 6 if command == "C" else 2
        numbers = [float(token) for token in tokens[index + 1:index + 1 + count]]
        index += 1 + count
        if command != "C":
            points.append((numbers[0], numbers[1]))
            continue
        (ax, ay), (bx, by, cx, cy, dx, dy) = points[-1], numbers
        for step in range(1, 25):
            t = step / 24
            u = 1 - t
            points.append((u**3 * ax + 3 * u * u * t * bx + 3 * u * t * t * cx + t**3 * dx,
                           u**3 * ay + 3 * u * u * t * by + 3 * u * t * t * cy + t**3 * dy))
    return points


def stroked(character, capitals, stroke, below=BELOW):
    """A letter from its strokes: (character, width, advance, rows of 0..15)."""
    from PIL import Image, ImageDraw

    advance, *paths = STROKES[character]
    unit = capitals / 100
    width = int(advance * unit + 0.999) + 3
    rows = ABOVE + capitals + below
    large = Image.new("L", (width * OVERSAMPLE, rows * OVERSAMPLE), 0)
    draw = ImageDraw.Draw(large)
    for path in paths:
        line = [((1 + x * unit) * OVERSAMPLE,
                 (ABOVE + capitals - y * unit) * OVERSAMPLE) for x, y in flatten(path)]
        draw.line(line, fill=255, width=round(stroke * unit * OVERSAMPLE), joint="curve")
    width, lines = quantise(large.resize((width, rows), Image.BOX), 1.0)
    return character, width, round(advance * unit * 16), lines


def faces():
    """Every face as (name, rows, capitals, space, [(character, width, advance, rows of 0..15)])."""
    atlas = shipped_atlas()
    for name, capitals, weight, stem, characters, small in FACES:
        yield (name, ABOVE + capitals + BELOW, capitals,
               round(atlas.space_advance * capitals / ATLAS_CAPITALS * 16),
               [capital(atlas, character, capitals, weight, stem=stem) for character in characters]
               + [stroked(character, capitals, SMALL_STROKE) for character in small])


def render(faces, guard, include, script) -> str:
    out = ["/* SPDX-License-Identifier: MPL-2.0 */",
           f"/* Written by {script}. Do not edit. */",
           f"#ifndef {guard}", f"#define {guard}", f'#include "{include}"', ""]
    for name, rows, capitals, space, glyphs in faces:
        data, entries = bytearray(), []
        for character, width, advance, lines in glyphs:
            entries.append(f"{{{ord(character)}, {width}, {advance}, {len(data)}}}")
            for line in lines:
                line = line + [0] * (len(line) % 2)
                data += bytes(line[i] << 4 | line[i + 1] for i in range(0, len(line), 2))
        out.append(f"static const struct rx3_label_glyph rx3_{name}_glyphs[{len(entries)}] = {{")
        out += ["    " + ", ".join(entries[i:i + 4]) + "," for i in range(0, len(entries), 4)]
        out.append("};")
        out.append(f"static const uint8_t rx3_{name}_coverage[{len(data)}] = {{")
        out += ["    " + ",".join(str(value) for value in data[i:i + 24]) + ","
                for i in range(0, len(data), 24)]
        out.append("};")
        out.append(f"static const struct rx3_label_face rx3_{name}_face = "
                   f"{{{rows}, {capitals}, {space}, {len(entries)}, rx3_{name}_glyphs, rx3_{name}_coverage}};")
        out.append("")
    out.append("#endif")
    return "\n".join(out) + "\n"


def write_or_check(header, text, argv, description) -> int:
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument("--check", action="store_true", help="fail when the header is out of date")
    arguments = parser.parse_args(argv)
    if arguments.check:
        return 0 if header.read_text(encoding="utf-8") == text else 1
    header.write_text(text, encoding="utf-8", newline="\n")
    print(f"{len(text)} characters -> {header}")
    return 0


def main(argv: list[str] | None = None) -> int:
    text = render(faces(), "RX3_LABEL_FONT_H", "../api/rx3_label.h", "build_label_font.py from the glyph atlas")
    return write_or_check(HEADER, text, argv, __doc__.splitlines()[0])


if __name__ == "__main__":
    raise SystemExit(main())
