# Pocket Lo-Fi

Offline pixel-art sampler and step sequencer for lo-fi and boom bap. Native aarch64 build, SDL2.

Status: development build. Desktop tests pass; the first console run on muOS (RG35XX Pro) is the hardware check.

## Controls

| Where | Control | Action |
|---|---|---|
| Perform | Y X B A | pads 1-4 of the group |
| Perform | L1 L2 R1 R2 | groups 1-4 (tap fixes, hold is temporary) |
| Perform | D-pad | select a pad without playing it |
| Anywhere | Select + Y / X / B / A / L1 / R1 | Perform / Chop / SEQ / FX / MIX / Projects |
| Perform | Select + L2 | choose a WAV for the selected pad |
| SEQ | A / B / Y | add step / remove / preview |
| SEQ | X | edit BPM, swing, Q, bars, nudge, PTN, copy, clear |
| SEQ (PTN field) | Y | SONG |
| FX | D-pad up/down, left/right | choose an effect, change it by 1 |
| FX | L2 / R2, Y | change by 10, turn the effect off |
| FX | hold X | momentary DJFX (stutter or reverse, chosen in the DJFX row) |
| GROOVE (SEQ, Select+Left) | D-pad, A | choose a swing template, apply it to the pattern |
| SETTINGS | Select + Right / Left / Down | SYSTEM / MIDI / POWER information |
| MIX | D-pad, L2 / R2, Y | pad and fine change, coarse change, field (VOL / PAN / CUT) |
| MIX | A, X, L1 / R1 | mute, solo, bank (the fifth view edits buses A-C) |
| RECORD (FILE, Select+L2 then Y) | A | record the master out (up to 5 s) into the selected pad |
| Anywhere | Start | play / stop; hold 0.5 s: panic |
| Anywhere | Select + Start | arm REC |
| Projects | Y name, Start confirm, X save, A open | kits |
| Projects | R1 | export the beat to `userdata/exports/NAME.wav` |
| Projects | L1 | package the selected kit to `userdata/exports/NAME.plkit`; packages in `userdata/imports` are listed (PKG) and imported with A |
| Any page with F1/F2 links | Select + Right / Left | open the first / second link (Select + Down: third link in SETTINGS) |
| Anywhere | Menu | back; quits from Perform |

## Files

Put PCM16 WAV files (mono or stereo, up to 10 s and 1 MiB) in `userdata/samples`. Kits are saved in `userdata/kits`, with their master FX and mixer channels (kit formats 6 and 7). Four original test samples are included. `log.txt` records the last launch. If the sound crackles, raise `AUDIO_FRAMES` in `Pocket Lo-Fi.sh` from 128 to 256 or 512.

## Credits and licenses

Pocket Lo-Fi is MIT licensed. Font atlas from DejaVu Sans Mono (DejaVu license). Uses the SDL2 library provided by the system (zlib). The C++ runtime is linked statically under the GCC Runtime Library Exception. See `licenses/`.
