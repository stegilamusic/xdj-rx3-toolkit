/* SPDX-License-Identifier: MPL-2.0
 *
 * The pad row: one painter and one touch machine, for every panel.
 *
 * Both walk the same rectangles, solved once by rx3_pad_layout.h. That is the
 * whole reason this file exists. Before it, a panel drew its controls from one
 * set of numbers and decided what a finger had hit from another copy of them,
 * and nothing anywhere made the two agree.
 *
 * The touch machine is what makes a control feel like a button. A press marks
 * it and paints it; sliding off cancels without firing; sliding back on
 * restores it; only a release still inside it fires. A control that acted on
 * contact would fire the moment a thumb brushed past on its way somewhere else.
 */

#include "../rx3_core.h"
#include "../api/rx3_panel_api.h"
#include "../services/rx3_images.h"
#include "rx3_pad_layout.h"
#include "rx3_pad_atlas.h"
#include "rx3_pad_strip.h"
#include "rx3_beatfx_look.h"
#include "rx3_pad_titles.h"
#include "rx3_screen_titles.h"
#include "rx3_pad_widgets.h"

/* What is under the finger, and whether it is still under it. */
static volatile int pad_press_deck = -1;
static volatile int pad_press_widget = -1;
static volatile int pad_press_part = -1;
static volatile unsigned int pad_press_inside;
static volatile unsigned int pad_drag_active;
static unsigned int pad_press_passive;
static int pad_drag_last_x;
static int pad_press_x, pad_press_value_x;
static unsigned int pad_press_ms;
static const struct rx3_pad_row *pad_press_row;

static unsigned int pad_widget_kind(const struct rx3_pad_row *row,
                                    unsigned int deck, unsigned int widget)
{
    unsigned int kind = row->kind ? row->kind(deck,widget) : row->widgets[widget].kind;
    if ((kind == RX3_PAD_SLIDER || kind == RX3_PAD_TOGGLE_SLIDER) &&
        (!row->slider_get || !row->slider_set)) return RX3_PAD_STATUS;
    return kind <= RX3_PAD_OUTLINE_BUTTON ? kind : RX3_PAD_STATUS;
}
static uint32_t pad_colour_rgb888(unsigned int rgb)
{
    unsigned int r = (rgb >> 11) & 31u, g = (rgb >> 5) & 63u, b = rgb & 31u;
    r=(r << 3) | (r >> 2);g=(g << 2) | (g >> 4);b=(b << 3) | (b >> 2);
    return (r << 16) | (g << 8) | b;
}

/* A row that names no colour is neutral, like the tiles of a strip. */
static uint32_t pad_neutral_face(int lit)
{
    const struct rx3_strip_palette *palette = &rx3_strip_palettes[rx3_image_is_light() ? 1 : 0];
    return lit ? palette->lit : palette->slot;
}
static uint32_t pad_widget_colour(const struct rx3_pad_row *row,
                                 unsigned int deck, unsigned int widget)
{
    return row->colour ? pad_colour_rgb888(row->colour(deck,widget)) : pad_neutral_face(0);
}

static unsigned int pad_row_live_count(const struct rx3_pad_row *row,
                                       unsigned int deck)
{
    unsigned int count = row->live_count ? row->live_count(deck) : row->count;
    if (count > row->count) count = row->count;
    if (count > RX3_PAD_CELL_MAX) count = RX3_PAD_CELL_MAX;
    return count ? count : 1u;
}

/* Solve one deck's row. Cells come back in screen x, so a hit test and a draw
   are talking about the same pixels whatever the scope. */
static int pad_row_cells(const struct rx3_pad_row *row, unsigned int deck,
                         struct rx3_pad_cell *cells)
{
    unsigned char weights[RX3_PAD_CELL_MAX];
    unsigned int i, count = pad_row_live_count(row, deck);
    int origin, span, base, solved;

    for (i = 0; i < count; i++)
        weights[i] = row->widgets[i].weight;
    if (row->strip) {
        /* Eleven pixels in from the left edge of either half, like the player's. */
        origin = (int)deck * RX3_PAD_DECK_STRIDE + 11;
        if (row->strip->tint) return rx3_strip_cells(weights, (int)count, origin, cells);
        for (i = 0; i < count; i++)
            weights[i] = pad_widget_kind(row, deck, i) == RX3_PAD_STEPPER ? 3 : 1;
        return rx3_strip_tiles(weights, (int)count, origin, cells);
    }
    if (row->scope == RX3_PAD_SCOPE_SCREEN) {
        origin = RX3_PAD_SCREEN_ORIGIN;
        span = RX3_PAD_SCREEN_SPAN;
        base = 0;
    } else {
        origin = RX3_PAD_DECK_ORIGIN;
        span = RX3_PAD_DECK_SPAN;
        base = (int)deck * RX3_PAD_DECK_STRIDE;
    }
    solved = rx3_pad_solve(weights, (int)count, origin, span, cells);
    for (i = 0; i < (unsigned int)solved; i++) {
        cells[i].x1 += base;
        cells[i].x2 += base;
    }
    return solved;
}

