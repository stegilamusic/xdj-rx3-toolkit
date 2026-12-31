/* SPDX-License-Identifier: MPL-2.0
 *
 * DECK 1 and DECK 2: the two boxes on the left of the main screen, and the
 * strips with the track titles.
 *
 * The player frames only the deck in use, with four windows one pixel thick.
 * The right and bottom ones stand three pixels off the box, one corner stays
 * open, and nothing repaints them when the display mode changes. Here the four
 * windows close round the box on both decks: the frame grey of the tabs, and
 * the player's light grey on the deck in use.
 *
 * The line under the name has the colour the drive was given in rekordbox. Its
 * default, blue, becomes the grey of the frame. The other seven were chosen by
 * the DJ and stay. This line and the three between the rows lie on the row
 * below, which the player paints again on its own when the deck in use changes
 * or a track is loaded: the line follows it, or that row would lose it. The
 * player repeats the drive's colour in a line on top of each strip. That line
 * is left out: on the main screen it continues the block with the title up to
 * the frame, and under a list it takes the ground's colour.
 */
#include "../services/rx3_hooks.h"
#include "../services/rx3_images.h"
#include "../services/rx3_log.h"
#include "rx3_deck_box.h"

/* ui_Deck_UpdateSelectLine(deck, in use), on every update of the two boxes. */
#define DECK_FRAME_UPDATE          ((unsigned long)0x0028f7c4)
/* What it keeps, and the words of its own code that point there: four windows
   for each deck, and the state last painted. Making the windows again sets
   that state back to 1. */
#define DECK_FRAME_SHOWN_LITERAL   ((unsigned long)0x0028fa14)
#define DECK_FRAME_SHOWN           ((unsigned long)0x00526888)
#define DECK_FRAME_WINDOWS_LITERAL ((unsigned long)0x0028fa18)
#define DECK_FRAME_WINDOWS         ((unsigned long)0x02683f90)
#define DECK_WINDOW_MOVE           ((unsigned long)0x001a0420)
#define DECK_WINDOW_COLOUR         ((unsigned long)0x001a0680)
#define DECK_WINDOW_FILL           ((unsigned long)0x001a245c)

/* The frame, one pixel outside the box, on the 1280x800 screen. */
#define DECK_FRAME_X      10
#define DECK_FRAME_Y      57
#define DECK_FRAME_STEP   221
#define DECK_FRAME_WIDTH  170
#define DECK_FRAME_HEIGHT 204
/* What the player's windows measure along the frame. */
#define DECK_WINDOW_WIDTH  172
#define DECK_WINDOW_HEIGHT 206

/* Window colours: blue, green and red in 5/6/5 bits, a byte each. The fill
   adapter takes both greys to their light value in LIGHT. */
#define DECK_FRAME_GREY   0x000c190cu
#define DECK_FRAME_IN_USE 0x00193219u
#define DECK_FRAME_CLEAR  0x00ff00ffu
/* States the player never writes there. */
#define DECK_STATE        0x100u
#define DECK_STATE_LIGHT  2u

#define DECK_LINE_LAYER 0x1101u
#define DECK_LINE_X1    11u
#define DECK_LINE_X2    179u
#define DECK_LINES      4u
#define DECK_LINE_BLUE  0xff100700u
#define DECK_LINE_GREY  0xff0c190cu

/* getColorRGB(drive colour, window colour), once in each of the two files that
   draw the strips: the main screen's, then the small ones under a list. Nothing
   else calls them. */
#define STRIP_COLOUR_HOME ((unsigned long)0x00285c88)
#define STRIP_COLOUR_LIST ((unsigned long)0x002afea8)
/* The windows of the main screen's two lines, 620x3, and the word of the
   player's code that points to what it keeps for the strips. */
#define STRIP_KEPT         ((unsigned long)0x02683758)
#define STRIP_KEPT_LITERAL ((unsigned long)0x002860a0)
#define STRIP_LINE_WINDOWS ((unsigned long)0x02683b70)
/* The block under the line: a pixel of ground, the cell with DECK 1 or DECK 2,
   the title, a pixel of ground. */
#define STRIP_CELL_X     1
#define STRIP_TITLE_X    96
#define STRIP_TITLE_END  619
#define STRIP_LINE_WIDTH 620
#define STRIP_LINE_THICK 3u
/* The fill adapter takes these to their light values in LIGHT. A transparent
   line would show what the last screen left there. */
#define STRIP_GROUND 0u
#define STRIP_CELL   0x00030603u
#define STRIP_TITLE  0x00040804u

