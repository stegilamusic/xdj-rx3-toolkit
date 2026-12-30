/* SPDX-License-Identifier: MPL-2.0 */
#include "../core/api/rx3_module_api.h"
#include "rx3_stems_mix.h"
#include "rx3_stemwave_decl.h"
#define EX_WAVE_RENEW_CHECK ((unsigned long)0x0012fc60)
typedef int (*ex_wave_renew_check_fn)(unsigned int);
static const uint8_t ex_wave_renew_guard[8] = {
    0xf0, 0x4f, 0x2d, 0xe9, 0x0c, 0xd0, 0x4d, 0xe2
};
static ex_wave_renew_check_fn original_ex_wave_renew_check;

/* DS_GR_LockWindow and DS_GR_UnlockWindow, then the routines that paint the
   small waveforms: beside a deck, for the oldest style, BLUE or RGB, and 3BAND,
   and in the strips of BROWSE, which take the deck as their argument. */
#define WINDOW_LOCK ((unsigned long)0x001a1c48)
static const uint8_t window_lock_guard[8] = {0x38, 0x40, 0x2d, 0xe9, 0x00, 0x40, 0xa0, 0xe1};
#define WINDOW_UNLOCK ((unsigned long)0x001a1cb0)
static const uint8_t window_unlock_guard[8] = {0x5c, 0x30, 0x9f, 0xe5, 0x10, 0x40, 0x2d, 0xe9};
#define COUNTER_FLAT ((unsigned long)0x00287030)
static const uint8_t counter_flat_guard[8] = {0xf0, 0x4f, 0x2d, 0xe9, 0x04, 0x8b, 0x2d, 0xed};
#define COUNTER_BANDS ((unsigned long)0x00287694)
static const uint8_t counter_bands_guard[8] = {0xf0, 0x4f, 0x2d, 0xe9, 0x02, 0x8b, 0x2d, 0xed};
#define COUNTER_3BAND ((unsigned long)0x00287274)
static const uint8_t counter_3band_guard[8] = {0xf0, 0x4f, 0x2d, 0xe9, 0x58, 0x27, 0x03, 0xe3};
#define LIST_COUNTER_BANDS ((unsigned long)0x002b1608)
static const uint8_t list_counter_bands_guard[8] = {0xf0, 0x4f, 0x2d, 0xe9, 0x02, 0x8b, 0x2d, 0xed};
#define LIST_COUNTER_3BAND ((unsigned long)0x002b0b60)
static const uint8_t list_counter_3band_guard[8] = {0xf0, 0x4f, 0x2d, 0xe9, 0x2c, 0xd0, 0x4d, 0xe2};
typedef void (*small_wave_fn)(unsigned int);
#define SMALL_WAVE_ROUTINES 5u
static const struct { unsigned long address; const uint8_t *guard; } small_wave_routines[SMALL_WAVE_ROUTINES] = {
    {COUNTER_FLAT, counter_flat_guard}, {COUNTER_BANDS, counter_bands_guard},
    {COUNTER_3BAND, counter_3band_guard}, {LIST_COUNTER_BANDS, list_counter_bands_guard},
    {LIST_COUNTER_3BAND, list_counter_3band_guard}
};

#include "rx3_stemwave_feature.h"
static int start(void)
{
    return stemwave_feature_install();
}
RX3_MODULE(rx3_stemwave_module,
    /* Stemwave belongs to the stems module: it starts while stems is on. */
    .name = "stems", .configured = stemwave_feature_configured,
    /* No stop: the core takes the refresh hook out. */
    .start = start,
    .track_did_load = stemwave_feature_track_did_load);
