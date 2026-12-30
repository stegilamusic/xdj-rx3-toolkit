/* SPDX-License-Identifier: MPL-2.0
 * Light theme policy, private to rx3_theme_module.c. The module decides what
 * is chrome, how pixels convert and when to switch; the core's image service
 * owns both tables and the fill adapter, and its input service owns SHIFT.
 */

#ifndef RX3_THEME_FEATURE_H
#define RX3_THEME_FEATURE_H

static int theme_enabled;
static void (*original_theme_render_pass)(void *manager);
/* Utility paints exactly one blue cell: the chosen row's name, or its value
   while the value is being changed. 0 until a cell has been seen. */
static unsigned int theme_utility_blue_cell;
static unsigned int theme_utility_name_refresh_pending;
/* The mode this module last selected: the core selects dark again when it
   releases the variants, but not the waveform pane. */
static int theme_light_shown;

/* Converted pixels live in one arena the module allocates once and keeps for
 * the life of the process: published records keep pointing into it.
 */
static uint8_t *theme_arena;
static size_t theme_arena_used;
static unsigned long theme_memory_kb;
static int theme_run_conversions(void);
static int theme_requests_pending(void);
static unsigned int theme_render_active;
static uint8_t theme_id_done[(STOCK_IMAGE_COUNT + 7u) / 8u];
static const uint16_t *theme_seen_source[4096];
static const uint16_t *theme_seen_pixels[4096];
static unsigned int theme_seen_count;

static int theme_light_active(void)
{
    return rx3_framework->images->light_active();
}

#include "rx3_theme_pixels.h"
#include "rx3_theme_text.h"
#include "rx3_theme_pane.h"

static int theme_view(void)
{
    return ((int (*)(void))0x001126d0u)();
}

/* UTILITY repaints the row names before the blue cell has followed the cursor,
   so within one pass the cell can lag. Trust it only on the cursor's row;
   elsewhere the name under the cursor is the cell. */
static int theme_utility_selected(const struct rx3_text_draw *draw)
{
    if (draw->box[1] < 11u || draw->box[1] >= 11u + 12u * 52u) return 0;
    unsigned int row = (draw->box[1] - 11u) / 52u;
    unsigned int side = draw->box[0] < 734u ? 1u : 2u;
    unsigned int cell = theme_utility_blue_cell;
    return cell && (cell >> 2) == draw->selection_index ?
        cell == ((row << 2) | side) : side == 1u && draw->selection_index == row;
}

static unsigned int theme_text_remap(const struct rx3_text_draw *draw)
{
    if (!theme_light_active()) return draw->native_colour;
    int selected = theme_view() == 7 ? theme_utility_selected(draw) :
                                       theme_on_field(draw->layer, draw->box);
    return selected ? draw->native_colour : theme_text_ink(draw->native_colour);
}

/* The player paints the ground of a notice as any other fill, so it is light. */
static unsigned int theme_notice(unsigned int native_colour)
{
    return theme_light_active() ? theme_text_ink(native_colour) : native_colour;
}

/* Native list and SOURCE row rectangles carry the live selection colour,
   even when their text models do not change with focus. */
static void theme_text_ground(const struct rx3_text_ground *ground)
{
    const uint16_t *box = ground->box;
    theme_field_painted(ground);
    if (ground->layer != 0x0001u || box[1] >= 12u * 52u ||
        theme_spread(ground->red, ground->green, ground->blue) <= THEME_COLOUR_SPREAD ||
        !((box[0] == 8u && box[2] == 734u) || (box[0] == 735u && box[2] == 1280u)) ||
        theme_view() != 7) return;
    unsigned int cell = (((box[1] + 10u) / 52u) << 2) | (box[0] == 8u ? 1u : 2u);
    if (cell != theme_utility_blue_cell) {
        theme_utility_name_refresh_pending =
            theme_utility_name_row(theme_utility_blue_cell, cell);
        theme_utility_blue_cell = cell;
    }
}
static const struct rx3_text_policy theme_text_policy = {theme_text_remap, theme_text_ground, theme_notice};