/* The rectangles of one widget: one for most, three for a stepper. */
static int pad_widget_parts(const struct rx3_pad_row *row, unsigned int deck, unsigned int widget,
                            struct rx3_pad_cell cell, struct rx3_pad_cell *parts)
{
    if (pad_widget_kind(row,deck,widget) == RX3_PAD_STEPPER) {
        if (row->strip) rx3_strip_stepper(cell, parts);
        else rx3_pad_stepper_parts(cell, parts);
        return 3;
    }
    parts[0] = cell;
    return 1;
}

/* Which ground a part is drawn on. A press takes the pressed artwork and a
   lit control the selected artwork; a press on something already lit stays
   lit, because the state a DJ is reading matters more than the finger. */
static unsigned int pad_part_ink(const struct rx3_pad_row *row,
                                 unsigned int deck, unsigned int widget,
                                 unsigned int part)
{
    if (row->is_on && row->is_on(deck, widget, part))
        return RX3_PAD_INK_SELECTED;
    if (pad_press_row == row && (int)deck == pad_press_deck && (int)widget == pad_press_widget &&
        (int)part == pad_press_part && pad_press_inside)
        return RX3_PAD_INK_PRESSED;
    return RX3_PAD_INK_INACTIVE;
}

/* Cells are solved in screen x, so a hit test can use them as they are. A draw
   cannot: each deck's window is its own 640 wide surface and a box is placed in
   that window's coordinates. So a box crosses into deck-local here and is
   clipped to the half being painted, which is how one control spanning both
   halves is drawn twice, once into each, and how it stops at the seam. */
static int pad_local_box(unsigned int deck, int *x1, int *x2)
{
    int base = (int)deck * RX3_PAD_DECK_STRIDE;
    int left = *x1 - base, right = *x2 - base;

    if (right < 0 || left > RX3_PAD_DECK_STRIDE - 1)
        return 0;
    if (left < 0) left = 0;
    if (right > RX3_PAD_DECK_STRIDE - 1) right = RX3_PAD_DECK_STRIDE - 1;
    *x1 = left;
    *x2 = right;
    return 1;
}

/* One caption, centred, one image per character.
 *
 * Centring is a halving rather than a division: this arm has no integer divide
 * instruction, so a division here is a call, and the row draws a lot of these.
 */
static void pad_draw_caption(void *render, const void *model, uint8_t window,
                             unsigned int deck, struct rx3_pad_cell cell,
                             const uint16_t *text, unsigned int ink, int y_offset)
{
    int pen, top, slack;
    unsigned int width;

    if (!text || !*text || !pad_atlas_ready)
        return;
    width = pad_atlas_text_width(text);
    slack = (cell.x2 - cell.x1 + 1) - (int)width;
    if (slack < 0)
        slack = 0;              /* too long for its cell: start at the left */
    pen = cell.x1 + (slack >> 1);
    top = RX3_PAD_CTRL_TOP +
          ((RX3_PAD_CTRL_BOTTOM - RX3_PAD_CTRL_TOP + 1 -
            (int)pad_atlas.cell_height) >> 1);

    top += y_offset;
    while (*text) {
        unsigned int codepoint = *text++;
        unsigned int cell_width = pad_atlas_cell_width(codepoint);
        if (cell_width) {
            /* The glyph origin sits ink_left into its cell, so the cell is
               drawn that far back for the letter to land on the pen. */
            int left = pen - (int)pad_atlas.ink_left;
            int right = left + (int)cell_width - 1;
            /* A letter is drawn whole or not at all. Half a glyph at the seam
               between the two windows is worse than the gap, and no caption
               crosses it. */
            if (pad_local_box(deck, &left, &right) &&
                right - left == (int)cell_width - 1)
                draw_native_image_local(
                    render, model, window, left, top,
                    right, top + (int)pad_atlas.cell_height - 1,
                    pad_atlas_image_id(codepoint, ink));
        }
        pen += (int)pad_atlas_advance(codepoint);
    }
}

