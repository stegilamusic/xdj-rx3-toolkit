/* SPDX-License-Identifier: MPL-2.0 */
/* Stems. The module owns its files, formats, resident payloads, per-deck mix,
 * pad and LED policy, panel and loading indication. The core owns the native
 * stream, pad and LED hooks, deck identity and track notifications.
 *
 * Stems are copied into anonymous RAM before publication to the audio thread,
 * so removing the USB drive after a completed load leaves no file mapping.
 * PcmReader runs at 44,100 frames per second and ReaderImpl converts sources
 * before it, so the stem frame index shares the deck's time domain for 44.1,
 * 48 and 96 kHz files. Instrumental is the full mix minus the prepared roles;
 * both come from the same decode path to keep phase, delay and gain aligned.
 */
#include "../core/api/rx3_module_api.h"
#include "rx3_stems_mix.h"
#define log_line rx3_framework->log_line
#define log_number rx3_framework->log_number

static size_t str_length(const char *s)
{
    size_t n = 0;
    while (s[n])
        n++;
    return n;
}

struct rx3_timeval { long seconds, microseconds; };
/* juce::Time::currentTimeMillis, which the panel compares the LED blink
   against, is gettimeofday reduced to milliseconds. */
static unsigned int now_ms(void)
{
    struct rx3_timeval value;
    if (gettimeofday(&value, 0))
        return 0;
    return (unsigned int)(((uint64_t)(unsigned long)value.seconds * 1000000u +
                           (uint64_t)(unsigned long)value.microseconds) / 1000u);
}

#include "rx3_stems_decl.h"

static int stems_deck_loading(const struct stems_deck_context *context)
{
    return context->reader && context->armed && !context->payloads[0].data;
}

static int stems_any_deck_loading(void)
{
    return stems_deck_loading(&stems_decks[0]) || stems_deck_loading(&stems_decks[1]);
}

/* The shared blink clock: the pads blink in the panel from the same origin
   the core gives the on-screen toggles, so the two cannot drift apart. */
static int blink_phase_is_on(void)
{
    return rx3_framework->input->blink_on();
}

/* Nothing of this module blinks: the next indication starts on its on phase. */
static void stems_blink_idle(void)
{
    if (!stems_echo_running(&stems_decks[0], 7u) && !stems_echo_running(&stems_decks[1], 7u))
        rx3_framework->input->blink_restart();
}

/* Watcher thread, since a pad handler may not write. What the last echo press
   read: the tempo fader's effect on it can only be seen on a deck. */
static void stems_echo_report(unsigned int deck)
{
    unsigned int report = __atomic_exchange_n(&stems_decks[deck].echo_report, 0u, __ATOMIC_SEQ_CST);
    if (!report) return;
    log_number("stem echo deck = ", deck + 1u);
    log_number("stem echo bpm x100 = ", report - 1u);
}

static void release_payload(struct stem_payload *payload)
{
    if (payload->block) {
        munmap(payload->block, payload->block_size);
        rx3_framework->memory->release(&stems_decks, payload->block_size);
    }
    if (payload->bands) {
        munmap(payload->bands, payload->bands_size);
        rx3_framework->memory->release(&stems_decks, payload->bands_size);
    }
    memset(payload, 0, sizeof(*payload));
}

static int path_in_stems(const char *filename, size_t filename_length,
                         char *output, size_t capacity)
{
    size_t n = 0;
    while (stems_dir[n] && n + 1u < capacity) {
        output[n] = stems_dir[n];
        n++;
    }
    if (stems_dir[n] || n + 2u + filename_length > capacity)
        return -1;
    if (n && output[n - 1u] != '/')
        output[n++] = '/';
    for (size_t i = 0; i < filename_length; i++)
        output[n++] = filename[i];
    output[n] = '\0';
    return 0;
}

/* StTrackInfo starts with an inline NUL-terminated path. ReaderImpl::loadFile
   passes it directly to endsWithIgnoreCase, which calls strlen(r0), and then
   to createSourceInputStream. Derive only the basename:
     /USB/Artist - Title.aiff -> $RX3_STEMS_DIR/Artist - Title.rx3stem */
