/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_STEMS_MIX_H
#define RX3_STEMS_MIX_H
#include "../core/api/rx3_platform.h"
/* What the Stems unit publishes to the Stemwave unit of the same module. Both
 * readers return nothing until Stems has started, and again once it stops.
 * They run on render and waveform threads: no allocation, I/O or waiting. */

/* A copied observation. Role bits match the stem container's public roles.
 * ready=0 means the audible stream is stock: render all available roles.
 * Never retain a pointer into Stems. */
/* One colour a part, wherever it shows: its lane, its mark in BROWSE and the
 * deck's waveform while it plays alone. RGB888. */
#define STEMS_COLOUR_INST 0xff3030u
#define STEMS_COLOUR_VOCAL 0x22e022u
#define STEMS_COLOUR_DRUMS 0x4060ffu

struct stems_mix_state { unsigned int selected, available, ready; };
struct stems_mix_state stems_mix_read(unsigned int deck);

/* Copies BLUE (format 0, stride 1), RGB (1, stride 2), legacy 3Band
   (2, stride 3), or PWV7 (3, stride 3) columns on the native 150 Hz grid. Never
   returns a pointer into Stems. count must equal the complete track axis.
   Returns 0 for unavailable, count on success.
   0xfffffffe: intentional audio-only package, see stems_wave_derive().
   0xffffffff: incompatible column axis. A count=0 probe writes nothing. */
unsigned int stems_wave_read(unsigned int deck, unsigned int mask, unsigned int format,
                             uint8_t *out, unsigned int count);

/* For a package that has no waveform in this format. `columns` holds the
   track's own, count times three bytes in format 3 (low, mid, high) or one
   height from 0 to 77 in formats 0 and 1, and gets what the roles in `mask`
   leave of it. Returns 0, with `columns` untouched, when nothing is known. */
unsigned int stems_wave_derive(unsigned int deck, unsigned int mask, unsigned int format,
                               uint8_t *columns, unsigned int count);

/* The other way round, Stemwave to Stems, on the render thread: the height of
   each of the track's own columns while the deck shows something else in their
   place, or null while it shows them. */
const uint8_t *stemwave_track_heights(unsigned int deck, unsigned int *count);
#endif
