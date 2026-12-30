<!-- SPDX-License-Identifier: MPL-2.0 -->
# Stem controls

The STEMS tab offers VOCAL and INST for a track prepared with the vocal, and VOCAL, INST and DRUMS for a track prepared with the vocal and drums. INST is never a file: it is rebuilt from the original mix minus the prepared stems, so it carries the bass. SHIFT + SLIP LOOP opens the same tab and gives it that deck's pads: pad 1 is VOCAL (green), pad 2 INST (red) and pad 3 DRUMS (blue). The pad under each, 5 to 7, cuts the same part with an echo out. SLIP LOOP alone is the player's, with its eight loops and RELEASE FX.

The pads are the tab's only while it is on screen, so they never do what the display does not show. Any pad-mode key, a tap on STEMS or another tab gives them back; the tab stays when the other deck still plays from it. Opened by touch, it leaves the pads alone. Underneath, the player is on the first page of its SLIP LOOP, which brings the pad lights and the page STATUS shows afterwards.

The tab is a strip in the place of the HOT CUE cells, after the stems page of the XDJ-AZ mods: a ruled title, one outlined toggle per role and, under each, a lane. A lane is the whole track as that role plays it, in the role's colour, with the deck's position across it. It comes from the package's waveforms, or from the prepared sound when the package has none; INST is no file, so its lane is then what those roles leave of the deck's own waveform. A muted role keeps its lane in grey. The module supplies the colours, the peaks and the position (`rx3_stems_strip.h`); the core lays the strip out and composes it as one picture (`core/ui/rx3_pad_strip.h`).

With the BROWSE columns module, a track whose package is on the drive carries a mark at the end of its row: a green, a red and a blue bar. The mark says the file is there, not that it is valid.

The STEM PADS option, set in the app's Stems module or in UTILITY > RX3 TOOLKIT (read at the next replug), offers a second layout, CUT 1-3, without the echo pads. Pad 4 is the EQ knobs', below. Pad 8, and the pads of a part the track does not have, are dark and do nothing.

## The EQ knobs

HI, MID and LOW of a channel are the player's EQ, or the volumes of VOCAL, INST and DRUMS on the deck it plays, after Stem Volume of the XDJ-AZ mods. Pad 4, or the EQ cell at the end of the tab, switches one deck. EQ KNOBS in UTILITY > RX3 TOOLKIT applies at once to both and is kept on the drive. It starts on CLASSIC EQ.

A knob always means what it shows. When the stems take it, its band of the EQ goes flat and the part goes where the knob stands. Given back, the part plays whole and the band goes where the knob stands. The volume runs like the player's isolator: silence on the left, whole over the five middle positions the player reads as flat, +6 dB on the right. With every knob in the middle and every part on, the track goes through untouched, bit for bit.

The stems take a knob only while it has something to move: the stems are in, the channel plays its own deck, and the track has that part. LOW stays an EQ on a track without DRUMS, and every knob does on PHONO, LINE or a computer.

The pad and the volume of a part are kept apart. A part that is heard goes silent under its pad, and comes back at the volume of its knob. One that is silent by its knob alone shows 0% and stays on, so the knob always brings it back. The slider on the screen moves the same volume as the knob: the last one to move sets it.

One hook carries it, on `MixerEngine::setEqualizer`, where every turn of these knobs reaches the mixer (`rx3_stems_eq.h`). Every 50 ms the module compares what the mixer has with what it should have, so a turn that crosses a change of hands is put right. If this code of the player is not the expected one, the knobs stay with the EQ and the EQ cell does not show.

The Toolkit exports one self-describing `.rx3stem` package per track, with
all prepared PCM roles, an internal manifest and optional embedded waveforms.

Preparation always makes VOCAL + DRUMS + INST (two stored PCM roles, seven
waveform combinations). Every preset selects a vocal-and-drums Demucs model,
including on CPU: Quality prefers htdemucs_ft with four shifts, Normal uses
htdemucs with two shifts, and Very fast uses htdemucs with one shift. Custom
models must provide vocals and drums. A package prepared earlier with the
vocal only gets its drums on the next run, keeping its vocal. Manual import
still accepts a vocal alone, or a vocal and drums.

A private audio-separator worker keeps one model loaded for the preparation
job. Cache hits do not start it. Failures discard the worker; cancellation
and job completion close it. Installed model asset hashes are part of the
PCM cache identity; waveform versions are independent, so an update can
rebuild waveforms from verified PCM without separating again.

