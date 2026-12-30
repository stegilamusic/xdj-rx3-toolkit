/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_STEMS_AUDIO_H
#define RX3_STEMS_AUDIO_H
#include "../core/api/rx3_dsp.h"
#include "../core/api/rx3_audio_api.h"

static unsigned int stems_available(const struct stems_deck_context *context)
{
    return (__atomic_load_n(&context->selection, __ATOMIC_SEQ_CST) >> 4u) & 7u;
}

static void stems_set_mask(struct stems_deck_context *context, unsigned int mask)
{
    uint32_t levels=0;
    for(unsigned int i=0;i<4u;i++)
        if(mask & (1u<<i)) levels |= 100u << (i*7u);
    __atomic_store_n(&context->levels, levels, __ATOMIC_SEQ_CST);
}
/* The volume of each part: whole for those no knob moves. */
static uint32_t stems_volumes(const struct stems_deck_context *context)
{
    uint32_t knobs=__atomic_load_n(&context->knobs, __ATOMIC_SEQ_CST);
    return (__atomic_load_n(&context->volumes, __ATOMIC_SEQ_CST) & knobs) | (STEMS_VOLUMES_WHOLE & ~knobs);
}
static int stems_knob_takes(const struct stems_deck_context *context, unsigned int role)
{
    return (__atomic_load_n(&context->knobs, __ATOMIC_SEQ_CST)>>(role*8u))&1u;
}
static void stems_set_volume(struct stems_deck_context *context, unsigned int role, unsigned int volume)
{
    uint32_t old=__atomic_load_n(&context->volumes, __ATOMIC_SEQ_CST);
    while(!__atomic_compare_exchange_n(&context->volumes,&old,(old & ~(255u<<(role*8u))) | volume<<(role*8u),0,
                                       __ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST)) ;
}
/* The parts that can be heard. */
static unsigned int stems_sounding(uint32_t levels, uint32_t volumes)
{
    unsigned int sounding=0;
    for(unsigned int i=0;i<4u;i++)
        if(((levels>>(i*7u))&127u) && (i==3u || ((volumes>>(i*8u))&255u))) sounding |= 1u<<i;
    return sounding;
}
static unsigned int stems_selected(const struct stems_deck_context *context)
{
    return stems_sounding(__atomic_load_n(&context->levels, __ATOMIC_SEQ_CST), stems_volumes(context)) &
           stems_available(context);
}
/* What a part plays at, in percent: 200 with its knob all the way up. */
static unsigned int stems_level(const struct stems_deck_context *context, unsigned int bit)
{
    uint32_t levels=__atomic_load_n(&context->levels, __ATOMIC_SEQ_CST), volumes=stems_volumes(context);
    for(unsigned int i=0;i<4u;i++) if(bit==(1u<<i)) {
        unsigned int level=(levels>>(i*7u))&127u, volume=i<3u ? (volumes>>(i*8u))&255u : STEMS_VOLUME_WHOLE;
        volume=volume<=STEMS_VOLUME_WHOLE ? (volume*100u+64u)/128u : 100u+((volume-128u)*100u+63u)/127u;
        return (level*volume+50u)/100u;
    }
    return 0;
}
/* Both physical pads and touch clients edit this same atomic word. */
static void stems_change_levels(struct stems_deck_context *context, unsigned int bits,
                               unsigned int value, int toggle)
{
    bits &= stems_available(context);
    if(!bits) return;
    if(value>100u) value=100u;
    uint32_t old=__atomic_load_n(&context->levels, __ATOMIC_SEQ_CST);
    for(;;) {
        uint32_t next=old;
        unsigned int sounding=toggle ? stems_sounding(old, stems_volumes(context)) : 0u;
        for(unsigned int i=0;i<4u;i++) if(bits & (1u<<i)) {
            unsigned int shift=i*7u;
            unsigned int level=toggle ? ((sounding>>i)&1u ? 0u : 100u) : value;
            next=(next & ~(127u<<shift)) | (level<<shift);
        }
        if(__atomic_compare_exchange_n(&context->levels,&old,next,0,
                                      __ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST)) return;
    }
}
/* A part that is heard goes silent, any other comes on. One that only its knob
   holds down stays on: the pad never hides a second reason for the silence. */
static void stems_toggle(struct stems_deck_context *context, unsigned int bits)
{
    stems_change_levels(context,bits,0,1);
}
static void stems_set_level(struct stems_deck_context *context, unsigned int bit,
                           unsigned int value)
{
    stems_change_levels(context,bit,value,0);
}

