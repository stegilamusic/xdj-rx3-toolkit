/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_STEMWAVE_FEATURE_H
#define RX3_STEMWAVE_FEATURE_H

#include "rx3_stemwave_render.h"

static int stemwave_enabled;
static struct stemwave_deck stemwave_decks[2];
static unsigned int stemwave_reported;

/* Availability and selected roles are published together by the stems loader. */
static struct stemwave_selection stemwave_selection_for(unsigned int deck)
{
    struct stems_mix_state state = stems_mix_read(deck);
    struct stemwave_selection selection = {
        .selected = state.ready ? state.selected : state.available,
        .available = state.available
    };
    return selection;
}

const uint8_t *stemwave_track_heights(unsigned int deck, unsigned int *count)
{
    if (deck >= 2u) return 0;
    unsigned int columns = __atomic_load_n(&stemwave_decks[deck].columns, __ATOMIC_SEQ_CST);
    *count = columns;
    return columns ? stemwave_decks[deck].heights : 0;
}

/* The player has just filled the columns with the track. Leave of it what the
   selected roles play, in the shape the package gives or the one measured from
   the sound; with neither, only the colour follows the selection. */
static void stemwave_paint(struct stemwave_deck *state, unsigned int deck, unsigned int shape,
                           const uint8_t *player, struct stemwave_selection selection)
{
    unsigned int offset = shape == WAVEFORM_RGB ? WAVEFORM_COUNT_BANDS :
        (shape == WAVEFORM_3BAND ? WAVEFORM_COUNT_BLUE : WAVEFORM_COUNT_FLAT);
    const uint32_t *count_pointer = *(const uint32_t *const *)(player + offset);
    unsigned int count = count_pointer ? *count_pointer : 0u;
    if (count > WAVEFORM_COLUMN_LIMIT)
        count = WAVEFORM_COLUMN_LIMIT;
    if (!count || shape > WAVEFORM_3BAND)
        return;
    struct waveform_column *columns = (struct waveform_column *)(WAVEFORM_COLUMNS_BASE + deck * WAVEFORM_COLUMN_STRIDE);
    unsigned int format = shape == WAVEFORM_3BAND ? 3u : shape;
    uint8_t *data = state->package_amplitudes;
    for (unsigned int i = 0; i < count; i++)
        state->heights[i] = (uint8_t)stemwave_height(&columns[i], shape);
    if (selection.selected) {
        unsigned int embedded = stems_wave_read(deck, selection.selected, format, data, count);
        if (embedded == count) {
            if (shape == WAVEFORM_3BAND)
                stemwave_decode_pwv7(columns, data, count);
            else
                stemwave_decode_columns(columns, data, count, shape);
        } else {
            stemwave_read_columns(columns, data, count, shape);
            if (stems_wave_derive(deck, selection.selected, format, data, count)) {
                if (shape == WAVEFORM_3BAND)
                    stemwave_decode_pwv7(columns, data, count);
                else
                    for (unsigned int i = 0; i < count; i++) columns[i].amplitude[0] = data[i];
            }
        }
        unsigned int source = embedded == count ? 1u : 2u;
        if (!(stemwave_reported & source)) {
            stemwave_reported |= source;
            rx3_framework->log_line(source == 1u ? "stem waveform: drawn from the package"
                                                 : "stem waveform: drawn from the sound");
        }
    }
    state->tint = stemwave_tint_for(selection);
    if (state->tint)
        stemwave_tint_columns(columns, count, shape, state->tint);
    stemwave_small_left(state->left, state->heights, columns, count, shape);
    __atomic_store_n(&state->columns, count, __ATOMIC_SEQ_CST);
}

static int hooked_ex_wave_renew_check(unsigned int deck)
{
    int result = original_ex_wave_renew_check(deck);
    if (deck >= 2u)
        return result;
    struct stemwave_deck *state = &stemwave_decks[deck];
    const uint8_t *player = (const uint8_t *)(WAVEFORM_STATE_BASE + deck * WAVEFORM_STATE_STRIDE);
    unsigned int shape = *(const uint32_t *)(player + WAVEFORM_MODE_OFFSET);
    struct stemwave_selection selection = stemwave_selection_for(deck);
    /* The full mix is the player's own drawing, whatever the style. */
    unsigned int shown = selection.selected == selection.available ? STEMWAVE_TRACK :
        selection.selected | selection.available << 4 | shape << 8;
    enum stemwave_action action = stemwave_renew_action(state, result, shown);
    if (action == STEMWAVE_REQUEST)
        ((void (*)(unsigned int, unsigned int))WAVEFORM_REQUEST_RENEW)(deck, 1u);
    else if (action == STEMWAVE_PAINT && shown != STEMWAVE_TRACK)
        stemwave_paint(state, deck, shape, player, selection);
    return result;
}

