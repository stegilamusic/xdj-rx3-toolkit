/* SPDX-License-Identifier: MPL-2.0
 * Key Shift implementation of the core feature-panel contract.
 */

#ifndef RX3_KEYSHIFT_PANEL_H
#define RX3_KEYSHIFT_PANEL_H

#include "rx3_keyshift_text.h"

static int keyshift_track_key[2] = {-1, -1};
static unsigned keyshift_metadata_active;
static uint16_t keyshift_labels[2][3][12];
static int keyshift_base_key(unsigned deck)
{
    return deck<2?__atomic_load_n(&keyshift_track_key[deck],__ATOMIC_SEQ_CST):-1;
}
static int keyshift_tempo_semitones(unsigned deck);
static int keyshift_effective_marked(unsigned deck);
/* The analysed key as heard before KEY: moved by the tempo fader when MASTER
 * TEMPO is off (rx3_keyshift_effective.h), the analysed key otherwise. */
static int keyshift_heard_base(unsigned deck)
{
    return rx3_harmonic_shifted(keyshift_base_key(deck),keyshift_tempo_semitones(deck));
}

/* Where a deck sits on the wheel right now, shift included. */
static int keyshift_current_key(unsigned int deck)
{
    if (deck >= 2u) return -1;
    return rx3_harmonic_shifted(keyshift_heard_base(deck),
                               rx3_keyshift_semitones(deck));
}

static struct rx3_harmonic_reference keyshift_reference(unsigned deck)
{
    struct rx3_harmonic_reference ref={-1,-1,0};
    if(deck>1 || !rx3_framework->browse || !rx3_framework->browse->reference)return ref;
    ref=rx3_framework->browse->reference();
    if(ref.deck==(int)deck)ref.key=-1;
    return ref;
}
static int keyshift_sync_compatible(unsigned int deck)
{
    struct rx3_harmonic_reference ref=keyshift_reference(deck);
    return keyshift_sync_enabled && deck<2 && keyshift_sync_harmonic &&
        rx3_harmonic_accepts(ref.key,keyshift_current_key(deck),ref.native_keys,keyshift_match_rules);
}
static int keyshift_match_delta(unsigned int deck)
{
    struct rx3_harmonic_reference ref=keyshift_reference(deck);
    if(!keyshift_sync_enabled || deck>1)return 0;
    return rx3_harmonic_delta(keyshift_heard_base(deck),rx3_keyshift_semitones(deck),
        ref.key,ref.native_keys,keyshift_match_rules,keyshift_sync_range,keyshift_sync_harmonic);
}

static unsigned int keyshift_live_count(unsigned int deck)
{
    /* Only the other deck needs a match/sync slot; MASTER keeps its key stepper. */
    return keyshift_sync_enabled && keyshift_current_key(deck)>=0 &&
        keyshift_current_key(deck^1u)>=0 && keyshift_reference(deck).deck!=(int)deck ? 2u : 1u;
}

static unsigned int keyshift_widget_kind(unsigned int deck, unsigned int widget)
{
    return widget == 0u ? RX3_PAD_STEPPER :
        keyshift_match_delta(deck) ? RX3_PAD_OUTLINE_BUTTON : RX3_PAD_STATUS;
}

/* The three strings the row shows are indexed the way the stepper's parts are:
   decrement, value, increment. keyshift_format_labels already writes them in
   that order, so nothing here has to be rearranged. */
static const uint16_t *keyshift_caption(unsigned int deck, unsigned int widget,
                                        unsigned int part)
{
    if (deck >= 2u || part >= 3u) return keyshift_labels[0][1];
    if (widget == 1u) {
        static const uint16_t empty[]={0};
        if(keyshift_reference(deck).deck==(int)deck)return empty;
        static const uint16_t compatible[]={'K','E','Y',' ','M','A','T','C','H',0};
        static const uint16_t identical[]={'S','A','M','E',' ','K','E','Y',0};
        static const uint16_t unavailable[]={'N','O',' ','S','Y','N','C',0};
        if (keyshift_sync_compatible(deck)) return compatible;
        if (!keyshift_match_delta(deck)) return keyshift_current_key(deck)>=0 &&
            keyshift_current_key(deck)==keyshift_reference(deck).key ? identical : unavailable;
        static const uint16_t sync[]={'K','E','Y',' ','S','Y','N','C',0};
        return sync;
    }
    keyshift_format_labels(keyshift_labels[deck], keyshift_heard_base(deck),
                           rx3_keyshift_semitones(deck),
                           keyshift_effective_marked(deck));
    return keyshift_labels[deck][part];
}

