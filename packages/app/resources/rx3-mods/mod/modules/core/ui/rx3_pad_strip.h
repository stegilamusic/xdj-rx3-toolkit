/* SPDX-License-Identifier: MPL-2.0
 *
 * The strip: the pad row's second look, for a row that sets `strip`.
 *
 * A ruled title over one thin outlined button per control and, under each
 * button, a lane: the whole track as that control hears it with the deck's
 * position across it. Or over tiles: one tall neutral cell per control, like the
 * player's BEAT FX, with two lines in it.
 * It stands exactly where the player prints HOT CUE and its two rows of cells,
 * so leaving a pad mode for a strip moves nothing on the screen. The look
 * follows the stems page of the XDJ-AZ mods; the code is this project's own.
 *
 * The strip is one RGB565 picture rather than fifty native fills: a lane is a
 * bar per column, and one image draw costs the renderer the same whatever it
 * holds. Everything here is integer arithmetic over plain types, with no
 * player call and no signed division, so a test renders it on a computer.
 */
#ifndef RX3_PAD_STRIP_H
#define RX3_PAD_STRIP_H
#include "rx3_pad_layout.h"
#include "rx3_label_font.h"

/* The pane backdrop the picture replaces, and the screen row it starts on. */
#define RX3_STRIP_WIDTH     630
#define RX3_STRIP_HEIGHT     80
#define RX3_STRIP_SCREEN_Y  495
/* The player's own cells: 619 px from screen x 11 and 651, on rows 518 and
   548, under a caption whose capitals stand on row 500. */
#define RX3_STRIP_SPAN      619
#define RX3_STRIP_GAP         9
#define RX3_STRIP_TITLE_Y     5
#define RX3_STRIP_RULE_Y      8
#define RX3_STRIP_TITLE_GAP  10
/* Between two letters of a title, in sixteenths of a pixel. */
#define RX3_STRIP_TITLE_TRACKING 12u
/* The player rules every pad mode up to these columns, however short its name. */
#define RX3_STRIP_RULE_LEFT  262
#define RX3_STRIP_RULE_RIGHT 356
#define RX3_STRIP_KEY_Y      23
#define RX3_STRIP_LANE_Y     53
#define RX3_STRIP_CELL_H     20
/* A tile starts on the row of BEAT FX BANK's cells and is as tall as X-PAD's. */
#define RX3_STRIP_TILE_Y     21
#define RX3_STRIP_TILE_H     46
#define RX3_STRIP_TILE_NAME   7
#define RX3_STRIP_TILE_NOTE  29
/* A finger is wider than a 20 px cell: a control owns both of its rows, the
   space between them and a margin around. */
#define RX3_STRIP_TOUCH_TOP    (RX3_STRIP_SCREEN_Y + RX3_STRIP_KEY_Y - 6)
#define RX3_STRIP_TOUCH_BOTTOM (RX3_STRIP_SCREEN_Y + RX3_STRIP_LANE_Y + RX3_STRIP_CELL_H + 4)

/* Every cell of a strip, a stepper being three. */
#define RX3_STRIP_PART_MAX (RX3_PAD_CELL_MAX * 3)

/* RGB888. `light` is the picture on the light theme, whose ground is the
   theme's own: see DM_GROUND in the theme-white module. `lit` is the grey the
   player lights a cell with, `plain` the second line of a tile and `faint` the
   lettering of one with nothing to do. */
struct rx3_strip_palette {
    uint32_t ground, rule, title, slot, off, lane_off, head, plain, faint, lit;
};
static const struct rx3_strip_palette rx3_strip_palettes[2] = {
    {0x000000u, 0x232323u, 0x7d7d7du, 0x232323u, 0x8a8a8au, 0x404040u, 0xffffffu, 0xc8c8c8u, 0x5f5f5fu, 0x636363u},
    {0xdcdcdcu, 0xefefefu, 0x606060u, 0xefefefu, 0x606060u, 0xb4b4b4u, 0x000000u, 0x404040u, 0xa5a5a5u, 0xa5a5a5u},
};