/* The core calls this for solid fills while the light table is shown. A fill
 * goes where the same colour goes in a picture, so a label's own piece of
 * panel meets the panel around it. A fill with a colour in it is carrying
 * meaning, a status or a selection, and is left exactly as it is. */
static unsigned int theme_fill(unsigned int colour, unsigned int width, unsigned int height)
{
    (void)width; (void)height;
    unsigned int channel[3] = {
        (colour >> THEME_FILL_RED_SHIFT & 0x1fu) << 3,
        (colour >> THEME_FILL_GREEN_SHIFT & 0x3fu) << 2,
        (colour >> THEME_FILL_BLUE_SHIFT & 0x1fu) << 3
    };
    if (theme_spread(channel[0], channel[1], channel[2]) > THEME_COLOUR_SPREAD) return colour;
    unsigned int level = theme_luma(channel[0], channel[1], channel[2]);
    theme_tone(level, theme_surface(level), channel);
    uint16_t pixel = theme_pack(channel[0], channel[1], channel[2]);
    return (unsigned int)(pixel >> 11) << THEME_FILL_RED_SHIFT |
           (pixel >> 5 & 0x3fu) << THEME_FILL_GREEN_SHIFT |
           (pixel & 0x1fu) << THEME_FILL_BLUE_SHIFT;
}

/* Set when a SHORTCUT press was taken for the combination, so its release is
   taken too. Without it the player sees a key come up that never went down. */
static uint8_t theme_shortcut_swallowed;
/* Set when the combination has been seen and the mode has not been flipped
 * yet. The flip itself does not happen on the key path: that runs inside the
 * player's own input handling, and repainting the whole interface from there
 * is how a key press turns into a dropped frame.
 */
static volatile int theme_toggle_pending;
static uint64_t theme_arena_wait_deadline_us;
static unsigned int theme_refresh_pending;
static unsigned int theme_home_repaint_pending;
static unsigned int theme_utility_repaint_pending;
static int theme_last_text_view = -1;
/* The light theme can start armed rather than active. The player paints its
   own first frame stock, and the display is taken over only once it has:
   switching during that first paint is what leaves half the chrome in one
   theme and half in the other, and it is not recoverable without a toggle. */
static int theme_light_armed;
static uint64_t theme_start_light_not_before_us;
/* The start takes the display light once the pictures drawn so far have their
   light copies, as a switch does. Taken at once, the screen kept dark pieces
   while they were converted a few at a time, about seventeen seconds for the
   four hundred of a start. The wait has an end: a deck short of memory turns
   light all the same. */
#define THEME_START_WAIT_US 5000000u
static uint64_t theme_start_deadline_us;
static int theme_start_ready(void)
{
    uint64_t now = monotonic_enough_us();
    if (!theme_start_deadline_us) theme_start_deadline_us = now + THEME_START_WAIT_US;
    return now >= theme_start_deadline_us || (theme_seen_count && !theme_requests_pending());
}
#include "rx3_theme_utility.h"

/* Watch for SHIFT + SHORTCUT and swallow the SHORTCUT that completes it.
 *
 * Swallowing matters. SHORTCUT on its own is a stock function, and letting it
 * through as well would mean the display mode and whatever that function does
 * both happen on one press. The release is swallowed too, or the player is left
 * believing a key it never saw pressed has just come up.
 */
static int theme_key(const struct rx3_key_event *event)
{
    if (event->key != THEME_KEY_SHORTCUT)
        return 0;
    /* SHIFT is reported per deck, on channels 1 and 2. SHORTCUT belongs to
       the unit and arrives on channel 0, so its own channel never holds the
       modifier. Either deck's SHIFT completes the combination, which is also
       what the hand does: one is pressed on whichever side is free. */
    if (event->operation == THEME_KEY_PRESS && rx3_framework->input->shift_held(RX3_NO_DECK)) {
        theme_shortcut_swallowed = 1u;
        __sync_bool_compare_and_swap(&theme_toggle_pending, 0, 1);
        return 1;
    }
    if ((event->operation & ~1u) == THEME_KEY_RELEASE && theme_shortcut_swallowed) {
        theme_shortcut_swallowed = 0u;
        return 1;
    }
    return 0;
}

