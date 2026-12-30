/* SPDX-License-Identifier: MPL-2.0
 * Private light theme state and the player structures it reaches into.
 * Which image table is shown, and the fill adapter, belong to the core's
 * image service; this module supplies the policy and decides when to switch.
 */

#ifndef RX3_THEME_DECL_H
#define RX3_THEME_DECL_H

/* The global dark remap: the stock chrome taken down rather than inverted. It
   is a mode of its own, not the absence of the light one, and it runs the
   conversion in theme_pixel_dark over the same image table. */
static int theme_global_dark;
/* Its kill switch. The watcher polls for it, so a set that goes wrong can be
   put back to stock without a restart. */
#define THEME_DARK_SENTINEL "/tmp/rx3-theme.off"

/* The fill colour the core's adapter hands over. Three channels in one word:
 * blue at bits 0..4, green at 8..13, red at 16..20. Green carries six bits
 * where the others carry five.
 */
#define THEME_FILL_BLUE_SHIFT  0u
#define THEME_FILL_GREEN_SHIFT 8u
#define THEME_FILL_RED_SHIFT   16u

/* The key that completes SHIFT + SHORTCUT. The core's input service tracks
 * SHIFT per channel, because the player reports it as an ordinary key.
 */
#define THEME_KEY_SHORTCUT 0x0210u
/* Key operations, as the player numbers them. A release arrives as either of
 * the two values above one, which is why the test masks the low bit away.
 */
#define THEME_KEY_PRESS 0u
#define THEME_KEY_RELEASE 2u

/* The first two instructions are position-independent on firmware 1.19/1.20. */
#define THEME_RENDER_PASS ((unsigned long)0x001d48a0)
static const uint8_t theme_render_pass_guard[8] = {
    0x38, 0x40, 0x2d, 0xe9, 0x00, 0x40, 0xa0, 0xe1
};

/* Native window invalidation, called once at a theme transition. */
#define THEME_DIRTY_WINDOWS ((unsigned long)0x001d1144)
static const uint8_t theme_dirty_windows_guard[8] = {
    0xf8, 0x40, 0x2d, 0xe9, 0xcc, 0x40, 0x9f, 0xe5
};

/* ui_Counter_DrawCautionWindow (0x002863f8) repaints a deck strip's message
   ("Not Loaded.") and its filled backing only when the deck's caution ID, state
   or language changes, so a theme switch alone leaves the old backing. The
   guard is its movw/movt loading the cache base 0x00526850; the caution IDs are
   at +8, one word per deck. */
#define THEME_COUNTER_CAUTION_CACHE ((unsigned long)0x00286420)
static const uint8_t theme_counter_caution_cache_guard[8] = {
    0x50, 0x28, 0x06, 0xe3, 0x52, 0x20, 0x40, 0xe3
};
#define THEME_COUNTER_CAUTION_IDS ((unsigned long)0x00526858)

/* A deck strip's line, the frame of the deck in use and the margins round them
   are windows of their own, painted once when they are made.
   ui_CTRL_COUNTER_Clear destroys all of the main screen's: the player calls it
   when a list opens, and makes them again when the main screen is back. */
#define THEME_COUNTER_CLEAR ((unsigned long)0x0028e858)
static const uint8_t theme_counter_clear_guard[8] = {
    0xf8, 0x40, 0x2d, 0xe9, 0x30, 0x42, 0x9f, 0xe5
};

/* The window of the lists, 1280x659, is opaque and lies over the top of the
   deck strips. ui_LIST_BROWSE_Clear hides it when a list closes. Entering the
   main screen shows it again, empty, over the line and the frame. */
#define THEME_LIST_WINDOW_ID 0x0b12u
#define THEME_OBJECT_BY_ID ((unsigned long)0x0018dae8)
static const uint8_t theme_object_by_id_guard[8] = {
    0x00, 0x30, 0x50, 0xe2, 0x10, 0x40, 0x2d, 0xe9
};
#define THEME_WINDOW_TYPE 0x14u
#define THEME_OBJECT_SHOWN_SLOT 4u
#define THEME_OBJECT_SHOW_SLOT 5u

/* ui_com_draw_ShowScreen: activates a winscape by ID (0 is the main screen,
   what the start screen hands over to). Entering a winscape reloads its
   resources, which recreates and clears every window it owns. */
#define THEME_SHOW_SCREEN ((unsigned long)0x0018e024)
static const uint8_t theme_show_screen_guard[8] = {
    0x10, 0x40, 0x2d, 0xe9, 0x00, 0x40, 0xa0, 0xe1
};

/* ui_CTRL_SIMPLE_COUNTER_Clear: the same for the small deck strips of a list.
   They can survive a HOME winscape reload: the 400x60 caution boxes and five
   margin windows (IDs 227..231, y709..789) then cover the newly painted HOME. */