struct rx3_strip_cell {
    struct rx3_pad_cell box;           /* in the picture's own columns */
    const uint16_t *label, *note;      /* note: the second line of a tile */
    uint32_t colour, edge, face;       /* wave, outline and label, lit ground */
    unsigned char on, pressed, plain;  /* plain: a status, with no outline */
    unsigned char idle;                /* a tile with nothing left to do */
    unsigned char gauge;               /* show the level in the toggle */
    unsigned char tile;                /* neutral, as tall as a toggle and its lane */
    unsigned int level;                /* 0 to 100, and past it a boost */
    const uint8_t *peaks;              /* one per lane column, or null */
};
struct rx3_strip_view {
    const uint16_t *title;
    int light, tiles, origin, playhead; /* playhead: lane column, or -1 */
    int count;
    struct rx3_strip_cell cells[RX3_STRIP_PART_MAX];
};

static void rx3_strip_fill(uint16_t *out, int x, int y, int width, int height, uint32_t rgb)
{
    const struct rx3_canvas canvas = {out, RX3_STRIP_WIDTH, RX3_STRIP_HEIGHT};
    rx3_canvas_fill(&canvas, x, y, width, height, rgb);
}

static void rx3_strip_text(uint16_t *out, const struct rx3_label_face *face, const uint16_t *text,
                           unsigned int pen, int y, unsigned int tracking, uint32_t rgb)
{
    const struct rx3_canvas canvas = {out, RX3_STRIP_WIDTH, RX3_STRIP_HEIGHT};
    rx3_label_draw(&canvas, face, text, pen, y, tracking, rgb);
}

/* The controls of one deck, from the column its strip starts on. */
static int rx3_strip_cells(const unsigned char *weights, int count, int origin,
                           struct rx3_pad_cell *cells)
{
    return rx3_pad_spread(weights, count, origin, RX3_STRIP_SPAN, RX3_STRIP_GAP, cells);
}

/* The same for tiles, of which a widget has one or, a stepper, three: every
   tile is as wide as the next, so they stand over the first pads of the deck. */
static int rx3_strip_tiles(const unsigned char *tiles, int count, int origin, struct rx3_pad_cell *cells)
{
    static const unsigned char even[RX3_PAD_CELL_MAX];
    struct rx3_pad_cell all[RX3_PAD_CELL_MAX];
    int total = 0, at = 0;
    for (int i = 0; i < count; i++) total += tiles[i];
    if (!rx3_strip_cells(even, total, origin, all)) return 0;
    for (int i = 0; i < count; i++) {
        cells[i].x1 = all[at].x1;
        at += tiles[i];
        cells[i].x2 = all[at - 1].x2;
    }
    return count;
}
static void rx3_strip_stepper(struct rx3_pad_cell cell, struct rx3_pad_cell *parts)
{
    static const unsigned char even[3];
    rx3_pad_spread(even, 3, cell.x1, cell.x2 - cell.x1 + 1, RX3_STRIP_GAP, parts);
}

/* A quiet role would be a flat line in ten pixels. Each lane is drawn against
   its own loudest column, up to four times, and near-silence stays small. */
static void rx3_strip_normalise(uint8_t *peaks, unsigned int columns)
{
    unsigned int highest = 0;
    for (unsigned int i = 0; i < columns; i++) if (peaks[i] > highest) highest = peaks[i];
    if (highest <= 24u) return;
    unsigned int gain = 255u * 16u / highest;
    if (gain > 64u) gain = 64u;
    for (unsigned int i = 0; i < columns; i++) {
        unsigned int value = (peaks[i] * gain + 8u) >> 4;
        peaks[i] = (uint8_t)(value > 255u ? 255u : value);
    }
}