/* A filled rectangle in one of the artwork's own grounds. */
static void pad_fill(void *render, const void *model, uint8_t window,
                     unsigned int deck, int x1, int y1, int x2, int y2,
                     uint32_t colour)
{
    const void *face = pad_button_face();
    /* No face captured yet means no model to cut a box from. The lettering is
       artwork and does not need one, so the row draws its captions and skips
       its fills rather than standing down altogether. */
    if (!face || x2 < x1 || !pad_local_box(deck, &x1, &x2))
        return;
    draw_native_box_local(render, face, model, window,
                          x1, y1, x2, y2, text_empty, PAD_COLOUR_INHERIT, colour);
}

/* Shared performance-control finish. RGB888 neutrals, semantic role accents.
   The frame is the one of the X-PAD cells. Keep the native 39 px hit band and
   atlas typography. */
#define PAD_FRAME_DARK 0x7b7b7bu
#define PAD_FRAME_LIGHT 0x8c8c8cu
#define PAD_TRACK_DARK 0x4a4a4au
#define PAD_TRACK_LIGHT 0xb4b4b4u
#define PAD_INSET 8
#define PAD_TRACK_HEIGHT 6
#define PAD_THUMB_WIDTH 6

static uint32_t pad_frame_colour(void)
{
    return rx3_image_is_light() ? PAD_FRAME_LIGHT : PAD_FRAME_DARK;
}
static uint32_t pad_track_colour(void)
{
    return rx3_image_is_light() ? PAD_TRACK_LIGHT : PAD_TRACK_DARK;
}

/* Full semantic colour, independent of theme. Pick contrasting atlas ink. */
static unsigned int pad_face_ink(uint32_t colour)
{
    unsigned int r=(colour>>16)&255u, g=(colour>>8)&255u, b=colour&255u;
    unsigned int dark_text=(r*299u+g*587u+b*114u >= 140000u);
    return dark_text == !!rx3_image_is_light() ? RX3_PAD_INK_PRESSED : RX3_PAD_INK_SELECTED;
}

static void pad_draw_slider(void *render, const void *model, uint8_t window,
                            const struct rx3_pad_row *row, unsigned int deck,
                            unsigned int widget, struct rx3_pad_cell cell)
{
    unsigned int maximum = row->slider_max ? row->slider_max(deck, widget) : 100u;
    unsigned int value = row->slider_get ? row->slider_get(deck, widget) : 0u;
    if (value > maximum) value = maximum;
    uint32_t accent = pad_widget_colour(row,deck,widget);
    uint32_t gauge=(pad_face_ink(accent)==RX3_PAD_INK_PRESSED) == !rx3_image_is_light()
        ? 0xffffffu : 0x292929u;
    unsigned int text_ink=value ? pad_face_ink(accent) : RX3_PAD_INK_PRESSED;
    const uint16_t *caption = row->caption ? row->caption(deck,widget,0) : 0;
    int labelled = caption && caption[0];
    struct rx3_pad_cell track = {cell.x1+PAD_INSET,cell.x2-PAD_INSET};
    int top = labelled ? RX3_PAD_CTRL_BOTTOM-7 :
              ((RX3_PAD_CTRL_TOP+RX3_PAD_CTRL_BOTTOM-PAD_TRACK_HEIGHT+1) >> 1);
    int bottom = top+PAD_TRACK_HEIGHT-1;

    /* The track lives inside the same button frame, so revealing a slider
       does not appear to replace the control with an unrelated page. */
    pad_fill(render,model,window,deck,cell.x1,RX3_PAD_CTRL_TOP,
             cell.x2,RX3_PAD_CTRL_BOTTOM,pad_frame_colour());
    pad_fill(render,model,window,deck,cell.x1+1,RX3_PAD_CTRL_TOP+1,
             cell.x2-1,RX3_PAD_CTRL_BOTTOM-1,value ? accent :
             pad_atlas_ground_colour(RX3_PAD_INK_PRESSED));
    pad_fill(render,model,window,deck,track.x1,top,track.x2,bottom,pad_track_colour());
    int filled = rx3_pad_slider_x(track,(int)value,(int)maximum);
    if (value)
        pad_fill(render,model,window,deck,track.x1,top,filled,bottom,gauge);
    int cap = filled-(PAD_THUMB_WIDTH >> 1);
    if (cap < track.x1) cap=track.x1;
    if (cap+PAD_THUMB_WIDTH-1 > track.x2) cap=track.x2-PAD_THUMB_WIDTH+1;
    pad_fill(render,model,window,deck,cap,top-2,cap+PAD_THUMB_WIDTH-1,bottom+2,
             gauge);

    if (labelled) {
        unsigned int percent = maximum ? (value*100u)/maximum : 0u;
        uint16_t level[5]; unsigned int n=0u;
        if(percent>=100u) level[n++]='1';
        if(percent>=10u) level[n++]=(uint16_t)('0'+(percent/10u)%10u);
        level[n++]=(uint16_t)('0'+percent%10u);level[n++]='%';level[n]=0;
        int level_width=(int)pad_atlas_text_width(level);
        int caption_width=(int)pad_atlas_text_width(caption);
        int available=cell.x2-cell.x1+1-2*PAD_INSET;
        /* Four-role rows still show the amount: omit only the percent suffix
           when needed, never the role name or the numeric value. */
        if (caption_width+level_width+PAD_INSET > available) {
            level[n-1u]=0;
            level_width=(int)pad_atlas_text_width(level);
        }
        struct rx3_pad_cell label_cell={cell.x1+PAD_INSET,cell.x2-PAD_INSET};
        struct rx3_pad_cell value_cell={label_cell.x2-level_width+1,label_cell.x2};
        /* Never overlap in a narrow four-role row. If a client's text is too
           long, keep its caption and let the track carry the amount. */
        if (caption_width+level_width+PAD_INSET <= label_cell.x2-label_cell.x1+1) {
            label_cell.x2=label_cell.x1+caption_width-1;
            pad_draw_caption(render,model,window,deck,value_cell,level,text_ink,-7);
        }
        pad_draw_caption(render,model,window,deck,label_cell,caption,text_ink,-7);
    }
}

