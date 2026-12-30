#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Write the lettering of the BROWSE headings, at build time.

The headings read "Track", "Artist", "Key": mixed case, 13 px capitals. The
shipped glyph atlas has capitals only, so the capitals and digits are scaled down
from it and the rest is drawn from the strokes in `core/build_label_font.py`. No
font file is read, and none is distributed.

    python3 mod/modules/browse-columns/build_heading_font.py          rewrite the header
    python3 mod/modules/browse-columns/build_heading_font.py --check  compare only
"""

from __future__ import annotations

import importlib.util
import pathlib

HERE = pathlib.Path(__file__).resolve().parent
HEADER = HERE / "rx3_heading_font.h"

CAPITALS, BELOW = 13, 5
STROKE = 13
FROM_ATLAS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"


def core_script():
    spec = importlib.util.spec_from_file_location(
        "rx3_build_label_font", HERE.parent / "core/build_label_font.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def render() -> str:
    core = core_script()
    atlas = core.shipped_atlas()
    glyphs = [core.capital(atlas, character, CAPITALS, 1.15, BELOW) for character in FROM_ATLAS]
    glyphs += [core.stroked(character, CAPITALS, STROKE, BELOW) for character in sorted(core.STROKES)]
    face = ("heading", core.ABOVE + CAPITALS + BELOW, CAPITALS, round(38 * CAPITALS / 100 * 16), glyphs)
    return core.render([face], "RX3_HEADING_FONT_H", "../core/api/rx3_label.h", "build_heading_font.py")


def main(argv: list[str] | None = None) -> int:
    return core_script().write_or_check(HEADER, render(), argv, __doc__.splitlines()[0])


if __name__ == "__main__":
    raise SystemExit(main())
