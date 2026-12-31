/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_THEME_PANE_H
#define RX3_THEME_PANE_H

/* The waveform pane in the light interface.
 *
 * The player repaints the pane for every frame, straight into one buffer, so
 * neither the image table nor the fill adapter ever sees it. Two detours are
 * enough: one clears the buffer to the light ground instead of to black, and
 * one runs once the upper half of each deck is drawn and before it is
 * mirrored. That second one turns the whites around, the highs of 3BAND and the
 * beat ticks, and leaves every colour as it is: a waveform keeps the colours it
 * is read by. Only a pale one, which stands out over black and is lost on the
 * light ground, gives up the white in it: same colour, deeper. */

/* What each five-bit grey becomes: the lighter half turns around, the darker
 * half is ink as it is. And how much of its white a pale colour gives up, by
 * its least channel; up to THEME_WAVE_DEEP there is nothing to give. */
#define THEME_WAVE_DEEP 12u
#define THEME_WAVE_GREY 16u
static uint16_t theme_pane_greys[32];
static uint8_t theme_wave_white[32];
/* The stretch the player marks behind the wave, over black: a shadow. */
#define THEME_PANE_DIM 0x3186u
static uint16_t theme_pane_dim;

static void theme_pane_prepare(void)
{
    for (unsigned int step = 0; step < 32u; step++) {
        unsigned int level = step * 255u / 31u;
        if (step >= THEME_WAVE_GREY) level = theme_surface(level);
        theme_pane_greys[step] = theme_pack(level, level, level);
        /* A small waveform is see-through at zero. */
        if (!theme_pane_greys[step]) theme_pane_greys[step] = THEME_PANE_MARK_INK;
        theme_wave_white[step] = step <= THEME_WAVE_DEEP ? 0u :
            (uint8_t)(((step - THEME_WAVE_DEEP) * 5u + 2u) / 4u);
    }
    unsigned int dim = THEME_GROUND - (THEME_PANE_DIM & 0x1fu) * 255u / 31u / 2u;
    theme_pane_dim = theme_pack(dim, dim, dim);
}

/* One pixel of a wave drawn in BLUE or RGB, whatever its size. */
static uint16_t theme_wave_light(unsigned int pixel)
{
    unsigned int red = pixel >> 11, green = pixel >> 5 & 0x3fu, low = pixel & 0x1fu;
    unsigned int least = red < low ? red : low;
    if (green >> 1 < least) least = green >> 1;
    unsigned int white = theme_wave_white[least];
    if (!white) return (uint16_t)pixel;
    if (red == low && (green >> 1) == red) return theme_pane_greys[red];
    return (uint16_t)((red - white) << 11 | (green - 2u * white) << 5 | (low - white));
}

static void theme_pane_fill(uint16_t *pixels, unsigned int count)
{
    for (unsigned int i = 0; i < count; i++) pixels[i] = THEME_PANE_GROUND;
}

static void theme_pane_convert(uint16_t *pixels, unsigned int count, unsigned int style)
{
    const uint32_t empty = THEME_PANE_GROUND << 16 | THEME_PANE_GROUND;
    for (unsigned int i = 0; i < count; i++) {
        /* Most of the pane: nothing was drawn here. */
        uint32_t next[2];
        while (i + 4u <= count) {
            memcpy(next, pixels + i, sizeof(next));
            if (next[0] != empty || next[1] != empty) break;
            i += 4u;
        }
        if (i == count) break;
        unsigned int pixel = pixels[i];
        if (pixel == THEME_PANE_GROUND) continue;
        unsigned int red = pixel >> 11, green = pixel >> 5 & 0x3fu, low = pixel & 0x1fu;
        if (!pixel) pixels[i] = THEME_PANE_GROUND;
        else if (pixel == THEME_PANE_DIM) pixels[i] = theme_pane_dim;
        else if (pixel == THEME_PANE_MARKED) pixels[i] = THEME_PANE_MARKED_LIGHT;
        else if (style != THEME_PANE_3BAND) pixels[i] = theme_wave_light(pixel);
        else if (red == low && (green >> 1) == red) pixels[i] = theme_pane_greys[red];
        else
            for (unsigned int n = 0; n < THEME_PANE_CROSSINGS; n++)
                if (pixel == theme_pane_crossing[n].stock) pixels[i] = theme_pane_crossing[n].light;
    }
}