/* One deck's strip. The picture takes the place of the pane backdrop, in the
 * box the player gave that backdrop: 630x80, from screen x 10 on deck 1 and 640
 * on deck 2. Two pictures per deck, because the native draw may still be reading
 * the last one while the next is composed. */
static uint16_t strip_pixels[2][2][RX3_STRIP_WIDTH * RX3_STRIP_HEIGHT];
static uint8_t strip_peaks[2][RX3_PAD_CELL_MAX][RX3_STRIP_SPAN];
static struct {
    unsigned int revision;
    int width[RX3_PAD_CELL_MAX], known[RX3_PAD_CELL_MAX];
} strip_lanes[2];
static volatile int strip_columns[2], strip_heads[2] = {-1, -1};

static const uint8_t *pad_strip_lane(const struct rx3_pad_strip *strip, unsigned int deck,
                                     unsigned int widget, int width, unsigned int revision)
{
    if (!revision || !strip->peaks || width < 1 || width > RX3_STRIP_SPAN) return 0;
    if (strip_lanes[deck].revision != revision) {
        strip_lanes[deck].revision = revision;
        for (unsigned int i = 0; i < RX3_PAD_CELL_MAX; i++) strip_lanes[deck].width[i] = 0;
    }
    if (strip_lanes[deck].width[widget] != width) {
        uint8_t *peaks = strip_peaks[deck][widget];
        strip_lanes[deck].width[widget] = width;
        strip_lanes[deck].known[widget] = strip->peaks(deck, widget, peaks, (unsigned int)width);
        if (strip_lanes[deck].known[widget]) rx3_strip_normalise(peaks, (unsigned int)width);
    }
    return strip_lanes[deck].known[widget] ? strip_peaks[deck][widget] : 0;
}

