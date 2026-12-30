/* SPDX-License-Identifier: MPL-2.0 */
/* What the STEMS strip shows beside its toggles: a colour per role, the whole
 * track as that role plays it, and where the deck is. Nothing here changes the
 * mix. */
#ifndef RX3_STEMS_STRIP_H
#define RX3_STEMS_STRIP_H

#include "rx3_stems_decl.h"
#include "rx3_stemwave_decl.h"
#include "rx3_stems_mix.h"
#include "../core/api/rx3_panel_api.h"

static const uint16_t stems_text_title[] = {'S','T','E','M','S',0};
/* By role bit: INST red, VOCAL green, DRUMS blue. */
static const struct rx3_pad_tint stems_tints[3] = {
    {STEMS_COLOUR_INST, {0xeb2c2cu, 0xbb1212u}, {0x230606u, 0xf0b6b6u}},
    {STEMS_COLOUR_VOCAL, {0x1fce1fu, 0x106c10u}, {0x041e04u, 0xbcf0bcu}},
    {STEMS_COLOUR_DRUMS, {0x3a58ebu, 0x2748e9u}, {0x080d23u, 0xbac4f0u}},
};

/* The height one waveform column stands for, 0 to 255. The deck's three forms
   keep it in different places; a package may carry any of them. */
static unsigned int stems_column_height(const uint8_t *column, unsigned int stride)
{
    if (stride == 3u) {
        unsigned int highest = column[0] > column[1] ? column[0] : column[1];
        return highest > column[2] ? highest : column[2];
    }
    /* Five bits: the blue form's byte, or bits 2 to 6 of the RGB pair. */
    unsigned int height = stride == 2u ? (((unsigned int)column[0] << 8 | column[1]) >> 2) & 31u
                                       : column[0] & 31u;
    return height * 255u / 31u;
}

/* One role's columns inside a validated waveform section, or null. */
static const uint8_t *stems_role_columns(const uint8_t *wave, unsigned int bit,
                                         unsigned int *count, unsigned int *step,
                                         unsigned int *stride)
{
    const struct rx3_wave_header *header = (const void *)wave;
    const struct rx3_wave_entry *entries = (const void *)(wave + 128u);
    /* Newer files are indexed by the set of roles sounding. The first format
       held single roles, vocal first. */
    unsigned int entry = header->version >= 2u ? bit - 1u : bit == 2u ? 0u : bit == 1u ? 1u : 2u;
    if (entry >= header->roles) return 0;
    *count = header->count;
    *step = header->stride;
    *stride = header->version == 2u || header->version == 3u ? 1u : header->stride;
    return wave + (unsigned int)entries[entry].offset;
}

/* Without a waveform section a prepared role is still there as sound. Sixty-four
   frames a slice are enough to see where it plays. */
static int stems_pcm_peaks(const struct stem_payload *payload, uint8_t *out, unsigned int columns)
{
    unsigned int frames = (unsigned int)payload->frames, slice = frames / columns;
    const Short2 *pcm = payload->data;
    unsigned int step = slice >> 6 ? slice >> 6 : 1u;
    if (!pcm || !slice) return 0;
    float gain = payload->format == FORMAT_S16_GAIN ? payload->pcm_gain : 1.0f;
    for (unsigned int i = 0; i < columns; i++) {
        int highest = 0;
        for (unsigned int j = i * slice; j < (i + 1u) * slice; j += step) {
            int left = pcm[j].left < 0 ? -(int)pcm[j].left : pcm[j].left;
            int right = pcm[j].right < 0 ? -(int)pcm[j].right : pcm[j].right;
            if (left > highest) highest = left;
            if (right > highest) highest = right;
        }
        float value = (float)highest * gain * (1.0f / 128.0f);
        out[i] = (uint8_t)(value > 255.0f ? 255u : (unsigned int)value);
    }
    return 1;
}

/* No strip is wider. */
#define STEMS_REST_COLUMNS 640u

/* The track's own waveform, in the style the player shows it: the height of one
   column, whose three bands stand on each other in 3BAND. While the deck draws
   the parts that play instead, Stemwave keeps the heights it covered. */
