/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_THEME_CONVERSION_H
#define RX3_THEME_CONVERSION_H
/* When a stock picture gets its light copy.
 *
 * The light interface never shows a picture that has none: the render thread
 * converts it whole, right before the player draws it. That costs a moment the
 * first time a screen is opened, so the module's worker makes it rare: while
 * the deck is dark it converts what has been drawn, and a switch finds the
 * copies made.
 *
 * Copies live in the arena and stay for the life of the process. Without room
 * for one, the picture is converted into one buffer at every draw: slower, and
 * just as right. */

/* The copy of each picture, set once by whichever thread has it first. */
static const uint16_t *theme_copies[STOCK_IMAGE_COUNT];
/* Drawn in the dark and not converted yet. */
static uint8_t theme_wanted[(STOCK_IMAGE_COUNT + 7u) / 8u];
/* Render thread: the light table has the copy, or there is nothing to convert. */
static uint8_t theme_settled[(STOCK_IMAGE_COUNT + 7u) / 8u];
/* One picture read at a time by each of the two threads. */
static struct theme_picture theme_drawn_picture, theme_ahead_picture;
/* The buffer for a picture the arena has no room for, and what it holds. */
static uint16_t theme_spare[THEME_SPARE_PIXELS];
static unsigned int theme_spare_image = STOCK_IMAGE_COUNT;
static unsigned int theme_ahead_cursor;
static uint64_t theme_memory_next_us;