/* Everything the picture needs to know of one part, its box aside. */
static void pad_strip_cell(const struct rx3_pad_row *row, unsigned int deck, unsigned int widget,
                           unsigned int part, int light, struct rx3_strip_cell *cell)
{
    const struct rx3_pad_strip *strip = row->strip;
    const struct rx3_pad_tint *tint = strip->tint ? strip->tint(deck, widget) : 0;
    unsigned int kind = pad_widget_kind(row, deck, widget);
    int mine = pad_press_row == row && pad_press_deck == (int)deck &&
        pad_press_widget == (int)widget && pad_press_part == (int)part;

    cell->label = row->caption ? row->caption(deck, widget, part) : 0;
    cell->tile = strip->tint && !tint && kind == RX3_PAD_TOGGLE;
    cell->plain = kind == RX3_PAD_STATUS || (strip->tint && !tint && !cell->tile);
    cell->pressed = mine && pad_press_inside;
    cell->level = 100u;
    if (cell->plain && strip->tint) return;
    cell->on = row->is_on && row->is_on(deck, widget, part);
    if (cell->tile) {
        cell->note = strip->note ? strip->note(deck, widget, part) : 0;
        return;
    }
    if (!strip->tint) {
        int range = 0, value = strip->travel ? strip->travel(deck, widget, &range) : 0;
        cell->idle = kind == RX3_PAD_STEPPER && range > 0 &&
            (part == 2u ? value >= range : !part && value <= -range);
        if (strip->note && !cell->plain) cell->note = strip->note(deck, widget, part);
        return;
    }
    cell->colour = tint->wave;
    cell->edge = tint->edge[light];
    cell->face = tint->face[light];
    if (kind == RX3_PAD_TOGGLE_SLIDER) {
        unsigned int maximum = row->slider_max ? row->slider_max(deck, widget) : 100u;
        unsigned int value = row->slider_get(deck, widget);
        cell->level = maximum ? value * 100u / maximum : 0u;
        cell->gauge = (mine && pad_drag_active) ||
            (row->slider_visible && row->slider_visible(deck, widget));
    }
}

static int pad_strip_paint(void *render, const void *model, uint8_t window,
                           unsigned int deck, const struct rx3_pad_row *row)
{
    static unsigned int turn[2];
    struct rx3_pad_cell cells[RX3_PAD_CELL_MAX], parts[3];
    struct rx3_strip_view view = {.title = row->strip->title, .tiles = !row->strip->tint, .playhead = -1};
    uint16_t box[4];

    memcpy(box, (const uint8_t *)model + 0x18u, sizeof(box));
    if (deck >= 2u || box[2] - box[0] < RX3_STRIP_WIDTH - 1 || box[3] - box[1] < RX3_STRIP_HEIGHT - 1)
        return 0;
    view.light = rx3_image_is_light() ? 1 : 0;
    view.origin = deck ? 11 : 1;
    int count = pad_row_cells(row, deck, cells);
    if (count <= 0) return 0;
    /* Cells are solved in screen x; the picture starts under its first column. */
    int left = cells[0].x1 - view.origin;
    unsigned int revision = row->strip->revision ? row->strip->revision(deck) : 0u;
    int columns = cells[0].x2 - cells[0].x1 + 1;
    if (revision && row->strip->playhead)
        view.playhead = row->strip->playhead(deck, (unsigned int)columns);
    for (int i = 0; i < count; i++) {
        int pieces = pad_widget_parts(row, deck, (unsigned int)i, cells[i], parts);
        for (int part = 0; part < pieces; part++) {
            struct rx3_strip_cell *cell = &view.cells[view.count++];
            pad_strip_cell(row, deck, (unsigned int)i, (unsigned int)part, view.light, cell);
            cell->box.x1 = parts[part].x1 - left;
            cell->box.x2 = parts[part].x2 - left;
            if (pieces == 1 && !cell->plain && !cell->tile)
                cell->peaks = pad_strip_lane(row->strip, deck, (unsigned int)i,
                                             cells[i].x2 - cells[i].x1 + 1, revision);
        }
    }
    turn[deck] ^= 1u;
    uint16_t *pixels = strip_pixels[deck][turn[deck]];
    rx3_strip_render(&view, pixels);
    unsigned int image = rx3_images.frame(pixels, RX3_STRIP_WIDTH, RX3_STRIP_HEIGHT);
    if (!image) return 0;
    draw_native_image_local(render, model, window, box[0], box[1],
                            box[0] + RX3_STRIP_WIDTH, box[1] + RX3_STRIP_HEIGHT, image);
    strip_columns[deck] = columns;
    strip_heads[deck] = view.playhead;
    return 1;
}

int pad_row_moved(const struct rx3_pad_row *row)
{
    if (!row || !row->strip || !row->strip->playhead) return 0;
    for (unsigned int deck = 0; deck < 2u; deck++)
        if (strip_columns[deck] > 0 && strip_heads[deck] >= 0 &&
            row->strip->playhead(deck, (unsigned int)strip_columns[deck]) != strip_heads[deck])
            return 1;
    return 0;
}

int pad_row_covers(const struct rx3_pad_row *row, int y)
{
    if (row && row->strip) return y >= RX3_STRIP_TOUCH_TOP && y <= RX3_STRIP_TOUCH_BOTTOM;
    return y >= RX3_PAD_TOUCH_TOP && y <= RX3_PAD_TOUCH_BOTTOM;
}

