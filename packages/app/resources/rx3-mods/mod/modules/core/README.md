<!-- SPDX-License-Identifier: MPL-2.0 -->
# Shared runtime core

The application selects this dependency when a module needs shared in-process services. It builds one `librx3_core.so`, preloaded into rbp. Modules use the public service contract; the core owns shared mechanisms and firmware integration. Separate compilation does not isolate a module crash from the player.

## Source layout

| Directory | Responsibility |
| --- | --- |
| `api/` | Public module and service contracts, opaque handle types, DSP kernels and ARM ABI declarations. Modules include nothing else from the core. |
| `runtime/` | Module composition, startup, shutdown and lifecycle dispatch. |
| `services/` | Hook ownership, logging, notification queue, mix observations, reusable DSP, and the shared input, audio, image, memory and loading services. |
| `firmware/` | ARM code patching, the RX3 TOOLKIT section of Utility and the adapter to rbp's native caution messages. |
| `ui/` | Panel layout, atlas, widgets and translated notice text. |
| `diagnostics/` | Render probe record format. |

`rx3_core_hook.c` keeps the native hooks and the render path. What it shares with the units above is declared in `rx3_core.h`, which no module includes.
| `assets/` | Shared glyph atlases and the STATUS / BEAT FX strip only. Module-specific artwork belongs to the module; `build_labels.py` builds the shared atlases and `scripts/generate_tabs.py` every tab. |

`rx3_core_hook.c` is the performance entry point: the constructor and destructor, the PcmReader::load deck-identity adapter, the native draw, touch and tab adapters, the private image tables and the panel painter. It names no feature and includes no module file; every feature is a separate module unit that reaches it through `api/`.

The build derives the packaged inputs and the compilation units from the directories: every `.c` one level down here, and every `.c` at the top of a feature module, in load order (`hook_units()` in `app/runtime/build.py`). Both the Makefile and application builder use it. Header rebuild dependencies and firmware-address inspection recurse into the service directories. `module.sh` owns the shell-side installation and launch contract.

## Pictures the mod composes

A panel row that sets `strip` is drawn as a strip instead of a row of buttons: `ui/rx3_pad_strip.h` composes it as one picture in the place of the HOT CUE cells. A row with a colour per control (`tint`) has thin outlined buttons, each over the whole track as that control hears it. Without, it has tiles, tall neutral cells like those of BEAT FX with two lines in them. Either way the whole height of a control is one touch target. `services/rx3_images.c` lends such a picture an image ID through `images->frame()`; the pixels stay with whoever composes them, and a picture that changes alternates between two buffers, because the native draw may still be reading the last one. `api/rx3_label.h` draws the lettering. `build_label_font.py` scales it down from the shipped atlas into `ui/rx3_label_font.h`; `--check` compares only.

BEAT FX stays the player's own pane, in the look of the strips. `ui/rx3_beatfx_look.h` goes over its pictures once, on copies made by `rx3_image_retouch()` before the picture tables are published: flat ground, flat cells, strip lettering, and grey where the player turns a cell blue. The light theme converts the result like any stock picture. A panel row that names no colour, such as SAMPLES, is drawn in the same greys. `ui/rx3_pad_titles.h` does the same for BEAT LOOP 2 and BEAT JUMP 2, the two pad pages the player titles in white: grey letters, thin grey rules. `ui/rx3_screen_titles.h` puts the titles of SOURCE, UTILITY and SHORTCUT on the ground of their bar, and `rx3_image_register_ground()` draws the numbers of the BEAT FX indicator on the ground of the unit beside them. `ui/rx3_deck_box.c` closes the player's frame round the DECK 1 and DECK 2 boxes, paints it again when the display mode changes, and turns the default blue of the line under the name grey. That line and the three between the rows lie on the row below, which the player paints again on its own: they follow it. The line the player draws over the track titles is left out: on the main screen it continues the block with the title up to the frame. A drive colour chosen in rekordbox stays.

A screen client can also stand in for a native rectangle (`draw_rectangle` in `api/rx3_screen_api.h`), and a text policy is told what is painted under the text (`ground` in `api/rx3_text_api.h`). Notices, which the player writes itself, ask the same policy for their colour (`notice`).

## Pads a panel borrows

STEMS and KEY can also play from the eight pads of a deck: SHIFT and a pad mode button open the panel and give it that deck's pads. `api/rx3_pad_page.h` holds the rules, the same for both. The pads are the panel's while it is on screen and the player's again without it, a press it takes also takes its release, and the other deck keeps its own. Several modules may answer the pad mode buttons (`on_mode_key` in `api/rx3_input_api.h`), and each native refresh of the lights has one owner (`on_lights`).

## Native messages

rbp already renders notices such as EMERGENCY LOOP through `ui::Caution`. The adapter in `firmware/rx3_message.c` uses `ui::Caution::set` and the player's B051 caution object for toolkit messages. It does not overwrite the Emergency Loop message or introduce a separate text renderer.

`services/rx3_notice.c` only arbitrates toolkit requests: copied text, ownership, queue order, priority, duration and cancellation. Native placement and rendering stay with rbp, and calls run on its render thread. Toolkit queue priority does not override the player's own caution priority. The adapter's hardware behaviour is still awaiting acceptance on the RX3.

New modules call `rx3_framework->notices->post(...)`, which keeps an explicit owner, handle the returned queue status and check service availability first. An accepted request does not prove the notice was displayed. The translated startup notice uses the same queue through a local adapter. `RX3_MESSAGES=0` or `/tmp/rx3-messages.off` disables toolkit notifications. This switch does not disable rbp's own warnings.

## Building and extending

Run `make hook test preflight PYTHON=.venv/bin/python`. The symbol test rejects imports outside the known player set; the framework tests compile modules without the performance implementation and rebuild from packaged manifest inputs.

New runtime modules include `api/rx3_module_api.h` and declare themselves with `RX3_MODULE(...)`. The core starts them in their manifest `order`. It fills the module's `rx3_framework` before `start(void)`, so a module stores no service pointer. A module registers through flat functions such as `rx3_on_key()`, `rx3_register_row()` or `rx3_hook()`. Each registration belongs to the module that is starting, the core undoes it when that module stops, and a missing service answers 0.

`tests/test_module_boundaries.py` rejects any include outside `api/` from a module and any module include from the core, with no exception. `tests/test_extracted_modules.py` links every module unit alone and checks it imports libc names only.