typedef void (*deck_frame_fn)(int, int);
static deck_frame_fn original_deck_frame;
static struct installed_hook deck_frame_hook;
static const uint8_t deck_frame_guard[8] = {0xf0, 0x41, 0x2d, 0xe9, 0x00, 0x70, 0x90, 0xe2};

typedef void (*strip_colour_fn)(unsigned int, uint32_t *);
static strip_colour_fn original_strip_colour[2];
static struct installed_hook strip_colour_hook[2];
static const uint8_t strip_colour_guard[8] = {0x00, 0x00, 0x51, 0xe3, 0x1e, 0xff, 0x2f, 0x01};

/* A bit for each deck whose line was made since it was last painted here. */
static unsigned int strip_unpainted;

/* The player fills the whole line with this. The cell is painted over it on the
   next update of the DECK boxes, which comes with every update of the screen. */
static void home_strip_colour(unsigned int drive, uint32_t *colour)
{
    (void)drive;
    if (colour) *colour = STRIP_TITLE;
    strip_unpainted = 3u;
}

static void list_strip_colour(unsigned int drive, uint32_t *colour)
{
    (void)drive;
    if (colour) *colour = STRIP_GROUND;
}

static void deck_frame_part(void *window, int x, int y, unsigned int width, unsigned int height,
                            uint32_t colour)
{
    ((int (*)(void *, unsigned int, uint32_t))DECK_WINDOW_COLOUR)(window, 1u, colour);
    ((int (*)(void *, int, int, uint32_t))DECK_WINDOW_FILL)(window, x, y, width | height << 16);
}

/* One side: in place, painted, and clear past the end of the frame. */
static void deck_frame_side(void *window, int x, int y, int across, uint32_t colour)
{
    if (!window) return;
    ((int (*)(void *, int, int))DECK_WINDOW_MOVE)(window, x, y);
    if (across) {
        deck_frame_part(window, 0, 0, DECK_FRAME_WIDTH, 1u, colour);
        deck_frame_part(window, DECK_FRAME_WIDTH, 0, DECK_WINDOW_WIDTH - DECK_FRAME_WIDTH, 1u,
                        DECK_FRAME_CLEAR);
    } else {
        deck_frame_part(window, 0, 0, 1u, DECK_FRAME_HEIGHT, colour);
        deck_frame_part(window, 0, DECK_FRAME_HEIGHT, 1u, DECK_WINDOW_HEIGHT - DECK_FRAME_HEIGHT,
                        DECK_FRAME_CLEAR);
    }
}

static void strip_line_updated(unsigned int index)
{
    if (!(strip_unpainted & 1u << index)) return;
    void *window = ((void *const *)STRIP_LINE_WINDOWS)[index];
    if (!window) return;
    strip_unpainted &= ~(1u << index);
    deck_frame_part(window, 0, 0, STRIP_CELL_X, STRIP_LINE_THICK, STRIP_GROUND);
    deck_frame_part(window, STRIP_CELL_X, 0, STRIP_TITLE_X - STRIP_CELL_X, STRIP_LINE_THICK, STRIP_CELL);
    deck_frame_part(window, STRIP_TITLE_END, 0, STRIP_LINE_WIDTH - STRIP_TITLE_END, STRIP_LINE_THICK,
                    STRIP_GROUND);
}

static void deck_frame_updated(int deck, int in_use)
{
    unsigned int index = deck != 0;
    strip_line_updated(index);
    /* Bottom, right, left and top: a pair of windows each, one per deck. */
    void *const *windows = (void *const *)DECK_FRAME_WINDOWS + index;
    volatile uint32_t *shown = (volatile uint32_t *)DECK_FRAME_SHOWN + index;
    uint32_t state = DECK_STATE | (in_use ? 1u : 0u) |
                     (rx3_image_is_light() ? DECK_STATE_LIGHT : 0u);
    if (*shown == state) return;
    uint32_t colour = in_use ? DECK_FRAME_IN_USE : DECK_FRAME_GREY;
    int top = DECK_FRAME_Y + (int)index * DECK_FRAME_STEP;
    deck_frame_side(windows[0], DECK_FRAME_X, top + DECK_FRAME_HEIGHT - 1, 1, colour);
    deck_frame_side(windows[2], DECK_FRAME_X + DECK_FRAME_WIDTH - 1, top, 0, colour);
    deck_frame_side(windows[4], DECK_FRAME_X, top, 0, colour);
    deck_frame_side(windows[6], DECK_FRAME_X, top, 1, colour);
    *shown = state;
}

