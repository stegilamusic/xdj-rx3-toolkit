/* SPDX-License-Identifier: MPL-2.0
 * Private light theme state and the player structures it reaches into.
 * Which image table is shown, and the fill adapter, belong to the core's
 * image service; this module supplies the policy and decides when to switch.
 */

#ifndef RX3_THEME_DECL_H
#define RX3_THEME_DECL_H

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

/* The last row of a DECK box: the arrow and the length of a loop. Their pieces
   come out of a reload in sight, with an arrow and "1/128". ui_Deck_Update keeps
   the two pictures it last put there, a pair of 16-bit IDs each, one per deck,
   and hides a piece only when that changes: after a reload it has to believe
   again in the pictures the pieces are made with, and to run once. */
#define THEME_DECK_UPDATE ((unsigned long)0x0028fa1c)
static const uint8_t theme_deck_update_guard[8] = {
    0xf0, 0x4f, 0x2d, 0xe9, 0xdc, 0x30, 0xa0, 0xe3
};
#define THEME_DECK_LOOP_CODE ((unsigned long)0x00290164)
static const uint32_t theme_deck_loop_code[2] = {0xe3061888u, 0xe3401052u};
#define THEME_DECK_LOOP_SIZE ((unsigned long)0x005268a8)
#define THEME_DECK_LOOP_ARROW ((unsigned long)0x005268b0)
#define THEME_DECK_LOOP_SIZE_MADE 0x14b9u
#define THEME_DECK_LOOP_ARROW_MADE 0x14e7u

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

/* ui_CTRL_PLAY_INFO_OnUser: writes the rows of INFO again, its icons and its
   cover, or the largest of the three discs for a track without one. It answers
   to 0 as its second argument, does nothing with INFO closed, and looks at
   what THEME_INFO_CHANGED says: 0x10 that there is something to write, 2 that
   the page is another one, which takes the cover and the moving titles away. */
#define THEME_INFO_UPDATE ((unsigned long)0x002ae2b8)
#define THEME_INFO_CHANGED ((unsigned long)0x0551ab2b)
#define THEME_INFO_WRITE 0x10u
#define THEME_INFO_NEW_PAGE 2u
static const uint8_t theme_info_update_guard[8] = {
    0x30, 0x33, 0x9f, 0xe5, 0x70, 0x40, 0x2d, 0xe9
};
#define THEME_INFO_DISC 0xbc6u

/* The bar beside a list of more than THEME_LIST_SHOWN rows: its window, 0 while
   there is none, and what ui_ListBrowse_RefreshAll works it out from. */
#define THEME_LIST_BAR ((unsigned long)0x02684e78)
#define THEME_LIST_BAR_LITERAL ((unsigned long)0x0029c6ec)
#define THEME_LIST_BAR_CODE ((unsigned long)0x0029bf50)
static const uint8_t theme_list_bar_code[8] = {
    0xa2, 0x0f, 0x60, 0xe2, 0x02, 0x80, 0x80, 0xe2
};
#define THEME_LIST_STATE ((unsigned long)0x0551ab28)
#define THEME_LIST_KEYBOARD (0x28u / 4u)
#define THEME_LIST_ROWS (0x78u / 4u)
#define THEME_LIST_FIRST (0x7cu / 4u)
#define THEME_LIST_SHOWN 12u
#define THEME_LIST_BAR_WIDTH 4u
#define THEME_LIST_BAR_HEIGHT 650u
/* With the keyboard of SEARCH under the list. */
#define THEME_LIST_BAR_SHORT 466u
/* Red in the lowest byte, and at the display's own depth. */
#define THEME_LIST_BAR_GROUND 0xff000000u
#define THEME_LIST_BAR_MARK 0xff122512u
/* DS_GR_SetWindowColor and DS_GR_FillRect. */
#define THEME_WINDOW_COLOUR ((unsigned long)0x001a0680)
static const uint8_t theme_window_colour_guard[8] = {
    0x40, 0x31, 0x9f, 0xe5, 0x30, 0x40, 0x2d, 0xe9
};
#define THEME_WINDOW_FILL ((unsigned long)0x001a245c)
static const uint8_t theme_window_fill_guard[8] = {
    0x30, 0x40, 0x2d, 0xe9, 0x14, 0xd0, 0x4d, 0xe2
};

/* The screen surface of each display layer lies under the windows, and shows
   where they are transparent. DS_HW_ClearScreen fills it with the layer's
   colour, but shows the empty screen at once; the player calls it only at
   start. What it reads: a record of 164 bytes a layer, and the two registers
   DS_HW_Core_Surface_FillRectangle takes its colour and its mode from. Its two
   literals tell whether they are where they are expected. */