/* Make each deck strip repaint its message and backing in the new mode: the
   next native counter update sees a caution ID it has not drawn. */
static void theme_forget_counter_cautions(void)
{
    if (memcmp((const void *)THEME_COUNTER_CAUTION_CACHE,
               theme_counter_caution_cache_guard, 8))
        return;
    volatile uint32_t *ids = (volatile uint32_t *)THEME_COUNTER_CAUTION_IDS;
    ids[0] = 0xffffffffu;
    ids[1] = 0xffffffffu;
}

/* What ui_LIST_BROWSE_Clear does with the window of the lists. */
static void theme_hide_list_window(void)
{
    if (memcmp((const void *)THEME_OBJECT_BY_ID, theme_object_by_id_guard, 8) ||
        memcmp((const void *)THEME_REFRESH_OBJECT, theme_refresh_object_guard, 8)) return;
    void *window = ((void *(*)(void *, unsigned int))THEME_OBJECT_BY_ID)(0, THEME_LIST_WINDOW_ID);
    if (!window || ((const uint8_t *)window)[4] != THEME_WINDOW_TYPE) return;
    void **vtable = *(void ***)window;
    if (!((int (*)(void *))vtable[THEME_OBJECT_SHOWN_SLOT])(window)) return;
    ((int (*)(void *, int))vtable[THEME_OBJECT_SHOW_SLOT])(window, 0);
    ((void (*)(void *, unsigned int))THEME_REFRESH_OBJECT)(0, THEME_LIST_WINDOW_ID);
}

/* With SHORTCUT open, its ground in the new mode. */
static void theme_repaint_shortcut_ground(void)
{
    if (memcmp((const void *)THEME_SHORTCUT_CLEAR, theme_shortcut_clear_guard, 8) ||
        memcmp((const void *)THEME_SHORTCUT_GROUND, theme_shortcut_ground_guard, 8) ||
        *(const uint32_t *)THEME_SHORTCUT_WINDOW_LITERAL != (uint32_t)THEME_SHORTCUT_WINDOW ||
        !*(const uint32_t *)THEME_SHORTCUT_WINDOW) return;
    ((void (*)(void))THEME_SHORTCUT_CLEAR)();
    ((void (*)(void))THEME_SHORTCUT_GROUND)();
}

/* Called at the render-pass boundary, before the native queue is consumed.
   Changing the table from a per-glyph callback mixes two themes in one pass.
   The key and Utility callbacks only publish requests. */
static unsigned int theme_settle_passes;
/* The header drawn with the switch went into the windows the reload then
   replaced: INFO and the clocks beside it are drawn once more after it. */
static unsigned int theme_header_repaint_pending;

/* A few passes after a switch, once the reload has drawn and the windows are
   the new ones. */
static void theme_run_settled(void)
{
    if (!theme_settle_passes || --theme_settle_passes)
        return;
    /* Keyed windows show the screen surface where they are transparent,
       such as the bottom row and the gaps round the deck strips of a list:
       clear it in the new mode first. */
    if (!memcmp((const void *)THEME_CLEAR_SCREEN, theme_clear_screen_guard, 8))
        ((int (*)(void))THEME_CLEAR_SCREEN)();
    if (theme_view() == 1) {
        theme_header_repaint_pending = 1u;
        theme_hide_list_window();
    }
    ((int (*)(void))THEME_DIRTY_WINDOWS)();
}

