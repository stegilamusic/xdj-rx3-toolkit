/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_STEMS_EQ_H
#define RX3_STEMS_EQ_H

#include "../core/api/rx3_module_api.h"
#include "rx3_stems_audio.h"

/* HI, MID and LOW of a channel: the player's EQ, or the volumes of VOCAL, INST
 * and DRUMS on the deck it plays, after Stem Volume of the XDJ-AZ mods.
 *
 * A knob always means what it shows. Taken for the stems, its band of the EQ
 * goes flat and the part goes where the knob stands: whole in the middle,
 * silent on the left, twice as loud on the right, like the player's isolator.
 * Given back, the part plays whole and the band goes where the knob stands.
 * A knob is taken only while it has something to move: the deck's stems are in,
 * the channel plays that deck, and the track has that part.
 *
 * The player sends each turn to its mixer through one function, hooked here.
 * What the mixer has is then compared with what it should have every 50 ms: a
 * turn that crosses a change of hands is put right by the next look. */
#define MIXER_EQ_SET     ((unsigned long)0x000570d8)
#define MIXER_EQ_GET     ((unsigned long)0x00057134)
#define MIXER_ROUTE_GET  ((unsigned long)0x00057a8c)
/* The word of the player's code that points to its mixer. */
#define MIXER_KEPT_LITERAL ((unsigned long)0x0004ce24)
#define MIXER_KEPT         ((unsigned long)0x011493c0)
static const uint8_t mixer_eq_set_guard[8] = {0x03, 0x00, 0x51, 0xe3, 0x01, 0xc0, 0xa0, 0xe1};
static const uint8_t mixer_eq_get_guard[8] = {0x03, 0x00, 0x51, 0xe3, 0x01, 0x30, 0xa0, 0xe1};
static const uint8_t mixer_route_get_guard[8] = {0x08, 0x40, 0x2d, 0xe9, 0x08, 0x10, 0x90, 0xe8};

/* A position goes by its bits, from 0 to 1 with the middle at a half, where
   both the EQ and the isolator are flat to the bit. */
#define STEMS_KNOB_FLAT    0x3f000000u
#define STEMS_KNOB_UNKNOWN 0xffffffffu
typedef void (*mixer_eq_set_fn)(void *, unsigned int, unsigned int, uint32_t);
typedef uint32_t (*mixer_eq_get_fn)(void *, unsigned int, unsigned int);
typedef unsigned int (*mixer_route_get_fn)(void *, unsigned int);
static mixer_eq_set_fn mixer_eq_set;            /* the player's own, under the hook */
static mixer_eq_get_fn mixer_eq_get;
static mixer_route_get_fn mixer_route_get;
static void *const volatile *mixer_kept;

/* Bands 0 to 2 are HI, MID and LOW. Each deck's knobs where they stand. */
static const unsigned int stems_knob_role[3] = {STEMS_VOCAL, STEMS_INST, STEMS_DRUMS};
static volatile uint32_t stems_knob[2][3];

/* The player reads the middle five of 256 positions as flat. So does this. */
static unsigned int stems_knob_volume(uint32_t bits)
{
    float value;
    __builtin_memcpy(&value, &bits, sizeof(value));
    if (!(value > 0.0f)) return 0u;
    unsigned int step = value < 1.0f ? (unsigned int)(value * 255.0f + 0.5f) : 255u;
    if (step < 126u) return (step * 128u + 63u) / 126u;
    return step <= 130u ? STEMS_VOLUME_WHOLE : 128u + ((step - 130u) * 127u + 62u) / 125u;
}

/* Any thread of the player that turns a knob. */
static void stems_knob_turned(void *mixer, unsigned int input, unsigned int band, uint32_t value)
{
    if (input < 2u && band < 3u) {
        struct stems_deck_context *context = &stems_decks[input];
        __atomic_store_n(&stems_knob[input][band], value, __ATOMIC_SEQ_CST);
        stems_set_volume(context, stems_knob_role[band], stems_knob_volume(value));
        if (stems_knob_takes(context, stems_knob_role[band])) return;
    }
    mixer_eq_set(mixer, input, band, value);
}

/* The parts of this deck that its channel's knobs move now, 255 in the byte of each. */
static uint32_t stems_knobs_due(unsigned int deck, void *mixer)
{
    const struct stems_deck_context *context = &stems_decks[deck];
    uint32_t due = 0;
#ifdef RX3_OVERCUE_PROTOTYPE
    if (context->overcue) return 0u;
#endif
    if (!__atomic_load_n(&context->knobs_wanted, __ATOMIC_SEQ_CST) ||
        __atomic_load_n(&context->status, __ATOMIC_SEQ_CST) != 2u || !context->reader ||
        !context->armed || !context->payloads[0].data || mixer_route_get(mixer, deck) != deck) return 0u;
    for (unsigned int role = 0; role < 3u; role++)
        if (stems_available(context) & (1u << role)) due |= 255u << (role * 8u);
    return due;
}