/* One line in the middle of a cell's columns. */
static void rx3_strip_line(uint16_t *out, const struct rx3_label_face *face, const uint16_t *text,
                           struct rx3_pad_cell box, int y, uint32_t rgb)
{
    unsigned int span = (unsigned int)(box.x2 - box.x1 + 1) << 4;
    unsigned int wide = rx3_label_width(face, text, 0u);
    rx3_strip_text(out, face, text, ((unsigned int)box.x1 << 4) + (span > wide ? (span - wide) >> 1 : 0u),
                   y, 0u, rgb);
}

/* What a finger holds is lit like what is on, and only a frame tells them apart. */
static void rx3_strip_tile(uint16_t *out, const struct rx3_strip_palette *palette,
                           const struct rx3_strip_cell *cell, int top, int height)
{
    const struct rx3_pad_cell box = cell->box;
    int width = box.x2 - box.x1 + 1, border = cell->on ? 1 : 0;
    uint32_t ink = cell->idle ? palette->faint : cell->plain && !cell->on ? palette->off : palette->head;

    if (border) rx3_strip_fill(out, box.x1, top, width, height, palette->head);
    rx3_strip_fill(out, box.x1 + border, top + border, width - 2 * border, height - 2 * border,
                   cell->on || (cell->pressed && !cell->idle) ? palette->lit : palette->slot);
    int lines = top + ((height - RX3_STRIP_TILE_H) >> 1);
    rx3_strip_line(out, &rx3_tile_face, cell->label, box, cell->note ? lines + RX3_STRIP_TILE_NAME :
                   top + ((height - rx3_tile_face.capitals) >> 1), ink);
    if (cell->note)
        rx3_strip_line(out, &rx3_label_face, cell->note, box, lines + RX3_STRIP_TILE_NOTE,
                       cell->on ? palette->head : palette->plain);
}

static void rx3_strip_key(uint16_t *out, const struct rx3_strip_palette *palette,
                          const struct rx3_strip_cell *cell)
{
    const struct rx3_pad_cell box = cell->box;
    int width = box.x2 - box.x1 + 1, lit = cell->on ? width : 0;
    uint32_t ink = cell->on ? cell->edge : palette->off;
    uint16_t text[24];
    unsigned int length = 0;

    while (cell->label && cell->label[length] && length < sizeof(text) / sizeof(*text) - 6u) {
        text[length] = cell->label[length];
        length++;
    }
    if (cell->gauge) {
        unsigned int level = cell->level;
        lit = (int)((unsigned int)width * (level > 100u ? 100u : level) / 100u);
        text[length++] = ' ';
        if (level >= 100u) text[length++] = (uint16_t)('0' + level / 100u);
        if (level >= 10u) text[length++] = (uint16_t)('0' + level / 10u % 10u);
        text[length++] = (uint16_t)('0' + level % 10u);
        text[length++] = '%';
        ink = cell->edge;
    }
    text[length] = 0;
    if (cell->plain) {
        rx3_strip_fill(out, box.x1, RX3_STRIP_KEY_Y, width, RX3_STRIP_CELL_H, palette->slot);
    } else {
        int border = cell->pressed ? 2 : 1;
        rx3_strip_fill(out, box.x1, RX3_STRIP_KEY_Y, width, RX3_STRIP_CELL_H, ink);
        rx3_strip_fill(out, box.x1 + border, RX3_STRIP_KEY_Y + border, width - 2 * border,
                       RX3_STRIP_CELL_H - 2 * border, palette->slot);
        if (lit > 2 * border)
            rx3_strip_fill(out, box.x1 + border, RX3_STRIP_KEY_Y + border, lit - 2 * border,
                           RX3_STRIP_CELL_H - 2 * border, cell->face);
    }
    rx3_strip_line(out, &rx3_label_face, text, box,
                   RX3_STRIP_KEY_Y + ((RX3_STRIP_CELL_H - rx3_label_face.capitals + 1) >> 1), ink);
}