static void theme_run_pending_toggle(void)
{
    /* An armed start becomes an ordinary toggle request rather than a second
       way of switching. The tab artwork, the image table and the waveform
       palette then move together, through the one path that already does it. */
    int starting_light = 0;
    if (theme_light_armed && !theme_light_active() &&
        monotonic_enough_us() >= theme_start_light_not_before_us && theme_start_ready()) {
        theme_light_armed = 0;
        starting_light = 1;
        __sync_bool_compare_and_swap(&theme_toggle_pending, 0, 1);
        log_line("display mode: the player has painted, taking the display light");
    }
    int request = __atomic_load_n(&theme_toggle_pending, __ATOMIC_SEQ_CST);
    if ((request == 1 || request == 2) && !starting_light &&
        !theme_light_active() && !theme_global_dark && theme_requests_pending()) {
        uint64_t now = monotonic_enough_us();
        if (!theme_arena_wait_deadline_us)
            theme_arena_wait_deadline_us = now + 1000000u;
        /* The watcher allocates after the firmware publishes its image table.
           Give it a bounded chance before falling back to the stock pixels. */
        if (!__atomic_load_n(&theme_arena, __ATOMIC_SEQ_CST) &&
            now < theme_arena_wait_deadline_us)
            return;
    }
    /* During DARK, images drawn on the current screen are converted into the
       dormant LIGHT table. If a DJ switches before that work is complete,
       finish it under the still-dark screen before exposing the light one. */
    if ((request == 1 || request == 2) && !starting_light &&
        !theme_light_active() && !theme_global_dark &&
        __atomic_load_n(&theme_arena, __ATOMIC_SEQ_CST) &&
        __atomic_load_n(&theme_memory_kb, __ATOMIC_SEQ_CST) >= THEME_CONVERT_RESERVE_KB &&
        theme_requests_pending())
        return;
    theme_arena_wait_deadline_us = 0;
    if ((request == 1 || request == 2) &&
        __sync_bool_compare_and_swap(&theme_toggle_pending, request, 3)) {
        /* A request taken while the start is still armed came from the DJ
           (SHIFT + SHORTCUT or Utility): the armed start clears itself before
           it publishes. Their choice wins, or the next switch to dark would
           find the start still armed and go light again on its own. */
        theme_light_armed = 0;
        int light = !theme_light_active();
        rx3_framework->images->select_variant(light);
        theme_light_shown = light;
        rx3_framework->text->invalidate();
        theme_forget_counter_cautions();
        if (!memcmp((const void *)THEME_SIMPLE_COUNTER_CLEAR,
                    theme_simple_counter_clear_guard, 8))
            ((void (*)(void))THEME_SIMPLE_COUNTER_CLEAR)();
        theme_repaint_shortcut_ground();
        theme_settle_passes = THEME_SETTLE_PASSES;
        /* The main screen's ground is painted when the screen is entered and
           never again. Enter it once more, as leaving SHORTCUT does, so the
           ground and the waveform pane edge follow the new mode. */
        if (theme_view() == 1 &&
            !memcmp((const void *)THEME_SHOW_SCREEN, theme_show_screen_guard, 8)) {
            if (!memcmp((const void *)THEME_COUNTER_CLEAR, theme_counter_clear_guard, 8))
                ((void (*)(void))THEME_COUNTER_CLEAR)();
            ((int (*)(unsigned int))THEME_SHOW_SCREEN)(0u);
        }
        theme_pane_apply(light);
        theme_home_repaint_pending = light != 0;
        /* The list refresh below draws the track list. Over UTILITY that is
           the wrong one: the menu's own rows are drawn again instead. */
        theme_refresh_pending = request != 2 && theme_view() != 7;
        theme_utility_repaint_pending = request != 2 && theme_view() == 7;
        if (request == 2 && theme_view() == 7)
            ((int (*)(int))0x0010167c)(1);
        __atomic_store_n(&theme_toggle_pending, 0, __ATOMIC_SEQ_CST);
    }
    if (theme_refresh_pending) {
        theme_refresh_pending = 0;
        ((void (*)(void))0x0018e214)();
        rx3_framework->panels->refresh();
        ((void (*)(void))0x00101aac)();
    }
}