static int stem_path_for_track(const void *track_info, char *output,
                                  size_t capacity)
{
    const char *track_path = (const char *)track_info;
    if (!track_path || !track_path[0] || !stems_dir || capacity < 16u)
        return -1;

    const char *base = track_path;
    const char *dot = 0;
    for (const char *p = track_path; *p; p++) {
        if (*p == '/' || *p == '\\') {
            base = p + 1;
            dot = 0;
        } else if (*p == '.') {
            dot = p;
        }
    }
    if (!base[0])
        return -1;
    const char *name_end = base + str_length(base);
    const char *end = dot && dot > base ? dot : name_end;
    char filename[768];
    size_t n = 0;
    while (base < end && n + 1u < sizeof(filename))
        filename[n++] = *base++;
    static const char suffix[] = ".rx3stem";
    for (size_t i = 0; i < sizeof(suffix); i++) {
        if (n + i >= sizeof(filename))
            return -1;
        filename[n + i] = suffix[i];
    }
    return path_in_stems(filename, n + sizeof(suffix) - 1u, output, capacity);
}

/* A track with a package on the drive, for the browser's rows. Database server
   task: one open, whatever the size of the package. */
static int stems_present(const char *track_path)
{
    char path[1024];
    if (stem_path_for_track(track_path, path, sizeof(path)) < 0) return 0;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    close(fd);
    return 1;
}
/* VOCAL, INST and DRUMS, in the strip's own colours. */
static const struct rx3_browse_mark stems_mark = {
    .present = stems_present, .count = 3u, .colours = {STEMS_COLOUR_VOCAL, STEMS_COLOUR_INST, STEMS_COLOUR_DRUMS}
};

#include "rx3_stems_panel.h"
#include "rx3_stems_feature.h"

/* Which roles a deck plays, when that changed: a deck with every role out plays
   on unheard, and nothing else in the log tells it from a fault. */
static void stems_levels_report(unsigned int deck)
{
    static uint32_t seen[2];
    const struct stems_deck_context *context = &stems_decks[deck];
    uint32_t levels = 0;
    for (unsigned int i = 0; i < 3u; i++) levels |= stems_level(context, 1u << i) << (i * 8u);
    if (!__atomic_load_n(&context->payloads[0].data, __ATOMIC_SEQ_CST) || seen[deck] == levels) return;
    seen[deck] = levels;
    char line[] = "deck 0 stems: INST 000 VOCAL 000 DRUMS 000";
    static const unsigned char at[3] = {19u, 29u, 39u};
    line[5] = (char)('1' + deck);
    for (unsigned int i = 0; i < 3u; i++) {
        unsigned int level = (levels >> (i * 8u)) & 255u;
        for (unsigned int digit = 3u; digit--; level /= 10u)
            line[at[i] + digit] = (char)('0' + level % 10u);
    }
    log_line(line);
}

static void stems_report(void)
{
    for (unsigned int deck = 0; deck < 2u; deck++) {
        stems_echo_report(deck);
        stems_levels_report(deck);
    }
    /* Which decks' EQ knobs move the stems: 1, 2 or both. */
    static unsigned int seen;
    unsigned int knobs = (stems_decks[0].knobs ? 1u : 0u) | (stems_decks[1].knobs ? 2u : 0u);
    if (knobs != seen) log_number("EQ knobs on the stems, decks = ", knobs);
    seen = knobs;
}

static int stems_configured(void)
{
    const char *directory = getenv("RX3_STEMS_DIR");
    return directory && directory[0];
}

static int stems_start(void)
{
    if (!rx3_framework->audio || !rx3_framework->input || !rx3_framework->panels ||
        !rx3_framework->memory ||
        !rx3_framework->loader) return 0;
    stems_dir = getenv("RX3_STEMS_DIR");
    if (stems_dir && !stems_dir[0]) stems_dir = 0;
    if (!stems_dir) return 0;
    if (!stems_feature_install()) return 0;
    /* Only a mark: the stems work without a browser to show it. */
    (void)rx3_add_mark(&stems_mark);
    return 1;
}

static void stems_stop(void)
{
    if (!rx3_framework || !rx3_framework->loader) return;
    stems_feature_remove();
}

RX3_MODULE(rx3_stems_module,
    .name = "stems", .configured = stems_configured,
    .start = stems_start, .stop = stems_stop, .tick = stems_knobs_tick, .report = stems_report,
    .track_did_load = stems_feature_track_did_load,
    .track_will_load = stems_feature_track_will_load);
