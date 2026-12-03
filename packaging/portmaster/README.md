# PortMaster port for muOS (RG35XX Pro)

*English · [Español](README.es.md)*

`pocketlofi.zip` package for PortMaster. Target: muOS 2606.0 Andromeda (kernel 4.9.170, aarch64), per the console screenshots. Status: **built and tested on Linux arm64; first run on the console pending**.

## Contents

```
Pocket Lo-Fi.sh                 launcher (PortMaster conventions)
Pocket Lo-Fi Ensayo.sh          automatic rehearsal with report (CON-06), if packaged
pocketlofi/
  pocket-lofi.aarch64           native binary
  port.json  gameinfo.xml  README.md  screenshot.png
  licenses/                     MIT, DejaVu, SDL2 (zlib), libstdc++
  userdata/samples/             four synthetic, original test WAVs
  userdata/kits/                kits saved from Projects
  userdata/exports/             beats exported to WAV (R1) and .plkit packages (L1)
  userdata/imports/             .plkit packages to import (PKG in Projects)
  tools/perf-bench.aarch64      render cost measurement (PF-01), over SSH
  tools/pocket-lofi-e2e.aarch64 harness that runs the automatic rehearsal (CON-06)
  ensayo/                       SATIE script (console mode), samples and PROVENANCE.txt
  ensayos/FECHA-HORA/           results of each rehearsal (created when it runs)
```

The binary only needs the system `libSDL2-2.0.so.0` (SDL ≥ 2.0.14) and glibc ≥ 2.17. libstdc++ and libgcc are linked statically. It uses the muOS SDL2, which includes its Mali patches; no other SDL2 is packaged.

