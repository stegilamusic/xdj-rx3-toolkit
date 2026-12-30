/* SPDX-License-Identifier: MPL-2.0
 *
 * BEAT LOOP 2 and BEAT JUMP 2, titled like every other pad page.
 *
 * The player letters these two in white and doubles their rules, thick and
 * white too, while GATE CUE and RELEASE FX, also second pages, keep the grey of
 * the first ones. Here all the pages have the one title: the same letters at
 * half their light, which is the very grey of BEAT LOOP and BEAT JUMP, between
 * the same thin rules. Integer arithmetic over plain types, so a test runs it.
 */
#ifndef RX3_PAD_TITLES_H
#define RX3_PAD_TITLES_H
#include "../api/rx3_platform.h"

#define RX3_TITLE_JUMP_2     0x13dcu
#define RX3_TITLE_LOOP_2     0x13f7u
#define RX3_TITLE_KEY        0xf81fu
/* The columns before the 2. The player leaves them in BEAT JUMP 2 only. */
#define RX3_TITLE_SPACE      5
/* Its two rules, and the thin ones of the other pages. */
#define RX3_TITLE_RULE_X1    11
#define RX3_TITLE_RULE_X2    273
#define RX3_TITLE_RULE_X3    367
#define RX3_TITLE_RULE_X4    630
#define RX3_TITLE_THICK_Y1   7
#define RX3_TITLE_THICK_Y2   10
#define RX3_TITLE_THIN_Y1    8
#define RX3_TITLE_THIN_Y2    9
#define RX3_TITLE_RULE_WHITE 0xff1f3f1fu
#define RX3_TITLE_RULE_GREY  0xff040804u

static int rx3_title_column_lit(const uint16_t *pixels, int width, int height, int x)
{
    for (int y = 0; y < height; y++)
        if (pixels[y * width + x] && pixels[y * width + x] != RX3_TITLE_KEY) return 1;
    return 0;
}

/* Sets the last character of a title apart from its word. */
static void rx3_title_space(uint16_t *pixels, int width, int height)
{
    int end = width - 1, start, word, move;
    while (end > 0 && !rx3_title_column_lit(pixels, width, height, end)) end--;
    for (start = end; start > 0 && rx3_title_column_lit(pixels, width, height, start - 1);) start--;
    for (word = start - 1; word > 0 && !rx3_title_column_lit(pixels, width, height, word);) word--;
    move = RX3_TITLE_SPACE - (start - word - 1);
    if (word <= 0 || move <= 0 || end + move >= width) return;
    for (int y = 0; y < height; y++) {
        uint16_t *row = pixels + y * width;
        /* Up to the columns the player leaves out, on the right. */
        if (row[end + move] == RX3_TITLE_KEY) continue;
        for (int x = end; x >= start; x--) row[x + move] = row[x];
        for (int x = start; x < start + move; x++) row[x] = 0;
    }
}

/* One of the two titles, RGB565. 0 leaves the player's. */
static int rx3_title_retouch(unsigned int image, uint16_t *pixels, unsigned int width, unsigned int height)
{
    if ((image != RX3_TITLE_JUMP_2 && image != RX3_TITLE_LOOP_2) || width != 96u || height != 13u) return 0;
    for (unsigned int i = 0; i < width * height; i++)
        if (pixels[i] != RX3_TITLE_KEY) pixels[i] = (uint16_t)((pixels[i] >> 1) & 0x7befu);
    rx3_title_space(pixels, (int)width, (int)height);
    return 1;
}

/* A thick white rule, {left, top, right, bottom} with the last two outside it,
   back to a thin grey one. 0 if it is something else. */
static int rx3_title_rule(uint16_t box[4], uint32_t *colour)
{
    if (box[1] != RX3_TITLE_THICK_Y1 || box[3] != RX3_TITLE_THICK_Y2 || *colour != RX3_TITLE_RULE_WHITE) return 0;
    if (!(box[0] == RX3_TITLE_RULE_X1 && box[2] == RX3_TITLE_RULE_X2) &&
        !(box[0] == RX3_TITLE_RULE_X3 && box[2] == RX3_TITLE_RULE_X4)) return 0;
    box[1] = RX3_TITLE_THIN_Y1;
    box[3] = RX3_TITLE_THIN_Y2;
    *colour = RX3_TITLE_RULE_GREY;
    return 1;
}
#endif