struct stems_track {
    const struct waveform_column *columns;
    const uint8_t *heights;
    unsigned int count, bands;
};
static struct stems_track stems_deck_track(unsigned int deck)
{
    const uint8_t *player = (const uint8_t *)(WAVEFORM_STATE_BASE + deck * WAVEFORM_STATE_STRIDE);
    struct stems_track track = {.bands = 1u};
    track.heights = stemwave_track_heights(deck, &track.count);
    if (track.heights) return track;
    unsigned int shape = *(const volatile uint32_t *)(player + WAVEFORM_MODE_OFFSET);
    unsigned int offset = shape == WAVEFORM_RGB ? WAVEFORM_COUNT_BANDS :
        shape == WAVEFORM_3BAND ? WAVEFORM_COUNT_BLUE : WAVEFORM_COUNT_FLAT;
    const uint32_t *held = *(const uint32_t *const volatile *)(player + offset);
    track.count = held && *held <= WAVEFORM_COLUMN_LIMIT ? *held : 0u;
    track.bands = shape == WAVEFORM_3BAND ? 3u : 1u;
    track.columns = (const struct waveform_column *)(WAVEFORM_COLUMNS_BASE + deck * WAVEFORM_COLUMN_STRIDE);
    return track;
}
static unsigned int stems_track_height(const struct stems_track *track, unsigned int column)
{
    unsigned int height = 0;
    if (track->heights) return track->heights[column];
    for (unsigned int i = 0; i < track->bands; i++) height += track->columns[column].amplitude[i];
    return height;
}

/* INST is no file: it is the track without the prepared roles, and so is its
   picture. Heights that sound together add up as squares. */
static int stems_rest_peaks(const struct stems_deck_context *context, unsigned int deck,
                            uint8_t *out, unsigned int columns)
{
    static uint32_t rest[STEMS_REST_COLUMNS];
    static uint8_t role[STEMS_REST_COLUMNS];
    unsigned int top = 0;
    const struct stems_track track = stems_deck_track(deck);
    if (columns > STEMS_REST_COLUMNS || track.count < columns) return 0;
    for (unsigned int i = 0; i < columns; i++) {
        unsigned int each = track.count / columns, over = track.count % columns;
        unsigned int from = i * each + i * over / columns;
        unsigned int to = (i + 1u) * each + (i + 1u) * over / columns;
        rest[i] = 0;
        for (unsigned int c = from; c < to; c++) {
            unsigned int here = stems_track_height(&track, c);
            if (here > rest[i]) rest[i] = here;
        }
        if (rest[i] > top) top = rest[i];
    }
    if (!top) return 0;
    for (unsigned int i = 0; i < columns; i++) {
        unsigned int full = rest[i] * 255u / top;
        rest[i] = full * full;
    }
    for (unsigned int p = 0; p < context->payload_count; p++) {
        if (!stems_pcm_peaks(&context->payloads[p], role, columns)) return 0;
        for (unsigned int i = 0; i < columns; i++) {
            unsigned int part = (unsigned int)role[i] * role[i];
            rest[i] = rest[i] > part ? rest[i] - part : 0u;
        }
    }
    for (unsigned int i = 0; i < columns; i++) {
        unsigned int root = 0;
        for (unsigned int bit = 128u; bit; bit >>= 1)
            if ((root + bit) * (root + bit) <= rest[i]) root += bit;
        out[i] = (uint8_t)root;
    }
    return 1;
}

/* Render thread, under the same reader barrier as the audio: the payloads do
   not move while a reader is counted. */