The launcher does not use `gptokeyb`: the app reads the gamepad through SDL GameController (PortMaster's `SDL_GAMECONTROLLERCONFIG`), and gptokeyb's Select+Start exit would clash with Select+Start (arm REC). **Menu** goes back and, from Perform, quits the app.

## Installing on the console

1. Copy `pocketlofi.zip` to `/mnt/mmc/MUOS/PortMaster/autoinstall/` on the SD card.
2. Open PortMaster in muOS; it installs the zips in `autoinstall` on startup.
3. Launch **Pocket Lo-Fi** from Ports.

If autoinstall does not work: the launcher goes in `/mnt/mmc/ROMS/Ports/` and the `pocketlofi` folder in the muOS ports folder. Check the paths for your muOS version. To add your own WAVs, copy them to `ports/pocketlofi/userdata/samples/`.

## First test on the console

`ports/pocketlofi/log.txt` records firmware, kernel, glibc, negotiated audio format (for example `AUDIO 48000Hz F32 2ch 128f`) and resolution. Keep it: it is the evidence for S0-01/S0-07.

Short checklist:

1. Starts in Perform, 640 × 480, no flicker or clipping.
2. Y X B A play (kick, snare, hat, keys after assigning them with Select+L2); L1 L2 R1 R2 switch group.
3. Select+B opens SEQ; A sets steps; Start plays without dropouts or crackles.
4. Projects (Select+R1): Y name, A letter, Start confirms, X saves; restart the app and open the kit with A.
5. Menu goes back and quits from Perform.
6. Select+A opens FX: VINYL, TAPE, DELAY and VERB change the sound without crackles; save the kit, restart and check that the FX come back when you open it.
7. Select+L1 opens MIX: lower a pad's volume, pan it and try A (mute) and X (solo); save, restart and check that the mix comes back.
8. In Projects, with a name set, R1 exports the beat to `ports/pocketlofi/userdata/exports/NOMBRE.wav`; copy it to a computer and listen to it.

**Audio block and CPU governor.** `Pocket Lo-Fi.sh` starts with `AUDIO_FRAMES=256` (5.3 ms at 48 kHz) and `CPU_GOVERNOR=performance`. On the RG35XX Pro, 128 frames or the default `schedutil` governor made the audio callback miss its deadline; 256 frames with `performance` ran without underruns (CON-08). The launcher saves each core's governor, sets `performance` only where the system allows it and puts the previous one back when the app quits; `log.txt` shows the `CPU governor` line. Leave `CPU_GOVERNOR=` empty to keep the firmware's choice. On muOS you can also pick the governor per launcher (Select on it → Content Options → Governor).

**A and B buttons.** On muOS the RG35XX Pro's SDL mapping follows the printed letters, so the launchers pass `FACE_BUTTONS=labels` ([ADR-040](../../docs/decisions/ADR-040.md)): the button printed A (right) is the app's A and the one printed B (bottom) is B. If A and B feel swapped on another device, change it to `FACE_BUTTONS=positions`. `log.txt` shows the `INPUT face=` line.

**If the audio crackles**, edit `Pocket Lo-Fi.sh` on the SD card and change `AUDIO_FRAMES=256` to `512`. Accepted values: 128, 256, 512 and 1024; any other value prevents startup and `log.txt` shows the usage line. Larger blocks add latency: 512 frames are 10.7 ms at 48 kHz. The `AUDIO … f` line in the log confirms the negotiated block.

## Automatic rehearsal (CON-06)

**Pocket Lo-Fi Ensayo** appears in Ports next to the app. It plays the SATIE v2 session by itself in about 8 minutes:
- loads the drums and the two Satie samples (PCM24) and chops them in Chop, with KEYS, HITS and TAG;
- flattens B04 and programs three patterns; in PTN02 a melody played live comes in with RECALL;
- applies FX, mixing and sidechain ducking;
- plays the SONG with HALF TIME, ROLL and TAPE STOP, saves the last 30 s with skip-back and shows SYSTEM;
- saves the kit and ends with 40 pad hits to measure latency. Then it quits by itself.

- **Do not touch the controls while it runs.** The harness sends the events on behalf of the built-in gamepad, so a real press would mix with the script.
- Each run creates `ports/pocketlofi/ensayos/FECHA-HORA/` with:
  - `informe.txt`: each script step and note, each page and status message, one `SEC` line per second (audio callback load p50/p99/max as % of the block deadline, blocks over deadline and late starts, frames and draw cost, memory), the `LATENCY` lines from the pad hits and a final `SUMMARY`.
  - `log.txt`: firmware, kernel, glibc, CPU and frequency governor, and the program output.
  - `screenshots/` (BMP captures of each page) and `kits/SATIE` (the kit the session made).
- To analyze it, copy that folder (or at least `informe.txt` and `log.txt`) to the computer and run `python3 tools/analyze_report.py CARPETA --html analisis.html`. It gives the verdict against S0-08 (PASA, FALLA or INCOMPLETO), locates each block over deadline with its page and the last action, and generates per-second charts of load, late starts, draw cost and memory.
- `AUDIO_FRAMES` and `CPU_GOVERNOR` in the rehearsal launcher work the same as in `Pocket Lo-Fi.sh`.

What it measures and what it does not:

- The `observed_upper_ms` latency runs from the input event the app processes to the audio block that plays it. It is an upper bound for that part. It **does not include** gamepad polling or the device buffer: the summary gives `block_ms` (one block) and the driver may hold more. Real acoustic latency is measured separately ([measure_latency.py](../../tools/measure_latency.py)).
- Callback load is the render time of each block against its deadline. S0-08 target: p99 < 50 % and no block over deadline. This rehearsal lasts about 8 minutes and does not replace the 30-minute S0-08 test.
- If the console's SDL does not accept injected events, the report shows it: `STEP` lines with no `PAGE`/`STATUS` after them. In that case another approach remains to be decided.

Full 1.0 acceptance is in [ACCEPTANCE_1_0](../../docs/user-guide/ACCEPTANCE_1_0.md) and usage in the [manual](../../docs/user-guide/MANUAL.md).

Note any button that does not respond or does something else (the physical mapping has not been validated), audio crackles and the contents of `log.txt`.

## Rebuilding

On a Linux arm64 machine with glibc 2.31 (Debian 11). On this Mac, OrbStack is used:

```sh
orb create --arch arm64 debian:bullseye plf-build
```

Dependencies on the machine (Debian 11 is on `archive.debian.org`): `build-essential`, `cmake` from bullseye-backports (3.25), `zip`, `python3`, `librsvg2-bin`, `binutils`. SDL2 2.32.10 is built from the official source (sha256 `5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165`, identical on libsdl.org and GitHub) and installed in `/opt/sdl2`, only for linking. `setup-build-machine.sh` does all of this and verifies the sha256. Then, from the repository root:

```sh
orb -m plf-build -u root packaging/portmaster/setup-build-machine.sh
orb -m plf-build -u root packaging/portmaster/build-port.sh
```

The script builds in `build/muos-aarch64`, runs CTest on aarch64 and leaves `build/portmaster/pocketlofi.zip` with its `.sha256`. It fails if the binary requires a glibc newer than 2.17: `src/core/glibc_compat.hpp` pins `pow`, `exp` and `powf` (used by the FX) to the aarch64 base version.

If `brew install --cask orbstack` fails at the `brew-postflight` step (macOS killed it with KILL on this Mac on 2026-12-01), install OrbStack manually from orbstack.dev and open it once.

## Sources

- [PortMaster: packaging](https://portmaster.games/contribute/porting/packaging/) and [build environments](https://portmaster.games/contribute/porting/build-environments/)
- [PortMaster Wiki: installing ports](https://jantrueno.github.io/PortMaster-Wiki/installation/installing-ports) and [FAQ](https://portmaster.games/faq)
- [muOS and PortMaster](https://muos.dev/help/portmaster)
