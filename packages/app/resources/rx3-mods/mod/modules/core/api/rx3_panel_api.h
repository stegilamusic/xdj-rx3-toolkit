/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_PANEL_API_H
#define RX3_PANEL_API_H
#include "rx3_platform.h"
/* What a control does when a finger arrives.
 *
 * A stepper is one widget with three touchable parts rather than three
 * controls that happen to sit together, because that is what it is: the ends
 * move a value the middle shows, and the row should not have to be told twice
 * that they belong to each other.
 */
#define RX3_PAD_OUTLINE_BUTTON 6u /* neutral face, semantic outline, fires on release */
#define RX3_PAD_STATUS  5u   /* informational; consumes touch without firing */
#define RX3_PAD_BUTTON  0u   /* fires on release */
#define RX3_PAD_TOGGLE  1u   /* fires on release; is_on lights it */
#define RX3_PAD_STEPPER 2u   /* one widget, three parts: [-] [value] [+] */
#define RX3_PAD_TOGGLE_SLIDER 4u /* tap toggles; hold 350 ms then drag adjusts */
#define RX3_PAD_SLIDER  3u   /* drag, and tap anywhere in the track */

/* A row is laid out inside one deck's half, or once across the screen and
   clipped into each half as it is drawn. */
#define RX3_PAD_SCOPE_DECK   0u
#define RX3_PAD_SCOPE_SCREEN 1u

struct rx3_pad_widget {
    unsigned char kind;
    unsigned char weight;   /* shares of the free width; 0 reads as 1 */
};

/* A row's tab artwork, named as module.sh staged it with stage_panel_asset.
 * The core loads the files and gives them image IDs. Panels 1 and 2 share the
 * two-row strip: `selected` and `none` are the row's own 90x50 half, and
 * `alone_*` the 180x50 strip shown when the other row is absent. Panel 3
 * replaces the STATUS strip: `selected` and `none` are 180x50 strips, and
 * `native_selected` is the strip while native BEAT FX is chosen. */
struct rx3_pad_tabs {
    const char *selected, *none;
    const char *alone_selected, *alone_none;
    const char *native_selected;
};

/* The strip: a row's second look, under a ruled title. With tint() it has a
 * thin outlined button per control and, under each, a lane: the whole track as
 * that control hears it. Without it, it has tiles: the tall neutral cells of
 * BEAT FX, all as wide as each other, with a caption and a note under it. A
 * tile with is_on() is lit. The core owns every size and draws the position;
 * the row supplies what only it knows. A strip is per deck, the whole height of
 * a control answers the finger, and a widget whose kind is RX3_PAD_STATUS is
 * its caption alone. Among toggles and lanes, a RX3_PAD_TOGGLE without a tint is
 * one such tile over both rows.
 */
struct rx3_pad_tint {
    uint32_t wave;                      /* RGB888, the same in both themes */
    uint32_t edge[2], face[2];          /* dark then light: outline and label, lit ground */
};
struct rx3_pad_strip {
    const uint16_t *title;
    const struct rx3_pad_tint *(*tint)(unsigned int deck, unsigned int widget);
    /* A new value whenever peaks() would answer differently, 0 for no lanes. */
    unsigned int (*revision)(unsigned int deck);
    /* Render thread, once per revision and lane width: the loudest point of each
       of `columns` equal slices of the track, 0 to 255. Returns 0 if unknown. */
    int (*peaks)(unsigned int deck, unsigned int widget, uint8_t *out, unsigned int columns);
    /* The slice being played, 0 to columns-1, or -1. Any thread, no waiting. */
    int (*playhead)(unsigned int deck, unsigned int columns);
    /* A tile's, optional: the second line of a part, or null for none. */
    const uint16_t *(*note)(unsigned int deck, unsigned int widget, unsigned int part);
    /* Tiles, optional, for a stepper: its value, and in `range` how far it goes
       either way. An end that has nowhere left to go turns grey. */
    int (*travel)(unsigned int deck, unsigned int widget, int *range);
};

/* One row of controls, declared rather than drawn.
 *
 * Nothing a feature supplies here is a coordinate. The core solves the row,
 * paints it and hit-tests it from the one set of rectangles, which is the
 * point: every panel used to lay its controls out in its draw and then work
 * out what had been touched by repeating the same arithmetic somewhere else,
 * with nothing keeping the two in step.
 */
struct rx3_pad_row {
    unsigned int panel_id;
    struct rx3_pad_tabs tabs;
    unsigned char scope;
    unsigned char count;                    /* declared widgets */
    const struct rx3_pad_widget *widgets;

    /* How many of them this deck shows now. Null means always `count`. A
       stems row is one to four wide by what actually loaded. */
    unsigned int (*live_count)(unsigned int deck);

    /* `part` is 0 for a plain widget, and 0, 1 or 2 for a stepper's
       decrement, value and increment. */
    const uint16_t *(*caption)(unsigned int deck, unsigned int widget,
                               unsigned int part);
    int (*is_on)(unsigned int deck, unsigned int widget, unsigned int part);
    void (*fire)(unsigned int deck, unsigned int widget, unsigned int part);

    /* Sliders, in the feature's own units, so the core owns the only division
       on the path and a feature never converts a coordinate. `committed` is
       set on the release that ends a drag and clear while it is moving. */
    unsigned int (*slider_max)(unsigned int deck, unsigned int widget);
    unsigned int (*slider_get)(unsigned int deck, unsigned int widget);
    void (*slider_set)(unsigned int deck, unsigned int widget,
                       unsigned int value, unsigned int committed);

    int (*needs_refresh)(void);
    /* Optional per-deck presentation; state and actions stay with the client. */
    unsigned int (*kind)(unsigned int deck, unsigned int widget);
    /* Optional RGB565 accent; the renderer converts to native RGB888. */
    uint16_t (*colour)(unsigned int deck, unsigned int widget);
    /* Hybrid controls show a track during a drag and while this returns true. */
    int (*slider_visible)(unsigned int deck, unsigned int widget);
    /* Optional, on the input or render thread: 1 when this row becomes the
       visible panel, 0 whenever the core leaves or bypasses it. Calls with
       0 can repeat. Panel 3 replaces the native STATUS tab. */
    void (*activate)(unsigned int active);
    /* Optional: draw and touch this row as a strip. */
    const struct rx3_pad_strip *strip;
};


/* Descriptors and callbacks have process lifetime. Register at start; the
 * core unregisters at stop. The renderer owns geometry, colours and touch capture.
 * open() queues a request; the render thread applies it.
 */
struct rx3_panel_service {
    /* Only from start(); the row goes when its module stops. */
    int (*register_row)(const struct rx3_pad_row *);
    int (*open)(unsigned int panel_id);
    /* Render thread only: repaint the performance row and tabs now. */
    void (*refresh)(void);
};
extern const struct rx3_panel_service rx3_panels;
#endif
