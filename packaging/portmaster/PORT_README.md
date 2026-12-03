# Pocket Lo-Fi

Offline pixel-art sampler and step sequencer for lo-fi and boom bap. Native aarch64 build, SDL2.

Status: development build. Desktop tests pass; the first console run on muOS (RG35XX Pro) is the hardware check.

## Controls

| Where | Control | Action |
|---|---|---|
| Perform | Y X B A | pads 1-4 of the group |
| Perform | L1 L2 R1 R2 | groups 1-4 (tap fixes, hold is temporary) |
| Perform | D-pad | select a pad without playing it |
| Perform | Select + Left / Right | previous / next bank (Select + Up / Down no longer change bank) |
| Perform | Select + Up | skip-back: the last 30 s of the master out into the selected pad (`samples/SKIP-NNN.wav`) |
| Perform | Select + Down, then hold a pad | ROLL off / 1/8 / 1/16 / 1/32: the held pad repeats (header shows ROLL) |
| Anywhere | Select + Y / X / B / A / L1 / R1 | Perform / Chop / SEQ / FX / MIX / Projects |
| Perform | Select + L2 | choose a WAV for the selected pad |
| SEQ | A / B / Y | add step / remove / preview |
| SEQ | X | edit BPM, swing, Q, bars, nudge, PTN, copy, clear, recall |
| SEQ (RECALL field) | A | add the hits you played in the last pass of the pattern (play on, even with REC off), quantized with Q |
| SEQ (PTN field) | Y | SONG |
| Chop | D-pad up/down, L2 / R2 | choose and change a parameter; after ZOOM: MODE (EQUAL, 1/4, 1/8, 1/16, HITS), KEYS (scale on 16 pads), TAG (pad colour OFF, 1-6, shown in Perform) |
| FX | D-pad up/down, left/right | choose an effect, change it by 1 |
| FX | L2 / R2, Y | change by 10, turn the effect off |
| FX | hold X | momentary DJFX (stutter, reverse, tape stop, half time or repeat 1/4-1/16, chosen in the DJFX row) |
| GROOVE (SEQ, Select+Left) | D-pad, A | choose a swing template, apply it to the pattern |
| SETTINGS | Select + Right / Left / Down | SYSTEM / MIDI / POWER information (SYSTEM shows AUDIO LOAD and MEMORY) |
| MIX | D-pad, L2 / R2, Y | pad and fine change, coarse change, field (VOL / PAN / CUT) |
| MIX | A, X, L1 / R1 | mute, solo, bank (the fifth view edits buses A-C: VOL / FILTER / DRIVE / DUCK) |
| MIX (SIDECHAIN row, buses view) | Left / Right, L2 / R2, Y | key pad by one pad, by one bank; Y switches to release (60-500 ms) |
| RECORD (FILE, Select+L2 then Y) | A | record the master out (up to 5 s) into the selected pad |
| RECORD | X | skip-back: the last 30 s of the master out into the selected pad |
| RECORD | Y | flatten the selected pad as it sounds into `samples/FLAT-NNN.wav` (up to 30 s) |
| Anywhere | Start | play / stop; hold 0.5 s: panic |
| Anywhere | Select + Start | arm REC |
| Projects | Y name, Start confirm, X save, A open | kits |
| Projects | R1 | export the beat to `userdata/exports/NAME.wav` |
| Projects | L1 | package the selected kit to `userdata/exports/NAME.plkit`; packages in `userdata/imports` are listed (PKG) and imported with A |
| Any page with F1/F2 links | Select + Right / Left | open the first / second link (Select + Down: third link in SETTINGS) |
| Anywhere | Menu | back; quits from Perform |

## Files

Put PCM16 or PCM24 WAV files (mono or stereo, WAVE_FORMAT_EXTENSIBLE included, up to 30 s; about 16 s above 96 kHz and about 21 s for 24-bit stereo at 96 kHz) in `userdata/samples`. Float, 8-bit and 32-bit WAV are rejected. Skip-back, flatten and resample takes are new files in `userdata/samples`; nothing is overwritten. Kits are saved in `userdata/kits`, with their master FX, mixer channels, sidechain and pad colours. Four original test samples are included. `log.txt` records the last launch. If the sound crackles, raise `AUDIO_FRAMES` in `Pocket Lo-Fi.sh` from 256 to 512. While the app runs, the launcher sets the `performance` CPU governor and restores the previous one on exit; set `CPU_GOVERNOR=` empty to keep the firmware's choice.

## Automatic test run

"Pocket Lo-Fi Ensayo" (if present in Ports) plays a full session by itself in about 8 minutes and quits. Do not touch the controls while it runs. Each run writes `ensayos/DATE-TIME/informe.txt` (steps, pages, status messages, audio callback load per second, frame cost, memory, input-to-audio latency and a summary), `log.txt`, screenshots and the saved kit. The SATIE samples come from a public-domain recording of Satie's Gymnopedie No. 1 (Musopen, via Wikimedia Commons) and from drums synthesized for this project; see `ensayo/PROVENANCE.txt`.

## Credits and licenses

Pocket Lo-Fi is MIT licensed. Font atlas from DejaVu Sans Mono (DejaVu license). Uses the SDL2 library provided by the system (zlib). The C++ runtime is linked statically under the GCC Runtime Library Exception. See `licenses/`.
