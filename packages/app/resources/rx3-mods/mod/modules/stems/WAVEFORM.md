<!-- SPDX-License-Identifier: MPL-2.0 -->
# The waveform follows your stems

The render port runs under QEMU and in the desktop emulator (firmware 1.20). It has not been validated on a deck. Waveform adaptation follows the Stems setting, and there is no separate module to select.

| Playing | Deck waveform |
| --- | --- |
| Everything | The player's own, untouched |
| One part | That part's shape in one flat colour: VOCAL green, INST red, DRUMS blue |
| Two parts of three | Their shape in the player's colours |
| Nothing | The track, in grey |

The colours are the ones of the STEMS tab (`STEMS_COLOUR_*` in `rx3_stems_mix.h`). A part alone is drawn in that single colour, the same in both themes and in every waveform style, with no shades for the lows, mids and highs. The middle line of a silent passage takes it too.

## Where the shape comes from

1. The package's embedded waveform for the display in use, through the bounded copy service. It holds one set of columns per combination of roles. Up to eight columns of difference from Rekordbox's axis are tolerated, because a lossy source is measured a few columns apart by the two decoders.
2. Otherwise the prepared sound. The loader measures each part once, before it publishes the set: three bands and the peak for each of the 150 columns a second (`rx3_stems_bands.h`). A deck draws a track with a gain of its own per band, which is read off the columns where the part is loudest. INST is no file: it is the track's columns without the prepared parts, as squares. No part is taller than the track in 3 Band. In Blue and RGB the part is raised to full height, as the player does with any track.
3. With neither, for instance a legacy file whose length does not match, the columns keep the track's shape and only the colour follows.

The measure takes 8 bytes a column for two parts, about 360 KB for five minutes, from the memory budget of the stems. Without memory for it, the stems still play.

## When it is drawn

The hook reads the selected and available roles on the player's render thread. A change of selection asks the player for its own redraw cycle, and the columns are edited only on the first check after the player has filled them. The full mix is the player's drawing again. The track's own heights are kept while a part covers them, because the INST lane of the STEMS tab is read off them.

The small waveforms, under the deck and in the strips of BROWSE, are painted after the player's own five routines: each column is lowered to what is left of the tallest point it stands for, then coloured. The position mark is left alone. A routine that does not match its guard keeps the player's drawing.

The implementation lives in `rx3_stemwave_*.h`, `rx3_stems_bands.h` and `rx3_stemwave_module.c`.
