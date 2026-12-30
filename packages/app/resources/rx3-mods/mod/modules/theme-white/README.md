<!-- SPDX-License-Identifier: MPL-2.0 -->
# Light display mode

The deck always starts in DARK. Use SHIFT + SHORTCUT or DISPLAY MODE in Utility to switch between DARK and LIGHT at any time.

To start in another mode, add `theme-white.mode = light` (or `wait`: light once the player has painted once; `dark`: every grey taken down to near black; `switch`: the default) to the drive's `RX3_RUNTIME/settings.cfg`. The older one-word `RX3_RUNTIME/display` file still works when that line is absent.

The look follows the Day theme of the XDJ-AZ mods; the code is this project's own. A neutral goes by its lightness (`rx3_theme_pixels.h`): black is the ground, a light grey, and what the player raises above it gets lighter, up to white. Its highlights become mid greys, and everything brighter is ink and is inverted. A colour used as ink is darkened until it reads at 4.5 to 1 or more, and a coloured fill, a sleeve, a status light or a waveform keeps its colour. The disc shown for a track without artwork is not converted.

Four paths carry it:

- **Fills**: the core's adapter hands every solid fill to `theme_fill()`.
- **Pictures**: a label carries its own piece of the panel behind it, so each picture is read once before it is converted, to tell the panel from the lettering and to find coloured tags, which stay as they are. Images are queued as they are drawn. While DARK is active, the module prepares the LIGHT versions of those images; a switch waits for pending conversions when the memory reserve allows it. Shared bitmaps reuse the same converted pixels. A bounded memory arena leaves further images stock when it fills.
- **Text**: native text names its colour by style, so the module points the player at a copy of its ink table with a light version of every style. Text on a coloured field, such as the selected row or a warning, keeps its stock ink: the module remembers the coloured rectangles in the order they are painted (`rx3_theme_text.h`).
- **Waveform pane**: the player paints it straight into a buffer for every frame. Two hooks clear it to the light ground and turn its neutrals, the white band of 3BAND and the beat ticks, before the lower half is mirrored. The shade the player draws behind BLUE and RGB is left out in both modes, so the wave stands on one colour. The playhead is red instead of white (`rx3_theme_pane.h`). If the player's code is not the one expected there, the pane stays dark. The small 3BAND waveforms, a deck's overview and the previews in the list, get a dark band instead of the white one too.

The Utility row and the optional light logo are included. `tests/test_theme_pixels.py` and `tests/test_theme_text.py` run these rules on a computer.

Optional light tab artwork is used only when all four images load. Otherwise the original dark tabs remain in the light interface. `scripts/generate_light_tabs.py` makes it from the dark tabs with the theme's own rule; run it after changing either.

Theme transitions now switch at a native render boundary, invalidate the active windows once, and redraw the header groups in a second native pass. The deck strips, with their margins and the frame of the deck in use, are cleared by the player's own teardown, so that it makes them again in the new mode; SHORTCUT's ground too. Two passes later, once the player has recreated its windows, the header and, in UTILITY, the menu are drawn once more. On the main screen the empty window of the lists, which entering the screen shows again, is hidden: it covered the frame.

Seen in the emulator with firmware 1.20, not on hardware.

Disabled by default. Create `/tmp/rx3-theme-white.off` before applying the runtime to opt out of this module.