/* Worker only: the render thread neither opens /proc nor allocates. */
static void theme_prepare_arena(void)
{
    if (!rx3_framework->images->variants_ready()) return;
    uint64_t now = monotonic_enough_us();
    if (now < theme_memory_next_us) return;
    theme_memory_next_us = now + 250000u;
    const struct rx3_memory_service *memory = rx3_framework->memory;
    unsigned long available = memory->available_kb();
    __atomic_store_n(&theme_memory_kb, available, __ATOMIC_SEQ_CST);
    if (__atomic_load_n(&theme_arena, __ATOMIC_SEQ_CST) || available < THEME_ARENA_FLOOR_KB) return;
    /* The same floor through the shared ledger: the arena itself is inside
       it, and allocations other modules have in flight are counted. */
    if (!memory->reserve(&theme_enabled, THEME_ARENA_BYTES,
                         THEME_ARENA_FLOOR_KB - THEME_ARENA_BYTES / 1024u)) return;
    void *arena = mmap(0, THEME_ARENA_BYTES, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (arena == MAP_FAILED) {
        memory->abandon(&theme_enabled, THEME_ARENA_BYTES);
        return;
    }
    memory->settle(&theme_enabled, THEME_ARENA_BYTES);
    __atomic_store_n(&theme_arena, arena, __ATOMIC_SEQ_CST);
}

/* Room for one copy, for either thread. */
static uint16_t *theme_arena_take(unsigned int pixels)
{
    uint8_t *arena = __atomic_load_n(&theme_arena, __ATOMIC_SEQ_CST);
    if (!arena || __atomic_load_n(&theme_memory_kb, __ATOMIC_SEQ_CST) < THEME_CONVERT_RESERVE_KB) return 0;
    size_t bytes = ((size_t)pixels * 2u + 3u) & ~(size_t)3u;
    size_t used = __atomic_load_n(&theme_arena_used, __ATOMIC_SEQ_CST);
    do {
        if (bytes > THEME_ARENA_BYTES - used) return 0;
    } while (!__atomic_compare_exchange_n(&theme_arena_used, &used, used + bytes, 0,
                                          __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
    return (void *)(arena + used);
}

/* A picture the theme converts: the player's own, in direct colour. */
static int theme_convertible(unsigned int image, struct rx3_native_image *native)
{
    return rx3_framework->images->native_image(image, native) && !native->paletted &&
           (native->format == THEME_FORMAT_RGB565 || native->format == THEME_FORMAT_RGB565_KEYED) &&
           native->width && native->height &&
           (uint64_t)native->width * native->height <= THEME_IMAGE_MAX_PIXELS;
}

static void theme_convert(struct theme_picture *picture, const struct rx3_native_image *native,
                          uint16_t *out)
{
    theme_read_begin(picture, native->pixels, native->width, native->height);
    for (unsigned int y = 0; y < native->height; y++) theme_read_row(picture, y);
    theme_read_end(picture);
    for (unsigned int y = 0; y < native->height; y++)
        theme_light_row(picture, y, out + y * native->width);
}

/* Render thread: the light table shows these pixels for this picture. The
   spare buffer is about to change hands, or its picture has a copy of its own. */
static void theme_show_copy(unsigned int image, const uint16_t *pixels)
{
    struct rx3_native_image native;
    if (theme_spare_image != image && pixels == theme_spare &&
        rx3_framework->images->native_image(theme_spare_image, &native))
        (void)rx3_framework->images->publish_variant(theme_spare_image, native.pixels);
    if (pixels == theme_spare) theme_spare_image = image;
    else if (theme_spare_image == image) theme_spare_image = STOCK_IMAGE_COUNT;
    (void)rx3_framework->images->publish_variant(image, pixels);
}

/* Render thread, right before the player draws a stock picture. The ones the
   core has replaced never reach the conversion: native_image() refuses them. */
static void theme_picture_drawn(unsigned int image)
{
    if (image >= STOCK_IMAGE_COUNT || !rx3_framework->images->variants_ready()) return;
    unsigned int byte = image >> 3u;
    uint8_t bit = (uint8_t)(1u << (image & 7u));
    theme_player_drew = 1;
    if (theme_settled[byte] & bit) return;
    const uint16_t *copy = __atomic_load_n(&theme_copies[image], __ATOMIC_ACQUIRE);
    if (!copy && !theme_light_active()) {
        if (!(theme_wanted[byte] & bit)) __atomic_fetch_or(&theme_wanted[byte], bit, __ATOMIC_SEQ_CST);
        return;
    }
    struct rx3_native_image native;
    if (!copy && !theme_convertible(image, &native)) {
        theme_settled[byte] |= bit;
        return;
    }
    if (!copy) {
        uint16_t *out = theme_arena_take(native.width * native.height);
        if (!out) {
            /* Still in the buffer from its last draw. */
            if (theme_spare_image == image || native.width * native.height > THEME_SPARE_PIXELS) return;
            theme_show_copy(image, theme_spare);
            theme_convert(&theme_drawn_picture, &native, theme_spare);
            return;
        }
        theme_convert(&theme_drawn_picture, &native, out);
        const uint16_t *none = 0;
        copy = __atomic_compare_exchange_n(&theme_copies[image], &none, out, 0,
                                           __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) ? out : none;
    }
    theme_show_copy(image, copy);
    theme_settled[byte] |= bit;
}

/* The disc in the place of a cover, there while a list reads the covers and for
   a track that has none. The player draws it from the middle of the function
   that draws a cover, so it is converted ahead, before anyone asks. */
static const uint16_t theme_discs[] = {0x994u, 0xadau, 0xbc6u};
static void theme_want_discs(void)
{
    for (unsigned int i = 0; i < sizeof(theme_discs) / sizeof(theme_discs[0]); i++)
        __atomic_fetch_or(&theme_wanted[theme_discs[i] >> 3u], (uint8_t)(1u << (theme_discs[i] & 7u)),
                          __ATOMIC_SEQ_CST);
}
/* Render thread, at every pass: the light table takes them as they come. */
static void theme_show_discs(void)
{
    for (unsigned int i = 0; i < sizeof(theme_discs) / sizeof(theme_discs[0]); i++)
        if (__atomic_load_n(&theme_copies[theme_discs[i]], __ATOMIC_ACQUIRE))
            theme_picture_drawn(theme_discs[i]);
}

/* Worker: one picture ahead of the switch. 0 when nothing is left to do. */
static int theme_convert_ahead(void)
{
    if (!__atomic_load_n(&theme_arena, __ATOMIC_SEQ_CST) ||
        __atomic_load_n(&theme_memory_kb, __ATOMIC_SEQ_CST) < THEME_CONVERT_RESERVE_KB) return 0;
    for (unsigned int n = 0; n < sizeof(theme_wanted); n++) {
        unsigned int byte = theme_ahead_cursor;
        unsigned int wanted = __atomic_load_n(&theme_wanted[byte], __ATOMIC_SEQ_CST);
        if (!wanted) {
            theme_ahead_cursor = byte + 1u < sizeof(theme_wanted) ? byte + 1u : 0u;
            continue;
        }
        unsigned int low = 0u;
        while (!(wanted & 1u << low)) low++;
        unsigned int image = byte * 8u + low;
        struct rx3_native_image native;
        uint16_t *out = 0;
        if (!__atomic_load_n(&theme_copies[image], __ATOMIC_ACQUIRE) && theme_convertible(image, &native) &&
            (out = theme_arena_take(native.width * native.height)) != 0) {
            const uint16_t *none = 0;
            theme_convert(&theme_ahead_picture, &native, out);
            (void)__atomic_compare_exchange_n(&theme_copies[image], &none, out, 0,
                                              __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
        }
        /* Not converted for want of room, too: its draw takes care of it. */
        __atomic_fetch_and(&theme_wanted[byte], (uint8_t)~(1u << low), __ATOMIC_SEQ_CST);
        return 1;
    }
    return 0;
}
#endif