#define THEME_SIMPLE_COUNTER_CLEAR ((unsigned long)0x002b5780)
static const uint8_t theme_simple_counter_clear_guard[8] = {
    0xf8, 0x45, 0x2d, 0xe9, 0x4c, 0x42, 0x9f, 0xe5
};

/* SHORTCUT's ground, a window of 1280x661 painted when the screen opens.
   ui_CTRL_SHORTCUT_Clear destroys it and ui_CTRL_SHORTCUT_rectBG makes it. */
#define THEME_SHORTCUT_CLEAR ((unsigned long)0x002aeaf4)
static const uint8_t theme_shortcut_clear_guard[8] = {
    0x10, 0x40, 0x2d, 0xe9, 0x18, 0x40, 0x9f, 0xe5
};
#define THEME_SHORTCUT_GROUND ((unsigned long)0x002aeb3c)
static const uint8_t theme_shortcut_ground_guard[8] = {
    0xf0, 0x41, 0x2d, 0xe9, 0x48, 0xd0, 0x4d, 0xe2
};
#define THEME_SHORTCUT_WINDOW ((unsigned long)0x02684fe4)
#define THEME_SHORTCUT_WINDOW_LITERAL ((unsigned long)0x002aeb18)

/* DS_HW_ClearScreen: fills the screen surface of each display layer with the
   layer's colour. The player calls it once, when it sets the resolution at
   start; keyed windows show that surface wherever they are transparent. */
#define THEME_CLEAR_SCREEN ((unsigned long)0x001ab900)
static const uint8_t theme_clear_screen_guard[8] = {
    0x70, 0x40, 0x2d, 0xe9, 0x10, 0x00, 0xc0, 0xf2
};

/* Render passes between a switch and what follows it: by then the reload has
   drawn and the windows are the new ones. */
#define THEME_SETTLE_PASSES 3u

#define THEME_COMPONENT_MANAGER ((unsigned long)0x001d0a30)
static const uint8_t theme_component_manager_guard[8] = {
    0x10, 0x40, 0x2d, 0xe9, 0x20, 0x40, 0x9f, 0xe5
};
#define THEME_ACTIVE_WINSCAPE ((unsigned long)0x001cc510)
static const uint8_t theme_active_winscape_guard[8] = {
    0x20, 0x00, 0x90, 0xe5, 0x1e, 0xff, 0x2f, 0xe1
};

/* ui_com_draw_RefreshObject queues a single native control for repaint.
   ui_Utility_SetText (0x002952e8) uses this row-name ID table; its first
   twelve entries are the names currently visible in UTILITY. */
#define THEME_REFRESH_OBJECT ((unsigned long)0x0018e1a0)
static const uint8_t theme_refresh_object_guard[8] = {
    0x70, 0x40, 0x2d, 0xe9, 0x00, 0x40, 0xa0, 0xe1
};
#define THEME_UTILITY_NAME_IDS ((unsigned long)0x004c97e8)
static const uint8_t theme_utility_name_ids_guard[8] = {
    0x8c, 0x00, 0x87, 0x00, 0x82, 0x00, 0x7d, 0x00
};
/* ui_Utility_SetText passes this control root to GetObjectByID, rather than
   searching the active winscape root. */
#define THEME_UTILITY_ROOT_LITERAL ((unsigned long)0x00295524)
static const uint8_t theme_utility_root_literal_guard[8] = {
    0x10, 0x46, 0x68, 0x02, 0xb8, 0x97, 0x4c, 0x00
};
#define THEME_UTILITY_ROOT_PTR ((unsigned long)0x02684610)
/* The menu's own area under the title, and a native solid rectangle record. */
#define THEME_UTILITY_ROWS_HEIGHT 659u
#define THEME_RECTANGLE_TYPE 3u
#define THEME_RECTANGLE_WORDS 13u

/* Magenta. The player writes every other value to the framebuffer and skips
 * this one, so it is transparency and never a colour. Converting it would
 * punch a hole in whatever image it belongs to.
 *
 * The same value is in tools/rx3_logo/container.py, which writes containers
 * this reads; the logo module's guard compares the two.
 */
#define COLOUR_KEY 0xf81fu

/* The renderer allocates once after checking free memory, then stops growing
   the arena. Allocation failure disables further image conversion. */
#define THEME_ARENA_BYTES (10u * 1024u * 1024u)
#define THEME_ARENA_FLOOR_KB (128u * 1024u)
#define THEME_CONVERT_RESERVE_KB (48u * 1024u)
#define THEME_IMAGE_MAX_BYTES (4u * 1024u * 1024u)

/* Direct colour, no palette. Only these are converted: a paletted bitmap needs
 * its palette converted instead, and that is shared between images.
 */