/* The player's own pages of the row: BEAT FX as the strips look, and the two
   white titles in the grey of the others. And three titles of whole screens, and
   the line over the browser's USB1. */
void pad_native_look(uint8_t *table)
{
    rx3_image_retouch(table, RX3_TITLE_JUMP_2, RX3_TITLE_JUMP_2, rx3_title_retouch);
    rx3_image_retouch(table, RX3_TITLE_LOOP_2, RX3_TITLE_LOOP_2, rx3_title_retouch);
    rx3_image_retouch(table, RX3_SCREEN_TITLE_UTILITY, RX3_SCREEN_TITLE_UTILITY, rx3_screen_title_retouch);
    rx3_image_retouch(table, RX3_SCREEN_TITLE_SHORTCUT, RX3_SCREEN_TITLE_SHORTCUT, rx3_screen_title_retouch);
    rx3_image_retouch(table, RX3_SCREEN_TITLE_SOURCE, RX3_SCREEN_TITLE_SOURCE, rx3_screen_title_retouch);
    rx3_image_retouch(table, RX3_DRIVE_LINE_FIRST, RX3_DRIVE_LINE_LAST, rx3_drive_line_retouch);
    rx3_image_retouch(table, RX3_BEATFX_BANK_TITLE, RX3_BEATFX_BANK_TITLE, rx3_beatfx_retouch);
    rx3_image_retouch(table, RX3_BEATFX_XPAD_FIRST, RX3_BEATFX_XPAD_GROUND, rx3_beatfx_retouch);
    rx3_image_retouch(table, RX3_BEATFX_CELL_FIRST, RX3_BEATFX_XPAD_TITLE, rx3_beatfx_retouch);
}

int pad_beatfx_rule(uint16_t box[4], int xpad)
{
    return rx3_beatfx_rule(box, xpad);
}

int pad_title_rule(uint16_t box[4], uint32_t *colour)
{
    return rx3_title_rule(box, colour);
}

