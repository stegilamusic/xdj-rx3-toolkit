/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_STEMWAVE_DECL_H
#define RX3_STEMWAVE_DECL_H

#define WAVEFORM_STATE_BASE   ((unsigned long)0x03275930)
#define WAVEFORM_STATE_STRIDE ((unsigned long)0x0001e8a0)
#define WAVEFORM_MODE_OFFSET  0x0cu
#define WAVEFORM_COUNT_FLAT   0x14u
#define WAVEFORM_COUNT_BANDS  0x1cu
#define WAVEFORM_COUNT_BLUE   0x24u
#define WAVEFORM_COLUMNS_BASE  ((unsigned long)0x0449ff08)
#define WAVEFORM_COLUMN_STRIDE ((unsigned long)0x0083d600)
#define WAVEFORM_COLUMN_LIMIT  540000u
#define WAVEFORM_PALETTE_BASE ((unsigned long)0x004422f8)
#define WAVEFORM_PALETTE_BYTES 0x20u
#define WAVEFORM_REQUEST_RENEW ((unsigned long)0x001856fc)

enum waveform_shape {
    WAVEFORM_BLUE = 0,
    WAVEFORM_RGB = 1,
    WAVEFORM_3BAND = 2
};

/* What a deck shows: the roles that play, or the track as it is. */
#define STEMWAVE_TRACK 0x80000000u
/* With every part cut the waveform keeps its place, in the grey of a cut lane. */
#define STEMWAVE_COLOUR_SILENT 0x8c8c8cu

/* The whole track, small: 512 columns beside a deck and 400 in the strips of
 * BROWSE, as many rows high, standing on the last. The player paints it into a
 * window of the deck with one routine per style. */
#define SMALL_WAVE_COLUMNS 512u
#define SMALL_WAVE_LIST_COLUMNS 400u
#define SMALL_WAVE_ROWS 37u
#define SMALL_WAVE_CUE 0xf800u          /* a position mark, every row of its column */
#define COUNTER_STATE ((unsigned long)0x02683758)
#define COUNTER_DECK 0x10u
#define COUNTER_WINDOWS 0x3f8u
#define LIST_COUNTER_STATE ((unsigned long)0x02684ff0)
#define LIST_COUNTER_WINDOWS 0x3e0u

struct waveform_column {
    uint8_t amplitude[3];
    uint8_t reserved;
    uint32_t colour[3];
};
_Static_assert(sizeof(struct waveform_column) == 16u, "waveform column stride");

struct stemwave_selection {
    unsigned int selected;
    unsigned int available;
};

struct stemwave_deck {
    volatile unsigned int drawn_mask;
    volatile unsigned int pending;
    volatile unsigned int columns;
    uint8_t package_amplitudes[WAVEFORM_COLUMN_LIMIT * 3u];
    /* The track's own heights, while its columns show something else. */
    uint8_t heights[WAVEFORM_COLUMN_LIMIT];
    /* The small waveform: how much of each column is left, out of 255, and the
       colour of the part, 0 for the player's. Read only while columns is set. */
    uint8_t left[SMALL_WAVE_COLUMNS];
    uint32_t tint;
};

#endif /* RX3_STEMWAVE_DECL_H */