/* Watcher thread. */
static void stems_knobs_settle(unsigned int deck)
{
    struct stems_deck_context *context = &stems_decks[deck];
    void *mixer = mixer_kept ? *mixer_kept : 0;
    if (!mixer) return;
    for (unsigned int band = 0; band < 3u; band++) {
        uint32_t unknown = STEMS_KNOB_UNKNOWN;
        if (__atomic_load_n(&stems_knob[deck][band], __ATOMIC_SEQ_CST) == unknown)
            __atomic_compare_exchange_n(&stems_knob[deck][band], &unknown, mixer_eq_get(mixer, deck, band),
                                        0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    }
    uint32_t due = stems_knobs_due(deck, mixer);
    uint32_t taken = due & ~__atomic_load_n(&context->knobs, __ATOMIC_SEQ_CST);
    if (taken) {
        /* A knob that turns meanwhile makes the exchange fail, and is read again. */
        uint32_t old = __atomic_load_n(&context->volumes, __ATOMIC_SEQ_CST), next;
        do {
            next = old & ~taken;
            for (unsigned int band = 0; band < 3u; band++)
                next |= (stems_knob_volume(__atomic_load_n(&stems_knob[deck][band], __ATOMIC_SEQ_CST)) <<
                         (stems_knob_role[band] * 8u)) & taken;
        } while (!__atomic_compare_exchange_n(&context->volumes, &old, next, 0,
                                              __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
        stems_levels_whole(context);
    }
    __atomic_store_n(&context->knobs, due, __ATOMIC_SEQ_CST);
    for (unsigned int band = 0; band < 3u; band++) {
        uint32_t want = due >> (stems_knob_role[band] * 8u) & 255u ? STEMS_KNOB_FLAT :
                        __atomic_load_n(&stems_knob[deck][band], __ATOMIC_SEQ_CST);
        if (mixer_eq_get(mixer, deck, band) != want) mixer_eq_set(mixer, deck, band, want);
    }
}

static int stems_setting_is(const char *value, const char *word)
{
    if (!value) return 0;
    while (*value && *value == *word) { value++; word++; }
    return *value == *word;
}

/* Every 50 ms. EQ KNOBS in Utility speaks for both decks when it changes; pad 4
   and the EQ cell of the panel then speak for their own. */
static unsigned int stems_knobs_chosen;
static void stems_knobs_tick(void)
{
    if (!stems_knobs_ready) return;
    unsigned int now = 1u + (unsigned int)stems_setting_is(rx3_framework->settings->value("stems.knobs"), "stems");
    for (unsigned int deck = 0; deck < 2u; deck++) {
        if (now != stems_knobs_chosen) __atomic_store_n(&stems_decks[deck].knobs_wanted, now - 1u, __ATOMIC_SEQ_CST);
        stems_knobs_settle(deck);
    }
    stems_knobs_chosen = now;
}

/* From start(). Without it the knobs are the EQ, and nothing offers more. */
static void stems_knobs_install(void)
{
    const uint8_t *get = rx3_framework->stock_code ? rx3_framework->stock_code(MIXER_EQ_GET) : 0;
    const uint8_t *route = rx3_framework->stock_code ? rx3_framework->stock_code(MIXER_ROUTE_GET) : 0;
    for (unsigned int deck = 0; deck < 2u; deck++)
        for (unsigned int band = 0; band < 3u; band++) stems_knob[deck][band] = STEMS_KNOB_UNKNOWN;
    if (!get || memcmp(get, mixer_eq_get_guard, sizeof(mixer_eq_get_guard)) ||
        !route || memcmp(route, mixer_route_get_guard, sizeof(mixer_route_get_guard)) ||
        *(const uint32_t *)MIXER_KEPT_LITERAL != (uint32_t)MIXER_KEPT ||
        !rx3_hook(MIXER_EQ_SET, mixer_eq_set_guard, (void *)stems_knob_turned, (void **)&mixer_eq_set)) {
        log_line("stems: the EQ knobs stay with the EQ");
        return;
    }
    mixer_eq_get = (mixer_eq_get_fn)MIXER_EQ_GET;
    mixer_route_get = (mixer_route_get_fn)MIXER_ROUTE_GET;
    mixer_kept = (void *const volatile *)MIXER_KEPT;
    stems_knobs_chosen = 0u;
    stems_knobs_ready = 1u;
}

/* From stop(), with the hook detached and its way to the player still there. */
static void stems_knobs_remove(void)
{
    if (!stems_knobs_ready) return;
    stems_knobs_ready = 0u;
    for (unsigned int deck = 0; deck < 2u; deck++) {
        __atomic_store_n(&stems_decks[deck].knobs_wanted, 0u, __ATOMIC_SEQ_CST);
        stems_knobs_settle(deck);
    }
    mixer_kept = 0;
}

#endif /* RX3_STEMS_EQ_H */
