# Browse Columns

Sets the native Browse track list out in columns, after the browser of the
XDJ-AZ mods: Preview, Track, the player's own second field, one field the DJ
picks and the key. The second field keeps its Rekordbox configuration; an export
that names none, which the player would list by title alone, gets Artist.
Folder/category navigation remains native. While this module is active, the
floating Browse LOAD 1 / LOAD 2 buttons are hidden and their touch actions are
disabled. The selected row keeps all its values; use the physical LOAD buttons
to load a track. Other screens retain their native controls.

The heading band names every column in mixed case, with a triangle: grey while
the list is not sorted by it, blue and turned to the direction once it is. The
number of tracks in the list stands after Track. Tap a heading to sort the
complete native list by that field; tap the active heading again to reverse its
order. In a playlist that shows its numbers, `#` returns to the playlist's own
order. The selected track is retained by its database ID, the covers and the
previews move with their tracks, and sorting does not replace the configured
columns. A drag away from the heading cancels the tap.
Folder/category lists and an open native menu do not capture these gestures.

The key is always the last column, written as the player writes it on its classic
setting (`Am`, `F#m`, `Bb`), whatever that setting is, and a dash when a track has
none. The player sorts it by that name. Picking **Key** as the third column leaves that room to the second one.
BPM and duration stand against the right edge of their column.

A track already played keeps its note and takes the green of a track on a deck, text
and icon (`rx3_browse_played.h`). The player has a darker green for it, which the
blue of the selected row swallows. The module changes that style in the player's ink
table, after checking the values it knows, and puts it back when it stops.

A module can add a mark to the rows (`rx3_add_mark()`): Stems adds one to every
track with a package on the drive.

Overflowing text in the selected row reuses the two native scrolling surfaces.
It pauses for two seconds, moves at 50 pixels/second until the last character
has left the cell (plus 24 pixels of trailing space), then returns to the start
and pauses again. The other columns stay visible; they do not gain a
separate scrolling surface.

Choose **BPM** (default), **Key**, **Artist**, **Duration**, or **Rating** in the Toolkit module settings. The build writes `browse-columns.column` (7, 10, 11, 13 or 15) to the drive's `RX3_RUNTIME/settings.cfg`. The deck reads it as data and keeps BPM for any value that is not one of these five. No settings code is executed. On the deck, UTILITY > RX3 TOOLKIT > THIRD COLUMN changes it too; the new column shows once the drive is plugged in again (the line reads AFTER REPLUG until then).

Rating shows the deck's own five stars, filled and empty, as the native column does when the list is sorted by rating; an unrated track shows five empty stars. On firmware 1.19 the player formats the rating record itself, so the column copies that text like any other field. Rating uses the generic metadata path rather than the fast local read, so it costs more per track than BPM, Key, Artist or Duration.

The previews follow the waveform colour of the drive's own settings. The player
gets a preview with the pictures of the colour in force when it asks, and no
other. When that colour changes it cancels the request and asks again, but it
still took a reply already on its way: the first row could stay in RGB in a
3Band list. The module cancels every reply whose number is not the awaited one.
The read after a cancelled one can also fail, and the player then falls back on
RGB. A preview without the picture of the colour in force is asked for again,
twice at most: an old analysis has no 3Band.

## USB settings

The inspected Rekordbox 7.2.16 export has `MYSETTING.DAT`, `MYSETTING2.DAT`, and
`DEVSETTING.DAT`. No third-column selection was identified. Rekordbox's existing
Column preference is distinct from player My Settings and is preserved.

- [Official Rekordbox 5.5 manual — device Column preference](https://cdn.rekordbox.com/files/20200214194946/rekordbox5.5.0_manual_EN.pdf)
- [rekordcrate settings structures](https://github.com/Holzhaus/rekordcrate/blob/main/src/setting.rs)

The third column is therefore selected in this module, not inferred from unused
USB bytes. Supporting a future export format requires identifying its actual
field; missing or unrecognised configuration defaults to BPM.

## Framework boundary

`core/services/rx3_browse.c` owns the native row hook, database record ownership
and the track metadata. This module rewrites the rows it is handed, sorts and
draws.

The native list is laid out from two tables in the player's data: where a
track's text ends when a second field follows, and where that field starts. The
module moves the two in place, after checking the values it knows, and puts them
back when it stops. So rows, scrolling and redraws stay the player's. The heading
band is a picture composed when it changes (`rx3_browse_header.h`), drawn when
the player fills that part of the list, and the two rules of the player's second
column are drawn once per column. `build_heading_font.py` makes its lettering from
the shipped glyph atlas and from strokes written in the script, with no font
file; `--check` compares only.

Key Match registers its own classification and image callbacks through the same
public service, so both modules can run without competing hooks.

Metadata queries run on the native database worker after its row stream has
finished. Bounded copies travel inside each queued row; no database work or
track-name matching occurs in the renderer. Native strings and records are freed
with their original allocators. No exported USB file is rewritten. Header touches enqueue a private native UI
message; the Browse worker issues the normal database request. A guarded database
dispatch hook preserves the direction across the native signed-byte conversion,
scoped to the current native task. The existing comparator performs the actual
sort, including cached requests; the renderer never reorders a visible page.

Overlapping row updates reuse raw metadata and track keys for up to thirty seconds
in a fixed 32-entry cache (about 34 KiB). Identity includes the database context,
connection, source index, navigation depth, sort and requested fields, plus the
native track row. Track-key changes and provider removal invalidate it through
an atomic generation. Expiry is absolute: repeated hits never keep a value alive
indefinitely. Read failures are retried; colours and MASTER compatibility are
not cached. This reduces redundant database work.

Firmware entry points are guarded against the examined rbp 1.19 image:
SHA-256 `60bcbd8876116bf09f0d8f747f95d7c7d3081ebd39d6fe14d56005a22f7f3b09`.