#define THEME_CLEAR_SCREEN ((unsigned long)0x001ab900)
static const uint8_t theme_clear_screen_guard[8] = {
    0x70, 0x40, 0x2d, 0xe9, 0x10, 0x00, 0xc0, 0xf2
};
#define THEME_CLEAR_SCREEN_LITERALS ((unsigned long)0x001aba68)
static const uint32_t theme_clear_screen_literals[2] = {0x0245a910u, 0x02458918u};
#define THEME_SCREEN_LAYERS ((unsigned long)0x0245b810)
#define THEME_SCREEN_LAYER_STEP 164u
#define THEME_SCREEN_LAYER_COUNT 2u
#define THEME_SCREEN_LAYER_ACTIVE 0x40000000u
#define THEME_SCREEN_FILL_COLOUR ((unsigned long)0x02459748)
#define THEME_SCREEN_FILL_MODE ((unsigned long)0x02459758)
#define THEME_SCREEN_FILL ((unsigned long)0x001a46dc)
/* DS_HW_SetLayerColor: 3 sets the ground of a layer, and has the whole of it
   put together again from its windows the next time the screen is shown. */
#define THEME_LAYER_COLOUR ((unsigned long)0x001a6958)
#define THEME_LAYER_GROUND 3u
static const uint8_t theme_layer_colour_guard[8] = {
    0xa0, 0x30, 0x9f, 0xe5, 0x03, 0x00, 0x51, 0xe3
};

/* SEARCH. The window of its keyboard goes down to the last row of the screen,
   the others stop ten rows earlier, and the player leaves it open below them:
   those rows stay of the keyboard's grey. ui_CTRL_KEYBOARD_Clear closes it. In
   the first passes after SEARCH the player would open it again. */
#define THEME_SEARCH_VIEW 14
#define THEME_INFO_VIEW 5
#define THEME_KEYBOARD_PASSES 8u
#define THEME_GROUND_PASSES 4u
#define THEME_KEYBOARD_CLEAR ((unsigned long)0x00295244)
static const uint8_t theme_keyboard_clear_guard[8] = {
    0x00, 0x00, 0x50, 0xe3, 0x10, 0x40, 0x2d, 0xe9
};
/* A rule between columns or sections is a fill this thin at most, of a grey
   from here up to the grey of the frames. */
#define THEME_RULE_WIDTH 2u
#define THEME_RULE_LEVEL 64u
#define THEME_FRAME_LEVEL 98u

/* DS_HW_UpdateScreen: puts the changed areas of the windows on the screen
   surface and shows it. Whoever draws calls it, on the player's own drawing
   thread; without it the changed areas add up. */
#define THEME_UPDATE_SCREEN ((unsigned long)0x001a6528)
static const uint8_t theme_update_screen_guard[8] = {
    0xf0, 0x4f, 0x2d, 0xe9, 0xa4, 0x80, 0xa0, 0xe3
};
/* A switch never holds the screen longer than this, whatever happens to it. */
#define THEME_HOLD_LIMIT_US 1000000u

/* Two of the player's ways to a picture that do not go through the one the core
   adapts: ui_com_draw_window_drawimage, for the notices and the start screen,
   and NS_PALRender_DrawImageMark, whose image is at 0x3c of its glyph. The
   small deck strips use the first for the letters of the hot cues, black on
   the colour of each cue: those stay black. */
#define THEME_WINDOW_IMAGE ((unsigned long)0x0018e54c)
static const uint8_t theme_window_image_guard[8] = {
    0xf0, 0x47, 0x2d, 0xe9, 0x00, 0x40, 0xa0, 0xe1
};
#define THEME_CUE_LETTER_FIRST 0x456u
#define THEME_CUE_LETTERS 8u
#define THEME_MARK_IMAGE ((unsigned long)0x001d3070)
static const uint8_t theme_mark_image_guard[8] = {
    0xf0, 0x4f, 0x2d, 0xe9, 0x94, 0xd0, 0x4d, 0xe2
};
#define THEME_MARK_IMAGE_ID 0x3cu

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

/* Light copies of the pictures. The worker maps the arena once, if the player
   keeps the floor free; a page of it is memory only once a copy is in it, and
   below the reserve no copy is added. A tour of every screen takes 7.5 MB. */
#define THEME_ARENA_BYTES (16u * 1024u * 1024u)
#define THEME_ARENA_FLOOR_KB (128u * 1024u)
#define THEME_CONVERT_RESERVE_KB (48u * 1024u)
#define THEME_IMAGE_MAX_PIXELS (2u * 1024u * 1024u)
/* The largest stock picture, 800x480: the one buffer for a picture without a
   copy of its own. */
#define THEME_SPARE_PIXELS (800u * 480u)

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
/* The lightest a ring that stands for a colour may be: 2 to 1 on white. Darker,
 * yellow and orange would both be brown. */
#define THEME_RING_LIGHT 30887u
/* Dim lettering drawn into a picture, and a disabled light button. */
#define THEME_DIM_INK 0x78u
#define THEME_DIM_PANEL 0x90u

/* Channels this close make a grey; up to the second, a tinted neutral, such as
 * the slate of the keyboard; beyond it, a colour.
 */
