/* SPDX-License-Identifier: MPL-2.0 */
/* What a part looks like when its package brings no waveform for the display in
 * use: the sound itself is measured once, on the loader's thread, and the
 * deck's own columns say the rest.
 *
 * The three bands are the player's: up to 300 Hz, 250 to 1200 Hz, 3 kHz and
 * above, each with its own release (app/stems/wave_dsp.py and wave_encoding.py
 * hold the exact transfer). They are measured more cheaply here. The two lower
 * bands run on every sixth frame of a running average, and the highs are what
 * changes over two frames. */
#ifndef RX3_STEMS_BANDS_H
#define RX3_STEMS_BANDS_H

#include "rx3_stems_io.h"
#include "rx3_stems_decl.h"

#define STEMS_COLUMN_FRAMES 294u        /* 44,100 frames, 150 columns a second */
#define STEMS_BAND_FRAMES 6u
/* Per column: low, mid, high, and the whole signal's peak. */
#define STEMS_BAND_BYTES 4u
#define STEMS_BAND_GAP 8u               /* as many columns as two decoders disagree by */
#define STEMS_HEIGHT_TOP 77.5f          /* the 31 steps of BLUE and RGB, at 2.5 rows each */
#define STEMS_HEIGHT_RAISE 12.0f        /* a part next to silent stays low */

/* b0, b1, b2, a1, a2 at 7350 Hz: low-pass 300, high-pass 250, low-pass 1200. */
static const float stems_band_filters[3][5] = {
    {0.01386562f, 0.02773124f, 0.01386562f, -1.64037129f, 0.69583377f},
    {0.85969579f, -1.71939157f, 0.85969579f, -1.69960846f, 0.73917469f},
    {0.15006364f, 0.30012729f, 0.15006364f, -0.64610197f, 0.24635655f},
};
/* What is left of a level one column later. */
static const float stems_band_release[3] = {0.935193f, 0.873991f, 0.816228f};

static float stems_band_filter(const float k[5], float z[2], float in)
{
    float out = k[0] * in + z[0];
    z[0] = k[1] * in - k[3] * out + z[1];
    z[1] = k[2] * in - k[4] * out;
    return out;
}

static uint8_t stems_band_byte(float value)
{
    return (uint8_t)(value >= 255.0f ? 255u : (unsigned int)value);
}

/* One part's columns. Returns 0 when the load was cancelled. */
static int stems_bands_measure(const struct stem_payload *payload, uint8_t *out,
                               unsigned int columns, const struct stems_io *io)
{
    const Short2 *pcm = payload->data;
    unsigned int frames = (unsigned int)payload->frames, at = 0;
    float scale = payload->format == FORMAT_S16_GAIN ? payload->pcm_gain : 1.0f;
    float state[3][2] = {{0}}, level[3] = {0};
    int before[2] = {0, 0};             /* left plus right, one and two frames ago */
    for (unsigned int c = 0; c < columns; c++) {
        unsigned int end = frames - at > STEMS_COLUMN_FRAMES ? at + STEMS_COLUMN_FRAMES : frames;
        float peak[3] = {0};
        int whole = 0, change = 0;
        if (!(c & 1023u) && stems_io_cancelled(io)) return 0;
        while (at < end) {
            unsigned int stop = end - at > STEMS_BAND_FRAMES ? at + STEMS_BAND_FRAMES : end;
            int sum = 0;
            for (; at < stop; at++) {
                int here = (int)pcm[at].left + pcm[at].right, step = here - before[1];
                before[1] = before[0];
                before[0] = here;
                sum += here;
                if (here < 0) here = -here;
                if (step < 0) step = -step;
                if (here > whole) whole = here;
                if (step > change) change = step;
            }
            float in = (float)sum * (0.5f / (float)STEMS_BAND_FRAMES);
            float low = stems_band_filter(stems_band_filters[0], state[0], in);
            float mid = stems_band_filter(stems_band_filters[2], state[2],
                            stems_band_filter(stems_band_filters[1], state[1], in));
            if (low < 0.0f) low = -low;
            if (mid < 0.0f) mid = -mid;
            if (low > peak[0]) peak[0] = low;
            if (mid > peak[1]) peak[1] = mid;
        }
        peak[2] = (float)change * 0.25f;
        for (unsigned int band = 0; band < 3u; band++) {
            float now = peak[band] * scale, kept = level[band];
            level[band] = now < kept ? now + (kept - now) * stems_band_release[band] : now;
            /* A tail too small to see must not reach the denormals, which some
               cores handle in software. */
            for (unsigned int i = 0; i < 2u; i++)
                if (state[band][i] < 1e-6f && state[band][i] > -1e-6f) state[band][i] = 0.0f;
        }
        /* The player draws the highs on 1 - cos(pi x), and that is two squared
           sines of half the angle. */
        float half = level[2] * (1.0f / 32768.0f);
        if (half > 1.0f) half = 1.0f;
        half *= 1.570796f - half * half * (0.645964f - half * half * 0.0751680f);
        out[0] = stems_band_byte(level[0] * (1.0f / 128.0f));
        out[1] = stems_band_byte(level[1] * (1.0f / 128.0f));
        out[2] = stems_band_byte(half * half * 256.0f);
        out[3] = stems_band_byte((float)whole * scale * (1.0f / 256.0f));
        out += STEMS_BAND_BYTES;
    }
    return 1;
}