/* These are the native list iterator slots, not resource object IDs. */
#define THEME_LIST_FIRST_SLOT 20u
#define THEME_LIST_NEXT_SLOT 18u
#define THEME_CONTROL_CHILDREN_SLOT 17u
#define THEME_CHILD_REFRESH_LIMIT 64u

static unsigned int theme_queue_children(void *children)
{
    if (!children)
        return 0;
    void **vtable = *(void ***)children;
    void *child = ((void *(*)(void *))vtable[THEME_LIST_FIRST_SLOT])(children);
    void *manager = ((void *(*)(void))GET_HMI_MANAGER)();
    unsigned int count = 0;
    while (child && count < THEME_CHILD_REFRESH_LIMIT) {
        ((void (*)(void *, int, void *))REFRESH_GLYPH)(manager, -1, child);
        count++;
        child = ((void *(*)(void *))vtable[THEME_LIST_NEXT_SLOT])(children);
    }
    return count;
}

static unsigned int theme_refresh_header(void)
{
    void *header = *(void **)THEME_HEADER_CONTROL;
    if (!header || ((const uint8_t *)header)[4] != 0x17u)
        return 0;
    /* The header has visible groups beneath a hidden control. Root traversal
       skips them. Queue the actual children without changing visibility. */
    void **vtable = *(void ***)header;
    return theme_queue_children(
        ((void *(*)(void *))vtable[THEME_CONTROL_CHILDREN_SLOT])(header));
}

/* The menu's rows leave gaps between them and a strip below, which show the
   ground the player painted when the menu opened. Paint it again through a
   copy of the rule between its two columns: same window, the whole menu. */
static void theme_utility_ground(void *menu)
{
    void **vtable = *(void ***)menu;
    void *children = ((void *(*)(void *))vtable[THEME_CONTROL_CHILDREN_SLOT])(menu);
    if (!children)
        return;
    vtable = *(void ***)children;
    void *child = ((void *(*)(void *))vtable[THEME_LIST_FIRST_SLOT])(children);
    for (unsigned int i = 0; child && i < THEME_CHILD_REFRESH_LIMIT; i++) {
        if (((const uint8_t *)child)[4] == THEME_RECTANGLE_TYPE) {
            static const uint16_t box[4] = {0u, 0u, 1280u, THEME_UTILITY_ROWS_HEIGHT};
            uint32_t ground[THEME_RECTANGLE_WORDS];
            memcpy(ground, child, sizeof(ground));
            memcpy((uint8_t *)ground + 0x18u, box, sizeof(box));
            ground[0x28u / 4u] = 0u;
            rx3_framework->screen->draw_rectangle(0, ground);
            return;
        }
        child = ((void *(*)(void *))vtable[THEME_LIST_NEXT_SLOT])(children);
    }
}

/* The UTILITY menu, ground and rows. */
static unsigned int theme_refresh_utility(void)
{
    if (theme_view() != 7 ||
        memcmp((const void *)THEME_UTILITY_ROOT_LITERAL, theme_utility_root_literal_guard, 8))
        return 0;
    void *menu = *(void **)THEME_UTILITY_ROOT_PTR;
    if (!menu || ((const uint8_t *)menu)[4] != 0x17u)
        return 0;
    theme_utility_ground(menu);
    void *manager = ((void *(*)(void))GET_HMI_MANAGER)();
    ((void (*)(void *, int, void *))REFRESH_GLYPH)(manager, -1, menu);
    return 1;
}

