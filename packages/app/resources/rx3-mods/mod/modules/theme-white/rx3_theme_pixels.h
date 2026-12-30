/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_THEME_PIXELS_H
#define RX3_THEME_PIXELS_H

/* What a colour becomes in the light interface, and how a stock picture is
 * read so that every one of its pixels goes to the right place.
 *
 * Nothing here reads a player address or writes a log, so a host compiles
 * and runs it. tests/test_theme_pixels.py does exactly that, which is the
 * only way a conversion gets checked without a deck in front of you.
 */

/* Split one RGB565 word into eight-bit channels, as the panel expands it. */
static void theme_unpack(uint16_t pixel, unsigned int *red, unsigned int *green,
                         unsigned int *blue)
{
    *red = (unsigned int)(pixel >> 8) & 0xf8u;
    *green = (unsigned int)(pixel >> 3) & 0xfcu;
    *blue = ((unsigned int)pixel & 0x1fu) * 8u;
}

static uint16_t theme_pack(unsigned int red, unsigned int green, unsigned int blue)
{
    /* A grey has one bit more of green than of the others: take it from the
       same step, or neighbouring greys come out pink and green in turn. */
    if (red == green && green == blue)
        green = ((red >> 3) << 1 | red >> 7) << 2;
    uint16_t packed = (uint16_t)(((red & 0xf8u) << 8) | ((green & 0xfcu) << 3) |
                                 (blue >> 3));
    /* One step of green off the colour key, the same nudge the logo container
       makes. A pixel that lands on the key would be punched out of the image
       it belongs to. */
    return packed == COLOUR_KEY ? (uint16_t)(packed | 1u << 5) : packed;
}

static unsigned int theme_spread(unsigned int red, unsigned int green,
                                 unsigned int blue)
{
    unsigned int high = red > green ? red : green;
    unsigned int low = red < green ? red : green;
    if (blue > high)
        high = blue;
    if (blue < low)
        low = blue;
    return high - low;
}

static unsigned int theme_luma(unsigned int red, unsigned int green,
                               unsigned int blue)
{
    return (red * THEME_LUMA_RED + green * THEME_LUMA_GREEN +
            blue * THEME_LUMA_BLUE) >> 8;
}

/* The lightness of a neutral surface.
 *
 * Turning black into white and white into black would make every ground glare
 * and lose the order the stock interface stacks its surfaces in. So the dark
 * surfaces keep that order in a light band: black is the ground, and what the
 * player raises above it gets lighter, up to white. Highlights come next, as
 * greys that dark text still reads on. Everything brighter is ink, and is
 * inverted. */
static unsigned int theme_surface(unsigned int level)
{
    if (level <= THEME_SURFACE_TOP)
        return THEME_GROUND + (level * (0xffu - THEME_GROUND) + THEME_SURFACE_TOP / 2u) /
                              THEME_SURFACE_TOP;
    if (level <= THEME_HIGHLIGHT_TOP)
        return THEME_HIGHLIGHT - (level - THEME_SURFACE_TOP);
    return (0xffu - level) * THEME_GROUND / 0xffu;
}

/* The lightness of neutral ink. A dim label sits barely above its ground on
 * the stock screen; inverted as it is, it would vanish. */
static unsigned int theme_neutral_ink(unsigned int level)
{
    unsigned int value = (0xffu - level) * THEME_GROUND / 0xffu;
    return value > THEME_INK_LIGHTEST ? THEME_INK_LIGHTEST : value;
}

/* A neutral at its new lightness. What little hue it has is kept, halved: the
 * slate of a button stays slate. */
static void theme_tone(unsigned int level, unsigned int value, unsigned int channel[3])
{
    unsigned int even = theme_spread(channel[0], channel[1], channel[2]) <= THEME_GREY_SPREAD;
    for (unsigned int i = 0; i < 3u; i++) {
        unsigned int tone = value;
        if (!even && channel[i] >= level) {
            tone += (channel[i] - level) >> 1;
            if (tone > 0xffu) tone = 0xffu;
        } else if (!even) {
            unsigned int less = (level - channel[i]) >> 1;
            tone = tone > less ? tone - less : 0u;
        }
        channel[i] = tone;
    }
}

/* A colour used as ink: the same hue, taken down until it reads at 4.5 to 1 on
 * the light panels. Lightness is measured on squared channels, close enough
 * to the display's own curve. */
