/* SPDX-License-Identifier: MPL-2.0
 *
 * BEAT FX in the look of the strips.
 *
 * The pane is the player's own: BEAT FX BANK, X-PAD and their touches. It is
 * also the only one of the four tabs that stood on a chequered ground, and the
 * chequer is painted into every one of its pictures. Here each picture loses
 * it: the ground is the strips' ground, the title is lettered and ruled like
 * theirs, and a cell has one flat face. What the player turns blue to delete an
 * effect is a neutral grey here. Frames, names and icons stay as it draws them.
 *
 * The work is done once, on private copies, before the picture tables are
 * published. The light theme converts the result like any other picture.
 * Integer arithmetic over plain types, so a test renders it on a computer.
 */
#ifndef RX3_BEATFX_LOOK_H
#define RX3_BEATFX_LOOK_H
#include "rx3_pad_strip.h"

/* The pictures of the pane. An effect has three cells: to delete, saved, on. */
#define RX3_BEATFX_BANK_TITLE  0x13d9u
#define RX3_BEATFX_XPAD_FIRST  0x14d4u
#define RX3_BEATFX_XPAD_LAST   0x14dcu
#define RX3_BEATFX_BANK_GROUND 0x14e9u
#define RX3_BEATFX_XPAD_GROUND 0x14eau
#define RX3_BEATFX_CELL_FIRST  0x159au
#define RX3_BEATFX_CELL_LAST   0x15c7u
#define RX3_BEATFX_XPAD_TITLE  0x15c8u
/* Where the player puts each title in its pane, and where the cells of a strip
   start there, so the names stand over the same columns as STEMS and KEY. */
#define RX3_BEATFX_TITLE_Y     3
#define RX3_BEATFX_BANK_X    259
#define RX3_BEATFX_XPAD_X    294
#define RX3_BEATFX_ORIGIN     11
/* The player rules both titles itself, on this row and up to this gap. */
#define RX3_BEATFX_RULE_Y      8
#define RX3_BEATFX_RULE_X1   262
#define RX3_BEATFX_RULE_X2   387

/* The two shades of each chequer, and the shade that outlines a lit cell. */
#define RX3_BEATFX_KEY      0xf81fu
#define RX3_BEATFX_DARK     0x2104u
#define RX3_BEATFX_DARK_2   0x3186u
#define RX3_BEATFX_LIT      0x632cu
#define RX3_BEATFX_LIT_2    0x7befu
#define RX3_BEATFX_WHITE    0xffffu
/* The blue of a cell to delete and of the bin that asks for one. */
#define RX3_BEATFX_BLUE     0x03fcu
#define RX3_BEATFX_BLUE_2   0x0334u
#define RX3_BEATFX_BIN_LIT  0x15a0u

static const uint16_t rx3_beatfx_bank_name[] = {'B','E','A','T',' ','F','X',' ','B','A','N','K',0};
static const uint16_t rx3_beatfx_xpad_name[] = {'X','-','P','A','D',0};

static void rx3_beatfx_title(const struct rx3_canvas *canvas, const uint16_t *name, int x)
{
    const struct rx3_strip_palette *palette = &rx3_strip_palettes[0];
    int gap[2];
    unsigned int left = rx3_strip_title_place(name, gap) + (RX3_BEATFX_ORIGIN << 4) - ((unsigned int)x << 4);
    rx3_canvas_fill(canvas, 0, 0, canvas->width, canvas->height, palette->ground);
    rx3_label_draw(canvas, &rx3_title_face, name, left, RX3_STRIP_TITLE_Y - RX3_BEATFX_TITLE_Y,
                   RX3_STRIP_TITLE_TRACKING, palette->title);
    /* Letters only: the pane's ground and rules are behind them. */
    for (int i = 0; i < canvas->width * canvas->height; i++)
        if (canvas->pixels[i] == rx3_canvas_pack(palette->ground)) canvas->pixels[i] = RX3_BEATFX_KEY;
}

/* One of the two rules of a title, {left, top, right, bottom} with the last two
   outside it: moved to where a strip has its own. 0 if it is something else. */
static int rx3_beatfx_rule(uint16_t box[4], int xpad)
{
    int gap[2];
    rx3_strip_title_place(xpad ? rx3_beatfx_xpad_name : rx3_beatfx_bank_name, gap);
    if (box[1] != RX3_BEATFX_RULE_Y || box[3] != RX3_BEATFX_RULE_Y + 1) return 0;
    if (box[2] == RX3_BEATFX_RULE_X1) box[2] = (uint16_t)(RX3_BEATFX_ORIGIN + gap[0]);
    else if (box[0] == RX3_BEATFX_RULE_X2) box[0] = (uint16_t)(RX3_BEATFX_ORIGIN + gap[1]);
    else return 0;
    box[1] = RX3_STRIP_RULE_Y;
    box[3] = RX3_STRIP_RULE_Y + 1;
    return 1;
}

