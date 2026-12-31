/* SPDX-License-Identifier: MPL-2.0 */
/* The DECK 1 and DECK 2 boxes on the left of the main screen: rx3_deck_box.c. */
#ifndef RX3_DECK_BOX_H
#define RX3_DECK_BOX_H
#include "../api/rx3_platform.h"
/* Startup thread. 0 leaves both boxes as the player draws them. */
int rx3_deck_box_install(void);
int rx3_deck_box_remove(void);
/* The line under DECK 1 or DECK 2. 1 when its colour was changed. */
int rx3_deck_box_line(uint16_t layer, const uint16_t box[4], uint32_t *colour);
/* A row has just been painted: 1 with the box and the colour of the line that
   lies on it, to paint again. */
int rx3_deck_box_row(uint16_t layer, uint16_t box[4], uint32_t *colour);
#endif
