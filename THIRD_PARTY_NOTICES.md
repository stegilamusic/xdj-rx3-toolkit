# Third-party software

RX3 Toolkit is released under the [GPL-3.0](LICENSE.txt). The parts below keep their own licenses.

## Included in the source code

| Part                                                                                                                                          | Where                                        | License                                                                                    |
| --------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------- | ------------------------------------------------------------------------------------------ |
| [deemix](https://github.com/bambanah/deemix), its interface and project layout, by bambanah and the original deemix authors                   | `packages/ui`, `packages/app`                | GPL-3.0                                                                                    |
| [XDJ-RX3 Mods](https://github.com/stegilamusic/xdj-rx3-mods), based on [XDJ-RX3 Toolkit](https://github.com/Tratosca/rx3-toolkit) by Tratosca | `packages/app/resources/rx3-mods`            | MPL-2.0, with [notices of its own](packages/app/resources/rx3-mods/THIRD_PARTY_NOTICES.md) |
| [Can I Mix It?](https://github.com/Tratosca/can-i-mix-it), its analysis engine, by Tratosca                                                   | `packages/ui/src/client/vendor/can-i-mix-it` | MIT                                                                                        |
| [Open Sans](https://fonts.google.com/specimen/Open+Sans)                                                                                      | `packages/ui/public/fonts/OpenSans`          | OFL-1.1 (Apache-2.0 for the older files)                                                   |
| [Material Icons](https://github.com/google/material-design-icons) by Google                                                                   | `packages/ui/public/fonts/icons`             | Apache-2.0                                                                                 |

## Included in the installers

| Part                                                                                                                                                                                                                                                              | License                                           |
| ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------- |
| [Electron](https://www.electronjs.org/) and Chromium                                                                                                                                                                                                              | MIT, and the licenses in `LICENSES.chromium.html` |
| [FFmpeg](https://ffmpeg.org/), built by [ffmpeg-static](https://github.com/eugeneware/ffmpeg-static)                                                                                                                                                              | GPL-3.0-or-later                                  |
| [Essentia.js](https://github.com/MTG/essentia.js) by the Music Technology Group, Universitat Pompeu Fabra                                                                                                                                                         | AGPL-3.0                                          |
| [Vue](https://vuejs.org/), Vue Router, Pinia, Vue I18n, [music-metadata](https://github.com/Borewit/music-metadata), [sql.js](https://github.com/sql-js/sql.js), [Got](https://github.com/sindresorhus/got), Toastify, mitt, flag-icon-css, electron-context-menu | MIT                                               |

## Downloaded only if you ask

The Mod page installs `cryptography` (Apache-2.0 or BSD-3-Clause), `pycdlib` (LGPL-2.1), `Pillow` (MIT-CMU), `inflate64` (LGPL-2.1-or-later) and `certifi`
(MPL-2.0) in a folder of its own.

Separation on this computer installs [audio-separator](https://github.com/nomadkaraoke/python-audio-separator) (MIT), PyTorch (BSD-3-Clause) and their
dependencies, and downloads the separation models: MelBand RoFormer by Kimberley Jensen and Demucs v4 by Meta, or Kim Vocal 2 on computers without a supported card.
None of them is part of this repository.

## Not covered by these licenses

The console's firmware, its keys, the manufacturer's names and trademarks, and your music and stems. None of them is included here.