static void rx3_strip_lane(uint16_t *out, const struct rx3_strip_palette *palette,
                           const struct rx3_strip_cell *cell, int playhead)
{
    const struct rx3_pad_cell box = cell->box;
    int width = box.x2 - box.x1 + 1, middle = RX3_STRIP_LANE_Y + RX3_STRIP_CELL_H / 2;
    unsigned int half = RX3_STRIP_CELL_H / 2 - 1;
    /* A muted role keeps its shape in grey: what comes back is on screen. */
    unsigned int level = cell->on && cell->level < 100u ? cell->level : 100u;

    rx3_strip_fill(out, box.x1, RX3_STRIP_LANE_Y, width, RX3_STRIP_CELL_H, palette->slot);
    if (!cell->peaks) return;
    for (int column = 0; column < width; column++) {
        int height = (int)(cell->peaks[column] * half * level / 25500u);
        if (height < 1) height = 1;
        rx3_strip_fill(out, box.x1 + column, middle - height, 1, height * 2,
                       cell->on ? cell->colour : palette->lane_off);
    }
    if (playhead >= 0 && playhead < width)
        rx3_strip_fill(out, box.x1 + playhead, RX3_STRIP_LANE_Y, 1, RX3_STRIP_CELL_H, palette->head);
}

/* A title's place in a strip: its left edge, in sixteenths of a pixel, and the
   columns between its two rules, the last one outside. A long name takes more. */
static unsigned int rx3_strip_title_place(const uint16_t *title, int gap[2])
{
    unsigned int width = rx3_label_width(&rx3_title_face, title, RX3_STRIP_TITLE_TRACKING);
    unsigned int left = (RX3_STRIP_SPAN << 3) - (width >> 1);
    gap[0] = (int)(left >> 4) - RX3_STRIP_TITLE_GAP;
    gap[1] = (int)((left + width) >> 4) + RX3_STRIP_TITLE_GAP;
    if (gap[0] > RX3_STRIP_RULE_LEFT) gap[0] = RX3_STRIP_RULE_LEFT;
    if (gap[1] < RX3_STRIP_RULE_RIGHT) gap[1] = RX3_STRIP_RULE_RIGHT;
    return left;
}

static void rx3_strip_render(const struct rx3_strip_view *view, uint16_t *out)
{
    const struct rx3_strip_palette *palette = &rx3_strip_palettes[view->light ? 1 : 0];

    rx3_strip_fill(out, 0, 0, RX3_STRIP_WIDTH, RX3_STRIP_HEIGHT, palette->ground);
    rx3_strip_fill(out, view->origin, RX3_STRIP_RULE_Y, RX3_STRIP_SPAN, 1, palette->rule);
    if (view->title && *view->title) {
        int gap[2];
        unsigned int left = rx3_strip_title_place(view->title, gap) + ((unsigned int)view->origin << 4);
        rx3_strip_fill(out, view->origin + gap[0], RX3_STRIP_RULE_Y, gap[1] - gap[0], 1, palette->ground);
        rx3_strip_text(out, &rx3_title_face, view->title, left, RX3_STRIP_TITLE_Y,
                       RX3_STRIP_TITLE_TRACKING, palette->title);
    }
    for (int i = 0; i < view->count && i < RX3_STRIP_PART_MAX; i++) {
        if (view->tiles) {
            rx3_strip_tile(out, palette, &view->cells[i], RX3_STRIP_TILE_Y, RX3_STRIP_TILE_H);
            continue;
        }
        if (view->cells[i].tile) {
            rx3_strip_tile(out, palette, &view->cells[i], RX3_STRIP_KEY_Y,
                           RX3_STRIP_LANE_Y + RX3_STRIP_CELL_H - RX3_STRIP_KEY_Y);
            continue;
        }
        rx3_strip_key(out, palette, &view->cells[i]);
        if (!view->cells[i].plain) rx3_strip_lane(out, palette, &view->cells[i], view->playhead);
    }
}
#endif