/* The parts that are on go back to 100: from there their knobs move them. */
static void stems_levels_whole(struct stems_deck_context *context)
{
    uint32_t old=__atomic_load_n(&context->levels, __ATOMIC_SEQ_CST), next;
    do {
        next=0;
        for(unsigned int i=0;i<4u;i++) if((old>>(i*7u))&127u) next |= 100u<<(i*7u);
    } while(!__atomic_compare_exchange_n(&context->levels,&old,next,0,__ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST));
}

static void stems_reset_mix(struct stems_deck_context *context)
{
    for (unsigned int i = 0; i < 4u; i++) context->from[i] = context->target[i] = 1.0f;
    context->fading = 0;
    context->read_to = 0;
    context->kept.levels = STEMS_KEPT_NONE;
    stems_set_mask(context, context->selection & 15u);
    /* The loader drained the audio thread, so nothing of the last track rings on. */
    __atomic_store_n(&context->echo_request, 0u, __ATOMIC_SEQ_CST);
    for (unsigned int i = 0; i < 3u; i++)
        __atomic_store_n(&context->echo[i].frames, 0u, __ATOMIC_SEQ_CST);
    context->echo_valid = 0;
}

/* Two stereo frames, worked on together. The compiler makes this NEON on the
   player and the host's own vectors in the tests. */
typedef float stems_floats __attribute__((vector_size(16)));
typedef long long stems_pairs __attribute__((vector_size(16)));
typedef int16_t stems_shorts __attribute__((vector_size(8)));
#define STEMS_VECTOR_FRAMES 2u

/* How far a change of levels has come at a track frame, of TRANSITION_FRAMES. The
   player reads a window of frames for each one it plays, so a fade runs along
   the track: a frame read again has the level it had. It runs either way from
   where it began, after a stretch longer than a window on the side before. */
#define STEMS_FADE_HELD 64
static float stems_gain_at(const struct stems_deck_context *context, unsigned int part, int index)
{
    int gone = index - context->fade_at;
    gone = gone >= 0 ? gone + 1 : -gone - STEMS_FADE_HELD;
    if (!context->fading || gone >= (int)TRANSITION_FRAMES) return context->target[part];
    if (gone <= 0) return context->from[part];
    return rx3_dsp_lerp(context->from[part], context->target[part],
                        (float)gone * (1.0f / (float)TRANSITION_FRAMES));
}

/* Whether a read is a jump, and not the next window of the same stretch. */
static int stems_read_afar(const struct stems_deck_context *context, int first)
{
    return first - context->read_to > STEMS_FADE_HELD || context->read_to - first > STEMS_FADE_HELD;
}

/* New levels, from the ones heard now: at the first frame not read yet, or
   where the player jumped to. A fade the player jumps out of, as at the end of
   a loop, goes on from there. */
static void stems_fade_to(struct stems_deck_context *context, const float target[4], int first, int last)
{
    int at = stems_read_afar(context, first) ? first : context->read_to;
    unsigned int fading = 0u;
    float from[4];
    for (unsigned int i = 0; i < 4u; i++) from[i] = stems_gain_at(context, i, context->read_to - 1);
    for (unsigned int i = 0; i < 4u; i++) {
        context->from[i] = from[i];
        context->target[i] = target[i];
        if (from[i] != target[i]) fading = 1u;
    }
    context->fade_at = at < first ? first : at > last ? last : at;
    context->fading = fading;
}

static float stems_part_scale(const struct stem_payload *part)
{
    return part->format == FORMAT_S16_GAIN ? part->pcm_gain : 1.0f;
}

static void stems_kept_prepare(struct stems_deck_context *context)
{
    struct stems_kept *kept = &context->kept;
    kept->residual = context->target[0];
    kept->parts = 0;
    kept->origin = kept->from = kept->to = 0;
    for (unsigned int j = 0; j < context->payload_count; j++) {
        const struct stem_payload *part = &context->payloads[j];
        float factor = (context->target[j + 1u] - context->target[0]) * (1.0f / 32768.0f);
        if (part->format == FORMAT_S16_GAIN) factor *= part->pcm_gain;
        if (factor == 0.0f) continue;
        kept->pcm[kept->parts] = (const Short2 *)part->data;
        kept->factor[kept->parts++] = factor;
    }
    kept->idle = !kept->parts && kept->residual == 1.0f;
}

