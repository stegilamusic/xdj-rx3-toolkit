/* SPDX-License-Identifier: MPL-2.0 */
#include "rx3_text.h"

static const void *policy_owner;
static const struct rx3_text_policy *policy;

static int claim(const void *owner, const struct rx3_text_policy *wanted)
{
    if (!owner || !wanted || !wanted->colour || policy_owner) return 0;
    policy = wanted;
    __atomic_store_n(&policy_owner, owner, __ATOMIC_RELEASE);
    return 1;
}
static void release(const void *owner)
{
    if (owner != policy_owner) return;
    __atomic_store_n(&policy_owner, 0, __ATOMIC_RELEASE);
    policy = 0;
}
static void invalidate(void)
{
#if defined(__arm__)
    void *root = *(void **)0x02684700u;
    if (root) {
        void *manager = ((void *(*)(void))0x001d09b4u)();
        ((void (*)(void *, int, void *))0x001d07b0u)(manager, -1, root);
    }
#endif
}
/* The owner-less entries are the module runtime's, filled where it builds the services. */
const struct rx3_text_owned rx3_text_owned = {claim, release};
const struct rx3_text_service rx3_text = {invalidate, 0};

void rx3_text_ground_painted(const void *rectangle)
{
    const struct rx3_text_policy *current = policy;
    if (!rectangle || !__atomic_load_n(&policy_owner, __ATOMIC_ACQUIRE) || !current ||
        !current->ground) return;
    const uint8_t *source = rectangle;
    struct rx3_text_ground ground;
    uint16_t layer;
    uint32_t colour;
    memcpy(&layer, source + 0x10u, sizeof(layer));
    ground.layer = layer;
    memcpy(ground.box, source + 0x18u, sizeof(ground.box));
    /* A rectangle record holds red in its low byte, five, six and five bits. */
    memcpy(&colour, source + 0x28u, sizeof(colour));
    ground.red = (colour & 0x1fu) << 3;
    ground.green = (colour >> 8 & 0x3fu) << 2;
    ground.blue = (colour >> 16 & 0x1fu) << 3;
    current->ground(&ground);
}

/* After each call that writes a notice: over the lists, of a deck's state, in
   the two counters and in the calibration of the touch panel. */
static const uint32_t notice_writers[] = {
    0x00194d38u, 0x001954a4u, 0x00286814u, 0x002b085cu, 0x00285698u
};
unsigned int rx3_text_notice(unsigned long writer, unsigned int native_colour)
{
    const struct rx3_text_policy *current = policy;
    if (!__atomic_load_n(&policy_owner, __ATOMIC_ACQUIRE) || !current || !current->notice)
        return native_colour;
    for (unsigned int i = 0; i < sizeof(notice_writers) / sizeof(notice_writers[0]); i++)
        if (notice_writers[i] == writer) return current->notice(native_colour);
    return native_colour;
}

void rx3_text_draw_native(void *render, void *glyph,
                          void (*native_draw)(void *, void *))
{
    const struct rx3_text_policy *current = policy;
    if (!__atomic_load_n(&policy_owner, __ATOMIC_ACQUIRE) || !current) {
        native_draw(render, glyph);
        return;
    }
    const uint8_t *source = glyph;
    struct rx3_text_draw draw;
    /* The glyph holds a 16-bit layer; copying it into the wider field would
       leave stack bytes in the window-table index. */
    uint16_t layer;
    memcpy(&layer, source + 0x10u, sizeof(layer));
    draw.layer = layer;
    memcpy(draw.box, source + 0x18u, sizeof(draw.box));
    memcpy(&draw.native_colour, source + 0x28u, 4u);
    draw.selection_index = 0u;
    draw.list_flags = 0u;
    draw.effective_colour = draw.native_colour;
    draw.window_format = 0u;
    draw.palette = 0;
#if defined(__arm__)
    draw.selection_index = *(const uint32_t *)0x05b528ecu;
    draw.list_flags = *(const uint8_t *)0x0551ab2bu;
    unsigned int slot = ((draw.layer & 0xffu) << 8) | (draw.layer >> 8);
    const uint32_t *const *windows = (const uint32_t *const *)0x05a15f68u;
    const uint32_t *window = windows[slot];
    if (window) {
        draw.window_format = window[2];
        if (draw.window_format == 2u && window[4]) {
            const uint32_t *palette = (const uint32_t *)(unsigned long)window[4];
            draw.palette = palette;
            draw.effective_colour = (draw.native_colour & 0xff000000u) |
                (palette[(draw.native_colour & 0xffu) + 1u] & 0x00ffffffu);
        }
    }
#endif
    unsigned int colour = current->colour(&draw);
    if (colour == draw.native_colour) {
        native_draw(render, glyph);
        return;
    }
    uint32_t copy[21];
    memcpy(copy, glyph, sizeof(copy));
    memcpy((uint8_t *)copy + 0x28u, &colour, sizeof(colour));
    native_draw(render, copy);
}
