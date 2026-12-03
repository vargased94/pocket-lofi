# Pocket Lo-Fi

**An offline, pixel-art lo-fi sampler and groovebox for handheld Linux consoles.**

Chop samples, sequence beats, add dusty FX and mix, all with physical buttons, no internet and no touch screen.

[![Status: public beta](https://img.shields.io/badge/status-public%20beta-orange)](#project-status)
[![Version 0.9.0](https://img.shields.io/badge/version-0.9.0-blue)](CHANGELOG.md)
[![License: MIT](https://img.shields.io/badge/license-MIT-green)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus)](CMakeLists.txt)
[![SDL2](https://img.shields.io/badge/SDL2-2.32-1d4f91)](https://www.libsdl.org/)
[![Target: RG35XX Pro / muOS](https://img.shields.io/badge/target-RG35XX%20Pro%20%C2%B7%20muOS-8a2be2)](packaging/portmaster/README.md)

![Pocket Lo-Fi running a lo-fi flip of Satie's Gymnopédie No. 1: Perform, Chop, SEQ, FX, MIX and the eight color themes](docs/media/tour.gif)

*Captured from the desktop build playing **SATIE**, a demo beat chopped, sequenced and mixed entirely inside the app.*


> [!WARNING]
> **Pocket Lo-Fi is in beta (0.9.0).** Milestones 0.2 to 0.9 are complete and tested on desktop (macOS, plus Linux aarch64 in a VM), but the app has **not yet run on the real console**. Physical controls, latency and memory on the RG35XX Pro are still to be validated, and file formats may change before 1.0. There is no packaged release yet: build from source.

## Why Pocket Lo-Fi?

Most handheld music apps are trackers. Pocket Lo-Fi is a **sampler-first groovebox**: a workflow inspired by classic hardware samplers, rebuilt from scratch for a pocket-sized Linux console with a D-pad, four face buttons and four shoulder buttons.

- 🎛️ **Fully offline.** No accounts, no network, no telemetry.
- 🎮 **Made for physical controls.** Every page works from the gamepad; the keyboard mirrors it on desktop.
- 🕹️ **Pixel art interface.** A 320 × 240 canvas scaled crisply, with eight color themes.
- ⏱️ **Sample-accurate timing.** The musical clock runs on audio frames, not UI timers.
- 💾 **Non-destructive.** Your WAV files are never modified; edits live in versioned kits.

## Features

### 🥁 Perform
- **64 pads** in four banks (A–D), 16 per bank, played in groups of four with the face buttons.
- Polyphonic one-shot voices with per-pad volume, pan, gate, loop, reverse and choke groups.
- **ROLL** note repeat at 1/8, 1/16 or 1/32, locked to the sequencer grid and swing.
- **Skip-back**: save the last 30 seconds of the master output to a pad, so you never lose a happy accident.
- Color tags per pad and a panic button (hold Start).

### ✂️ Sample lab (Chop)
- Waveform editor with zoom up to 16×, frame-accurate start/end markers and undo/redo.
- **Pitch** ±24 semitones (varispeed), reverse, loop and sound profiles (e.g. VINTAGE).
- **Slice modes**: equal slices, grid slices at 1/4, 1/8 or 1/16 of the tempo, or **HITS** (transient detection), up to 16 slices.
- **KEYS**: spread one region across 16 pads in a scale (chromatic, major, minor, dorian, pentatonic) to play melodies.
- Imports WAV PCM16/PCM24, mono or stereo, 8–192 kHz, up to 30 seconds.

### 🎼 Groove (SEQ and SONG)
- **16 patterns** of 1–4 bars, 16 steps per bar, with BPM (30–300) and swing (50–75 %).
- Velocity per step, **microtiming** (NUDGE) and live recording with adjustable quantize.
- **RECALL**: forgot to press record? Pull in what you just played over the running pattern.
- Pattern copy/clear and next-bar pattern switching while playing.
- **SONG** mode chains patterns into a full arrangement.

### 🌫️ Dusty FX
- Original lo-fi master chain: delay, reverb, vinyl, tape, wow, crackle/hiss, bitcrusher/sample-rate reduction, resonant filter, gain and a limiter at 0 dBFS.
- **DJFX** performance effects: tape stop, half time and beat repeat.
- Factory presets (Dusty Soul, Bedroom Tape, Boom Bap Punch, Jazz Echo…) plus user slots.

### 🎚️ Mix and export
- Per-pad channels with volume, pan, low cut, mute and solo; buses A/B/C with **sidechain ducking**.
- Peak and LUFS metering, resample to a pad and **flatten** a pad as it sounds.
- Export the beat to WAV and share kits as portable `.plkit` packages.
- Autosave with crash recovery.

## Screenshots

| Perform | Chop |
|:---:|:---:|
| ![Perform page with 16 pads and the waveform of the selected pad](docs/media/perform.png) | ![Chop page with region markers on a piano phrase](docs/media/chop.png) |
| **SEQ** | **SONG** |
| ![Step sequencer playing a drum pattern at 82 BPM](docs/media/seq.png) | ![Song mode chaining four patterns](docs/media/song.png) |
| **FX** | **MIX** |
| ![FX page with delay, feedback and reverb](docs/media/fx.png) | ![Mixer with per-pad volume, pan and low cut](docs/media/mix.png) |

### Eight themes

| Amber | Game Boy | Vaporwave | Dusty Jazz |
|:---:|:---:|:---:|:---:|
| ![Amber theme](docs/media/themes/amber.png) | ![Game Boy theme](docs/media/themes/game-boy.png) | ![Vaporwave theme](docs/media/themes/vaporwave.png) | ![Dusty Jazz theme](docs/media/themes/dusty-jazz.png) |
| **Midnight** | **Ocean** | **Akai Classic** | **Monochrome** |
| ![Midnight theme](docs/media/themes/midnight.png) | ![Ocean theme](docs/media/themes/ocean.png) | ![Akai Classic theme](docs/media/themes/akai-classic.png) | ![Monochrome theme](docs/media/themes/monochrome.png) |

## Quick start (desktop)

**Requirements:** a C++20 compiler, CMake 3.21+, Make and **SDL2 2.32.10** with its CMake config (the version is pinned exactly; build it from the [official release](https://github.com/libsdl-org/SDL/releases/tag/release-2.32.10) if your package manager ships another one). Verified on macOS arm64 with Apple Clang; Linux aarch64 builds the console port, and early milestones were also built on Windows with MSVC.

```sh
git clone https://github.com/vargased94/pocket-lofi.git
cd pocket-lofi
cmake --preset desktop-release            # add -DSDL2_DIR=<sdl2-prefix>/lib/cmake/SDL2 if CMake cannot find SDL2
cmake --build --preset desktop-release
ctest --preset desktop-release
```

Run the sampler with a data folder and a theme:

```sh
./build/desktop-release/pocket-lofi --perform-dev --data-root userdata/my-beats --theme game-boy
```

Drop your WAV files into `userdata/my-beats/samples/`, then press **Shift+2** on a pad to assign one. Kits are saved in `kits/` and exports in `exports/` inside the same folder.

Other presets: `desktop-debug` and `desktop-sanitizers` (ASan + UBSan).

### Controls

On desktop the keyboard mirrors the console gamepad:

| Keyboard | Gamepad | Action |
|---|---|---|
| J / I / K / L | Y / X / B / A | Play pads · page actions |
| 1 / 2 / 3 / 4 | L1 / L2 / R1 / R2 | Pad groups · values |
| Arrows | D-pad | Move, select, banks |
| Shift | Select | Shortcut modifier |
| Space | Start | Play/stop · hold 0.5 s for panic |
| Shift + J / I / K / L | Select + Y / X / B / A | Perform / Chop / SEQ / FX |
| Shift + 1 / 2 / 3 / 4 | Select + L1 / L2 / R1 / R2 | MIX / FILE / Projects / Settings |
| Esc | Menu | Back · quit from Perform |
| F12 | n/a | Save a screenshot (desktop) |

The full guide lives in the [user manual](docs/user-guide/MANUAL.md).

## On the console (RG35XX Pro)

Pocket Lo-Fi targets the **Anbernic RG35XX Pro** running **muOS**, installed through **PortMaster**. The native aarch64 port builds and passes the test suite on Linux arm64, and includes an automatic rehearsal mode that plays the SATIE beat and writes a timing and memory report.

See the [PortMaster guide](packaging/portmaster/README.md) to build `pocketlofi.zip` and install it. First runs on real hardware are the next milestone, and reports are very welcome.

## Project status

| Version | Scope | Status |
|---|---|---|
| 0.1 Green Cartridge | Pads, banks, WAV, voices | ✅ Desktop |
| 0.2 Sample Laboratory | Chop, pitch, reverse, loop, profiles | ✅ Desktop |
| 0.3 Groove Machine | Patterns, swing, overdub, microtiming | ✅ Desktop |
| 0.4 Dusty Circuits | Lo-fi FX chain and DJFX | ✅ Desktop |
| 0.5 Pocket Studio | Mixer, buses, resample, export | ✅ Desktop |
| 0.6 Memory Card | Library, packages, recovery | ✅ Desktop |
| 0.9 Public Beta | Optimization, chains, docs, tests | ✅ Desktop · ⏳ console |
| **1.0 Pocket Lo-Fi** | Make and export a full beat on the console, no PC | ⏳ Pending hardware validation |

Later extensions, not part of 1.0: AIFF/FLAC/MP3, time-stretch, MIDI, USB audio and a desktop companion. See the [roadmap](docs/development/ROADMAP.md), [changelog](CHANGELOG.md) and [project status](PROJECT_STATUS.md).

## Under the hood

- **C++20 core** with no SDL, storage or UI dependencies; SDL2 handles window, input and audio.
- **Real-time safe audio callback**: no heap allocation, locks, I/O or logging; bounded single-producer queues to talk to it.
- **Frame-based musical clock**, so sequencer events land on the exact audio frame.
- **Generational saves**: each save writes a new kit generation, and referenced samples are never deleted.
- **Tested end to end**: unit tests in CTest (including sanitizer builds) plus a scripted end-to-end harness that drives the real app with a virtual gamepad and checks the rendered audio for clipping and NaN/Inf. See [tests/e2e](tests/e2e/README.md).
- **Architecture decisions** are recorded as ADRs in [docs/decisions](docs/decisions/README.md).

## Documentation

| Guide | What it covers |
|---|---|
| [User manual](docs/user-guide/MANUAL.md) | Every page, control and workflow of version 0.9 |
| [Target workflow](docs/user-guide/WORKFLOW.md) | The intended flow, from a new project to an exported WAV |
| [Demo beats](docs/user-guide/BEAT_DEMOS.md) | How the BEAT, JAZZ, DUSTY and SATIE sessions were made |
| [1.0 acceptance](docs/user-guide/ACCEPTANCE_1_0.md) | The checklist that accepts 1.0 on the RG35XX Pro |
| [PortMaster port](packaging/portmaster/README.md) | Building and installing on muOS |
| [Vision](docs/VISION.md) · [Roadmap](docs/development/ROADMAP.md) · [Architecture](docs/architecture/SYSTEM.md) | Goals, milestones and system design |
| [Testing](docs/development/TESTING.md) · [End-to-end harness](tests/e2e/README.md) | Quality strategy and the scripted end-to-end harness |

Each guide links to its Spanish version.

## Demo beats

The repository ships the scripts that build four demo sessions, played **only with the virtual gamepad** on the real app: BEAT, JAZZ, DUSTY (CC0 samples from the Versilian Community Sample Library) and SATIE (a lo-fi flip of Satie's *Gymnopédie No. 1*, a public-domain recording). Sources, licenses and checksums are documented in [BEAT_DEMOS](docs/user-guide/BEAT_DEMOS.md). No commercial samples are included.

## Contributing

Feedback, bug reports and console test results are welcome. Please open an [issue](https://github.com/vargased94/pocket-lofi/issues) with your OS or firmware version and steps to reproduce.

Before sending code, read [AGENTS.md](AGENTS.md): it lists the project rules (no heap or locks in the audio callback, deterministic tests for every musical change, no third-party DSP or GPL code). The user manuals and public guides are available in English and Spanish (`*.es.md`). Architecture decisions, engine specs and project tracking are written in Spanish. A Spanish version of this README is available in [README.es.md](README.es.md).

## License

[MIT](LICENSE) © 2026 Eduardo Vargas. Interface font: DejaVu Sans Mono, embedded as a glyph atlas (see [assets/fonts](assets/fonts/README.md)). SDL2 is used under the zlib license.

Pocket Lo-Fi is an independent project. It is not affiliated with or endorsed by Roland, Akai, Anbernic or any other hardware maker; product names are used only to describe the workflow and target device.
