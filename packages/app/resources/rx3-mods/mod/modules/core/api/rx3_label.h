/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_LABEL_H
#define RX3_LABEL_H
/* Small lettering for pictures the mod composes itself. Header-only and pure:
 * whoever owns a picture brings its own face, written at build time, and the
 * integer types, from rx3_platform.h on the deck.
 *
 * A face holds coverage 0 to 15, two pixels a byte, high nibble first; every
 * row starts a byte. The ink starts one pixel into its cell and one row below
 * its top. Advances are in sixteenths of a pixel. */
struct rx3_label_glyph { uint8_t character, width; uint16_t advance, offset; };
struct rx3_label_face {
    uint8_t rows, capitals, space, count;
    const struct rx3_label_glyph *glyphs;
    const uint8_t *coverage;
};

/* An opaque RGB565 picture, its rows end to end. */
struct rx3_canvas { uint16_t *pixels; int width, height; };

static inline uint16_t rx3_canvas_pack(uint32_t rgb)
{
    return (uint16_t)(((rgb >> 8) & 0xf800u) | ((rgb >> 5) & 0x07e0u) | ((rgb >> 3) & 0x001fu));
}

static inline void rx3_canvas_fill(const struct rx3_canvas *out, int x, int y,
                                   int width, int height, uint32_t rgb)
{
    uint16_t pixel = rx3_canvas_pack(rgb);
    int right = x + width, bottom = y + height;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (right > out->width) right = out->width;
    if (bottom > out->height) bottom = out->height;
    for (int row = y; row < bottom; row++)
        for (int column = x; column < right; column++)
            out->pixels[row * out->width + column] = pixel;
}

static inline const struct rx3_label_glyph *rx3_label_find(const struct rx3_label_face *face,
                                                           unsigned int character)
{
    for (unsigned int i = 0; i < face->count; i++)
        if (face->glyphs[i].character == character) return &face->glyphs[i];
    return 0;
}

/* In sixteenths of a pixel. */
static inline unsigned int rx3_label_width(const struct rx3_label_face *face, const uint16_t *text,
                                           unsigned int tracking)
{
    unsigned int width = 0;
    for (; text && *text; text++) {
        const struct rx3_label_glyph *glyph = rx3_label_find(face, *text);
        width += glyph ? glyph->advance + tracking : *text == ' ' ? face->space + tracking : 0u;
    }
    return width;
}

/* `y` is the row the capitals stand under. Coverage is blended over what the
   picture already holds, so a label may cross the edge of a level. */
static inline void rx3_label_draw(const struct rx3_canvas *out, const struct rx3_label_face *face,
                                  const uint16_t *text, unsigned int pen, int y,
                                  unsigned int tracking, uint32_t rgb)
{
    unsigned int red = (rgb >> 19) & 31u, green = (rgb >> 10) & 63u, blue = (rgb >> 3) & 31u;
    for (; text && *text; text++) {
        const struct rx3_label_glyph *glyph = rx3_label_find(face, *text);
        if (!glyph) {
            if (*text == ' ') pen += face->space + tracking;
            continue;
        }
        int left = (int)((pen + 8u) >> 4) - 1;
        const uint8_t *row = face->coverage + glyph->offset;
        for (unsigned int j = 0; j < face->rows; j++, row += (glyph->width + 1u) >> 1) {
            int to = y - 1 + (int)j;
            if (to < 0 || to >= out->height) continue;
            for (unsigned int i = 0; i < glyph->width; i++) {
                unsigned int cover = i & 1u ? row[i >> 1] & 15u : row[i >> 1] >> 4;
                int at = left + (int)i;
                if (!cover || at < 0 || at >= out->width) continue;
                uint16_t *pixel = &out->pixels[to * out->width + at];
                unsigned int under = 15u - cover;
                unsigned int r = (red * cover + (unsigned int)(*pixel >> 11) * under + 7u) / 15u;
                unsigned int g = (green * cover + ((*pixel >> 5) & 63u) * under + 7u) / 15u;
                unsigned int b = (blue * cover + (*pixel & 31u) * under + 7u) / 15u;
                *pixel = (uint16_t)(r << 11 | g << 5 | b);
            }
        }
        pen += glyph->advance + tracking;
    }
}
#endif