/* A small waveform: what it leaves at zero shows what is under it. */
static void theme_preview_convert(uint16_t *out, const uint16_t *pixels, unsigned int count)
{
    for (unsigned int i = 0; i < count; i++) out[i] = theme_wave_light(pixels[i]);
}

static void theme_strip_head_edge(uint16_t *pixels, unsigned int stride)
{
    for (unsigned int row = 0; row < THEME_STRIP_HEAD_ROWS; row++, pixels += stride)
        pixels[0] = pixels[THEME_STRIP_HEAD_EDGE] = 0u;
}

/* The letter of a cue mark is black, and black is what these strips call empty:
 * over the stock black pane it makes no difference. Holes closed above and on
 * both sides are letters, and take an ink that is not zero. */
static void theme_pane_letters(uint16_t *strip)
{
    for (unsigned int y = 1; y < THEME_PANE_MARK_ROWS; y++) {
        uint16_t *row = strip + y * THEME_PANE_STRIDE, *above = row - THEME_PANE_STRIDE;
        unsigned int last = THEME_PANE_STRIDE;    /* the last pixel painted */
        for (unsigned int x = 0; x < THEME_PANE_STRIDE; x++) {
            if (!row[x]) continue;
            if (last < x && x - last > 1u && x - last <= THEME_PANE_MARK_HOLE) {
                unsigned int closed = 1u;
                for (unsigned int i = last + 1u; i < x; i++) closed &= above[i] != 0u;
                if (closed) for (unsigned int i = last + 1u; i < x; i++)
                    row[i] = THEME_PANE_MARK_INK;
            }
            last = x;
        }
    }
}

/* One firmware word through the core's guarded writer: it is written only
 * while it still holds one of the two values known for it. */
static int theme_pane_word(unsigned long address, uint32_t stock, uint32_t changed, int change)
{
    const uint32_t *wanted = change ? &changed : &stock, *held = change ? &stock : &changed;
    return !memcmp((const void *)address, wanted, 4u) ||
           (rx3_framework->write_guarded &&
            rx3_framework->write_guarded(address, held, wanted, 4u));
}

/* Both modes: the pane is one colour behind the wave. */
static int theme_pane_flat(int flat)
{
    int blue = theme_pane_word(THEME_PANE_SHADE_BLUE, THEME_PANE_SHADE_DRAWN,
                               THEME_PANE_SHADE_NONE, flat);
    int rgb = theme_pane_word(THEME_PANE_SHADE_RGB, THEME_PANE_SHADE_DRAWN,
                              THEME_PANE_SHADE_NONE, flat);
    return blue && rgb;
}

#if defined(__arm__)
static void *theme_pane_clear_original, *theme_pane_drawn_original, *theme_preview_original;
static void *theme_whole_original[THEME_WHOLE_WAVES];
static void *theme_strip_head_original[THEME_STRIP_HEADS];
static int theme_pane_ready;
static uint16_t theme_preview_pixels[THEME_PREVIEW_PIXELS];

static int theme_pane_light(void)
{
    return theme_pane_ready && rx3_framework->images->light_active();
}

/* Both detours sit in the middle of ui_PLAYMODE_Set. Each answers with the
   address the player goes on from. */