static void theme_ink(unsigned int channel[3])
{
    unsigned int light = (channel[0] * channel[0] * THEME_LUMA_RED +
                          channel[1] * channel[1] * THEME_LUMA_GREEN +
                          channel[2] * channel[2] * THEME_LUMA_BLUE) >> 8;
    if (light <= THEME_INK_LIGHT)
        return;
    unsigned int square = (THEME_INK_LIGHT << 16) / light, scale = 0u;
    for (unsigned int bit = 0x80u; bit; bit >>= 1)
        if ((scale | bit) * (scale | bit) <= square) scale |= bit;
    for (unsigned int i = 0; i < 3u; i++)
        channel[i] = (channel[i] * scale) >> 8;
}

/* One stock picture, read once before it is converted.
 *
 * The player's bitmaps are flat: a label carries its own piece of the panel
 * behind it, and a pad its panel, its coloured tag and the letter on the tag.
 * Which grey is the panel and which is the ink is only known from the whole
 * picture, so its rows are counted first.
 *
 * `row` calls take every row once, in order. */
struct theme_box {
    unsigned int left, top, right, bottom;
};
struct theme_picture {
    const uint16_t *pixels;
    unsigned int width, height;
    unsigned int keyed, neutral, peak, solid, boxes;
    unsigned int greys[256];
    /* Coloured rectangles: whatever lies on them keeps its stock contrast. */
    struct theme_box box[THEME_BOXES];
    uint8_t column[THEME_PICTURE_WIDTH];
    /* The new lightness of each neutral, and that of the panel. */
    uint8_t level[256];
    unsigned int ground;
};

static int theme_coloured(uint16_t pixel)
{
    unsigned int red, green, blue;
    if (pixel == COLOUR_KEY)
        return 0;
    theme_unpack(pixel, &red, &green, &blue);
    return theme_spread(red, green, blue) > THEME_COLOUR_SPREAD;
}

static const struct theme_box *theme_box_at(const struct theme_picture *picture,
                                            unsigned int x, unsigned int y)
{
    for (unsigned int i = 0; i < picture->boxes; i++) {
        const struct theme_box *box = &picture->box[i];
        if (x >= box->left && x <= box->right && y >= box->top && y <= box->bottom)
            return box;
    }
    return 0;
}

static int theme_run_coloured(const struct theme_picture *picture, unsigned int y,
                              unsigned int left, unsigned int right)
{
    const uint16_t *row = picture->pixels + y * picture->width;
    for (unsigned int x = left; x <= right; x++)
        if (!theme_coloured(row[x])) return 0;
    return 1;
}

/* A coloured run may be the top of a tag. A tag is coloured two pixels deep
 * all the way round and ends where its bottom does; an outline is one pixel
 * deep, and a letter's strokes do not close, or run on below. */
static void theme_find_box(struct theme_picture *picture, unsigned int y,
                           unsigned int left, unsigned int right)
{
    if (picture->boxes == THEME_BOXES || y + 1u >= picture->height ||
        !theme_run_coloured(picture, y + 1u, left, right)) return;
    unsigned int bottom = y + 1u;
    for (unsigned int below = y + 2u; below < picture->height; below++) {
        if (!theme_run_coloured(picture, below, left, left + 1u) ||
            !theme_run_coloured(picture, below, right - 1u, right)) break;
        if (theme_run_coloured(picture, below, left, right) &&
            theme_run_coloured(picture, below - 1u, left, right)) bottom = below;
    }
    if (bottom - y + 1u < THEME_BOX_MIN_HEIGHT) return;
    if (bottom + 1u < picture->height &&
        (theme_run_coloured(picture, bottom + 1u, left, left + 1u) ||
         theme_run_coloured(picture, bottom + 1u, right - 1u, right))) return;
    struct theme_box *box = &picture->box[picture->boxes++];
    box->left = left; box->right = right; box->top = y; box->bottom = bottom;
}

static void theme_read_begin(struct theme_picture *picture, const uint16_t *pixels,
                             unsigned int width, unsigned int height)
{
    memset(picture, 0, sizeof(*picture));
    picture->pixels = pixels;
    picture->width = width;
    picture->height = height;
}

/* A key or a row icon painted on a colour from edge to edge, whose drawing may
 * well touch its sides: most of its border and half of its area are coloured. */
static int theme_on_colour(const struct theme_picture *picture)
{
    unsigned int border = 0u, area = 0u;
    if (picture->width < THEME_BOX_MIN_WIDTH || picture->height < THEME_BOX_MIN_HEIGHT ||
        picture->width > THEME_ICON_SIDE || picture->height > THEME_ICON_SIDE) return 0;
    for (unsigned int y = 0; y < picture->height; y++)
        for (unsigned int x = 0; x < picture->width; x++) {
            if (!theme_coloured(picture->pixels[y * picture->width + x])) continue;
            area++;
            border += !x || !y || x + 1u == picture->width || y + 1u == picture->height;
        }
    return area * 2u >= picture->width * picture->height &&
           border * 5u >= (picture->width + picture->height - 2u) * 6u;
}

