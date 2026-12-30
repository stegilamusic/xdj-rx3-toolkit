/* SPDX-License-Identifier: MPL-2.0 */
#ifndef RX3_TEXT_API_H
#define RX3_TEXT_API_H
#include "rx3_platform.h"

/* Borrowed render-thread context for one native text draw. The native colour
 * is the glyph's stored value; effective_colour is its resolved window colour.
 * A policy returns the native colour to use for this draw only. */
struct rx3_text_draw {
    unsigned int layer;
    uint16_t box[4];
    unsigned int native_colour;
    unsigned int effective_colour;
    unsigned int window_format;
    const uint32_t *palette;
    /* Native visible-list cursor (zero-based), shared by BROWSE and UTILITY. */
    unsigned int selection_index;
    /* Native list state flags, including whether the list owns focus. */
    unsigned int list_flags;
};
/* One solid rectangle of the native screens, as it is painted. The channels are
 * eight bits each. A text drawn on it later carries the same layer. */
struct rx3_text_ground {
    unsigned int layer;
    uint16_t box[4];
    unsigned int red, green, blue;
};
struct rx3_text_policy {
    unsigned int (*colour)(const struct rx3_text_draw *);
    /* Optional. Render thread: what later text will stand on. */
    void (*ground)(const struct rx3_text_ground *);
    /* Optional. The colour of a notice: the boxes over the lists, "Not Loaded.",
       "END". The player writes them itself, each on a ground of its own. */
    unsigned int (*notice)(unsigned int native_colour);
};
struct rx3_text_service {
    /* Render thread at the mode-switch boundary. Queues native text redraw. */
    void (*invalidate)(void);
    /* Only from start(). The core keeps what this registers for the module
       that is starting and releases it when that module stops. */
    /* One policy at a time. Its callback runs on the render thread; no
       allocation, I/O or wait. */
    int (*use_policy)(const struct rx3_text_policy *);
};
extern const struct rx3_text_service rx3_text;
#endif