#define THEME_FORMAT_RGB565 1u
#define THEME_FORMAT_RGB565_KEYED 2u

/* The light interface, as lightness. Black is the ground everything sits on;
 * the dark greys the player builds its panels from rise from it to white; its
 * highlights step down from THEME_HIGHLIGHT; anything brighter is ink and is
 * inverted, white coming out black and black coming out THEME_GROUND.
 */
#define THEME_GROUND 0xdcu
#define THEME_SURFACE_TOP 0x40u
#define THEME_HIGHLIGHT_TOP 0x78u
#define THEME_HIGHLIGHT 0xd8u
/* Neutral ink is never lighter than this: 4.4 to 1 on the ground. */
#define THEME_INK_LIGHTEST 0x60u
/* Coloured ink is never lighter than this, as a sum of weighted squares: a
 * little over 4.5 to 1 on the ground.
 */
#define THEME_INK_LIGHT 7712u
/* Dim lettering drawn into a picture, and a disabled light button. */
#define THEME_DIM_INK 0x78u
#define THEME_DIM_PANEL 0x90u

/* Channels this close make a grey; up to the second, a tinted neutral, such as
 * the slate of the keyboard; beyond it, a colour.
 */
#define THEME_GREY_SPREAD 12u
#define THEME_COLOUR_SPREAD 0x30u

/* Reading a picture. A grey that covers one part in five is a panel; one in
 * fifty is lettering rather than its soft edges; a picture whose background is
 * one third see-through has no panel of its own.
 */
#define THEME_PANEL_SHARE 5u
#define THEME_INK_SHARE 50u
#define THEME_FLOATING_SHARE 3u
/* The smallest coloured tag that carries a letter, how many one picture can
 * hold, and the side of a coloured square no letter's stroke contains.
 */
#define THEME_BOX_MIN_WIDTH 10u
#define THEME_BOX_MIN_HEIGHT 8u
#define THEME_BOXES 8u
#define THEME_SHAPE_SIDE 6u
/* The largest icon of a list row. */
#define THEME_ICON_SIDE 48u
#define THEME_PICTURE_WIDTH 1280u

/* The dark conversion is decided on a tighter spread than anything above: a
   pixel is taken down only if it is already grey. */
#define THEME_DARK_SPREAD 0x17u
/* One multiplier for all three channels, each shifted to land in its own
   field. It works out at roughly a third of the original brightness. */
#define THEME_DARK_SCALE 0x2ccd1u

/* Weights summing to 256, so the luma is a shift rather than a division. */
#define THEME_LUMA_RED 0x36u
#define THEME_LUMA_GREEN 0xb7u
#define THEME_LUMA_BLUE 0x13u

/* Native text names its colour by style. GS_DEFAULT_Gamma_argb16 takes the
 * style from the second byte of the colour word and a variant from the first,
 * 0 or 4, and reads three shades of it from one table: the two soft edges of a
 * letter, then its body. Style 0 is white. The table has thirty styles; a word
 * can point 2299 entries into it. The function finds it through one literal.
 */
#define THEME_INK_TABLE ((unsigned long)0x00442ee8)
#define THEME_INK_LITERAL ((unsigned long)0x001a2fac)
#define THEME_INK_WORDS 2300u
#define THEME_INK_STYLES 30u
#define THEME_INK_VARIANT 4u
/* Where the light copy of style 0 goes, past every stock one. */
#define THEME_INK_FIRST 32u
/* The stock black on light, for a player whose table is not this one. */
#define THEME_INK_FALLBACK 0x0c04u
/* Between the ground and the panels: what a letter's edges fade into. A pixel
 * of zero is see-through, so black is one step above it.
 */
#define THEME_INK_GROUND 0xe6u
#define THEME_INK_BLACK 8u

/* The waveform pane (ui_PLAYMODE_Set). It is painted afresh for every frame:
 * the whole buffer is cleared, each column is drawn upwards from the middle
 * line, its beat ticks go on top, and the upper half is then mirrored.
 *
 * THEME_PANE_CLEAR is where the clear begins, with the buffer in r0; the clear
 * itself ends at THEME_PANE_CLEARED. Every path that has drawn the columns, of
 * either deck and any style, passes THEME_PANE_DRAWN before it mirrors them.
 */
#define THEME_PANE_CLEAR ((unsigned long)0x0024fed0)
static const uint8_t theme_pane_clear_guard[8] __attribute__((unused)) = {
    0x00, 0x10, 0xa0, 0xe3, 0x20, 0x26, 0x01, 0xe3
};
#define THEME_PANE_CLEARED ((unsigned long)0x0024fee0)
#define THEME_PANE_DRAWN ((unsigned long)0x002501cc)
static const uint8_t theme_pane_drawn_guard[8] __attribute__((unused)) = {
    0x14, 0x70, 0x9d, 0xe5, 0x00, 0x00, 0x57, 0xe3
};
/* BLUE and RGB columns end in a shade, brightest at the bars. The branch that
 * goes to it goes to the end of the routine instead, so what the clear left
 * there stays: one colour behind the wave, in either mode. 3BAND has no shade.
 */