static unsigned int theme_refresh_home_child(unsigned int target)
{
    if (theme_view() != 1) return 0;
    void *component = ((void *(*)(void))THEME_COMPONENT_MANAGER)();
    void *winscape = component ?
        ((void *(*)(void *))THEME_ACTIVE_WINSCAPE)(component) : 0;
    if (!winscape) return 0;
    void *children = (uint8_t *)winscape + 0x24u;
    void **vtable = *(void ***)children;
    void *child = ((void *(*)(void *))vtable[THEME_LIST_FIRST_SLOT])(children);
    for (unsigned int i = 0; child && i < 3u; i++) {
        if (i == target) {
            void *manager = ((void *(*)(void))GET_HMI_MANAGER)();
            ((void (*)(void *, int, void *))REFRESH_GLYPH)(manager, -1, child);
            return 1;
        }
        child = ((void *(*)(void *))vtable[THEME_LIST_NEXT_SLOT])(children);
    }
    return 0;
}

static void theme_refresh_text_for_view(void)
{
    int view = theme_view();
    if (view != theme_last_text_view) theme_forget_fields();
    if (view != 7) {
        theme_utility_blue_cell = 0;
        theme_utility_name_refresh_pending = 0;
    }
    if (theme_light_active() && view != theme_last_text_view &&
        (view == 3 || view == 7 || view == 12))
        rx3_framework->text->invalidate();
    theme_last_text_view = view;
}

static unsigned int theme_browse_refresh_due;
static void theme_refresh_utility_name(void *manager)
{
    unsigned int pending = theme_utility_name_refresh_pending;
    theme_utility_name_refresh_pending = 0;
    if (!pending || pending > 12u || !theme_light_active() ||
        theme_view() != 7 ||
        memcmp((const void *)THEME_REFRESH_OBJECT, theme_refresh_object_guard, 8) ||
        memcmp((const void *)THEME_UTILITY_NAME_IDS, theme_utility_name_ids_guard, 8) ||
        memcmp((const void *)THEME_UTILITY_ROOT_LITERAL, theme_utility_root_literal_guard, 8))
        return;
    const uint16_t *names = (const uint16_t *)THEME_UTILITY_NAME_IDS;
    void *root = *(void **)THEME_UTILITY_ROOT_PTR;
    if (!root) return;
    ((void (*)(void *, unsigned int))THEME_REFRESH_OBJECT)(root, names[pending - 1u]);
    original_theme_render_pass(manager);
}
static void hooked_theme_render_pass(void *manager)
{
    if (theme_render_active) { original_theme_render_pass(manager); return; }
    theme_render_active = 1;
    int previous_theme = theme_light_active();
    theme_run_pending_toggle();
    theme_run_settled();
    theme_refresh_text_for_view();
    int converted = theme_run_conversions();
    /* A DARK prewarm publishes only into the dormant LIGHT table. It changes
       no visible pixel, so it must not dirty every native window. */
    int repaint = (converted && (theme_light_active() || theme_global_dark)) ||
                  previous_theme != theme_light_active();
    /* Rail tiles drawn before their conversion was published keep the stock
       pixels: the dirty-window pass does not reach them. Once nothing is left
       to convert, ask BROWSE for one native refresh. */
    if (converted && theme_light_active() &&
        theme_view() == 3) theme_browse_refresh_due = 1u;
    if (theme_browse_refresh_due && !theme_requests_pending()) {
        theme_browse_refresh_due = 0u;
        theme_refresh_pending = 1u;
    }
    if (repaint) ((int (*)(void))THEME_DIRTY_WINDOWS)();
    original_theme_render_pass(manager);
    /* A winscape entry consumes the root queue. Draw the independent header
       groups afterwards, in a second native pass on the same UI thread. */
    if (theme_light_active() &&
        theme_view() == 1 &&
        (theme_home_repaint_pending || repaint)) {
        theme_home_repaint_pending = 0;
        if (theme_refresh_home_child(1u))
            original_theme_render_pass(manager);
        unsigned int queued = theme_refresh_header();
        queued += theme_refresh_home_child(2u);
        if (queued) original_theme_render_pass(manager);
    } else if (repaint && theme_refresh_header()) {
        original_theme_render_pass(manager);
    }
    if (theme_utility_repaint_pending) {
        theme_utility_repaint_pending = 0;
        if (theme_refresh_utility()) original_theme_render_pass(manager);
    }
    if (theme_header_repaint_pending) {
        theme_header_repaint_pending = 0;
        if (theme_refresh_header()) original_theme_render_pass(manager);
    }
    theme_refresh_utility_name(manager);
    theme_render_active = 0;
}