/* The key a part leads to: the next one down or up, the one KEY SYNC offers, or
   for the value the current one. -1 when it leads nowhere or no key is known. */
static int keyshift_part_key(unsigned int deck, unsigned int widget, unsigned int part)
{
    if (deck >= 2u || part >= 3u) return -1;
    int shift = rx3_keyshift_semitones(deck);
    int delta = widget == 1u ? keyshift_match_delta(deck) : part == 0u ? -1 : part == 2u ? 1 : 0;
    if ((widget == 1u && !delta) || shift + delta < -12 || shift + delta > 12) return -1;
    return rx3_harmonic_shifted(keyshift_heard_base(deck), shift + delta);
}

/* Under every action, the key it leads to, and for KEY SYNC the move too;
   under the current key, how far it is from the track's own. */
static const uint16_t *keyshift_note(unsigned int deck, unsigned int widget, unsigned int part)
{
    static uint16_t notes[2][4][12];
    if (deck >= 2u || widget > 1u || part >= 3u) return 0;
    uint16_t *note = notes[deck][widget * 3u + (widget ? 0u : part)], *end;
    int key = keyshift_part_key(deck, widget, part);
    if (!widget && part == 1u) {
        end = keyshift_put_signed(note, rx3_keyshift_semitones(deck));
    } else {
        if (key < 0) return 0;
        end = rx3_key_text(note, key);
        if (keyshift_effective_marked(deck)) *end++ = '~';
        if (widget) {
            *end++ = ' '; *end++ = '(';
            end = keyshift_put_signed(end, keyshift_match_delta(deck));
            *end++ = ')';
        }
    }
    *end = 0;
    return note;
}
static int keyshift_travel(unsigned int deck, unsigned int widget, int *range)
{
    *range = widget == 0u ? 12 : 0;
    return rx3_keyshift_semitones(deck);
}

static unsigned int keyshift_refresh_pending;
static void keyshift_publish_key(unsigned deck,int key)
{
    if(deck>1)return;
    __atomic_store_n(&keyshift_track_key[deck],key,__ATOMIC_SEQ_CST);
    if(rx3_framework->browse && rx3_framework->browse->deck_key)
        rx3_framework->browse->deck_key(deck,keyshift_heard_base(deck),rx3_keyshift_semitones(deck));
    __atomic_store_n(&keyshift_refresh_pending,1u,__ATOMIC_SEQ_CST);
}
static int keyshift_needs_refresh(void)
{
    static struct rx3_harmonic_reference previous={-1,-1,0};
    struct rx3_harmonic_reference current={-1,-1,0};
    if(rx3_framework->browse && rx3_framework->browse->reference)current=rx3_framework->browse->reference();
    int changed=current.deck!=previous.deck || current.key!=previous.key || current.native_keys!=previous.native_keys;
    previous=current;
    return (__atomic_exchange_n(&keyshift_refresh_pending, 0u, __ATOMIC_SEQ_CST) != 0u) || changed;
}
static void keyshift_capture_text(const struct rx3_text_observation *observation)
{
    if(keyshift_metadata_active)return;
    const uint16_t *box=observation->box;
    int deck=keyshift_text_deck(observation->layer,box[0],box[1],box[2],box[3]);
    if (deck<0) return;
    int key=keyshift_key_from_glyph_text(observation->text,observation->length);
    if (key==keyshift_base_key(deck)) return;
    keyshift_publish_key((unsigned)deck,key);
}

/* The key the deck plays in is always lit, like the effect that is selected in
   BEAT FX; the fourth tile is when the two decks mix. */
static int keyshift_is_on(unsigned int deck, unsigned int widget,
                          unsigned int part)
{
    return widget == 1u ? keyshift_sync_compatible(deck) : part == 1u;
}

