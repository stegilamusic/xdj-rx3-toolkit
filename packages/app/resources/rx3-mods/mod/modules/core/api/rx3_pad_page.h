/* SPDX-License-Identifier: MPL-2.0
 *
 * A panel that also takes a deck's eight pads. SHIFT and a pad mode key open it
 * and give it the pads of that deck. Underneath, the player is on the first page
 * of that mode: that brings the lights, and the page STATUS shows once the panel
 * closes. The pads are the panel's while it is up and the player's again without
 * it, so they never do what the screen does not show.
 */
#ifndef RX3_PAD_PAGE_H
#define RX3_PAD_PAGE_H
#include "rx3_input_api.h"
#include "rx3_panel_api.h"

struct rx3_pad_page {
    unsigned int panel, mode;           /* the panel, and the key: mode as in rx3_mode_event */
    volatile unsigned int up;           /* the panel is on screen */
    volatile unsigned int held[2];      /* it has this deck's pads */
    volatile unsigned int captured[2];  /* pads whose release is still its own */
};

static inline int rx3_pad_page_holds(const struct rx3_pad_page *page, unsigned int deck)
{
    return deck < 2u && __atomic_load_n(&page->held[deck], __ATOMIC_SEQ_CST);
}

static inline int rx3_pad_page_shown(const struct rx3_pad_page *page, unsigned int pad_mode,
                                     unsigned int pad_page)
{
    return pad_mode == page->mode && !pad_page;
}

/* From the row's activate(). Opened by touch, the panel leaves the pads alone. */
static inline void rx3_pad_page_activate(struct rx3_pad_page *page, unsigned int active)
{
    __atomic_store_n(&page->up, active, __ATOMIC_SEQ_CST);
    for (unsigned int deck = 0; deck < 2u && !active; deck++)
        __atomic_store_n(&page->held[deck], 0u, __ATOMIC_SEQ_CST);
}

/* The answer to a pad mode key. Any other press gives this deck's pads back,
   and closes the panel unless the other deck still plays from it. On a deck
   already in that mode the player would turn to its second page: it does not
   see a press that only swaps its own page and the panel. */
static inline unsigned int rx3_pad_page_key(struct rx3_pad_page *page,
                                            const struct rx3_panel_service *panels,
                                            const struct rx3_mode_event *event)
{
    if (event->deck >= 2u) return 0u;
    unsigned int own = event->mode == page->mode, wanted = own && event->shift;
    if (wanted && !__atomic_load_n(&page->up, __ATOMIC_SEQ_CST) && !panels->open(page->panel)) return 0u;
    unsigned int had = __atomic_exchange_n(&page->held[event->deck], wanted, __ATOMIC_SEQ_CST);
    unsigned int answer = wanted || rx3_pad_page_holds(page, event->deck ^ 1u) ? RX3_MODE_KEEP_PANEL : 0u;
    if (own && (wanted || had) && rx3_pad_page_shown(page, event->pad_mode, event->pad_page))
        answer |= RX3_MODE_TAKEN;
    return answer;
}

/* The pad a press lands on, 0 to 7. RX3_PAD_PAGE_TAKEN is an event of the panel
   with nothing to do, RX3_PAD_PAGE_FREE one of the player. A captured press also
   takes its release, so the player never sees half of a gesture. */
#define RX3_PAD_PAGE_FREE  (-1)
#define RX3_PAD_PAGE_TAKEN (-2)
static inline int rx3_pad_page_press(struct rx3_pad_page *page, const struct rx3_pad_event *event)
{
    if (event->code < 0x4117u || event->code > 0x411eu || event->deck >= 2u) return RX3_PAD_PAGE_FREE;
    unsigned int pad = event->code - 0x4117u, bit = 1u << pad;
    if (!event->operation && rx3_pad_page_holds(page, event->deck) &&
        rx3_pad_page_shown(page, event->pad_mode, event->pad_page)) {
        __atomic_fetch_or(&page->captured[event->deck], bit, __ATOMIC_SEQ_CST);
        return (int)pad;
    }
    if (!(__atomic_load_n(&page->captured[event->deck], __ATOMIC_SEQ_CST) & bit)) return RX3_PAD_PAGE_FREE;
    if (event->operation == 2u || event->operation == 3u)
        __atomic_fetch_and(&page->captured[event->deck], ~bit, __ATOMIC_SEQ_CST);
    return RX3_PAD_PAGE_TAKEN;
}
#endif