static void theme_read_row(struct theme_picture *picture, unsigned int y)
{
    const uint16_t *row = picture->pixels + y * picture->width;
    unsigned int run = 0u, deep = 0u;
    if (!y && theme_on_colour(picture)) {
        picture->boxes = 1u;
        picture->box[0].right = picture->width - 1u;
        picture->box[0].bottom = picture->height - 1u;
    }
    for (unsigned int x = 0; x <= picture->width; x++) {
        int coloured = x < picture->width && theme_coloured(row[x]);
        if (coloured) { run++; continue; }
        if (run >= THEME_BOX_MIN_WIDTH && !theme_box_at(picture, x - run, y))
            theme_find_box(picture, y, x - run, x - 1u);
        run = 0u;
    }
    for (unsigned int x = 0; x < picture->width; x++) {
        uint16_t pixel = row[x];
        const struct theme_box *box = picture->boxes ? theme_box_at(picture, x, y) : 0;
        if (box) {
            x = box->right;
            deep = 0u;
            continue;
        }
        if (pixel == COLOUR_KEY) {
            picture->keyed++;
            if (x < THEME_PICTURE_WIDTH) picture->column[x] = 0u;
            deep = 0u;
            continue;
        }
        unsigned int red, green, blue;
        theme_unpack(pixel, &red, &green, &blue);
        if (theme_spread(red, green, blue) <= THEME_COLOUR_SPREAD) {
            picture->neutral++;
            picture->greys[theme_luma(red, green, blue)]++;
            if (x < THEME_PICTURE_WIDTH) picture->column[x] = 0u;
            deep = 0u;
            continue;
        }
        unsigned int high = red > green ? red : green;
        if (blue > high) high = blue;
        if (high > picture->peak) picture->peak = high;
        /* A dot, a triangle, a level bar: a shape rather than lettering. */
        if (x < THEME_PICTURE_WIDTH) {
            if (picture->column[x] < 0xffu) picture->column[x]++;
            deep = picture->column[x] >= THEME_SHAPE_SIDE ? deep + 1u : 0u;
            if (deep >= THEME_SHAPE_SIDE) picture->solid = 1u;
        }
    }
}

/* Fill the lightness of the greys between two whose places are decided. */
static void theme_ramp(struct theme_picture *picture, unsigned int from, unsigned int to)
{
    unsigned int first = picture->level[from], last = picture->level[to], span = to - from;
    for (unsigned int level = from + 1u; level < to; level++) {
        unsigned int along = level - from;
        picture->level[level] = (uint8_t)((first * (span - along) + last * along +
                                           span / 2u) / span);
    }
}

/* Every row has been read: decide where each neutral goes.
 *
 * The panel, and any grey that covers a fair part of the picture, goes where a
 * solid fill of that grey goes, so a label never shows its own edges. The
 * brightest ink is inverted. The greys in between are mostly the soft edges of
 * the lettering, and fall in between. */
static void theme_read_end(struct theme_picture *picture)
{
    uint8_t placed[256];
    unsigned int panel = 0u, brightest = 0u, darkest = 0xffu;
    memset(placed, 0, sizeof(placed));
    for (unsigned int level = 0; level < 256u; level++) {
        unsigned int count = picture->greys[level];
        if (count > picture->greys[panel]) panel = level;
        if (count * THEME_INK_SHARE < picture->neutral || !count) continue;
        if (level < darkest) darkest = level;
        brightest = level;
    }
    int floating = picture->keyed * THEME_FLOATING_SHARE > picture->width * picture->height;
    if (!picture->neutral) {
        panel = 0u;
        darkest = 0u;
    }
    if (floating) {
        /* Lettering with nothing of its own behind it. */
        panel = 0u;
        picture->level[0] = (uint8_t)theme_surface(0u);
        placed[0] = 1u;
        if (brightest > THEME_SURFACE_TOP / 2u) {
            picture->level[brightest] = (uint8_t)theme_neutral_ink(brightest);
            placed[brightest] = 1u;
        }
    } else {
        for (unsigned int level = 0; level < 256u; level++)
            if (level == panel ||
                (picture->neutral && picture->greys[level] * THEME_PANEL_SHARE >= picture->neutral)) {
                picture->level[level] = (uint8_t)theme_surface(level);
                placed[level] = 1u;
            }
        if (panel > THEME_SURFACE_TOP && panel <= THEME_HIGHLIGHT_TOP &&
            brightest < panel + THEME_SURFACE_TOP / 4u && darkest < panel) {
            /* Dark lettering on a mid grey, such as a disabled LOAD: with both
               taken to the light end nothing would be left to read. */
            picture->level[panel] = THEME_DIM_PANEL;
            picture->level[darkest] = THEME_HIGHLIGHT;
            placed[darkest] = 1u;
        } else if (panel > THEME_HIGHLIGHT_TOP && brightest >= panel + THEME_SURFACE_TOP) {
            /* A pressed key: white on a light grey, not black on white. */
            picture->level[panel] = (uint8_t)theme_surface(THEME_HIGHLIGHT_TOP);
        }
        if (brightest > THEME_SURFACE_TOP && !placed[brightest]) {
            picture->level[brightest] = (uint8_t)(brightest <= THEME_HIGHLIGHT_TOP ?
                THEME_DIM_INK : theme_neutral_ink(brightest));
            placed[brightest] = 1u;
        }
    }
    picture->ground = picture->level[panel];
    if (!placed[0]) picture->level[0] = (uint8_t)theme_surface(0u);
    if (!placed[255]) picture->level[255] = 0u;
    placed[255] = 1u;
    for (unsigned int from = 0u, level = 1u; level < 256u; level++)
        if (placed[level]) {
            theme_ramp(picture, from, level);
            from = level;
        }
}