static void keyshift_fire(unsigned int deck, unsigned int widget,
                          unsigned int part)
{
    if (deck >= 2u) return;
    if (widget == 1u) {
        /* Re-evaluate on release: the other deck may have changed while held. */
        int delta=keyshift_match_delta(deck);
        if (delta) rx3_keyshift_change(deck,delta);
    } else if (part == 0u) {
        rx3_keyshift_change(deck,-1);
    } else if (part == 1u) {
        rx3_keyshift_change(deck,-rx3_keyshift_semitones(deck));
    } else {
        rx3_keyshift_change(deck,1);
    }
    if(rx3_framework->browse && rx3_framework->browse->deck_key)
        rx3_framework->browse->deck_key(deck,keyshift_base_key(deck),rx3_keyshift_semitones(deck));
}

/* SHIFT + BEAT JUMP opens the panel and gives it this deck's pads: 1 to 3 are
   the tiles of the stepper and 4 is KEY SYNC, in the order of the screen. */
#define KEYSHIFT_PANEL     1u
#define KEYSHIFT_BEAT_JUMP 3u
static struct rx3_pad_page keyshift_page = {.panel = KEYSHIFT_PANEL, .mode = KEYSHIFT_BEAT_JUMP};
static void keyshift_activate(unsigned int active) { rx3_pad_page_activate(&keyshift_page, active); }
static unsigned int keyshift_mode_key(const struct rx3_mode_event *event)
{
    return rx3_pad_page_key(&keyshift_page, rx3_framework->panels, event);
}
static int keyshift_pad_is_sync(unsigned int deck, unsigned int pad)
{
    return pad == 3u && keyshift_live_count(deck) > 1u;
}
static int keyshift_pad(const struct rx3_pad_event *event)
{
    int pad = rx3_pad_page_press(&keyshift_page, event);
    if (pad < 0) return pad == RX3_PAD_PAGE_TAKEN;
    if (pad < 3) keyshift_fire(event->deck, 0u, (unsigned int)pad);
    else if (keyshift_pad_is_sync(event->deck, (unsigned int)pad)) keyshift_fire(event->deck, 1u, 0u);
    __atomic_store_n(&keyshift_refresh_pending, 1u, __ATOMIC_SEQ_CST);
    return 1;
}

/* White, and full where the deck stands: pad 2 on the track's own key, pad 1
   below it, pad 3 above. Pad 4 is lit when the decks mix, dim when KEY SYNC has
   a key to offer. The rest is dark. */
static void keyshift_light(unsigned int deck, unsigned int control, struct rx3_light *light)
{
    if (control > 7u || !rx3_pad_page_holds(&keyshift_page, deck)) return;
    int shift = rx3_keyshift_semitones(deck), full = 0, known = control < 3u;
    if (known) {
        full = control == (shift < 0 ? 0u : shift > 0 ? 2u : 1u);
    } else if (keyshift_pad_is_sync(deck, control)) {
        full = keyshift_sync_compatible(deck);
        known = full || keyshift_match_delta(deck);
    }
    light->state = full ? RX3_LIGHT_ON : RX3_LIGHT_DIM;
    light->rgb = known ? 0xffffffu : 0u;
}

/* Separate sync action; harmonic mode retains an inert compatibility status. */
static const struct rx3_pad_widget keyshift_widgets[2] = {
    {RX3_PAD_STEPPER,3}, {RX3_PAD_BUTTON,1}
};
static const uint16_t keyshift_title[] = {'K','E','Y',0};
static const struct rx3_pad_strip keyshift_strip = {
    .title=keyshift_title, .note=keyshift_note, .travel=keyshift_travel
};
static const struct rx3_pad_row keyshift_row = {
    .panel_id=KEYSHIFT_PANEL, .scope=RX3_PAD_SCOPE_DECK,
    .tabs={.selected="key-tab-selected", .none="key-tab-none",
           .alone_selected="single-key-selected", .alone_none="single-key-none"},
    .count=2u, .widgets=keyshift_widgets, .live_count=keyshift_live_count,
    .caption=keyshift_caption, .is_on=keyshift_is_on, .fire=keyshift_fire,
    .activate=keyshift_activate, .needs_refresh=keyshift_needs_refresh, .kind=keyshift_widget_kind,
    .strip=&keyshift_strip
};

#endif /* RX3_KEYSHIFT_PANEL_H */
