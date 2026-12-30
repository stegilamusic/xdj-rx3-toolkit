/* SPDX-License-Identifier: MPL-2.0 */
/* The pad row's painter and touch machine, private to the core: see
   rx3_pad_widgets.c. */
#ifndef RX3_PAD_WIDGETS_H
#define RX3_PAD_WIDGETS_H
#include "../api/rx3_panel_api.h"
/* Before the picture tables are published, on the rendering thread. */
void pad_native_look(uint8_t *table);
/* The rules beside a title. 1 when the box, or the colour, was changed. */
int pad_beatfx_rule(uint16_t box[4], int xpad);
int pad_title_rule(uint16_t box[4], uint32_t *colour);
void pad_row_paint(void *render, const void *model, uint8_t window,
                   unsigned int deck, const struct rx3_pad_row *row);
void pad_row_clear_press(void);
/* Whether a press on this screen row is the row's to answer. */
int pad_row_covers(const struct rx3_pad_row *row, int y);
/* Watcher thread: a strip's playhead has left the column it was drawn on. */
int pad_row_moved(const struct rx3_pad_row *row);
int pad_row_touch(const struct rx3_pad_row *row, unsigned int deck,
                  int x, unsigned int phase);
#endif
