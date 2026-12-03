# End-to-end tests

*English · [Español](README.es.md)*

`pocket-lofi-e2e` runs the real Perform window and sends it keys from a script on another thread with `SDL_PushEvent`. It does not modify the window code. With `SDL_VIDEODRIVER=dummy` it opens no window, and with `SDL_AUDIODRIVER=disk` it writes the audio output to `SDL_DISKAUDIOFILE` (float32 stereo, 48 kHz, in real time).

It is not part of CTest: the scenarios last seconds and depend on the real clock. It is used to verify complete flows before a physical test.

## Script format

One command per line; empty lines and lines starting with `#` are ignored.

| Command | Effect |
|---|---|
| `wait MS` | waits |
| `tap TECLA [shift]` | presses and releases (30 ms) |
| `hold TECLA MS [shift]` | holds the key |
| `repeat N TECLA [shift]` | N presses |
| `quit` | closes the window |
| `btn BOTON [MS]` | presses a button on the SDL virtual gamepad (80 ms by default) |
| `sel BOTON` | Select held around BOTON |
| `down BOTON` / `up BOTON` | holds BOTON down until `up`, also during other gamepad steps (for example X with DJFX while Start is pressed) |
| `gwait MS` | waits (same as `wait`) |

Gamepad buttons use the app's labels: `a` (east), `b` (south), `x` (west), `y` (north), `l1`, `r1`, `l2`/`r2` (triggers as axes), `up`, `down`, `left`, `right`, `select`, `start` and `menu`. If the script uses the gamepad, an SDL virtual gamepad is connected after startup and the window receives the same events as from a physical gamepad.

`TECLA` is an SDL scancode name: `J`, `Left`, `Space`, `Return`, `F1`, `Tab`…

The harness accepts `--theme ID`; without it, it uses the theme saved in SETTINGS (or Amber), same as the app.

`# text` lines in the script do nothing except appear as `NOTE` in the report.

### Session report (CON-06)

| Option | Effect |
|---|---|
| `--report FILE` | writes a timestamped report: command, system, SDL, video, negotiated audio, gamepad, each step (`STEP`) and note (`NOTE`), each page (`PAGE`) and status message (`STATUS`), one `SEC` line per second and a `SUMMARY` on close |
| `--latency-probe` | measures each pad hit made in Perform, from the event to the audio block that plays it (`LATENCY`, `LATENCY-SUMMARY`) |
| `--audio-frames N` | requested audio block: 128, 256, 512 or 1024 |
| `--face-buttons positions\|labels` | how the gamepad mapping names A and B ([ADR-040](../../docs/decisions/ADR-040.md)); `a` and `b` in the script stay the app's A and B in both modes |
| `--builtin-pad-test` | connects a virtual gamepad before opening the window, which takes it as its own gamepad; the harness must send the events on its behalf, as on the console |

Each `SEC` line has this format: `audio blocks=375 p50=4% p99=6% max=8% over=0 late=0 | video frames=12 draw_avg=1.10ms draw_max=2.30ms | rss_kb=…`.
- The percentiles and the maximum are the lower edge of bins of 1 % of the block deadline (`p50=4%` = between 4 and 5 %).
- `over` counts blocks that took longer than their deadline.
- `late` counts blocks that started more than 1.5 periods after the previous one.

`tools/analyze_report.py INFORME|CARPETA [--log log.txt] [--html analisis.html]` reads the report and, if it is next to it, the launcher's `log.txt`.
- **Verdict.** Exits with 0 if it passes, 1 if an S0-08 target fails (p99 < 50 %, zero blocks over deadline, script status 0, input delivered) and 2 if the report is incomplete.
- **Warnings.** They do not cause a failure: session shorter than 30 min, late starts > 0.1 %, frames longer than 16.7 ms, growing memory, p95 latency > 10 ms and a CPU governor other than `performance` when there were blocks over deadline.
- **Tests.** `tools/test_analyze_report.py`, registered in CTest as `tools.analyze_report` when Python 3.9 or later is available.
- `draw` is the cost of drawing and presenting a frame on the main thread.

The callback only updates atomic counters (`src/audio/callback_load.hpp`). The main thread reads them once per second and never writes in the callback.