/* Works out the frames from one to another, as the player has just read them. */
static void stems_kept_steady(struct stems_kept *kept, int from, int to, const struct rx3_stereo *read)
{
    float (*played)[2] = kept->played + (from - kept->origin);
    float (*mixed)[2] = kept->mixed + (from - kept->origin);
    float residual = kept->residual;
    unsigned int i = 0, frames = (unsigned int)(to - from);
    for (; i + STEMS_VECTOR_FRAMES <= frames; i += STEMS_VECTOR_FRAMES) {
        stems_floats in, out;
        __builtin_memcpy(&in, read + i, sizeof(in));
        /* A frame of silence stays silent: 0 or -0 on both sides. */
        stems_pairs sounding = ((stems_pairs)in & 0x7fffffff7fffffffLL) != 0;
        out = residual == 1.0f ? in : in * residual;
        for (unsigned int j = 0; j < kept->parts; j++) {
            stems_shorts samples;
            __builtin_memcpy(&samples, kept->pcm[j] + from + i, sizeof(samples));
            out += __builtin_convertvector(samples, stems_floats) * kept->factor[j];
        }
        out = (stems_floats)((stems_pairs)out & sounding);
        __builtin_memcpy(played + i, &in, sizeof(in));
        __builtin_memcpy(mixed + i, &out, sizeof(out));
    }
    for (; i < frames; i++) {
        float left = read[i].left, right = read[i].right;
        played[i][0] = left;
        played[i][1] = right;
        if (left != 0.0f || right != 0.0f) {
            left *= residual;
            right *= residual;
            for (unsigned int j = 0; j < kept->parts; j++) {
                const Short2 *pcm = kept->pcm[j] + from + i;
                left += (float)pcm->left * kept->factor[j];
                right += (float)pcm->right * kept->factor[j];
            }
        }
        mixed[i][0] = left;
        mixed[i][1] = right;
    }
}

/* The same with levels on the move. */
static void stems_kept_fade(struct stems_deck_context *context, int from, int to, const struct rx3_stereo *read)
{
    struct stems_kept *kept = &context->kept;
    for (int index = from; index < to; index++, read++) {
        float left = read->left, right = read->right;
        kept->played[index - kept->origin][0] = left;
        kept->played[index - kept->origin][1] = right;
        if (left != 0.0f || right != 0.0f) {
            float residual = stems_gain_at(context, 0, index);
            left *= residual;
            right *= residual;
            for (unsigned int j = 0; j < context->payload_count; j++) {
                const struct stem_payload *part = &context->payloads[j];
                const Short2 *pcm = (const Short2 *)part->data + index;
                float gain = (stems_gain_at(context, j + 1u, index) - residual) * (1.0f / 32768.0f);
                float scale = stems_part_scale(part);
                left += (float)pcm->left * scale * gain;
                right += (float)pcm->right * scale * gain;
            }
        }
        kept->mixed[index - kept->origin][0] = left;
        kept->mixed[index - kept->origin][1] = right;
    }
}

static int stems_within(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}
static void stems_kept_mix(struct stems_deck_context *context, int from, int to, const struct rx3_stereo *read)
{
    int moving = to, settled = to;
    if (context->fading) {
        moving = stems_within(context->fade_at - STEMS_FADE_HELD - (int)TRANSITION_FRAMES + 1, from, to);
        settled = stems_within(context->fade_at + (int)TRANSITION_FRAMES - 1, moving, to);
    }
    stems_kept_steady(&context->kept, from, moving, read);
    stems_kept_fade(context, moving, settled, read + (moving - from));
    stems_kept_steady(&context->kept, settled, to, read + (settled - from));
}

/* Whether the player still reads the same there: a track fills in as it loads. */
static int stems_kept_same(const float (*played)[2], const struct rx3_stereo *read, unsigned int frames)
{
    stems_pairs differ = {0};
    unsigned int i = 0;
    for (; i + STEMS_VECTOR_FRAMES <= frames; i += STEMS_VECTOR_FRAMES) {
        stems_pairs a, b;
        __builtin_memcpy(&a, played + i, sizeof(a));
        __builtin_memcpy(&b, read + i, sizeof(b));
        differ |= a ^ b;
    }
    if (i < frames) {
        long long a, b;
        __builtin_memcpy(&a, played + i, sizeof(a));
        __builtin_memcpy(&b, read + i, sizeof(b));
        differ[0] |= a ^ b;
    }
    return !(differ[0] | differ[1]);
}