__attribute__((used)) static unsigned long theme_pane_clear(uint16_t *pixels)
{
    if (!theme_pane_light()) return (unsigned long)theme_pane_clear_original;
    theme_pane_fill(pixels, 2u * THEME_PANE_ROWS * THEME_PANE_STRIDE);
    return THEME_PANE_CLEARED;
}
__attribute__((used)) static unsigned long theme_pane_drawn(void)
{
    uint16_t *pixels = *(uint16_t *volatile *)THEME_PANE_BUFFER;
    if (pixels && theme_pane_light()) {
        for (unsigned int deck = 0; deck < 2u; deck++)
            theme_pane_convert(pixels + deck * THEME_PANE_ROWS * THEME_PANE_STRIDE,
                               THEME_PANE_HALF * THEME_PANE_STRIDE,
                               *(const volatile uint32_t *)(THEME_PANE_STYLE +
                                                            deck * THEME_PANE_STYLE_STEP));
        for (unsigned int strip = 0; strip < THEME_PANE_MARK_STRIPS; strip++) {
            uint16_t *marks = ((uint16_t *volatile *)THEME_PANE_MARKS)[strip];
            if (marks) theme_pane_letters(marks);
        }
    }
    return (unsigned long)theme_pane_drawn_original;
}

/* Answers with what to copy in r0 and where to go on in r1. */
__attribute__((used)) static uint64_t theme_preview(const uint16_t *pixels, unsigned int count)
{
    if (pixels && count <= THEME_PREVIEW_PIXELS && rx3_framework->images->light_active()) {
        theme_preview_convert(theme_preview_pixels, pixels, count);
        pixels = theme_preview_pixels;
    }
    return (uint64_t)(unsigned long)theme_preview_original << 32 | (unsigned long)pixels;
}

/* A deck's whole track, drawn and not yet handed back: beside the deck, and in
   the strip of the lists. */
__attribute__((used)) static unsigned long theme_whole_wave(uint16_t *pixels, unsigned int stride,
                                                           unsigned int which)
{
    if (pixels && rx3_framework->images->light_active())
        theme_preview_convert(pixels, pixels, stride * THEME_WHOLE_ROWS);
    return (unsigned long)theme_whole_original[which];
}

__attribute__((used)) static unsigned long theme_strip_head(uint16_t *pixels, unsigned int pitch,
                                                           unsigned int which)
{
    if (pixels && pitch / 2u > THEME_STRIP_HEAD_EDGE && rx3_framework->images->light_active())
        theme_strip_head_edge(pixels, pitch / 2u);
    return (unsigned long)theme_strip_head_original[which];
}

/* The buffer is in r0 and a call to memset follows, so only r0 and lr count. */
__attribute__((naked)) static void theme_pane_clear_entry(void)
{
    __asm__ volatile("push {r0, lr}\n"
                     "bl theme_pane_clear\n"
                     "mov r12, r0\n"
                     "pop {r0, lr}\n"
                     "bx r12\n");
}
/* The displaced code reloads r7 and sets the flags; the rest may be live. */
__attribute__((naked)) static void theme_pane_drawn_entry(void)
{
    __asm__ volatile("push {r0-r3, r12, lr}\n"
                     "bl theme_pane_drawn\n"
                     "mov r7, r0\n"
                     "pop {r0-r3, r12, lr}\n"
                     "bx r7\n");
}

/* The displaced code sets r2 and r3; r12 is free here. */
__attribute__((naked)) static void theme_preview_entry(void)
{
    __asm__ volatile("push {r0-r3, r7, lr}\n"
                     "mov r0, r8\n"
                     "mul r1, r6, r5\n"
                     "bl theme_preview\n"
                     "mov r8, r0\n"
                     "mov r12, r1\n"
                     "pop {r0-r3, r7, lr}\n"
                     "bx r12\n");
}

/* The pixels are in r2 and how many a row at sp+16. The window is handed back
   next: of the registers a call may use, none is read again. */
#define THEME_WHOLE_ENTRY(which) \
    __asm__ volatile("mov r0, r2\n" \
                     "ldr r1, [sp, #16]\n" \
                     "mov r2, #" #which "\n" \
                     "bl theme_whole_wave\n" \
                     "bx r0\n")
__attribute__((naked)) static void theme_whole_deck_entry(void) { THEME_WHOLE_ENTRY(0); }
__attribute__((naked)) static void theme_whole_list_entry(void) { THEME_WHOLE_ENTRY(1); }
static void (*const theme_whole_entry[THEME_WHOLE_WAVES])(void) = {
    theme_whole_deck_entry, theme_whole_list_entry
};

