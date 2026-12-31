<!-- SPDX-License-Identifier: MPL-2.0 -->
# Light display mode

The deck always starts in DARK. Use SHIFT + SHORTCUT or DISPLAY MODE in Utility to switch between DARK and LIGHT at any time.

To start in another mode, add `theme-white.mode = light` (or `wait`: light once the player has painted once; `dark`: the player's own colours, with no switch; `switch`: the default) to the drive's `RX3_RUNTIME/settings.cfg`. The older one-word `RX3_RUNTIME/display` file still works when that line is absent.

The look follows the Day theme of the XDJ-AZ mods; the code is this project's own. A neutral goes by its lightness (`rx3_theme_pixels.h`): black is the ground, a light grey, and what the player raises above it gets lighter, up to white. Its highlights become mid greys, and everything brighter is ink and is inverted. A colour used as ink is darkened until it reads at 4.5 to 1 or more. A coloured fill, a sleeve or a status light keeps its colour, and so do the rings of COLOR in TRACK FILTER, only deeper where they would fade.

Four paths carry it:

- **Fills**: the core's adapter hands every solid fill to `theme_fill()`. A thin rule takes the grey of the frames: as a surface it would be lost on the ground.
- **Pictures**: a label carries its own piece of the panel behind it, so each picture is read once before it is converted, to tell the panel from the lettering and to find coloured tags, which stay as they are. The render thread converts a picture that has no light copy right before the player draws it, so none is ever seen in its dark colours (`rx3_theme_conversion.h`). To make that rare, a worker converts what the dark screens draw, one picture at a time: a switch finds the copies made. Copies stay in a 16 MB arena, mapped once and only if enough memory is free; a tour of every screen takes 7.5 MB. Without room for a copy, one buffer serves each picture in turn.
- **Text**: native text names its colour by style, so the module points the player at a copy of its ink table with a light version of every style. Text on a coloured field, such as the selected row or a warning, keeps its stock ink: the module remembers the coloured rectangles in the order they are painted (`rx3_theme_text.h`).
- **Waveform pane**: the player paints it straight into a buffer for every frame. Two hooks clear it to the light ground and turn its neutrals, the white band of 3BAND and the beat ticks, before the lower half is mirrored. A pale colour of BLUE or RGB gives up part of its white and keeps its hue, or it would fade on the light ground; a deep one is not touched. The shade the player draws behind BLUE and RGB is left out in both modes, so the wave stands on one colour. The playhead is red instead of white, and deep gold instead of yellow with SLIP on (`rx3_theme_pane.h`). If the player's code is not the one expected there, the pane stays dark. The small waveforms, a deck's overview and the previews in the list, follow the same rule in all three styles, and the playheads in the list have a dark edge.

The Utility row and the optional light logo are included. `tests/test_theme_pixels.py` and `tests/test_theme_text.py` run these rules on a computer, `tests/test_bounded_runtime.py` the conversion on both threads and `tests/test_runtime_transitions.py` the switch.

Optional light tab artwork is used only when all four images load. Otherwise the original dark tabs remain in the light interface. `scripts/generate_light_tabs.py` makes it from the dark tabs with the theme's own rule; run it after changing either.

## A switch

A switch happens at a native render boundary and shows one new frame. The player makes its windows again over a few passes, each in its own time, so the screen stays on the last frame of the old mode (`theme_hold_screen()`) until the new one is whole, and no longer than a second whatever happens. In the emulator that takes between 30 and 100 ms, depending on the screen.

Meanwhile what the player paints once, when a screen is entered, is made again through its own routines: the deck strips with their margins and the frame of the deck in use, SHORTCUT's ground, the rows and the cover of INFO, the loop length, the bar beside a long list, the header, the menu of UTILITY and the ground under the windows. On the main screen the empty window of the lists, which entering the screen shows again, is hidden: it covered the frame.

Two leftovers of the player's own, hardly seen in the dark, are cleaned in both modes: the last rows of the keyboard after SEARCH, and the top of the waveforms after INFO is opened.

Seen in the emulator with firmware 1.20, not on hardware.

Disabled by default. Create `/tmp/rx3-theme-white.off` before applying the runtime to opt out of this module.