/* The same thread paints the small waveforms, after each routine of the player
   that fills one. */
static void stemwave_small(unsigned int deck, unsigned long windows, unsigned int width)
{
    if (deck >= 2u || !__atomic_load_n(&stemwave_decks[deck].columns, __ATOMIC_SEQ_CST)) return;
    void *window = *(void *const *)(windows + deck * 4u);
    uint16_t *pixels = 0;
    int pitch = 0;
    if (!window || ((int (*)(void *, void *, int *))WINDOW_LOCK)(window, &pixels, &pitch)) return;
    if (pixels && pitch >= (int)(width * 2u))
        stemwave_small_paint(pixels, (unsigned int)pitch / 2u, width, stemwave_decks[deck].left,
                             stemwave_decks[deck].tint);
    ((int (*)(void *))WINDOW_UNLOCK)(window);
}

static small_wave_fn original_small_wave[SMALL_WAVE_ROUTINES];
static void stemwave_counter(unsigned int routine, unsigned int deck)
{
    original_small_wave[routine](deck);
    stemwave_small(*(const uint32_t *)(COUNTER_STATE + COUNTER_DECK), COUNTER_STATE + COUNTER_WINDOWS,
                   SMALL_WAVE_COLUMNS);
}
static void stemwave_list_counter(unsigned int routine, unsigned int deck)
{
    original_small_wave[routine](deck);
    stemwave_small(deck, LIST_COUNTER_STATE + LIST_COUNTER_WINDOWS, SMALL_WAVE_LIST_COLUMNS);
}
static void hooked_counter_flat(unsigned int deck) { stemwave_counter(0u, deck); }
static void hooked_counter_bands(unsigned int deck) { stemwave_counter(1u, deck); }
static void hooked_counter_3band(unsigned int deck) { stemwave_counter(2u, deck); }
static void hooked_list_bands(unsigned int deck) { stemwave_list_counter(3u, deck); }
static void hooked_list_3band(unsigned int deck) { stemwave_list_counter(4u, deck); }
static const small_wave_fn hooked_small_wave[SMALL_WAVE_ROUTINES] = {
    hooked_counter_flat, hooked_counter_bands, hooked_counter_3band,
    hooked_list_bands, hooked_list_3band
};

/* Each on its own: one that is not the routine expected keeps the player's
   drawing. */
static void stemwave_small_install(void)
{
    if (memcmp((const void *)WINDOW_LOCK, window_lock_guard, 8u) ||
        memcmp((const void *)WINDOW_UNLOCK, window_unlock_guard, 8u)) return;
    for (unsigned int i = 0; i < SMALL_WAVE_ROUTINES; i++)
        if (!rx3_hook(small_wave_routines[i].address, small_wave_routines[i].guard,
                      (void *)hooked_small_wave[i], (void **)&original_small_wave[i]))
            rx3_framework->log_line("stem waveform: a small waveform keeps the player's drawing");
}

static int stemwave_feature_configured(void)
{
    const char *setting = getenv("RX3_STEMS_DIR");
    stemwave_enabled = setting && setting[0];
    return stemwave_enabled;
}

static int stemwave_feature_install(void)
{
    /* This direct call needs its own guard before any waveform writes.
       Hardware validation is pending. */
    const char *stems = getenv("RX3_STEMS_DIR");
    if (!stems || !stems[0]) {
        rx3_framework->log_line("stemwave refused: stems provider not configured");
        return 0;
    }
    static const uint8_t renew_guard[8] = {0x56, 0x0e, 0x80, 0xe2, 0x01, 0x20, 0x41, 0xe2};
    if (!stemwave_enabled || memcmp((const void *)WAVEFORM_REQUEST_RENEW, renew_guard, 8u))
        return 0;
    original_ex_wave_renew_check = (ex_wave_renew_check_fn)rx3_hook(
        EX_WAVE_RENEW_CHECK, ex_wave_renew_guard,
        hooked_ex_wave_renew_check, (void **)&original_ex_wave_renew_check);
    if (!original_ex_wave_renew_check)
        return 0;
    stemwave_small_install();
    rx3_framework->log_line("stem waveform: refresh hook installed");
    return 1;
}

static void stemwave_feature_track_did_load(unsigned int deck, void *reader,
                                           const void *track_info)
{
    (void)reader;
    (void)track_info;
    if (deck >= 2u)
        return;
    struct stemwave_deck *state = &stemwave_decks[deck];
    __atomic_store_n(&state->drawn_mask, STEMWAVE_TRACK, __ATOMIC_SEQ_CST);
    __atomic_store_n(&state->pending, 0u, __ATOMIC_SEQ_CST);
    __atomic_store_n(&state->columns, 0u, __ATOMIC_SEQ_CST);
    __sync_synchronize();
}

#endif /* RX3_STEMWAVE_FEATURE_H */