/* From blue to white by way of the smoothed edges of the lettering, whose red
   rises with them: the same steps from the lit grey to white. */
static void rx3_beatfx_neutral_cell(uint16_t *pixels, unsigned int count)
{
    for (unsigned int i = 0; i < count; i++) {
        unsigned int red = pixels[i] >> 11, grey = 0x63u + ((0x9cu * red * 8u + red * 0x9cu / 4u) >> 8);
        if (pixels[i] == RX3_BEATFX_KEY || pixels[i] == RX3_BEATFX_WHITE) continue;
        if (pixels[i] == RX3_BEATFX_BLUE || pixels[i] == RX3_BEATFX_BLUE_2) pixels[i] = RX3_BEATFX_LIT;
        else pixels[i] = rx3_canvas_pack(grey * 0x010101u);
    }
}

/* The bin goes from its face to blue, and its blue rises with it: white here. */
static void rx3_beatfx_neutral_bin(uint16_t *pixels, unsigned int count)
{
    for (unsigned int i = 0; i < count; i++) {
        unsigned int blue = pixels[i] & 31u;
        if (pixels[i] == RX3_BEATFX_KEY || blue <= 4u) continue;
        unsigned int grey = 0x21u + (blue - 4u) * 0xdeu / 24u;
        pixels[i] = rx3_canvas_pack((grey > 255u ? 255u : grey) * 0x010101u);
    }
}

/* A lit cell is the one framed in white. Its lighter shade is also the shade
   every other frame is drawn in, so only its inside is flattened. */
static void rx3_beatfx_cells(uint16_t *pixels, unsigned int width, unsigned int height)
{
    unsigned int first = 0, last;
    for (unsigned int i = 0; i < width * height; i++) {
        if (pixels[i] == RX3_BEATFX_BLUE) {
            rx3_beatfx_neutral_cell(pixels, width * height);
            return;
        }
    }
    for (unsigned int i = 0; i < width * height; i++)
        if (pixels[i] == RX3_BEATFX_DARK_2) pixels[i] = RX3_BEATFX_DARK;
    while (first < width && pixels[first] != RX3_BEATFX_WHITE) first++;
    for (last = first; last < width && pixels[last] == RX3_BEATFX_WHITE;) last++;
    for (unsigned int y = 1; y + 1u < height; y++)
        for (unsigned int x = first + 1u; x + 1u < last; x++)
            if (pixels[y * width + x] == RX3_BEATFX_LIT_2) pixels[y * width + x] = RX3_BEATFX_LIT;
}

/* One picture of the pane, RGB565. 0 leaves the player's: it is not one of
   them, or not the size this was drawn for. */
static int rx3_beatfx_retouch(unsigned int image, uint16_t *pixels, unsigned int width, unsigned int height)
{
    const struct rx3_canvas canvas = {pixels, (int)width, (int)height};
    int bank = image == RX3_BEATFX_BANK_TITLE;

    if (image == RX3_BEATFX_BANK_GROUND || image == RX3_BEATFX_XPAD_GROUND) {
        if (width < RX3_STRIP_WIDTH || height != RX3_STRIP_HEIGHT) return 0;
        rx3_canvas_fill(&canvas, 0, 0, RX3_STRIP_WIDTH, RX3_STRIP_HEIGHT, rx3_strip_palettes[0].ground);
        return 1;
    }
    if (image == RX3_BEATFX_BANK_TITLE || image == RX3_BEATFX_XPAD_TITLE) {
        if (width != 128u || height < 11u || height > 13u) return 0;
        rx3_beatfx_title(&canvas, bank ? rx3_beatfx_bank_name : rx3_beatfx_xpad_name,
                         bank ? RX3_BEATFX_BANK_X : RX3_BEATFX_XPAD_X);
        return 1;
    }
    if (image >= RX3_BEATFX_XPAD_FIRST && image <= RX3_BEATFX_XPAD_LAST) {
        if (width != 612u || height != 46u) return 0;
        rx3_beatfx_cells(pixels, width, height);
        return 1;
    }
    /* The bin has a flat face already. Only the colour goes. */
    if (image == RX3_BEATFX_BIN_LIT && width == 32u && height == 32u) {
        rx3_beatfx_neutral_bin(pixels, width * height);
        return 1;
    }
    if (image < RX3_BEATFX_CELL_FIRST || image > RX3_BEATFX_CELL_LAST || width != 132u || height != 38u) return 0;
    if (image == RX3_BEATFX_CELL_FIRST) {
        /* An empty cell was a black hole in the chequer. */
        for (unsigned int i = 0; i < width * height; i++)
            if (pixels[i] != RX3_BEATFX_KEY) pixels[i] = RX3_BEATFX_DARK;
        return 1;
    }
    rx3_beatfx_cells(pixels, width, height);
    return 1;
}
#endif
