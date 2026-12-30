/* SPDX-License-Identifier: MPL-2.0
 * Private Stems state and data formats, compiled by rx3_stems_module.c.
 */

#ifndef RX3_STEMS_DECL_H
#define RX3_STEMS_DECL_H

#include "rx3_stems_limits.h"
#ifdef RX3_OVERCUE_PROTOTYPE
#include "overcue/overcue.h"
#endif

typedef struct { int16_t left, right; } Short2;

/* Crossfade length when a level changes, in frames of the track. */
#define TRANSITION_FRAMES 256u
/* The parts by their place in every table here, and a volume: 128 is whole, 0
   silent and 255 twice as loud. Three of them make a word, a byte each. */
#define STEMS_INST  0u
#define STEMS_VOCAL 1u
#define STEMS_DRUMS 2u
#define STEMS_VOLUME_WHOLE 128u
#define STEMS_VOLUMES_WHOLE 0x808080u
/* The longest beat an echo repeats: 60 BPM. A slower grid is halved. */
#define STEMS_ECHO_FRAMES 44100u


enum stem_mode {
    MODE_NONE = 0,
    MODE_INSTRUMENTAL = 1,
    MODE_VOCAL = 2,
    MODE_BOTH = MODE_INSTRUMENTAL | MODE_VOCAL
};

enum stem_format { FORMAT_F32 = 1, FORMAT_S16 = 2, FORMAT_S16_GAIN = 3 };

struct __attribute__((packed)) stem_header {
    char magic[8];
    uint32_t sample_rate;
    uint32_t channels;
    uint32_t format;
    uint32_t header_size;
    uint64_t frames;
    uint8_t reserved[32];
};

static float stems_pcm_gain(const struct stem_header *h)
{
    if(h->format==FORMAT_S16) {
        for(unsigned int i=0;i<32;i++) if(h->reserved[i]) return 0;
        return 1.0f;
    }
    if(h->format!=FORMAT_S16_GAIN) return 0;
    float gain;
    memcpy(&gain,h->reserved,4);
    if(!(gain>=1.0f && gain<=64.0f)) return 0;
    for(unsigned int i=4;i<32;i++) if(h->reserved[i]) return 0;
    return gain;
}

/* A package's waveform section, validated once when the package loads. */
struct __attribute__((packed)) rx3_wave_header {
    char magic[8];
    uint32_t version, size, rate, cadence, count, stride, roles, entry_size;
    uint8_t source_hash[32], analysis_hash[32];
    uint64_t frames;
    uint8_t reserved[16];
};
struct __attribute__((packed)) rx3_wave_entry {
    uint32_t role, stride;
    uint64_t offset, size;
    uint8_t hash[32], reserved[8];
};

struct stem_payload {
    const void *data;
    uint32_t format;
    float pcm_gain;
    uint64_t frames;
    void *block;
    size_t block_size;
    const uint8_t *wave;
    unsigned int wave_size;
    /* Measured from the sound, one part after the other, when `wave` does not
       serve every display (rx3_stems_bands.h). Held by the first payload. */
    uint8_t *bands;
    size_t bands_size;
    unsigned int band_columns;
};

/* A role repeating the beat before `origin`. Owned by the audio thread;
   `frames` is nonzero while it rings, and the pad lights read it. All three
   positions are track frames: `press` starts the repeats and moves with a jump,
   `leave` is where a role came back. */
struct stems_echo_tail {
    volatile unsigned int frames;
    int origin, press, leave, leaving;
    float level;
};

/* What the echoes add, by track frame, for the stretch being read: a ring, for
   the reason given below. */
#define STEMS_ECHO_KEPT 256u
struct stems_echo_kept {
    int from, to;
    float added[STEMS_ECHO_KEPT][2];            /* left and right */
};

/* The mix at levels that hold still. The player asks for a window of 25 frames
   for every frame it plays, 44100 times a second on each deck, so all but one
   of them were asked for just before: what they were and what they became is
   kept, and only the frames new to the stretch being read are worked out. */