#include "rx3_theme_conversion.h"
static int theme_requests_pending(void)
{
    if (theme_job.source) return 1;
    for (unsigned int i = 0; i < sizeof(theme_requested); i++)
        if (theme_requested[i]) return 1;
    return 0;
}

/* The one letter the module exports chooses the starting mode. The four are
   distinct states rather than one switch: what the deck shows at the first
   frame, and whether it moves afterwards, are separate questions. l starts
   light, d runs the global dark remap, w is light once the player has painted,
   and anything else is dark and switchable from Utility. */
static void theme_read_mode(const char *theme)
{
    theme_global_dark = theme[0] == 'd';
    /* l and w take the same armed toggle at a render boundary; only w waits
       for the player's first paint. l used to log and never switch. */
    theme_light_armed = theme[0] == 'w' || theme[0] == 'l';
    if (theme_global_dark) {
        log_line("global dark theme active (sentinel: " THEME_DARK_SENTINEL ")");
    } else if (theme[0] == 'w') {
        theme_start_light_not_before_us = monotonic_enough_us() + 1000000u;
        log_line("display mode: light, held back until the player has painted once");
    } else if (theme[0] == 'l') {
        theme_start_light_not_before_us = 0u;
        log_line("display mode: light from the first frame");
    } else {
        log_line("display mode: dark to begin with, switch it in Utility");
    }
}

static int theme_starting(void) { return theme_light_armed && !theme_light_active(); }
static const struct rx3_image_policy theme_policy = {theme_remap_image, theme_fill, theme_starting};

static int theme_feature_install(void)
{
    if (!theme_enabled)
        return 0;
    if (memcmp((const void *)THEME_DIRTY_WINDOWS, theme_dirty_windows_guard, 8) ||
        memcmp((const void *)THEME_COMPONENT_MANAGER, theme_component_manager_guard, 8) ||
        memcmp((const void *)THEME_ACTIVE_WINSCAPE, theme_active_winscape_guard, 8)) {
        log_line("light theme: unexpected window invalidation prologue");
        return 0;
    }
    original_theme_render_pass = (void (*)(void *))rx3_hook(
        THEME_RENDER_PASS, theme_render_pass_guard,
        hooked_theme_render_pass, (void **)&original_theme_render_pass);
    if (!original_theme_render_pass)
        return 0;
    if (!rx3_use_image_variants(&theme_policy))
        return 0;
    if (!rx3_use_text_policy(&theme_text_policy))
        return 0;
    /* The fill substitution is the theme; the key only turns it on. So a key
       that cannot be watched leaves a working feature with no switch, which is
       worth saying and is not worth refusing the feature over. */
    if (!rx3_on_key(20u, theme_key))
        log_line("light theme: no live switch, SHIFT+SHORTCUT will not toggle it");
    theme_inks_install();
    theme_pane_install();
    utility_install_theme_row();
    rx3_framework->images->select_variant(0);
    log_line("light theme: solid fills are ready to be replaced");
    return 1;
}

/* The core has taken out the hooks, the image variants, the text policy, the
   key and the Utility row before this runs, and the worker has stopped. */
static void theme_feature_remove(void)
{
    original_theme_render_pass = 0;
    theme_refresh_pending = 0;
    theme_home_repaint_pending = 0;
    theme_header_repaint_pending = 0;
    theme_utility_repaint_pending = 0;
    if (theme_light_shown) {
        rx3_framework->images->select_variant(0);
        theme_pane_apply(0);
        theme_light_shown = 0;
    }
    (void)theme_pane_flat(0);
    theme_inks_remove();
    theme_toggle_pending = 0;
    theme_arena_wait_deadline_us = 0;
}

#endif /* RX3_THEME_FEATURE_H */