#define THEME_PANE_SHADE_BLUE ((unsigned long)0x0024d920)
#define THEME_PANE_SHADE_RGB ((unsigned long)0x0024d4e4)
#define THEME_PANE_SHADE_DRAWN 0x0a00002cu
#define THEME_PANE_SHADE_NONE 0x0afffffbu
#define THEME_PANE_BUFFER ((unsigned long)0x02498cc8)
#define THEME_PANE_STRIDE 892u
#define THEME_PANE_ROWS 222u
#define THEME_PANE_HALF 111u
/* #dcdcdc, THEME_GROUND, as the pane holds it. */
#define THEME_PANE_GROUND 0xdefbu
/* Four strips hold the cue marks, one above and one below each deck; every
 * pixel of theirs that is not zero is laid over the pane. A hole this narrow in
 * a mark is part of a letter.
 */
#define THEME_PANE_MARKS ((unsigned long)0x02498cd0)
#define THEME_PANE_MARK_STRIPS 4u
#define THEME_PANE_MARK_ROWS 20u
#define THEME_PANE_MARK_HOLE 9u
#define THEME_PANE_MARK_INK 0x0841u
/* The dim orange above a marked stretch, and its light counterpart. */
#define THEME_PANE_MARKED 0x6160u
#define THEME_PANE_MARKED_LIGHT 0xee32u

/* The same 3BAND waveform, small: the deck's whole track (ui_Counter and
 * ui_Simple_Counter FillWaveBuff_3Band) loads its white in two instructions,
 * once for the part already played and once for the rest. Zero is a hole in
 * these windows, so their ink is not zero.
 */
#define THEME_SMALL_WAVE_WORDS 4u
static const struct { unsigned long address; uint32_t white, ink; } theme_small_wave[]
    __attribute__((unused)) = {
    {0x00287320, 0xe30f0fffu, 0xe3000841u}, {0x0028759c, 0xe3e00000u, 0xe3000841u},
    {0x002b0c28, 0xe30f0fffu, 0xe3000841u}, {0x002b0e94, 0xe3e02000u, 0xe3002841u}
};
/* And a track's preview in the list (ui_ListBrowse_DrawPreviewWave): where it
 * is about to be copied into its window, from r8, r5 by r6 pixels.
 */
#define THEME_PREVIEW_COPY ((unsigned long)0x00298410)
static const uint8_t theme_preview_guard[8] __attribute__((unused)) = {
    0x96, 0x05, 0x02, 0xe0, 0x68, 0x30, 0x9d, 0xe5
};
#define THEME_PREVIEW_PIXELS (256u * 50u)
/* One window a row, there while the list shows a preview in it, and
 * ui_ListBrowse_SetPreviewWaveLine, which paints one again.
 */
#define THEME_PREVIEW_WINDOWS ((unsigned long)0x02684708)
#define THEME_PREVIEW_WINDOW_STEP 28u
#define THEME_PREVIEW_ROWS 12u
#define THEME_PREVIEW_PAINT ((unsigned long)0x00298610)

/* The playhead is white, red or yellow by what the deck is doing. White is
 * lost on the light ground, so the two instructions that load it load the
 * stock red instead: `mvn r2, #0` for deck 1 and `mvneq r12, #0` for deck 2.
 */
#define THEME_PLAYHEAD_ONE ((unsigned long)0x00250390)
#define THEME_PLAYHEAD_ONE_WHITE 0xe3e02000u
#define THEME_PLAYHEAD_ONE_RED 0xe3a02b3eu
#define THEME_PLAYHEAD_TWO ((unsigned long)0x0025050c)
#define THEME_PLAYHEAD_TWO_WHITE 0x03e0c000u
#define THEME_PLAYHEAD_TWO_RED 0x03a0cb3eu

/* Asks the player to draw one deck again, so the pane picks the change up
 * without waiting for the next track.
 */
#define REFRESH_DECK ((unsigned long)0x001856fc)

#define THEME_HEADER_CONTROL ((unsigned long)0x02684400)
/* Queue one glyph for repaint, from the render thread. */
#define GET_HMI_MANAGER ((unsigned long)0x001d09b4)
#define REFRESH_GLYPH   ((unsigned long)0x001d07b0)
/* Stock records the conversion may be asked for. */
#define STOCK_IMAGE_COUNT RX3_NATIVE_IMAGE_COUNT

#endif /* RX3_THEME_DECL_H */
