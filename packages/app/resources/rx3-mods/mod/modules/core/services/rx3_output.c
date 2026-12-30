/* SPDX-License-Identifier: MPL-2.0 */
/* A deck can play while nothing is heard. The decks' levels are in the keyshift
 * report; this measures the other end, what the player hands to the sound card,
 * and whether the card is taking it. Between the two, the log says where the
 * sound stops. The audio thread only counts: no I/O, waiting or allocation. */
#include "../api/rx3_platform.h"
#include "../api/rx3_dsp.h"
#include "rx3_audio.h"
#include "rx3_hooks.h"
#include "rx3_log.h"
#include "rx3_output.h"

/* djengine::DjEngineIF::audioDeviceIOCallback: decks, mixer and effects for one
   block. On return each output channel holds what goes to one device, left and
   right in turn, two floats to a frame. DeviceRouteMngr numbers them: master,
   headphones, booth. */
#define OUTPUT_CALLBACK ((unsigned long)0x00044534)
static const uint8_t output_guard[8] = {0xf0,0x47,0x2d,0xe9,0x03,0x90,0xa0,0xe1};
#define DEVICES 3
#define SAMPLE_RATE 44100u

typedef void (*output_fn)(void *, const float **, int, float **, int, int);
static struct installed_hook output_hook;
static output_fn original_output;
static uint64_t (*output_clock)(void);

/* Since the last report. The audio thread raises them, the watcher takes them.
   wrong counts the channel blocks with an impossible sample in them. */
static unsigned int blocks, wrong, late, longest_block, longest_wait, peak[DEVICES];
static uint64_t last_entry;

static void raise_to(unsigned int *top, unsigned int value)
{
    if (value > __atomic_load_n(top, __ATOMIC_SEQ_CST)) __atomic_store_n(top, value, __ATOMIC_SEQ_CST);
}

static unsigned int take(unsigned int *value) { return __atomic_exchange_n(value, 0u, __ATOMIC_SEQ_CST); }

static void output_measure(float *const *output, int channels, int frames)
{
    for (int device = 0; device < channels && device < DEVICES; device++) {
        if (!output[device]) continue;
        uint32_t word = rx3_dsp_top(output[device], (unsigned int)frames * 2u);
        float top;
        memcpy(&top, &word, sizeof(top));
        if (word >= RX3_DSP_IMPOSSIBLE) __atomic_add_fetch(&wrong, 1u, __ATOMIC_SEQ_CST);
        else raise_to(&peak[device], (unsigned int)(top * 1000.0f));
    }
}

static void output_hooked(void *self, const float **input, int inputs, float **output, int outputs, int frames)
{
    uint64_t entered = output_clock();
    original_output(self, input, inputs, output, outputs, frames);
    if (!output || frames <= 0) return;
    unsigned int budget = (unsigned int)frames * 1000000u / SAMPLE_RATE;
    /* The card holds two blocks: past that it has played something twice, or nothing. */
    if (last_entry && entered > last_entry) {
        unsigned int waited = (unsigned int)(entered - last_entry);
        raise_to(&longest_wait, waited);
        if (waited > budget * 2u) __atomic_add_fetch(&late, 1u, __ATOMIC_SEQ_CST);
    }
    last_entry = entered;
    output_measure(output, outputs, frames);
    raise_to(&longest_block, (unsigned int)(output_clock() - entered));
    __atomic_add_fetch(&blocks, 1u, __ATOMIC_SEQ_CST);
}

void rx3_output_install(uint64_t (*clock_us)(void))
{
    output_clock = clock_us;
    if (!install_hook(&output_hook, OUTPUT_CALLBACK, output_guard, (void *)output_hooked, (void **)&original_output))
        log_line("output: not measured on this player");
}

/* The master is device 0 of the card rbp opens by name; autoexec.sh looks for
   the same one. Its number changes with what is plugged in. */
static int read_text(const char *path, char *text, unsigned int size)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    long got = read(fd, text, size - 1u);
    close(fd);
    text[got > 0 ? got : 0] = 0;
    return got > 0;
}

/* Says so when the card does not run or its position stands still. */
static void output_card(void)
{
    static const char name[] = "cs4344audiorev8";
    static char last_position[24];
    char path[] = "/proc/asound/card0/pcm0p/sub0/status", id[] = "/proc/asound/card0/id", text[256];
    for (char card = '0'; card < '4'; card++) {
        id[17] = path[17] = card;
        if (!read_text(id, text, sizeof(text)) || memcmp(text, name, sizeof(name) - 1u)) continue;
        if (!read_text(path, text, sizeof(text))) return;
        int running = !memcmp(text, "state: RUNNING", 14u);
        char position[24] = {0};
        for (char *at = text; *at; at++) {
            if (memcmp(at, "hw_ptr", 6u)) continue;
            for (unsigned int i = 0; i + 1u < sizeof(position) && at[i] && at[i] != '\n'; i++) position[i] = at[i];
            break;
        }
        int moved = memcmp(position, last_position, sizeof(position)) != 0;
        memcpy(last_position, position, sizeof(position));
        if (running && moved) return;
        for (char *at = text; *at; at++) if (*at == '\n') *at = ' ';
        log_line("output: the sound card is not playing");
        log_line(text);
        return;
    }
}

void rx3_output_report(void)
{
    if (!original_output || !take(&blocks)) return;
    const struct rx3_log_field fields[] = {
        {"output x1000: master ", take(&peak[0])}, {", headphones ", take(&peak[1])}, {", booth ", take(&peak[2])},
        {"; longest block us ", take(&longest_block)}, {", longest wait us ", take(&longest_wait)},
        {", late ", take(&late)}, {", impossible ", take(&wrong)}, {", repaired ", rx3_audio_repaired()},
    };
    rx3_log_numbers(fields, sizeof(fields) / sizeof(fields[0]));
    output_card();
}

void rx3_output_remove(void) { if (original_output) (void)uninstall_hook(&output_hook); }