If the window already has a mapped gamepad open (the console's), it listens only to that gamepad. In that case the harness sends `SDL_CONTROLLERBUTTON*`/`SDL_CONTROLLERAXISMOTION` with its identifier instead of using the virtual gamepad. The `INPUT mode=` line in the report shows which path it used.

## Usage

```sh
cmake --build --preset desktop-release --target pocket-lofi-e2e
mkdir -p /tmp/plf/samples   # copy kick.wav, snare.wav, hat.wav and keys.wav here
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=/tmp/plf/out.raw \
  ./build/desktop-release/pocket-lofi-e2e tests/e2e/scenarios/song-save.txt --data-root /tmp/plf \
  --pad A01 /tmp/plf/samples/kick.wav --pad A02 /tmp/plf/samples/snare.wav \
  --pad A03 /tmp/plf/samples/hat.wav --pad A04 /tmp/plf/samples/keys.wav
python3 -I tools/e2e_onsets.py /tmp/plf/out.raw
```

`tools/e2e_onsets.py` reports NaN/Inf or clipping, differences between channels and the frames of each onset. `tools/e2e_fuzz.py SEMILLA N` generates N random keys (no Esc) to run them with the `desktop-sanitizers` preset.

## Scenarios

| File | Checks |
|---|---|
| `song-save.txt` | PTN01 and PTN02 in SEQ, chain PTN01→PTN02→PTN01 in SONG, playback and save as `AA` |
| `song-reopen.txt` | Open `AA` in another process and play SONG; then open a kit `BB` with no chain (created beforehand with `pocket-lofi --perform-dev --pad A01 kick.wav --save-kit /tmp/plf/kits/BB`) and check for silence |
| `seq-edit.txt` | BPM, swing, bars, velocity, NUDGE, COPY with cancelled replacement and CLEAR; saved as `AAA` |
| `ptn-live-switch.txt` | With `--kit AAA`: step through PTN03→PTN04 live and return to PTN02 before the bar |
| `rec-overdub.txt` | REC armed, hits in Perform with Q 100 % and a second pass without duplicates |
| `gamepad-save.txt` | Gamepad only: pads, SEQ, SONG, name and save in Projects |
| `gamepad-reopen.txt` | Gamepad only: open the saved kit in another process and play SONG |
| `gamepad-groups-import.txt` | Gamepad only: Select+L2 imports a WAV; L2/R2 (axes) switch group (`--pad A05 snare.wav`) |
| `gamepad-menu-quit.txt` | Menu goes back from SEQ and quits from Perform |
| `fx-master.txt` | With `--pad A04 keys.wav`: the same pad dry, with BITS 6 (samples on the 1/32 grid) and with GAIN +10 dB |
| `mix-channels.txt` | With `--pad A01 kick.wav --pad A04 keys.wav`: A04 dry, at −12 dB and L50, muted, and A01 soloed |
| `package-export.txt` / `package-import.txt` | Save `AA`, package it with F4; copied to `imports/`, Projects lists it as PKG and imports it as `AA-2` |
| `recovery.txt` / `recovery-open.txt` | One step in SEQ and a 36 s wait: `recovery/auto-N` saves it; a second process opens the AUTOSAVE |
| `pages.txt` | GROOVE applies HEAVY (62 %) to PTN01; SYSTEM, MIDI and POWER show live information (four screenshots) |
| `resample.txt` | With `--pad A01 kick.wav`: A01 routed to bus A with FILTER 50, pattern playing, RECORD captures ~2 s of the master into `samples/REC-001.wav` assigned to A01 |
| `dj.txt` | With `--pad A01 kick.wav`: quarter-note pattern playing, DJFX STUT 1/16 held with I (hits every 8,470 frames), loading JAZZ ECHO and saving to USER 1 |
| `profile.txt` | With `--pad A04 keys.wav`: dry hit, PRF VINTAGE assigned in Chop, hit again; F12 captures Chop and SOUND PROFILE |
| `settings.txt` | SETTINGS: theme changed twice and REC OFFSET 10 ms; a second process without `--theme` starts with the saved theme |
| `meter.txt` | With `--pad A01 kick.wav --pad A04 keys.wav`: pattern playing, meter in MIX, GAIN +12 in FX (LIM), export with LUFS; F12 saves screenshots to `DATA/screenshots/` |
| `export-wav.txt` | With `--pad A01 kick.wav --pad A04 keys.wav`: steps in SEQ, DELAY 40, name `AA` and F3; leaves `exports/AA.wav` with one bar plus the tail |
| `mix-save.txt` | With `--pad A01 kick.wav --pad A04 keys.wav`: A01 muted, A04 at −12 dB, L50 and 100 Hz cut, hits and save as `AA` (kit v7 with `mixer` version 2) |
| `mix-reopen.txt` | In another process: open `AA` and repeat the hits; must match `mix-save` sample for sample |
| `fx-save.txt` | With `--pad A04 keys.wav`: DELAY 40, VINYL 60, GAIN −3, hit and save as `AA` (kit v6 with `fx`) |
| `fx-reopen.txt` | In another process: open `AA` in Projects and repeat the hit; must match `fx-save` sample for sample |
| `fx-space.txt` | With `--pad A01 kick.wav`: dry, with DELAY 50 and TIME 300 ms, and with VERB 60 |
| `fx-dusty.txt` | With `--pad A04 keys.wav`: dry, with VINYL 60 + TAPE 100 + WOW 100, and CRACKLE 100 over silence |
| `sampler-features.txt` | With `--pad A01 kick.wav --pad A04 keys.wav` (SMP-02, ADR-036 to 039): ROLL 1/16 with the transport running, SKIP-BACK to A03, RECALL to PTN01, TAG 3 on A04 from Chop, flatten A04 in RECORD, ducking of A04 (bus A, DUCK 100) keyed by A01, DJFX TAPE STOP and the SYSTEM monitor; seven screenshots with F12 |

Expected and actual results are in HANDOFF.md.