/* What DS_GR_LockWindow gave: the pixels at sp+120, a row in bytes at sp+112.
   The window is handed back next here too. */
#define THEME_STRIP_HEAD_ENTRY(which) \
    __asm__ volatile("ldr r0, [sp, #120]\n" \
                     "ldr r1, [sp, #112]\n" \
                     "mov r2, #" #which "\n" \
                     "bl theme_strip_head\n" \
                     "bx r0\n")
__attribute__((naked)) static void theme_strip_head_white(void) { THEME_STRIP_HEAD_ENTRY(0); }
__attribute__((naked)) static void theme_strip_head_slip(void) { THEME_STRIP_HEAD_ENTRY(1); }
static void (*const theme_strip_head_entry[THEME_STRIP_HEADS])(void) = {
    theme_strip_head_white, theme_strip_head_slip
};

/* Without all of it, the pane stays the dark well the stock interface has. */
static void theme_pane_install(void)
{
    theme_pane_prepare();
    theme_pane_ready = theme_pane_flat(1) &&
        rx3_hook(THEME_PANE_CLEAR, theme_pane_clear_guard,
                 (void *)theme_pane_clear_entry, &theme_pane_clear_original) &&
        rx3_hook(THEME_PANE_DRAWN, theme_pane_drawn_guard,
                 (void *)theme_pane_drawn_entry, &theme_pane_drawn_original);
    if (!theme_pane_ready)
        log_line("light theme: the waveform pane is not the one expected, it stays dark");
    if (!rx3_hook(THEME_PREVIEW_COPY, theme_preview_guard,
                  (void *)theme_preview_entry, &theme_preview_original))
        log_line("light theme: the previews in the list keep their white");
    for (unsigned int i = 0; i < THEME_WHOLE_WAVES; i++)
        if (!rx3_hook(theme_whole_wave_code[i].address, theme_whole_wave_code[i].guard,
                      (void *)theme_whole_entry[i], &theme_whole_original[i]))
            log_line("light theme: a deck's small waveform keeps its pale colours");
    for (unsigned int i = 0; i < THEME_STRIP_HEADS; i++)
        if (!rx3_hook(theme_strip_head_code[i].address, theme_strip_head_code[i].guard,
                      (void *)theme_strip_head_entry[i], &theme_strip_head_original[i]))
            log_line("light theme: a list's small playhead has no edge");
}
#else
static int theme_pane_ready;
static void *theme_preview_original;
static void theme_pane_install(void) {}
#endif

/* Render thread, at a mode switch. */
static void theme_pane_apply(int light)
{
    int small = 1;
    for (unsigned int i = 0; i < THEME_SMALL_WAVE_WORDS; i++)
        small &= theme_pane_word(theme_small_wave[i].address, theme_small_wave[i].white,
                                 theme_small_wave[i].ink, light);
    if (!small) log_line("light theme: a deck's small waveform keeps its white");
    for (unsigned int row = 0; theme_preview_original && row < THEME_PREVIEW_ROWS; row++)
        if (*(const volatile uint32_t *)(THEME_PREVIEW_WINDOWS + row * THEME_PREVIEW_WINDOW_STEP))
            ((void (*)(unsigned int))THEME_PREVIEW_PAINT)(row);
    if (!theme_pane_ready) return;
    int heads = 1;
    for (unsigned int i = 0; i < THEME_PLAYHEAD_WORDS; i++)
        heads &= theme_pane_word(theme_playhead[i].address, theme_playhead[i].stock,
                                 theme_playhead[i].light, light);
    if (!heads) log_line("light theme: a playhead keeps its colour");
    /* Both decks, so the change lands without waiting for a track to load. */
    ((void (*)(unsigned int, unsigned int))REFRESH_DECK)(0u, 1u);
    ((void (*)(unsigned int, unsigned int))REFRESH_DECK)(1u, 1u);
}
#endif