#define THEME_GREY_SPREAD 12u
#define THEME_COLOUR_SPREAD 0x30u

/* Reading a picture. A grey that covers one part in five is a panel; one in
 * fifty, or this many pixels on a wide key, is lettering rather than its soft
 * edges; a grey that fills this many rows from side to side is a band; a
 * picture whose background is one third see-through has no panel of its own.
 */
#define THEME_PANEL_SHARE 5u
#define THEME_INK_SHARE 50u
#define THEME_INK_PIXELS 48u
#define THEME_BAND_ROWS 4u
#define THEME_FLOATING_SHARE 3u
/* The smallest coloured tag that carries a letter, how many one picture can
 * hold, and the side of a coloured square no letter's stroke contains.
 */
#define THEME_BOX_MIN_WIDTH 10u
#define THEME_BOX_MIN_HEIGHT 8u
#define THEME_BOXES 8u
#define THEME_SHAPE_SIDE 6u
/* The largest picture that is one sign: the point or the plus of a number. */
#define THEME_SIGN_SIDE 12u
#define THEME_RING_SIDE 36u
#define THEME_RING_EDGE 5u
/* The largest icon of a list row. */
#define THEME_ICON_SIDE 48u
#define THEME_PICTURE_WIDTH 1280u
/* Colours of one picture kept converted: a power of two. */
#define THEME_KNOWN_COLOURS 128u

/* The tiles of the category rail that lie on the colour of the drive, the four
 * PLAYLIST banks: with none chosen in rekordbox, and always for an empty bank,
 * that is this navy, a dark ground like the grey of the other tiles.
 */
#define THEME_RAIL_WIDTH 104u
#define THEME_RAIL_HEIGHT 70u
#define THEME_RAIL_NAVY 0x118cu
#define THEME_RAIL_GREY 0x20u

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
/* The style each deck's columns are drawn in; 2 is 3BAND. Its highs are white,
 * and where they cross another band white with a little of its colour: over the
 * mids, over the lows and over both. Next to the ink of the highs alone, those
 * would read as holes on the light ground: ink with a little of the colour.
 */
#define THEME_PANE_STYLE ((unsigned long)0x0327593c)
#define THEME_PANE_STYLE_STEP 0x1e8a0u
#define THEME_PANE_3BAND 2u
#define THEME_PANE_CROSSINGS 3u
static const struct { uint16_t stock, light; } theme_pane_crossing[THEME_PANE_CROSSINGS] = {
    {0xff9au, 0x51a0u}, {0xd6ffu, 0x00ebu}, {0xf75au, 0x30e0u}
};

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
/* The playheads over the small waveform of a list's strips, the white one and
 * the yellow one SLIP adds, each drawn once in a window of its own
 * (ui_Simple_Counter_CreateLineWindow and CreateSliplineWindow): two pixels
 * wide, one from the left. The hook is where each is about to give its window
 * back. Those of the main screen have a black edge on both sides, which over
 * black is not seen; over the light ground it is what makes them out, so here
 * these get one too.
 */
#define THEME_STRIP_HEADS 2u
#define THEME_STRIP_HEAD_ROWS 49u
#define THEME_STRIP_HEAD_EDGE 3u
static const struct { unsigned long address; uint8_t guard[8]; }
theme_strip_head_code[THEME_STRIP_HEADS] __attribute__((unused)) = {
    {0x002b128c, {0x04, 0x40, 0x85, 0xe0, 0xf0, 0x03, 0x94, 0xe5}},
    {0x002b15d8, {0x04, 0x40, 0x85, 0xe0, 0xf8, 0x03, 0x94, 0xe5}}
};
/* In BLUE and RGB (ui_Counter and ui_Simple_Counter FillWaveBuff_New): where
 * each is drawn, about to give its window back.
 */
#define THEME_WHOLE_WAVES 2u
#define THEME_WHOLE_ROWS 37u
static const struct { unsigned long address; uint8_t guard[8]; }
theme_whole_wave_code[THEME_WHOLE_WAVES] __attribute__((unused)) = {
    {0x00287a2c, {0x08, 0x20, 0x9d, 0xe5, 0x02, 0x91, 0x89, 0xe0}},
    {0x002b19b0, {0x08, 0x10, 0x9d, 0xe5, 0xf0, 0x2f, 0x04, 0xe3}}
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
 * The yellow of SLIP is lost there too, on a loop above all, and goes to a
 * deeper gold.
 */
#define THEME_PLAYHEAD_WORDS 4u
static const struct { unsigned long address; uint32_t stock, light; } theme_playhead[]
    __attribute__((unused)) = {
    {0x00250390, 0xe3e02000u, 0xe3a02b3eu}, {0x0025050c, 0x03e0c000u, 0x03a0cb3eu},
    {0x002507e4, 0xe3e0201fu, 0xe3a02b2du}, {0x002503d0, 0xe3e0c01fu, 0xe3a0cb2du}
};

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