/* Whether the package can draw its parts in every display by itself. */
static int stems_wave_complete(const uint8_t *wave)
{
    return wave && ((const struct rx3_wave_header *)(const void *)wave)->version == 3u;
}

/* Loader thread, before the set is published. Without memory for it, or when
   the load is cancelled, the set goes on without: only its shape is missed. */
static void stems_bands_load(struct stem_payload payloads[3], unsigned int count,
                             const struct stems_io *io)
{
    /* The third file is the bass of an old set, which plays with INST. */
    unsigned int parts = count > 2u ? 2u : count;
    if (!parts || stems_wave_complete(payloads[0].wave)) return;
    unsigned int columns = ((unsigned int)payloads[0].frames + STEMS_COLUMN_FRAMES - 1u) /
                           STEMS_COLUMN_FRAMES;
    size_t each = (size_t)columns * STEMS_BAND_BYTES, bytes = each * parts;
    const struct rx3_memory_service *memory = rx3_framework->memory;
    if (!memory->reserve(&stems_decks, bytes, RX3_STEMS_PLAYER_RESERVE_KIB)) return;
    uint8_t *bands = mmap(0, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (bands == MAP_FAILED) {
        memory->abandon(&stems_decks, bytes);
        return;
    }
    for (unsigned int i = 0; i < parts; i++)
        if (!stems_bands_measure(&payloads[i], bands + i * each, columns, io)) {
            munmap(bands, bytes);
            memory->abandon(&stems_decks, bytes);
            return;
        }
    memory->settle(&stems_decks, bytes);
    payloads[0].bands = bands;
    payloads[0].bands_size = bytes;
    payloads[0].band_columns = columns;
}

/* The player raises each band of a track by a gain of its own, from 0.8 to 3,
   or 5 for the highs. Where a part is alone in a band, the deck's column is
   that part's level times the gain; everywhere else it is higher. So the gain
   is near the lowest ratio met where the part is loud. */
static float stems_band_gain(const uint8_t *track, const uint8_t *part, unsigned int band,
                             unsigned int columns)
{
    unsigned int met[96] = {0}, total = 0, loud = 0, bin = 0;
    for (unsigned int i = 0; i < columns; i++)
        if (part[i * STEMS_BAND_BYTES + band] > loud) loud = part[i * STEMS_BAND_BYTES + band];
    loud = loud / 3u > 8u ? loud / 3u : 8u;
    for (unsigned int i = 0; i < columns; i++) {
        unsigned int level = part[i * STEMS_BAND_BYTES + band];
        if (level < loud) continue;
        unsigned int ratio = 32u * track[i * 3u + band] / level;   /* sixteenths of a gain */
        met[ratio < 95u ? ratio : 95u]++;
        total++;
    }
    if (!total) return 1.0f;
    for (unsigned int seen = met[0]; seen * 10u < total && bin < 95u; seen += met[bin]) bin++;
    float gain = ((float)bin + 0.5f) * (1.0f / 16.0f), most = band == 2u ? 5.0f : 3.0f;
    return gain < 0.8f ? 0.8f : gain > most ? most : gain;
}

/* The compiler's own would ask the player for a maths library. Half the
   exponent is within 4%, and each step squares the error. */
static float stems_square_root(float value)
{
    union { float value; uint32_t bits; } root = {value};
    if (!(value > 0.0f)) return 0.0f;
    root.bits = 0x1fbd1df5u + (root.bits >> 1);
    root.value = 0.5f * (root.value + value / root.value);
    return 0.5f * (root.value + value / root.value);
}

/* What the parts in `mask` add up to in one value of one column. `track` is
   the deck's, `gain` a row of three for each part, or null for a height.
   Levels that sound together add up as squares, and a height already goes by
   the square of the level. INST, which is no file, is the track without the
   parts that are. */
static float stems_band_sum(const uint8_t *bands, unsigned int parts, unsigned int band_columns,
                            unsigned int mask, float (*gain)[3], unsigned int column,
                            unsigned int band, float track)
{
    unsigned int rest = mask & 1u;
    float sum = rest ? gain ? track * track : track : 0.0f;
    for (unsigned int p = 0; p < parts; p++) {
        const uint8_t *part = bands + (p * band_columns + column) * STEMS_BAND_BYTES;
        if (((mask >> (p + 1u)) & 1u) == rest) continue;
        float level = gain ? (float)part[band] * gain[p][band]
                           : (float)part[3] * (float)part[3] * (STEMS_HEIGHT_TOP / 65025.0f);
        if (gain) level *= level;
        sum += rest ? -level : level;
    }
    return sum;
}

/* `columns` holds the track as the deck draws it, and gets what the roles in
   `mask` leave of it. Format 3 is three bands a column, low, mid and high, on
   the track's own scale. The others are one height, raised until its loudest
   point is at the top, as the player does with any track. */
static void stems_bands_apply(const uint8_t *bands, unsigned int parts, unsigned int band_columns,
                              unsigned int mask, unsigned int format, uint8_t *columns,
                              unsigned int count)
{
    unsigned int shared = count < band_columns ? count : band_columns;
    unsigned int stride = format == 3u ? 3u : 1u;
    if (stride == 3u) {
        float gain[2][3] = {{0}};
        for (unsigned int p = 0; p < parts; p++)
            for (unsigned int band = 0; band < 3u; band++)
                gain[p][band] = 0.5f * stems_band_gain(columns, bands + p * band_columns * STEMS_BAND_BYTES,
                                                       band, shared);
        for (unsigned int i = 0; i < shared; i++)
            for (unsigned int band = 0; band < 3u; band++) {
                uint8_t *value = &columns[i * 3u + band];
                float height = stems_square_root(stems_band_sum(bands, parts, band_columns, mask, gain,
                                                                i, band, (float)*value)) + 0.5f;
                /* No part is taller than the track it is in. */
                if (height < (float)*value) *value = (uint8_t)height;
            }
    } else {
        float top = STEMS_HEIGHT_TOP / STEMS_HEIGHT_RAISE;
        for (unsigned int i = 0; i < shared; i++) {
            float height = stems_band_sum(bands, parts, band_columns, mask, 0, i, 0u, (float)columns[i]);
            if (height > top) top = height;
        }
        for (unsigned int i = 0; i < shared; i++) {
            float height = stems_band_sum(bands, parts, band_columns, mask, 0, i, 0u, (float)columns[i]);
            columns[i] = height > 0.0f ? (uint8_t)(height * STEMS_HEIGHT_TOP / top) : 0u;
        }
    }
    if (!(mask & 1u)) memset(columns + shared * stride, 0, (size_t)(count - shared) * stride);
}
#endif