Verified manual imports from the same source, with the same roles, keep their
PCM, import hashes, checks and processing identity when reused. An older
waveform can be rebuilt as RX3WAV3 from that PCM without running separation.
A failed waveform calculation leaves the existing package untouched.


Touch controls follow the same order and omit unavailable roles. The package is loaded and validated as a unit; corrupt packages are rejected rather than partly activated.

An echo pad cuts its stem and repeats the last beat it played four times, at 71, 35, 18 and 9 percent, then stops. The beat comes from the player's BPM at the moment of the press, and because exactly one beat repeats, the echo stays on the grid wherever the press lands. The same pad, or the one above, brings the stem back and ends the echo within the usual 256-frame fade. A stem held low by its slider echoes at that level. A track with no BPM is muted without an echo, and below 60 BPM the beat is halved. The echo runs in the deck stream, ahead of the channel fader and EQ, so closing the fader closes the echo too. The touch controls have no echo. The player asks for every frame about 25 times over, so the capture takes in only what the last block did not bring, and what the echoes add is kept by track frame for as long as they ring.

The echo is addressed by track position, like the stems themselves, because the deck's stream re-reads frames and steps back. VOCAL and DRUMS repeat from the resident package. INST is the original mix without them, so the last second of each deck's mix is kept, 0.7 MB across both decks, on every track with stems whether or not a pad is pressed. The default layout skips that capture. A stopped deck holds its echo until it plays again, and a jump keeps the echo in time. Each press logs the BPM it read, and each change of the stems that are on goes to the log too.

The Toolkit no longer separates bass. Legacy `.rx3stem`, `.rx3drums` and `.rx3bass` files, and packages holding bass, remain readable: their bass plays, and its waveform is drawn, at the INST level. It has no pad or control of its own.
Legacy optional files can reduce the available set when invalid.

The source port uses the time-stretch playback stream and fades between levels over 256 frames of the track, about six milliseconds. The player reads a window of 25 frames for each one it plays, so the fade runs along the track: a frame read again has the level it had. A jump out of a fade, as at the end of a short loop, goes on from the level heard last.

Waveform adaptation is included with Stems. The Toolkit can skip waveform calculation, or calculate/recalculate it later per track without repeating separation. Audio-only packages use container version 3 and require the updated loader. The deck's waveform follows the active stems either way: a part that plays alone is drawn in one flat colour, VOCAL green, INST red, DRUMS blue, with every part cut the waveform is grey, and two parts of three keep the player's colours. The shape comes from the package's waveforms, or from the prepared sound when it has none (`WAVEFORM.md`). This still needs device validation.

Enabled by default. Prepare tracks in the app's Stems preparation tab.

The limits live in `rx3_stems_limits.h`; the computer reads the same values in `app/stems/limits.py`, and a test compiles the header to compare them. A track is loaded from 0.1 s to 31 min 42 s. The loader keeps a whole package resident (PCM, waveforms, index and manifest) and caps what both decks hold together at 512 MiB, so a package with drums is refused past about 24 min 54 s. It rechecks the available-memory estimate before each allocation, preserving 300 MiB for the player. The sum includes earlier roles in the pending set as well as the other deck. Mismatched optional lengths are rejected; only a contiguous valid prefix beginning with vocals is published for legacy files. Packages are all-or-nothing. Not yet run on hardware.

The computer refuses a track the loader would certainly reject, before separating or importing it, and says what to do. Above 256 MiB, half the shared ceiling, it warns instead: the deck refuses such a package only while the other deck holds more than the rest of the 512 MiB. The free memory at load time is not known on the computer, and no promise is made about it. Not yet run on hardware.

With RX3WAV3 and the conservative manifest allowance, duration thresholds are:

| Prepared roles | Above 256 MiB (shared-memory risk) | Maximum duration |
| --- | --- | --- |
| VOCAL | about 24 min 58 s | 31 min 42 s |
| VOCAL + DRUMS | about 12 min 27 s | 24 min 54 s |

The application calculates these thresholds from package sizes, not from
these rounded durations. RX3WAV3 keeps the six-byte waveform column stride.

Each available stem has one combined button/volume control. Tap to mute (0%) or enable (100%). Hold for 350 ms and move horizontally to adjust the volume relative to its initial value, without a jump on contact or a toggle on release. Intermediate levels stay visible: the toggle fills to the level and shows it in percent, and the lane shrinks with it. At 100% the figure hides two seconds after release, and at 0% the toggle is off. Drums are blue, vocals green, instrumental red, with bass included in instrumental. A new track resets the levels. Every change of level uses the same 256-frame fade. This control has been exercised in the ARM emulator, not on hardware.