#define STEMS_KEPT_FRAMES 512u
#define STEMS_KEPT_WINDOW 128u
#define STEMS_KEPT_NONE 0xffffffffu             /* no levels: they are 28 bits */
struct stems_kept {
    uint32_t levels, volumes;                   /* what the rest was made for */
    unsigned int idle;                          /* the track plays as it is */
    unsigned int parts;                         /* those that change anything */
    const Short2 *pcm[3];
    float factor[3];
    float residual;                             /* the track's own level */
    int origin, from, to;                       /* the first frame there is room for, and those kept */
    float played[STEMS_KEPT_FRAMES][2];         /* left and right, as the player read them */
    float mixed[STEMS_KEPT_FRAMES][2];
};

struct stems_deck_context {
#ifdef RX3_OVERCUE_PROTOTYPE
    unsigned int overcue;
#endif
    void *volatile reader;
    volatile unsigned int status;
    volatile unsigned int selection;
    /* Four 7-bit percentages; one atomic snapshot for buttons and audio. */
    volatile uint32_t levels;
    volatile uint32_t generation;
    volatile int armed;
    /* Where the deck plays and how long the set is, in frames: the strip's
       playhead. The audio thread writes the first, a load the second. */
    volatile int position;
    volatile unsigned int length;
    volatile unsigned int readers_active;
    /* The channel's HI, MID and LOW. `knobs_wanted`: the DJ gave them to the
       stems. `knobs`: the parts they move now, 255 in the byte of each. Those
       play at their level times their volume, the others at their level. */
    volatile unsigned int knobs_wanted;
    volatile uint32_t knobs, volumes;
    /* Audio thread only. The levels, the track's own first, and while `fading`
       those they come from, along the track from frame `fade_at`. A fade may
       begin unheard at `read_to`, the end of the last read. */
    float from[4], target[4];
    unsigned int fading;
    int fade_at, read_to;
    unsigned int payload_count;
    struct stems_kept kept;                     /* audio thread only */
    struct stem_payload payloads[3];
    /* A pad asks; the audio thread answers at its next block. */
    volatile unsigned int echo_request;
    volatile unsigned int echo_frames;
    volatile unsigned int echo_level[3];
    /* The track frames the history holds, and where the last block ended. */
    int echo_low, echo_high, echo_valid, echo_next;
    int echo_held_from, echo_held_to;           /* the last block it took in */
    struct stems_echo_tail echo[3];
    struct stems_echo_kept echo_kept;
    /* Reported by the watcher: what the last press read. */
    volatile unsigned int echo_report;
    int pending_has_stem;
    int pending_fds[3];
    char pending_path[1024];
};

struct stems_load_request {
    struct stems_deck_context *context;
    void *reader;
    uint32_t generation;
    int fds[3];
};

static struct stems_deck_context stems_decks[2] = {
    {.pending_fds = {-1,-1,-1}}, {.pending_fds = {-1,-1,-1}}
};
static volatile unsigned int stems_callbacks_enabled;
/* STEM PADS in Utility, read once at start: pads 1 to 3 cut a role, and with 1
   the pad under each, 5 to 7, echoes it out. */
static unsigned int stems_echo_pads;
/* The EQ knobs can be given to the stems on this player (rx3_stems_eq.h). */
static unsigned int stems_knobs_ready;
static const char *stems_dir;

/* Nonzero while one of these role bits is asked for or still ringing. */
static unsigned int stems_echo_running(const struct stems_deck_context *context,
                                       unsigned int bits)
{
    unsigned int running = __atomic_load_n(&context->echo_request, __ATOMIC_SEQ_CST);
    for (unsigned int i = 0; i < 3u; i++)
        if (__atomic_load_n(&context->echo[i].frames, __ATOMIC_SEQ_CST)) running |= 1u << i;
    return running & bits;
}

#endif /* RX3_STEMS_DECL_H */
