/* SPDX-License-Identifier: MPL-2.0
 * Light theme policy, private to rx3_theme_module.c. The module decides what
 * is chrome, how pixels convert and when to switch; the core's image service
 * owns both tables and the fill adapter, and its input service owns SHIFT.
 */

#ifndef RX3_THEME_FEATURE_H
#define RX3_THEME_FEATURE_H

static int theme_enabled;
/* The drive asks for the player's own dark interface and no switch. Only the
   plain ground behind the waveform is this module's then. */
static int theme_dark_only;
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
static unsigned int theme_render_active;
/* Set by the first stock picture the player draws. */
static int theme_player_drew;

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
 * meaning, a status or a selection, and is left exactly as it is. A thin rule
 * goes where the frames go: as a surface it would be lost on the ground. */
static unsigned int theme_fill(unsigned int colour, unsigned int width, unsigned int height)
{
    unsigned int channel[3] = {
        (colour >> THEME_FILL_RED_SHIFT & 0x1fu) << 3,
        (colour >> THEME_FILL_GREEN_SHIFT & 0x3fu) << 2,
        (colour >> THEME_FILL_BLUE_SHIFT & 0x1fu) << 3
    };
    if (theme_spread(channel[0], channel[1], channel[2]) > THEME_COLOUR_SPREAD) return colour;
    unsigned int level = theme_luma(channel[0], channel[1], channel[2]);
    if ((width <= THEME_RULE_WIDTH || height <= THEME_RULE_WIDTH) &&
        level >= THEME_RULE_LEVEL && level < THEME_FRAME_LEVEL) level = THEME_FRAME_LEVEL;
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
#include "rx3_theme_utility.h"
#include "rx3_theme_conversion.h"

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

static void theme_refresh_deck_loop(void)
{
    if (memcmp((const void *)THEME_DECK_LOOP_CODE, theme_deck_loop_code, 8) ||
        memcmp((const void *)THEME_DECK_UPDATE, theme_deck_update_guard, 8)) return;
    for (unsigned int deck = 0; deck < 2u; deck++) {
        ((volatile uint16_t *)THEME_DECK_LOOP_SIZE)[deck] = THEME_DECK_LOOP_SIZE_MADE;
        ((volatile uint16_t *)THEME_DECK_LOOP_ARROW)[deck] = THEME_DECK_LOOP_ARROW_MADE;
        ((void (*)(int))THEME_DECK_UPDATE)((int)deck);
    }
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

/* With INFO open, its rows and its cover. */
static void theme_refresh_info(void)
{
    if (memcmp((const void *)THEME_INFO_UPDATE, theme_info_update_guard, 8)) return;
    volatile uint8_t *changed = (volatile uint8_t *)THEME_INFO_CHANGED;
    uint8_t before = *changed;
    theme_picture_drawn(THEME_INFO_DISC);
    *changed = THEME_INFO_WRITE | THEME_INFO_NEW_PAGE;
    ((int (*)(int, int))THEME_INFO_UPDATE)(0, 0);
    *changed = THEME_INFO_WRITE;
    ((int (*)(int, int))THEME_INFO_UPDATE)(0, 0);
    *changed = before;
}

static void theme_fill_bar(void *window, unsigned int y, unsigned int height, uint32_t colour)
{
    ((int (*)(void *, unsigned int, uint32_t))THEME_WINDOW_COLOUR)(window, 1u, colour);
    ((int (*)(void *, int, int, uint32_t))THEME_WINDOW_FILL)(window, 0, (int)y,
                                                             THEME_LIST_BAR_WIDTH | height << 16);
}

/* With a long list open, the bar beside it: a window of its own, which the
   player draws only when it writes the list. Where the mark stands is
   ui_ListBrowse_RefreshAll's own sum. */
static void theme_refresh_list_bar(void)
{
    if (*(const uint32_t *)THEME_LIST_BAR_LITERAL != (uint32_t)THEME_LIST_BAR ||
        memcmp((const void *)THEME_LIST_BAR_CODE, theme_list_bar_code, 8) ||
        memcmp((const void *)THEME_WINDOW_COLOUR, theme_window_colour_guard, 8) ||
        memcmp((const void *)THEME_WINDOW_FILL, theme_window_fill_guard, 8)) return;
    void *window = *(void **)THEME_LIST_BAR;
    const uint32_t *list = (const uint32_t *)THEME_LIST_STATE;
    unsigned int rows = list[THEME_LIST_ROWS], first = list[THEME_LIST_FIRST];
    if (!window || rows <= THEME_LIST_SHOWN) return;
    unsigned int hidden = rows - THEME_LIST_SHOWN;
    if (first > hidden) first = hidden;
    unsigned int top = first * THEME_LIST_BAR_HEIGHT / rows;
    unsigned int height = THEME_LIST_BAR_HEIGHT - hidden * THEME_LIST_BAR_HEIGHT / rows;
    if (!height) {
        height = 1u;
        top = first * (THEME_LIST_BAR_HEIGHT - 5u) / hidden + 1u;
    }
    theme_fill_bar(window, 0u, list[THEME_LIST_KEYBOARD] ? THEME_LIST_BAR_SHORT : THEME_LIST_BAR_HEIGHT,
                   THEME_LIST_BAR_GROUND);
    theme_fill_bar(window, top ? top - 1u : 0u, height, THEME_LIST_BAR_MARK);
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

/* The screen while a switch is under way.
 *
 * A switch takes a few passes: the player makes its windows again, each in its
 * own time, and would show every stage. The screen stays on the last frame of
 * the old mode until the new one is whole, so one follows the other. The
 * windows keep their changed areas meanwhile, and nothing is lost. */
static int (*original_theme_update_screen)(unsigned int layer);
static int theme_screen_held;
static uint64_t theme_held_since_us;
/* The passes a switch takes are over: show it at the end of this one. */
static unsigned int theme_screen_whole;
static unsigned int theme_keyboard_passes;
static unsigned int theme_ground_passes;

static int hooked_theme_update_screen(unsigned int layer)
{
    if (theme_screen_held && monotonic_enough_us() - theme_held_since_us < THEME_HOLD_LIMIT_US)
        return 1;
    theme_screen_held = 0;
    return original_theme_update_screen(layer);
}

static void theme_hold_screen(void)
{
    if (!original_theme_update_screen) return;
    theme_held_since_us = monotonic_enough_us();
    theme_screen_held = 1;
}

/* The ground under the windows in the new mode, as DS_HW_ClearScreen makes it
   but without showing it empty. */
static void theme_repaint_screen_ground(void)
{
    if (memcmp((const void *)THEME_CLEAR_SCREEN, theme_clear_screen_guard, 8) ||
        memcmp((const void *)THEME_CLEAR_SCREEN_LITERALS, theme_clear_screen_literals, 8) ||
        memcmp((const void *)THEME_LAYER_COLOUR, theme_layer_colour_guard, 8)) return;
    for (unsigned int layer = 0; layer < THEME_SCREEN_LAYER_COUNT; layer++) {
        struct {
            uint32_t flags, unused;
            uint16_t width, height;
            uint32_t mode;
        } head;
        uint32_t colour;
        void *surface;
        const uint8_t *record = (const uint8_t *)(THEME_SCREEN_LAYERS + layer * THEME_SCREEN_LAYER_STEP);
        memcpy(&head, record, sizeof(head));
        memcpy(&colour, record + 0x78u, sizeof(colour));
        memcpy(&surface, record + 0x80u, sizeof(surface));
        if (!(head.flags & THEME_SCREEN_LAYER_ACTIVE) || !surface) continue;
        struct {
            int x, y;
            uint16_t width, height;
        } whole = {0, 0, head.width, head.height};
        *(volatile uint32_t *)THEME_SCREEN_FILL_COLOUR = colour;
        *(volatile uint32_t *)THEME_SCREEN_FILL_MODE = head.mode;
        ((int (*)(void *, const void *))THEME_SCREEN_FILL)(surface, &whole);
        ((int (*)(unsigned int, unsigned int, uint32_t))THEME_LAYER_COLOUR)(
            layer, THEME_LAYER_GROUND, colour);
    }
}

/* At the end of a pass: everything of the new mode is drawn. */
static void theme_show_screen(void)
{
    if (!theme_screen_whole) return;
    theme_screen_whole = 0u;
    theme_repaint_screen_ground();
    theme_screen_held = 0;
}

/* A window that goes away leaves on the screen what no other covers. Out of
   SEARCH that is its keyboard, on the last rows, and it closes once the next
   screen lies over it. Into INFO it is the top of the waveforms. */
static void theme_run_leftovers(void)
{
    if (theme_keyboard_passes && !--theme_keyboard_passes) {
        ((void (*)(int))THEME_KEYBOARD_CLEAR)(1);
        theme_ground_passes = THEME_GROUND_PASSES;
    } else if (theme_ground_passes && !--theme_ground_passes && !theme_screen_held)
        theme_repaint_screen_ground();
}

/* A few passes after a switch, once the reload has drawn and the windows are
   the new ones. */
static void theme_run_settled(void)
{
    if (!theme_settle_passes || --theme_settle_passes)
        return;
    theme_screen_whole = 1u;
    int view = theme_view();
    if (view == 1 || view == THEME_INFO_VIEW) theme_refresh_deck_loop();
    if (view == THEME_INFO_VIEW) theme_refresh_info();
    theme_refresh_list_bar();
    if (view == 1) {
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
    if (theme_light_armed && !theme_light_active() &&
        monotonic_enough_us() >= theme_start_light_not_before_us && theme_player_drew &&
        rx3_framework->images->variants_ready()) {
        theme_light_armed = 0;
        __sync_bool_compare_and_swap(&theme_toggle_pending, 0, 1);
        log_line("display mode: the player has painted, taking the display light");
    }
    int request = __atomic_load_n(&theme_toggle_pending, __ATOMIC_SEQ_CST);
    if ((request == 1 || request == 2) &&
        __sync_bool_compare_and_swap(&theme_toggle_pending, request, 3)) {
        /* A request taken while the start is still armed came from the DJ
           (SHIFT + SHORTCUT or Utility): the armed start clears itself before
           it publishes. Their choice wins, or the next switch to dark would
           find the start still armed and go light again on its own. */
        theme_light_armed = 0;
        int light = !theme_light_active();
        theme_hold_screen();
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
        int main_screen = theme_view() == 1 &&
            !memcmp((const void *)THEME_SHOW_SCREEN, theme_show_screen_guard, 8);
        if ((main_screen || theme_view() == THEME_INFO_VIEW) &&
            !memcmp((const void *)THEME_COUNTER_CLEAR, theme_counter_clear_guard, 8))
            ((void (*)(void))THEME_COUNTER_CLEAR)();
        if (main_screen)
            ((int (*)(unsigned int))THEME_SHOW_SCREEN)(0u);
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
    if (view != theme_last_text_view) {
        theme_forget_fields();
        if (view == THEME_INFO_VIEW) theme_ground_passes = THEME_GROUND_PASSES;
    }
    if (view == THEME_SEARCH_VIEW)
        theme_keyboard_passes = 0;
    else if (theme_last_text_view == THEME_SEARCH_VIEW &&
             !memcmp((const void *)THEME_KEYBOARD_CLEAR, theme_keyboard_clear_guard, 8))
        theme_keyboard_passes = THEME_KEYBOARD_PASSES;
    if (view != 7) {
        theme_utility_blue_cell = 0;
        theme_utility_name_refresh_pending = 0;
    }
    if (theme_light_active() && view != theme_last_text_view &&
        (view == 3 || view == 7 || view == 12))
        rx3_framework->text->invalidate();
    theme_last_text_view = view;
}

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
    theme_show_discs();
    int previous_theme = theme_light_active();
    theme_run_pending_toggle();
    theme_run_settled();
    theme_refresh_text_for_view();
    int repaint = previous_theme != theme_light_active();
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
    theme_run_leftovers();
    theme_show_screen();
    theme_render_active = 0;
}

/* The player's other two ways to a stock picture, converted like the first. */
static void (*original_theme_window_image)(void *, int, int, unsigned int);
static void hooked_theme_window_image(void *window, int x, int y, unsigned int image)
{
    if (image - THEME_CUE_LETTER_FIRST >= THEME_CUE_LETTERS) theme_picture_drawn(image);
    original_theme_window_image(window, x, y, image);
}
static void (*original_theme_mark_image)(void *, const void *);
static void hooked_theme_mark_image(void *render, const void *glyph)
{
    uint32_t image;
    memcpy(&image, (const uint8_t *)glyph + THEME_MARK_IMAGE_ID, sizeof(image));
    theme_picture_drawn(image);
    original_theme_mark_image(render, glyph);
}

/* The one letter the module exports chooses the starting mode. The four are
   distinct states rather than one switch: what the deck shows at the first
   frame, and whether it moves afterwards, are separate questions. l starts
   light, d is dark and stays dark, w is light once the player has painted, and
   anything else is dark and switchable from Utility. */
static void theme_read_mode(const char *theme)
{
    theme_dark_only = theme[0] == 'd';
    /* l and w take the same armed toggle at a render boundary; only w waits
       for the player's first paint. l used to log and never switch. */
    theme_light_armed = theme[0] == 'w' || theme[0] == 'l';
    if (theme_dark_only) {
        log_line("display mode: dark, and it stays dark");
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
static const struct rx3_image_policy theme_policy = {theme_picture_drawn, theme_fill, theme_starting};

static int theme_feature_install(void)
{
    if (!theme_enabled)
        return 0;
    if (theme_dark_only) {
        (void)theme_pane_flat(1);
        return 1;
    }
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
    if (!rx3_hook(THEME_WINDOW_IMAGE, theme_window_image_guard,
                  (void *)hooked_theme_window_image, (void **)&original_theme_window_image) ||
        !rx3_hook(THEME_MARK_IMAGE, theme_mark_image_guard,
                  (void *)hooked_theme_mark_image, (void **)&original_theme_mark_image))
        log_line("light theme: the pictures of some notices keep their stock colours");
    if (!rx3_hook(THEME_UPDATE_SCREEN, theme_update_screen_guard,
                  (void *)hooked_theme_update_screen, (void **)&original_theme_update_screen))
        log_line("light theme: a switch shows its steps");
    /* The fill substitution is the theme; the key only turns it on. So a key
       that cannot be watched leaves a working feature with no switch, which is
       worth saying and is not worth refusing the feature over. */
    if (!rx3_on_key(20u, theme_key))
        log_line("light theme: no live switch, SHIFT+SHORTCUT will not toggle it");
    theme_want_discs();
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
    original_theme_window_image = 0;
    original_theme_mark_image = 0;
    original_theme_update_screen = 0;
    theme_screen_held = 0;
    theme_screen_whole = 0;
    theme_keyboard_passes = theme_ground_passes = 0;
    theme_settle_passes = 0;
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
}

#endif /* RX3_THEME_FEATURE_H */
