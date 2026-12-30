/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_STEMWAVE_RENDER_H
#define RX3_STEMWAVE_RENDER_H

#include "rx3_stems_mix.h"
#include "rx3_stemwave_decl.h"

/* The colour of a part that plays alone, the grey of silence, or 0: the full
   mix and two parts of three stay in the player's colours. The bass of an old
   set, bit 3, plays with INST. */
static uint32_t stemwave_tint_for(struct stemwave_selection selection)
{
    if (selection.selected == selection.available) return 0u;
    switch (selection.selected & 7u) {
    case 0u: return STEMWAVE_COLOUR_SILENT;
    case 1u: return STEMS_COLOUR_INST;
    case 2u: return STEMS_COLOUR_VOCAL;
    case 4u: return STEMS_COLOUR_DRUMS;
    default: return 0u;
    }
}

/* A part alone is one flat colour, the one of the STEMS tab: no shades for the
   lows, mids and highs inside it. */
static uint16_t stemwave_pixel_of(uint32_t colour)
{
    return (uint16_t)((colour >> 8 & 0xf800u) | (colour >> 5 & 0x07e0u) | (colour >> 3 & 0x001fu));
}

enum stemwave_action { STEMWAVE_KEEP, STEMWAVE_REQUEST, STEMWAVE_PAINT };

/* A return of 1 starts a stock rebuild. Paint only on the first later check.
   A changed selection requests that cycle instead of editing old columns. */
static enum stemwave_action stemwave_renew_action(struct stemwave_deck *state,
                                                  int result,
                                                  unsigned int selected)
{
    if (result == 1) {
        __atomic_store_n(&state->pending, 1u, __ATOMIC_SEQ_CST);
        return STEMWAVE_KEEP;
    }
    if (__sync_bool_compare_and_swap(&state->pending, 1u, 0u)) {
        __atomic_store_n(&state->drawn_mask, selected, __ATOMIC_SEQ_CST);
        __atomic_store_n(&state->columns, 0u, __ATOMIC_SEQ_CST);
        return STEMWAVE_PAINT;
    }
    if (__sync_val_compare_and_swap(&state->drawn_mask, 0u, 0u) == selected)
        return STEMWAVE_KEEP;
    __atomic_store_n(&state->drawn_mask, selected, __ATOMIC_SEQ_CST);
    return STEMWAVE_REQUEST;
}

static const uint32_t stemwave_bands_palette[8] =
    {0, 0xffff, 0xfd20, 0xff9a, 0x02bc, 0xd6ff, 0xb341, 0xf75a};

/* What one column of the player holds as a colour: a pixel, or the address of
   one in its palette. */
static unsigned int stemwave_pixel(uint32_t value)
{
    return value - WAVEFORM_PALETTE_BASE < WAVEFORM_PALETTE_BYTES
        ? *(const uint16_t *)(unsigned long)value : value & 0xffffu;
}

static unsigned int stemwave_height(const struct waveform_column *column, unsigned int shape)
{
    unsigned int height = column->amplitude[0];
    if (shape == WAVEFORM_3BAND) height += (unsigned int)column->amplitude[1] + column->amplitude[2];
    return height < 255u ? height : 255u;
}

/* The player's columns back into the values they were made of: three bands, or
   one height. */
static void stemwave_read_columns(const struct waveform_column *columns, uint8_t *data,
                                  unsigned int count, unsigned int shape)
{
    for (unsigned int i = 0; i < count; i++) {
        const struct waveform_column *column = &columns[i];
        if (shape != WAVEFORM_3BAND) {
            data[i] = column->amplitude[0];
            continue;
        }
        unsigned int top = 0, band[3] = {0, 0, 0};
        for (unsigned int layer = 0; layer < 3u; layer++) {
            /* The player leaves out a step no band ends at, wherever it is. */
            if (!column->amplitude[layer]) continue;
            unsigned int pixel = stemwave_pixel(column->colour[layer]), mask = 7u;
            while (mask && stemwave_bands_palette[mask] != pixel) mask--;
            top += column->amplitude[layer];
            for (unsigned int b = 0; b < 3u; b++)
                if (mask & (4u >> b)) band[b] = top;
        }
        for (unsigned int b = 0; b < 3u; b++)
            data[i * 3u + b] = (uint8_t)(band[b] < 255u ? band[b] : 255u);
    }
}

static void stemwave_tint_columns(struct waveform_column *columns, unsigned int count,
                                  unsigned int shape, uint32_t tint)
{
    unsigned int layers = shape == WAVEFORM_3BAND ? 3u : 1u, pixel = stemwave_pixel_of(tint);
    /* An empty BLUE or RGB column draws the middle line in its colour. An empty
       3BAND one draws it in white, unless it has one step of its own. */
    for (unsigned int i = 0; i < count; i++) {
        if (layers == 3u && !stemwave_height(&columns[i], shape)) columns[i].amplitude[0] = 1u;
        for (unsigned int layer = 0; layer < layers; layer++)
            columns[i].colour[layer] = pixel;
    }
}

/* How much is left of each column of the small waveform: its tallest point
   against the track's. */