static int stems_strip_peaks(unsigned int deck, unsigned int widget, uint8_t *out,
                             unsigned int columns)
{
    struct stems_deck_context *context = &stems_decks[deck];
    unsigned int bit = stems_control_bit(stems_available(context), widget);
    int known = 0;
    if (!bit || !columns) return 0;
    __sync_add_and_fetch(&context->readers_active, 1u);
    if (__atomic_load_n(&context->reader, __ATOMIC_SEQ_CST) && context->armed &&
        context->payloads[0].data) {
        const uint8_t *wave = context->payloads[0].wave, *data = 0;
        unsigned int count = 0, step = 0, stride = 0;
        if (wave) data = stems_role_columns(wave, bit, &count, &step, &stride);
        if (data && count >= columns) {
            for (unsigned int i = 0; i < columns; i++) {
                unsigned int from = i * (count / columns) + i * (count % columns) / columns;
                unsigned int to = (i + 1u) * (count / columns) + (i + 1u) * (count % columns) / columns;
                unsigned int highest = 0;
                for (unsigned int c = from; c < to; c++) {
                    unsigned int height = stems_column_height(data + c * step, stride);
                    if (height > highest) highest = height;
                }
                out[i] = (uint8_t)highest;
            }
            known = 1;
        } else if (bit != 1u && (bit >> 2) < context->payload_count) {
            known = stems_pcm_peaks(&context->payloads[bit >> 2], out, columns);
        } else if (bit == 1u) {
            known = stems_rest_peaks(context, deck, out, columns);
        }
    }
    __sync_sub_and_fetch(&context->readers_active, 1u);
    return known;
}

/* The upper bits of `selection` count loads, and move again when a set is
   published. Without a waveform section INST is read off the deck's waveform,
   which the player fills on its own time: a few of its columns tell. */
static unsigned int stems_strip_revision(unsigned int deck)
{
    struct stems_deck_context *context = &stems_decks[deck];
    if (__atomic_load_n(&context->status, __ATOMIC_SEQ_CST) != 2u || !context->armed) return 0u;
    unsigned int loads = (__atomic_load_n(&context->selection, __ATOMIC_SEQ_CST) >> 8) + 1u, seen = 0;
    if (!context->payloads[0].wave) {
        const struct stems_track track = stems_deck_track(deck);
        for (unsigned int i = 0; i < 16u && track.count >= 32u; i++)
            seen = seen * 31u + stems_track_height(&track, track.count / 16u * i + track.count / 32u);
    }
    return (seen & 0xffffu) << 16 | (loads & 0x7fffu) | 0x8000u;
}

static int stems_strip_playhead(unsigned int deck, unsigned int columns)
{
    struct stems_deck_context *context = &stems_decks[deck];
    if (__atomic_load_n(&context->status, __ATOMIC_SEQ_CST) != 2u || !columns) return -1;
    int position = __atomic_load_n(&context->position, __ATOMIC_SEQ_CST);
    unsigned int slice = (unsigned int)__atomic_load_n(&context->length, __ATOMIC_SEQ_CST) / columns;
    if (!slice) return -1;
    unsigned int column = position > 0 ? (unsigned int)position / slice : 0u;
    return (int)(column < columns ? column : columns - 1u);
}

static const struct rx3_pad_tint *stems_strip_tint(unsigned int deck, unsigned int widget)
{
    unsigned int status = __atomic_load_n(&stems_decks[deck].status, __ATOMIC_SEQ_CST);
    unsigned int bit = stems_control_bit(stems_available(&stems_decks[deck]), widget);
    /* NO STEMS and STEMS ERR are read, not pressed. */
    return bit && (status == 1u || status == 2u) ? &stems_tints[bit >> 1] : 0;
}

/* The EQ cell says what the knobs are. */
static const uint16_t stems_text_eq_classic[] = {'C','L','A','S','S','I','C',0};
static const uint16_t stems_text_eq_stems[] = {'S','T','E','M','S',0};
static const uint16_t *stems_strip_note(unsigned int deck, unsigned int widget, unsigned int part)
{
    (void)part;
    if (!stems_is_eq(deck, widget)) return 0;
    return stems_eq_wanted(deck) ? stems_text_eq_stems : stems_text_eq_classic;
}

static const struct rx3_pad_strip stems_strip = {
    .title = stems_text_title, .tint = stems_strip_tint, .revision = stems_strip_revision,
    .peaks = stems_strip_peaks, .playhead = stems_strip_playhead,
    .note = stems_strip_note
};
#endif
