/* SPDX-License-Identifier: MPL-2.0 */
/* The arrows of pads 7 and 8. module.sh patches the jumps, and gives both pads
 * the plain 32 of BEAT LOOP because the player has no other. Here the pictures
 * they had, an 8 between its arrow and its frame, take that 32 for number, and
 * the two pads draw those instead. On any doubt the plain 32 stays: a pad never
 * reads 8 while it jumps 32. */
#include "../core/api/rx3_module_api.h"

/* The plain 32, unlit; the lit one follows. */
#define PLAIN_32 0x1403u
/* The columns a number stands in, in every pad picture. */
#define NUMBER_X     60u
#define NUMBER_WIDTH 30u
/* The two halves of the pad row, by window and layer. */
#define DECK_1_LAYER 0x1701u
#define DECK_2_LAYER 0x1801u

/* The four native images of the two pads: their picture before the patch, the
   word the patch writes it in, and their number in each deck's half. */
static const struct {
    uint16_t picture, plain;
    unsigned long word;
    uint16_t number[2];
} jump_images[4] = {
    {0x13f2u, PLAIN_32,      0x0052e5d0u, {0x15au, 0x66u}},  /* pad 7 */
    {0x13f3u, PLAIN_32 + 1u, 0x0052e5b8u, {0x159u, 0x65u}},  /* pad 7, lit */
    {0x13f4u, PLAIN_32,      0x0052e594u, {0x157u, 0x63u}},  /* pad 8 */
    {0x13f5u, PLAIN_32 + 1u, 0x0052e57cu, {0x156u, 0x62u}},  /* pad 8, lit */
};

static int jump_configured(void)
{
    for (unsigned int i = 0; i < 4u; i++)
        if (*(const uint32_t *)jump_images[i].word != jump_images[i].plain) return 0;
    return 1;
}

/* BEAT LOOP draws the same plain 32 on its own pad 8: only the number of the
   native image tells the two apart. */
static int jump_draw(void *render, const void *image)
{
    const uint8_t *record = image;
    uint16_t number, layer, box[4];
    uint32_t picture;
    memcpy(&picture, record + 0x44u, sizeof(picture));
    if (picture != PLAIN_32 && picture != PLAIN_32 + 1u) return 0;
    memcpy(&number, record + 6u, sizeof(number));
    memcpy(&layer, record + 0x10u, sizeof(layer));
    if (layer != DECK_1_LAYER && layer != DECK_2_LAYER) return 0;
    for (unsigned int i = 0; i < 4u; i++) {
        if (jump_images[i].number[layer == DECK_2_LAYER] != number || jump_images[i].plain != picture) continue;
        if (!rx3_framework->images->spliced(jump_images[i].picture)) return 0;
        memcpy(box, record + 0x18u, sizeof(box));
        rx3_framework->screen->draw_image(render, image, box[0], box[1], box[2], box[3],
                                          jump_images[i].picture);
        return 1;
    }
    return 0;
}
static const struct rx3_screen_client jump_screen = {.draw_image = jump_draw};

static int jump_start(void)
{
    for (unsigned int i = 0; i < 4u; i++)
        if (!rx3_splice_image(jump_images[i].picture, jump_images[i].plain, NUMBER_X, NUMBER_WIDTH)) return 0;
    return rx3_claim_screen(&jump_screen);
}

RX3_MODULE(rx3_beatjump_module,
    .name = "beatjump-32bars", .configured = jump_configured,
    .start = jump_start);
