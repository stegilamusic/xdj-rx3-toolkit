/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_DSP_H
#define RX3_DSP_H
#include "rx3_platform.h"
/* Scalar kernels can be inlined in an existing sample loop. No allocation,
 * I/O, hidden state, normalization or clipping. Caller owns all buffers.
 */
static inline float rx3_dsp_lerp(float from, float to, float alpha)
{ return from + (to - from) * alpha; }
static inline float rx3_dsp_loop_edge(unsigned int at, unsigned int length)
{
    if (length < 128u) return 1.0f;
    if (at < 32u) return (float)(at + 1u) * (1.0f / 32.0f);
    if (at >= length - 32u) return (float)(length - at) * (1.0f / 32.0f);
    return 1.0f;
}
/* The largest magnitude in a run of floats, as a word: less the sign bit they
 * order like integers, with infinity and what is not a number above them all.
 * Kept to a plain maximum so that it compiles to four samples a step. */
static inline uint32_t rx3_dsp_top(const void *floats, unsigned int count)
{
    const uint8_t *bytes = (const uint8_t *)floats;
    uint32_t top = 0;
    for (unsigned int i = 0; i < count; i++) {
        uint32_t word;
        __builtin_memcpy(&word, bytes + i * 4u, 4u);
        word &= 0x7fffffffu;
        if (word > top) top = word;
    }
    return top;
}
/* 16 times full scale: from here up it is a fault, not sound. */
#define RX3_DSP_IMPOSSIBLE 0x41800000u
/* Silences the impossible samples of a stereo block and returns how many there
 * were. The player's filters keep what they are given, so one of them leaves
 * the mixer mute until a restart. */
static inline unsigned int rx3_dsp_repair(void *block, unsigned int frames)
{
    if (rx3_dsp_top(block, frames * 2u) < RX3_DSP_IMPOSSIBLE) return 0u;
    uint8_t *bytes = (uint8_t *)block;
    unsigned int found = 0;
    for (unsigned int i = 0; i < frames * 2u; i++) {
        uint32_t word;
        __builtin_memcpy(&word, bytes + i * 4u, 4u);
        if ((word & 0x7fffffffu) < RX3_DSP_IMPOSSIBLE) continue;
        __builtin_memset(bytes + i * 4u, 0, 4u);
        found++;
    }
    return found;
}
struct rx3_gain_ramp { float from, to; unsigned int cursor, frames; };
struct rx3_audio_level { float peak, mean_square; };
/* counts below are interleaved stereo FRAMES, not individual samples.
 * PCM16 uses 1/32768. Gain ramp advances once per frame; first frame takes
 * step 1, last frame reaches target. Zero frames means immediate target.
 * mix permits exact src==dst, but not partial overlap. convert requires
 * disjoint buffers. Non-finite samples propagate through processing: a stage
 * hands its block back through rx3_dsp_repair.
 */
struct rx3_dsp_service {
    void (*pcm16_to_float)(float *, const int16_t *, unsigned int frames);
    void (*gain)(float *, unsigned int frames, struct rx3_gain_ramp *);
    void (*mix)(float *, const float *, unsigned int frames, float gain);
    struct rx3_audio_level (*level)(const float *, unsigned int frames);
    uint64_t (*frames_from_ms)(unsigned int ms, unsigned int sample_rate);
};
extern const struct rx3_dsp_service rx3_dsp;
#endif