/* The line under the name and the three between the rows: where each starts, how
   thick it is, and where the row it lies on starts. */
static const struct {
    uint8_t top, thick, row;
} deck_line[DECK_LINES] = {{46u, 3u, 46u}, {88u, 2u, 89u}, {132u, 2u, 133u}, {176u, 2u, 177u}};
/* Their colours on each deck, 0 until they have been painted. */
static uint32_t deck_line_colour[2][DECK_LINES];

int rx3_deck_box_line(uint16_t layer, const uint16_t box[4], uint32_t *colour)
{
    if (!original_deck_frame || layer != DECK_LINE_LAYER || box[0] != DECK_LINE_X1 ||
        box[2] != DECK_LINE_X2) return 0;
    unsigned int deck = box[1] >= DECK_FRAME_STEP;
    unsigned int top = box[1] - deck * DECK_FRAME_STEP;
    for (unsigned int i = 0; i < DECK_LINES; i++) {
        if (top != deck_line[i].top || box[3] != box[1] + deck_line[i].thick) continue;
        int blue = !i && *colour == DECK_LINE_BLUE;
        if (blue) *colour = DECK_LINE_GREY;
        deck_line_colour[deck][i] = *colour;
        return blue;
    }
    return 0;
}

int rx3_deck_box_row(uint16_t layer, uint16_t box[4], uint32_t *colour)
{
    if (!original_deck_frame || layer != DECK_LINE_LAYER || box[0] != DECK_LINE_X1) return 0;
    unsigned int deck = box[1] >= DECK_FRAME_STEP;
    unsigned int top = box[1] - deck * DECK_FRAME_STEP;
    for (unsigned int i = 0; i < DECK_LINES; i++) {
        if (top != deck_line[i].row || !deck_line_colour[deck][i] ||
            box[3] <= box[1] + deck_line[i].thick) continue;
        box[1] = (uint16_t)(deck * DECK_FRAME_STEP + deck_line[i].top);
        box[2] = DECK_LINE_X2;
        box[3] = (uint16_t)(box[1] + deck_line[i].thick);
        *colour = deck_line_colour[deck][i];
        return 1;
    }
    return 0;
}

static int strip_line_install(void)
{
    static const unsigned long address[2] = {STRIP_COLOUR_HOME, STRIP_COLOUR_LIST};
    static const strip_colour_fn replacement[2] = {home_strip_colour, list_strip_colour};
    int installed = *(const uint32_t *)STRIP_KEPT_LITERAL == (uint32_t)STRIP_KEPT;
    for (unsigned int i = 0; installed && i < 2u; i++)
        installed = install_hook(&strip_colour_hook[i], address[i], strip_colour_guard,
                                 (void *)replacement[i], (void **)&original_strip_colour[i]) != 0;
    if (!installed) log_line("warning: the line over the track titles stays");
    return installed;
}

int rx3_deck_box_install(void)
{
    int lines = strip_line_install();
    static const uint32_t move_guard[2] = {0xe92d4070u, 0xe24dd008u};
    static const uint32_t colour_guard[2] = {0xe59f3140u, 0xe92d4030u};
    static const uint32_t fill_guard[2] = {0xe92d4030u, 0xe24dd014u};
    if (memcmp((const void *)DECK_WINDOW_MOVE, move_guard, 8) ||
        memcmp((const void *)DECK_WINDOW_COLOUR, colour_guard, 8) ||
        memcmp((const void *)DECK_WINDOW_FILL, fill_guard, 8) ||
        *(const uint32_t *)DECK_FRAME_SHOWN_LITERAL != (uint32_t)DECK_FRAME_SHOWN ||
        *(const uint32_t *)DECK_FRAME_WINDOWS_LITERAL != (uint32_t)DECK_FRAME_WINDOWS ||
        !install_hook(&deck_frame_hook, DECK_FRAME_UPDATE, deck_frame_guard,
                      (void *)deck_frame_updated, (void **)&original_deck_frame)) {
        log_line("warning: the DECK boxes keep the player's frame");
        return 0;
    }
    return lines;
}

int rx3_deck_box_remove(void)
{
    for (unsigned int i = 0; i < 2u; i++) {
        if (!uninstall_hook(&strip_colour_hook[i])) return 0;
        original_strip_colour[i] = 0;
    }
    if (!uninstall_hook(&deck_frame_hook)) return 0;
    original_deck_frame = 0;
    memset(deck_line_colour, 0, sizeof(deck_line_colour));
    return 1;
}