/* One pixel outside the coloured rectangles. */
static uint16_t theme_light_pixel(const struct theme_picture *picture, uint16_t pixel)
{
    unsigned int channel[3];
    if (pixel == COLOUR_KEY)
        return pixel;
    theme_unpack(pixel, &channel[0], &channel[1], &channel[2]);
    if (theme_spread(channel[0], channel[1], channel[2]) <= THEME_COLOUR_SPREAD) {
        unsigned int level = theme_luma(channel[0], channel[1], channel[2]);
        theme_tone(level, picture->level[level], channel);
        return theme_pack(channel[0], channel[1], channel[2]);
    }
    /* The soft edge of a coloured stroke is that colour over black. Lay it
       over the new panel instead, or every letter gets a dark rim. */
    unsigned int high = channel[0] > channel[1] ? channel[0] : channel[1];
    if (channel[2] > high) high = channel[2];
    unsigned int cover = high >= picture->peak ? 0x100u : (high << 8) / picture->peak;
    for (unsigned int i = 0; i < 3u; i++) {
        channel[i] = (channel[i] << 8) / cover;
        if (channel[i] > 0xffu) channel[i] = 0xffu;
    }
    if (!picture->solid) theme_ink(channel);
    for (unsigned int i = 0; i < 3u; i++)
        channel[i] = (channel[i] * cover + picture->ground * (0x100u - cover)) >> 8;
    return theme_pack(channel[0], channel[1], channel[2]);
}

static void theme_light_row(const struct theme_picture *picture, unsigned int y, uint16_t *out)
{
    const uint16_t *row = picture->pixels + y * picture->width;
    uint16_t last = COLOUR_KEY, made = COLOUR_KEY;
    for (unsigned int x = 0; x < picture->width; x++) {
        const struct theme_box *box = picture->boxes ? theme_box_at(picture, x, y) : 0;
        if (box) {
            for (; x <= box->right; x++) out[x] = row[x];
            x--;
            continue;
        }
        if (row[x] != last) {
            last = row[x];
            made = theme_light_pixel(picture, last);
        }
        out[x] = made;
    }
}

/* One pixel, for a dark room.
 *
 * The mirror of the light conversion, and a narrower one. A pixel with any
 * real colour in it is left alone: only what is already grey is taken down to
 * roughly a third of its brightness, which is what turns the stock chrome
 * black without touching a status colour or a sleeve.
 *
 * The three channels share one multiplier. Read from the disassembly at
 * 0003164c, where the shifts differ per channel but the constant does not.
 */
static uint16_t theme_pixel_dark(uint16_t pixel)
{
    unsigned int green = (unsigned int)(pixel >> 3) & 0xfcu;
    unsigned int red = (unsigned int)(pixel >> 8) & 0xf8u;
    unsigned int blue = ((unsigned int)pixel << 3) & 0xffu;
    unsigned int high = red > green ? red : green;
    unsigned int low = red > green ? green : red;
    if (low > blue)
        low = blue;
    if (high < blue)
        high = blue;
    if (pixel == COLOUR_KEY)
        return pixel;
    if (high - low > THEME_DARK_SPREAD)
        return pixel;
    return (uint16_t)((((red * THEME_DARK_SCALE) >> 11) & 0x7800u) |
                      ((blue * THEME_DARK_SCALE) >> 22) |
                      (((green * THEME_DARK_SCALE) >> 16) & ~0x1fu));
}

#endif
