/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_THEME_TEXT_H
#define RX3_THEME_TEXT_H

/* What native text becomes on the light screens.
 *
 * Every surface is light there except the ones that carry a colour: a selected
 * row, a chip, a warning. Text on those keeps its stock contrast, so the
 * coloured rectangles are remembered as they are painted, together with what
 * is painted over a part of them. Text anywhere else is ink: neutral ink goes
 * dark, a colour is taken down until it reads. */
#define THEME_FIELDS 48u
struct theme_field {
    unsigned int layer, coloured;
    uint16_t box[4];
};
/* Oldest first. */
static struct theme_field theme_fields[THEME_FIELDS];
static unsigned int theme_field_count;

static void theme_forget_fields(void)
{
    theme_field_count = 0u;
}
/* A rectangle was painted: it hides the fields inside it, and is remembered
   when it has a colour or lies over part of a field. */
static void theme_field_painted(const struct rx3_text_ground *ground)
{
    const uint16_t *box = ground->box;
    unsigned int kept = 0u;
    unsigned int coloured =
        theme_spread(ground->red, ground->green, ground->blue) > THEME_COLOUR_SPREAD;
    unsigned int wanted = coloured && box[2] >= box[0] + THEME_BOX_MIN_WIDTH &&
                          box[3] >= box[1] + THEME_BOX_MIN_HEIGHT;
    for (unsigned int i = 0; i < theme_field_count; i++) {
        const struct theme_field *field = &theme_fields[i];
        if (field->layer == ground->layer && box[0] < field->box[2] &&
            box[2] > field->box[0] && box[1] < field->box[3] && box[3] > field->box[1]) {
            if (box[0] <= field->box[0] && box[1] <= field->box[1] &&
                box[2] >= field->box[2] && box[3] >= field->box[3]) continue;
            wanted |= field->coloured;
        }
        theme_fields[kept++] = *field;
    }
    if (wanted && kept == THEME_FIELDS)
        for (kept = 0u; kept < THEME_FIELDS - 1u; kept++) theme_fields[kept] = theme_fields[kept + 1u];
    if (wanted) {
        struct theme_field *field = &theme_fields[kept++];
        field->layer = ground->layer;
        field->coloured = coloured;
        memcpy(field->box, box, sizeof(field->box));
    }
    theme_field_count = kept;
}
/* What was painted last under one point. */
static unsigned int theme_field_at(unsigned int layer, unsigned int x, unsigned int y)
{
    for (unsigned int i = theme_field_count; i--;) {
        const struct theme_field *field = &theme_fields[i];
        if (field->layer == layer && x >= field->box[0] && x < field->box[2] &&
            y >= field->box[1] && y < field->box[3]) return field->coloured;
    }
    return 0u;
}
/* Text stands on a field with its left edge or, centred, with its middle. */
static unsigned int theme_on_field(unsigned int layer, const uint16_t box[4])
{
    unsigned int y = (box[1] + box[3]) / 2u;
    return theme_field_at(layer, box[0] + 1u, y) |
           theme_field_at(layer, (box[0] + box[2]) / 2u, y);
}

/* The player's ink table with a light copy of each style added to it. */
static uint32_t theme_inks[THEME_INK_WORDS];
static int theme_inks_ready;

static void theme_inks_prepare(const uint32_t *stock)
{
    memcpy(theme_inks, stock, sizeof(theme_inks));
    for (unsigned int style = 0; style < THEME_INK_STYLES; style++) {
        uint32_t body = stock[style * 8u + 3u];
        unsigned int channel[3] = {body >> 16 & 0xffu, body >> 8 & 0xffu, body & 0xffu};
        if (theme_spread(channel[0], channel[1], channel[2]) > THEME_COLOUR_SPREAD) {
            theme_ink(channel, THEME_INK_LIGHT);
        } else {
            unsigned int level = theme_luma(channel[0], channel[1], channel[2]);
            theme_tone(level, theme_neutral_ink(level), channel);
        }
        for (unsigned int shade = 1; shade <= 3u; shade++) {
            uint32_t word = 0u;
            for (unsigned int i = 0; i < 3u; i++) {
                unsigned int ink = channel[i] < THEME_INK_BLACK ? THEME_INK_BLACK : channel[i];
                word = word << 8 | (THEME_INK_GROUND * (3u - shade) + ink * shade) / 3u;
            }
            theme_inks[(THEME_INK_FIRST + style) * 8u + shade] = word;
        }
    }
}

/* The light copy of a native text colour. Text the player already draws for a
   light surface, black on a bright tag, stays as it is. */
static unsigned int theme_text_ink(unsigned int colour)
{
    unsigned int style = colour >> 8 & 0xffu;
    if (style >= THEME_INK_STYLES) style = 0u;
    else if (colour & THEME_INK_VARIANT) return colour;
    if (theme_inks_ready) return (THEME_INK_FIRST + style) << 8;
    return style ? style << 8 | THEME_INK_VARIANT : THEME_INK_FALLBACK;
}

static int theme_inks_point(uint32_t from, uint32_t to)
{
    return rx3_framework->write_guarded &&
           rx3_framework->write_guarded(THEME_INK_LITERAL, &from, &to, sizeof(to));
}
static void theme_inks_install(void)
{
    static const uint32_t white[4] = {0u, 0x00848684u, 0x00c6c7c6u, 0x00ffffffu};
    const uint32_t *stock = (const uint32_t *)THEME_INK_TABLE;
    if (*(const uint32_t *)THEME_INK_LITERAL == THEME_INK_TABLE &&
        !memcmp(stock, white, sizeof(white))) {
        theme_inks_prepare(stock);
        theme_inks_ready = theme_inks_point(THEME_INK_TABLE, (uint32_t)(unsigned long)theme_inks);
    }
    if (!theme_inks_ready)
        log_line("light theme: the ink table is not the one expected, text takes the stock inks");
}
static void theme_inks_remove(void)
{
    if (!theme_inks_ready) return;
    theme_inks_ready = 0;
    (void)theme_inks_point((uint32_t)(unsigned long)theme_inks, THEME_INK_TABLE);
}
/* A UTILITY edit moves its blue fill from the name to the value without
   redrawing the name. Return the visible name row to queue, one-based so zero
   means no new repaint. */
static unsigned int theme_utility_name_row(unsigned int previous, unsigned int cell)
{
    unsigned int row = cell >> 2;
    return cell != previous && (cell & 3u) == 2u && row < 12u ? row + 1u : 0u;
}
#endif