/* One deck's half of the row. */
void pad_row_paint(void *render, const void *model, uint8_t window,
                          unsigned int deck, const struct rx3_pad_row *row)
{
    struct rx3_pad_cell cells[RX3_PAD_CELL_MAX], parts[3];
    int count, i, part, parts_count, left;

    if (row->strip && pad_strip_paint(render, model, window, deck, row))
        return;
    count = pad_row_cells(row, deck, cells);
    if (count <= 0)
        return;

    /* The whole pane, in the ground of the strips: a control only ever paints
       its own box. */
    left = (int)deck * RX3_PAD_DECK_STRIDE + (deck ? 0 : 10);
    pad_fill(render, model, window, deck, left, 0, left + RX3_STRIP_WIDTH - 1, RX3_STRIP_HEIGHT - 1,
             rx3_strip_palettes[rx3_image_is_light() ? 1 : 0].ground);

    for (i = 0; i < count; i++) {
        unsigned int kind = pad_widget_kind(row,deck,(unsigned int)i);
        if (kind == RX3_PAD_STATUS) {
            /* A readable status has no button frame, accent rail or press state. */
            pad_fill(render,model,window,deck,cells[i].x1,RX3_PAD_CTRL_TOP,
                cells[i].x2,RX3_PAD_CTRL_BOTTOM,pad_atlas_ground_colour(RX3_PAD_INK_PRESSED));
            pad_draw_caption(render,model,window,deck,cells[i],
                row->caption ? row->caption(deck,(unsigned int)i,0u) : 0,
                RX3_PAD_INK_PRESSED,0);
            continue;
        }
        int dragging = pad_press_row == row && pad_press_deck == (int)deck &&
                       pad_press_widget == i && pad_drag_active;
        if (kind == RX3_PAD_SLIDER || (kind == RX3_PAD_TOGGLE_SLIDER &&
            (dragging || (row->slider_visible && row->slider_visible(deck,(unsigned int)i))))) {
            pad_draw_slider(render, model, window, row, deck,
                            (unsigned int)i, cells[i]);
            continue;
        }
        parts_count = pad_widget_parts(row, deck, (unsigned int)i, cells[i], parts);
        for (part = 0; part < parts_count; part++) {
            unsigned int ink = pad_part_ink(row, deck, (unsigned int)i,
                                            (unsigned int)part);
            uint32_t accent = pad_widget_colour(row,deck,(unsigned int)i);
            int outlined=kind == RX3_PAD_OUTLINE_BUTTON;
            int step_action=kind == RX3_PAD_STEPPER && part != 1;
            int neutral=outlined || step_action;
            int pressed=pad_press_row == row && pad_press_deck == (int)deck &&
                pad_press_widget == i && pad_press_part == part && pad_press_inside;
            unsigned int caption_ink = neutral || kind == RX3_PAD_TOGGLE_SLIDER ||
                kind == RX3_PAD_STEPPER || row->scope == RX3_PAD_SCOPE_SCREEN ||
                ink != RX3_PAD_INK_INACTIVE ? RX3_PAD_INK_PRESSED : RX3_PAD_INK_INACTIVE;
            uint32_t face=!neutral && ink!=RX3_PAD_INK_INACTIVE
                ? accent : pad_atlas_ground_colour(caption_ink);
            if (!neutral && ink!=RX3_PAD_INK_INACTIVE) caption_ink=pad_face_ink(face);
            uint32_t edge=accent;
            /* Pale colours need a darker contour on a light canvas. */
            if (rx3_image_is_light() && neutral) edge=(accent & 0xfefefeu) >> 1;
            if (!row->colour) {
                face=pad_neutral_face(ink!=RX3_PAD_INK_INACTIVE);
                edge=rx3_strip_palettes[rx3_image_is_light() ? 1 : 0].head;
                caption_ink=RX3_PAD_INK_PRESSED;
            }
            unsigned int border=outlined ? (pressed ? 3u : 2u) : 1u;
            pad_fill(render,model,window,deck,parts[part].x1,RX3_PAD_CTRL_TOP,
                     parts[part].x2,RX3_PAD_CTRL_BOTTOM,
                     outlined || pressed ? edge : pad_frame_colour());
            pad_fill(render,model,window,deck,parts[part].x1+(int)border,RX3_PAD_CTRL_TOP+(int)border,
                     parts[part].x2-(int)border,RX3_PAD_CTRL_BOTTOM-(int)border,face);
            if(!neutral && row->colour && ink!=RX3_PAD_INK_INACTIVE)
                pad_fill(render,model,window,deck,parts[part].x1+PAD_INSET,RX3_PAD_CTRL_BOTTOM-3,
                         parts[part].x2-PAD_INSET,RX3_PAD_CTRL_BOTTOM-1,accent);
            pad_draw_caption(render, model, window, deck, parts[part],
                             row->caption ? row->caption(deck, (unsigned int)i,
                                                         (unsigned int)part) : 0,
                             caption_ink, 0);
        }
    }
}

/* Ask for a repaint. Never paint from here: this runs on the input path, and
   the renderer's own thread drains this flag and holds the refresh window. */
static void pad_row_invalidate(void)
{
    __atomic_store_n(&performance_refresh_pending, 1u, __ATOMIC_SEQ_CST);
}

void pad_row_clear_press(void)
{
    pad_press_row = 0;
    pad_press_deck = -1;
    pad_press_widget = -1;
    pad_press_part = -1;
    pad_press_inside = 0u;
    pad_drag_active = 0u;
    pad_press_passive = 0u;
}

/* Find the widget and part under a screen x, or say there is none. */
static int pad_row_locate(const struct rx3_pad_row *row, unsigned int deck,
                          int x, unsigned int *widget, unsigned int *part)
{
    struct rx3_pad_cell cells[RX3_PAD_CELL_MAX], parts[3];
    int count = pad_row_cells(row, deck, cells);
    int found = rx3_pad_hit(cells, count, x);
    int parts_count, index;

    if (found < 0)
        return 0;
    parts_count = pad_widget_parts(row, deck, (unsigned int)found, cells[found], parts);
    index = rx3_pad_hit(parts, parts_count, x);
    if (index < 0)
        return 0;               /* the space between a stepper's parts */
    *widget = (unsigned int)found;
    *part = (unsigned int)index;
    return 1;
}

static void pad_row_slide(const struct rx3_pad_row *row, unsigned int deck,
                          int x, unsigned int committed)
{
    struct rx3_pad_cell cells[RX3_PAD_CELL_MAX];
    unsigned int widget = (unsigned int)pad_press_widget, maximum, value;
    int count = pad_row_cells(row, deck, cells);

    if (pad_press_widget < 0 || pad_press_widget >= count || !row->slider_set)
        return;
    maximum = row->slider_max ? row->slider_max(deck, widget) : 100u;
    if (pad_widget_kind(row,deck,widget) == RX3_PAD_TOGGLE_SLIDER)
        x = pad_press_value_x + x - pad_press_x;
    value = (unsigned int)rx3_pad_slider_value(cells[widget], x, (int)maximum);
    /* Only a real move is worth a repaint: a drag reports far faster than the
       row is redrawn, and re-arming the refresh window on every report would
       hold it open for as long as a finger is down. */
    if (!committed && row->slider_get && row->slider_get(deck, widget) == value)
        return;
    row->slider_set(deck, widget, value, committed);
    pad_row_invalidate();
}