static void stemwave_small_left(uint8_t left[SMALL_WAVE_COLUMNS], const uint8_t *heights,
                                const struct waveform_column *columns, unsigned int count,
                                unsigned int shape)
{
    unsigned int each = count / SMALL_WAVE_COLUMNS, over = count % SMALL_WAVE_COLUMNS;
    for (unsigned int i = 0; i < SMALL_WAVE_COLUMNS; i++) {
        unsigned int from = i * each + i * over / SMALL_WAVE_COLUMNS;
        unsigned int to = (i + 1u) * each + (i + 1u) * over / SMALL_WAVE_COLUMNS;
        unsigned int track = 0, now = 0;
        for (unsigned int c = from; c < to; c++) {
            unsigned int height = stemwave_height(&columns[c], shape);
            if (heights[c] > track) track = heights[c];
            if (height > now) now = height;
        }
        left[i] = (uint8_t)(!track || now >= track ? 255u : now * 255u / track);
    }
}

/* A small waveform the player has just painted, bottom row last: each column
   is lowered to what is left of it and takes the part's colour. */
static void stemwave_small_paint(uint16_t *pixels, unsigned int stride, unsigned int width,
                                 const uint8_t left[SMALL_WAVE_COLUMNS], uint32_t tint)
{
    uint16_t *ground = pixels + (SMALL_WAVE_ROWS - 1u) * stride;
    uint16_t flat = stemwave_pixel_of(tint);
    for (unsigned int x = 0; x < width; x++) {
        uint16_t made[SMALL_WAVE_ROWS];
        unsigned int height = 0;
        while (height < SMALL_WAVE_ROWS && *(ground + x - height * stride)) height++;
        if (!height || (height == SMALL_WAVE_ROWS && pixels[x] == SMALL_WAVE_CUE &&
                        ground[x] == SMALL_WAVE_CUE)) continue;
        unsigned int share = left[x * SMALL_WAVE_COLUMNS / width];
        unsigned int now = (height * share + 127u) / 255u;
        /* Row y * height / now of the old column, stepped without dividing. */
        for (unsigned int y = 0, row = 0, rest = 0; y < now; y++) {
            made[y] = tint ? flat : *(ground + x - row * stride);
            for (rest += height; rest >= now; rest -= now) row++;
        }
        for (unsigned int y = 0; y < height; y++)
            *(ground + x - y * stride) = y < now ? made[y] : 0u;
    }
}


/* Decode precomputed columns using native display semantics, not stem colours.
   Native modes verified in rbp: Blue=0, RGB=1, 3Band=2. The 31 steps of the
   first two are 2.5 rows each there, 77 in all. */
static void stemwave_decode_columns(struct waveform_column *columns,
                                    const uint8_t *data, unsigned int count,
                                    unsigned int shape)
{
    static const uint16_t blue[8]={0x09f1u,0x0af7u,0x037fu,0x0d5eu,0x55beu,0x757fu,0x757fu,0xcf3fu};
    static const uint16_t bands[3]={0x02bcu,0xfd20u,0xffffu};
    for(unsigned int i=0;i<count;i++) {
        struct waveform_column *c=&columns[i];
        memset(c,0,sizeof(*c));
        if(shape==WAVEFORM_BLUE) {
            c->amplitude[0]=(uint8_t)((data[i]&31u)*5u/2u);
            c->colour[0]=blue[data[i]>>5u];
        } else if(shape==WAVEFORM_RGB) {
            unsigned int value=((unsigned int)data[i*2u]<<8u)|data[i*2u+1u];
            c->amplitude[0]=(uint8_t)(((value>>2u)&31u)*5u/2u);
            c->colour[0]=(value&0xe000u)|((value&0x1c00u)>>2u)|((value&0x0380u)>>5u);
        } else {
            for(unsigned int band=0;band<3u;band++) {
                c->amplitude[band]=data[i*3u+band];
                c->colour[band]=bands[band];
            }
        }
    }
}

/* PWV7 carries overlapping envelopes, not three stacked band heights.
   Split their union at each envelope boundary, using the native mixed colours.
   Palette: bit 0 high, bit 1 mid, bit 2 low. No audio filtering in the UI. */
static void stemwave_decode_pwv7(struct waveform_column *columns,
                                 const uint8_t *data, unsigned int count)
{
    for(unsigned int i=0;i<count;i++) {
        struct waveform_column *c=&columns[i];
        unsigned int heights[3]={data[i*3u+2u],data[i*3u+1u],data[i*3u]};
        unsigned int previous=0;
        memset(c,0,sizeof(*c));
        for(unsigned int layer=0;layer<3u;layer++) {
            unsigned int mask=0, next=256u;
            for(unsigned int b=0;b<3u;b++) {
                if(heights[b]>previous) {
                    mask|=1u<<b;
                    if(heights[b]<next) next=heights[b];
                }
            }
            if(!mask) break;
            c->amplitude[layer]=(uint8_t)(next-previous);
            c->colour[layer]=stemwave_bands_palette[mask];
            previous=next;
        }
    }
}

#endif /* RX3_STEMWAVE_RENDER_H */
