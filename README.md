<p align="center"><img src="packages/app/build/icon.svg" width="112" alt=""></p>

<h1 align="center">RX3 Toolkit</h1>

<p align="center">Your music library, stems and mods for the XDJ-RX3, in one app.</p>

<p align="center">
<a href="https://github.com/stegilamusic/xdj-rx3-toolkit/releases/latest"><b>Download</b></a> &nbsp;|&nbsp;
<a href="#install">Install</a> &nbsp;|&nbsp;
<a href="#stems">Stems</a> &nbsp;|&nbsp;
<a href="#the-mod">The mod</a> &nbsp;|&nbsp;
<a href="#build-it-yourself">Build</a> &nbsp;|&nbsp;
<a href="README.it.md">Italiano</a>
</p>

<p align="center"><img src="docs/library.webp" width="100%" alt="The library: covers with format, key and quality, the stems each track has, and the player at the bottom"></p>

RX3 Toolkit works with the music **already on your computer**. It does not download or stream tracks.

## What it does

- **Library**: point it at your music folder. Tracks, albums, artists, playlists and favorites, with BPM, key and an audio quality score. It finds duplicates and moves the copies you choose to a separate folder.
- **Playlists**: build them in the app, then copy them to a folder or a drive with an `.m3u8`, or export everything as a rekordbox XML.
- **Stems**: separate vocals and drums on your computer, for free, or with your LALAL.AI account. The file for the console is prepared by itself.
- **Mod**: choose the modules, build a sample bank, add your logo and write it all to a USB drive.

In English and Italian. It reads MP3, FLAC, WAV, AIFF, M4A, OGG and Opus.

## Install

Get the file for your system from the **[latest release](https://github.com/stegilamusic/xdj-rx3-toolkit/releases/latest)**.

| System                    | File                                                                      |
| ------------------------- | ------------------------------------------------------------------------- |
| **Windows** 10 or 11, x64 | `Windows-x64-Setup.exe`, or `Windows-x64-Portable.zip` without installing |
| **macOS**                 | `macOS-Apple-Silicon.dmg` or `macOS-Intel.dmg`                            |
| **Ubuntu, Debian, Mint**  | `_amd64.deb`                                                              |
| **Other Linux**, x64      | `Linux-x64.zip`                                                           |

The installers are not signed, so Windows and macOS ask for confirmation the first time. You can check them with `SHA256SUMS.txt`.

The library works straight away. Stems and mods also need **[Python](https://www.python.org/downloads/) 3.10 to 3.14**: the app tells you if it is missing, and
keeps the packages it installs in a folder of its own.

## Stems

<p align="center"><img src="docs/stems.webp" width="100%" alt="The Stems page, with the choice between this computer and LALAL.AI"></p>

- **This computer**: free, and your tracks stay with you. The first time it downloads PyTorch, audio-separator and the models: about 3.5 GB with an NVIDIA card, 600 MB with lighter models without one. After that it works offline.
- **LALAL.AI**: uses the minutes of your own account, with your own key. With the LALAL.AI app, drag the tracks that still miss their stems from this page into its window, then import what it made.

Every track shows which stems it has. Choose your USB drive and the page tells how many of the tracks rekordbox exported to it have their stems there. One click copies the ones that are ready, in `RX3_STEMS`. To play them the console needs the mod.

## The mod

<p align="center"><img src="docs/modules.webp" width="100%" alt="The Mod page, with the modules to choose from"></p>

<p align="center"><img src="docs/samples.webp" width="100%" alt="The Samples page: eight coloured pads, each with the waveform of its sound, and the settings of the first one"></p>

The mod lives on the USB drive. The console starts with it only while that drive is in, and nothing is written to the console: start without the drive and it is as
it was.

> [!CAUTION]
> The mod is unofficial and can crash the player. This version has run only in the emulator, with firmware 1.20. Earlier ones were tried on a real XDJ-RX3, and once the sound stopped while the decks kept playing: the cause is not known yet. Try it at home first, at your own risk.

> [!IMPORTANT]
> **No firmware and no key are included.** To prepare the drive the app needs the console's key. You can take it from the open source package on the manufacturer's own
> website: the app does it for you after you have read and accepted the terms, and keeps the key on your computer.

## The other projects

|                                                                     |                                                                                     |
| ------------------------------------------------------------------- | ----------------------------------------------------------------------------------- |
| **[XDJ-RX3 Emulator](https://github.com/stegilamusic/xdj-rx3-emu)** | Runs the original firmware on your computer, with the whole console drawn around it |
| **[XDJ-RX3 Mods](https://github.com/stegilamusic/xdj-rx3-mods)**    | The mod this app installs, with its source code and guides                          |

## Build it yourself

You need Node.js 24 and [pnpm](https://pnpm.io/) 11.

```sh
pnpm install
pnpm start      # builds and opens the app
pnpm run ci     # lint, types, build and tests
pnpm make       # packages for your system, in release/
```

| Folder                            | What it holds                                                                                                            |
| --------------------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| `packages/app`                    | The Electron app: files, stems, USB drive                                                                                |
| `packages/ui`                     | The interface, in Vue                                                                                                    |
| `packages/library`                | Scanning, tags, playlists, rekordbox XML, LALAL.AI                                                                       |
| `packages/app/resources/rx3-mods` | The mod, copied from its repository. [`SOURCE.json`](packages/app/resources/rx3-mods/SOURCE.json) says from which commit |

Please do not add firmware, keys, music or stems to issues and pull requests.

## Credits and license

The mod is based on [XDJ-RX3 Toolkit](https://github.com/Tratosca/rx3-toolkit) by Tratosca. The interface started from [deemix](https://github.com/bambanah/deemix)
by bambanah, without its download part. BPM and key come from [Essentia.js](https://github.com/MTG/essentia.js), the quality score from
[Can I Mix It?](https://github.com/Tratosca/can-i-mix-it). The whole list is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

[GPL-3.0](LICENSE.txt). The mod in `packages/app/resources/rx3-mods` is under [MPL-2.0](packages/app/resources/rx3-mods/LICENSE).

This is an independent project, not affiliated with AlphaTheta Corporation. XDJ-RX3, Pioneer DJ and rekordbox are trademarks of their owners.
The tracks, artists and covers in the pictures were made for this project.