/* Reading may go either way. A jump, or a track that reads differently, starts
   afresh with as much room before it as after it. */
static void stems_mix_kept(struct stems_deck_context *context, int index,
                           struct rx3_stereo *output, unsigned int frames)
{
    struct stems_kept *kept = &context->kept;
    while (frames) {
        unsigned int window = frames < STEMS_KEPT_WINDOW ? frames : STEMS_KEPT_WINDOW, i = 0;
        int end = index + (int)window;
        int from = index > kept->from ? index : kept->from, to = end < kept->to ? end : kept->to;
        if (from > to || index < kept->origin || end - kept->origin > (int)STEMS_KEPT_FRAMES ||
            !stems_kept_same((const float (*)[2])(kept->played + (from - kept->origin)),
                             output + (from - index), (unsigned int)(to - from))) {
            kept->origin = index - (int)(STEMS_KEPT_FRAMES / 2u);
            kept->from = kept->to = index;
        }
        if (index < kept->from) {
            stems_kept_mix(context, index, kept->from, output);
            kept->from = index;
        }
        if (end > kept->to) {
            stems_kept_mix(context, kept->to, end, output + (kept->to - index));
            kept->to = end;
        }
        const float (*mixed)[2] = (const float (*)[2])(kept->mixed + (index - kept->origin));
        for (; i + STEMS_VECTOR_FRAMES <= window; i += STEMS_VECTOR_FRAMES)
            __builtin_memcpy(output + i, mixed + i, STEMS_VECTOR_FRAMES * sizeof(*output));
        if (i < window) __builtin_memcpy(output + i, mixed + i, sizeof(*output));
        index += (int)window;
        output += window;
        frames -= window;
    }
}

static void stems_mix(struct stems_deck_context *context, int position,
                        struct rx3_stereo *output, unsigned int frames)
{
#ifdef RX3_OVERCUE_PROTOTYPE
    if(context->overcue) {
        if(position>=0)rx3_overcue_render((unsigned int)(context-stems_decks),
            (unsigned int)position,output,frames,stems_selected(context));
        return;
    }
#endif
    unsigned int count = context->payload_count;
    if (!output || !frames || !count || count > 3u || !context->payloads[0].data) return;
    struct stems_kept *kept = &context->kept;
    uint32_t levels = __atomic_load_n(&context->levels, __ATOMIC_SEQ_CST), volumes = stems_volumes(context);
    int next = position + (int)frames;
    if (levels == kept->levels && volumes == kept->volumes && kept->idle && !context->fading) {
        context->read_to = next;
        return;
    }
    uint64_t limit = context->payloads[0].frames;
    for (unsigned int i = 1; i < count; i++)
        if (context->payloads[i].frames < limit) limit = context->payloads[i].frames;
    if (limit > 0x7fffffffu) limit = 0x7fffffffu;
    /* The frames of this block that the parts cover. */
    int first = position < 0 ? 0 : position, last = next > (int)limit ? (int)limit : next;
    if (first >= last) return;
    if (levels != kept->levels || volumes != kept->volumes ||
        (context->fading && stems_read_afar(context, first))) {
        float target[4];
        for (unsigned int i = 0; i < 4u; i++) {
            /* Legacy bass payloads remain part of INST. */
            unsigned int role = i == 3u ? STEMS_INST : i, volume = (volumes >> (role * 8u)) & 255u;
            target[i] = (float)((levels >> (role * 7u)) & 127u) * 0.01f;
            if (volume < STEMS_VOLUME_WHOLE) target[i] *= (float)volume * (1.0f / 128.0f);
            else if (volume > STEMS_VOLUME_WHOLE) target[i] *= 1.0f + (float)(volume - 128u) * (1.0f / 127.0f);
        }
        stems_fade_to(context, target, first, last);
        kept->levels = levels;
        kept->volumes = volumes;
        stems_kept_prepare(context);
    }
    context->read_to = next;
    if (context->fading && (first - context->fade_at >= (int)TRANSITION_FRAMES - 1 ||
                            context->fade_at - last >= (int)TRANSITION_FRAMES + STEMS_FADE_HELD - 1))
        context->fading = 0u;
    if (!context->fading && kept->idle) return;
    stems_mix_kept(context, first, output + (first - position), (unsigned int)(last - first));
}

#endif /* RX3_STEMS_AUDIO_H */