/* The row's whole input contract. Phases are release 0, press 1 and drag 2,
   with x relative to the deck that captured the press. Returning 0 on a press
   leaves the touch to the player, which is what the gaps between controls are
   for. */
int pad_row_touch(const struct rx3_pad_row *row, unsigned int deck,
                         int x, unsigned int phase)
{
    unsigned int widget = 0, part = 0;
    int screen_x = x + (int)deck * RX3_PAD_DECK_STRIDE;

    if (phase != 1u && pad_press_row && pad_press_row != row) {
        pad_row_clear_press();
        pad_row_invalidate();
        return 1;
    }
    if (!row || deck >= 2u) return 0;

    if (phase == 1u) {
        if (!pad_row_locate(row, deck, screen_x, &widget, &part))
            return 0;
        pad_row_clear_press();
        pad_press_x = screen_x;
        pad_press_ms = now_ms();
        if (pad_widget_kind(row,deck,widget) == RX3_PAD_TOGGLE_SLIDER) {
            struct rx3_pad_cell cells[RX3_PAD_CELL_MAX];
            pad_row_cells(row,deck,cells);
            pad_press_value_x = rx3_pad_slider_x(cells[widget],
                (int)row->slider_get(deck,widget),
                (int)(row->slider_max ? row->slider_max(deck,widget) : 100u));
        }
        pad_press_row = row;
        pad_press_deck = (int)deck;
        pad_press_widget = (int)widget;
        pad_press_part = (int)part;
        pad_press_inside = 1u;
        pad_press_passive = pad_widget_kind(row,deck,widget) == RX3_PAD_STATUS;
        if (pad_press_passive) return 1;
        if (pad_widget_kind(row,deck,widget) == RX3_PAD_SLIDER) {
            /* Tapping the track is the first event of a drag, not a case of
               its own: the value follows the finger from the moment it lands. */
            pad_drag_active = 1u;
            pad_drag_last_x = screen_x;
            pad_row_slide(row, deck, screen_x, 0u);
        }
        pad_row_invalidate();
        return 1;
    }

    if (pad_press_deck < 0)
        return 0;

    /* A status touched before it became actionable must never fire on release.
       Also swallow a captured action that has become a status in the meantime. */
    if (pad_press_passive || pad_widget_kind(row,(unsigned int)pad_press_deck,
            (unsigned int)pad_press_widget) == RX3_PAD_STATUS) {
        pad_press_passive=1u;
        if (phase != 2u) pad_row_clear_press();
        return 1;
    }
    if (phase == 2u) {
        if (!pad_drag_active &&
            pad_widget_kind(row,deck,(unsigned int)pad_press_widget) == RX3_PAD_TOGGLE_SLIDER &&
            (unsigned int)(now_ms() - pad_press_ms) >= 350u &&
            (screen_x - pad_press_x >= 6 || pad_press_x - screen_x >= 6)) {
            pad_drag_active = 1u;
            pad_row_invalidate();
        }
        if (pad_drag_active) {
            pad_drag_last_x = screen_x;
            pad_row_slide(row, deck, screen_x, 0u);
        } else {
            unsigned int over = 0u;
            if (pad_row_locate(row, deck, screen_x, &widget, &part) &&
                (int)widget == pad_press_widget && (int)part == pad_press_part)
                over = 1u;
            if (over != pad_press_inside) {
                pad_press_inside = over;
                pad_row_invalidate();
            }
        }
        return 1;
    }

    /* Release. */
    if (pad_drag_active) {
        /* Native release reports may clear coordinates: commit the last
           position measured while the finger was down. */
        pad_row_slide(row, deck, pad_drag_last_x, 1u);
    } else if (pad_press_inside && row->fire) {
        row->fire((unsigned int)pad_press_deck, (unsigned int)pad_press_widget,
                  (unsigned int)pad_press_part);
    }
    pad_row_clear_press();
    pad_row_invalidate();
    return 1;
}

