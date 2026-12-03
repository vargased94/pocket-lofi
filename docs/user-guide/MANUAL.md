# Pocket Lo-Fi 0.9 Manual
*English · [Español](MANUAL.es.md)*

Lo-fi sampler and sequencer for the RG35XX Pro (muOS) and desktop. Everything works offline and with the physical controls. On desktop, the keyboard mimics the gamepad: J/I/K/L are Y/X/B/A, 1–4 are L1/L2/R1/R2, the arrow keys are the D-pad, Shift is Select, Space is Start and Esc is Menu.

## Navigation

| Action | Gamepad | Keyboard |
|---|---|---|
| Perform, Chop, SEQ, FX | Select + Y / X / B / A | Shift + J / I / K / L |
| MIX, FILE, Projects, SETTINGS | Select + L1 / L2 / R1 / R2 | Shift + 1 / 2 / 3 / 4 |
| Next / previous page | — | Tab / Shift+Tab |
| F1 / F2 links of a page | Select + right / left | F1 / F2 |
| F3 link (POWER in SETTINGS) | Select + down | F3 |
| Back; in Perform, quit | Menu (or B where B has no other use) | Esc |
| Play / stop; hold 0.5 s: panic | Start | Space |
| Arm REC | Select + Start | Shift + Space |

## Basic workflow

1. **Samples.** Copy PCM16 or PCM24 WAV files (mono or stereo, `WAVE_FORMAT_EXTENSIBLE` included; up to 30 s) to `userdata/samples`. Above 96 kHz the maximum drops to about 16 s; a stereo PCM24 file at 96 kHz reaches about 21 s, because the file cannot exceed 12 MiB. Float, 8-bit and 32-bit are not supported. If a WAV does not fit, the app shows WAV REJECTED and the pad does not change.
2. **Assign.** In Perform, the D-pad selects a pad. Select+L2 opens the WAV picker; A assigns it.
3. **Play.** Y X B A trigger the four pads of the group; L1 L2 R1 R2 change group and Select+left/right change bank (A–D).
   - **ROLL (note repeat).** Select+down cycles ROLL OFF → 1/8 → 1/16 → 1/32. While it is active, every pad you hold repeats at that tempo division and the Perform header shows, for example, `ROLL 1/16`. With the transport running, the repeats land on the pattern grid (with its swing); when stopped, they follow the pattern tempo from the moment you press. Releasing the pad stops it; ROLL OFF cuts all repeats.
   - **Skip-back.** Select+up saves the last 30 s of the master output to the selected pad (see "Record and export").
   - **Color.** A pad with a TAG (Chop) shows a color stripe using the theme palette.
   - **Changed controls.** On the gamepad, Select+up/down no longer change bank: bank is now on Select+left/right. On the keyboard, up/down without Shift still work.
4. **Chop (trim).** Mark start and end with X (or L1/R1) and listen with A. Y assigns the region to another pad.
   - D-pad up/down selects the parameter and L2/R2 change it: PITCH, REV, LOOP, GATE, CHOKE, PRF (sound profile), SL (slices), ZOOM, MODE, KEYS and TAG.
   - **MODE** decides how the region is sliced:
     - **EQUAL:** SL equal slices, as before.
     - **1/4, 1/8, 1/16:** one slice per note at the BPM of the pattern being edited in SEQ, from the start of the region and up to 16. Whatever is left at the end is discarded.
     - **HITS:** the start of the region plus the attacks detected in it, up to 16 slices. Detection is approximate: soft attacks may give few slices.
   - **KEYS** (OFF, CHROM, MAJOR, MINOR, DORIAN, PENTA): when assigning with Y, the whole region goes to 16 consecutive pads, each with its scale note on top of the pad's PITCH. If the highest note goes above +24 semitones, everything drops one octave at a time. If the 16 pads do not fit from the target (they would go past D16), choose A01, B01, C01 or D01.
   - **TAG** (OFF, 1–6): pad color, visible in Perform.
   - Select+up/down undo and redo, including MODE, KEYS and TAG.
5. **Sequence (SEQ).** A sets a step, B clears it, Y previews the row.
   - X cycles BPM, SWING, Q, BARS, NUDGE, PTN, COPY, CLEAR and RECALL.
   - **RECALL:** A inserts the hits you played in the last pass of the edited pattern while the transport was running (not in SONG), even if REC was off. They are quantized with Q and hits already there are not duplicated. The message reads "RECALLED N HITS TO PTNxx"; if there is nothing, "NOTHING TO RECALL / PLAY PADS WITH PLAY ON".
   - L1/R1 change bar and L2/R2 the velocity.
   - From the PTN field, Y opens SONG to chain patterns.
6. **Groove (SEQ, F2).** Swing templates: STRAIGHT 50 %, LIGHT 54 %, MEDIUM 58 %, HEAVY 62 %, LAZY 66 % and MAXIMUM 75 %. A applies them to the edited pattern.
7. **Live recording.** With REC armed and the transport running, the pads you play are recorded into the pattern, ROLL repeats included. Q sets the quantization. With ROLL 1/32, quantizing to 1/16 may drop half the repeats (a pad does not repeat on the same tick).

## Sound

**Per-pad profiles (Chop, PRF; description in F1 SOUND PROFILE):**
- **CLEAN:** the original sound.
- **VINTAGE:** 12 bits and 26 kHz with soft highs.
- **DIGITAL:** 8 bits and 22 kHz, with aliasing.
- **ANALOG:** soft saturation and warm highs.

**Master FX (FX page, 20 rows):** D-pad up/down selects the row and left/right change it by ±1; L2/R2 change it by ±10; Y turns the row off.

| Row | What it does |
|---|---|
| DJFX | Momentary effect: STUT 1/4–1/32, REVERSE, TAPE STOP, HALF TIME or RPT 1/4, 1/8, 1/16. It sounds **while you hold X**. |
| DELAY, TIME, SYNC, FDBK | Send echo. SYNC locks it to bar divisions based on BPM. |
| VERB, SIZE | Light send reverb. |
| VINYL, CRACKLE, TAPE, HISS, WOW | Vinyl and cassette color, noise and wobble. |
| BITS, RATE | Bitcrusher. |
| CUTOFF, RESO | Resonant low-pass filter. |
| ISO LO, ISO MID, ISO HI | DJ isolator; −24 = KILL. |
| GAIN | Gain before the limiter, which never lets the signal exceed 0 dBFS. |

**DJFX performance modes:**
- **TAPE STOP:** the audio slows down to a stop over one beat and then stays silent.
- **HALF TIME:** each beat plays at half speed, one octave down.
- **RPT 1/4, 1/8, 1/16:** quantized beat repeat. It repeats the last chunk of that division, aligned with the transport grid; when stopped, it starts at the moment you press.

**PRESETS (FX, F1):** five factory presets and four user presets. A loads the preset and X saves the current FX to USER 1–4.

## Mixing (MIX)

- **Channels.** Up/down select the pad and Y changes the field: VOL, PAN, CUT (low cut) or BUS.
- **Adjust.** Left/right adjust in fine steps and L2/R2 in coarse steps (6 dB, 25 of pan, 3 cut steps).
- **Mute and solo.** A is mute and X is solo. A muted pad never sounds; with any solo active, only soloed pads sound.
- **Banks and buses.** L1/R1 cycle banks A–D and a fifth view, BUSES, with VOL, FILTER, DRIVE, DUCK and mute for A, B and C. Pads reach a bus through the BUS field.
- **Sidechain (ducking).** DUCK (0–100 %, in steps of 10) is how much each bus drops when the key pad plays. The SIDECHAIN row, below the buses, selects:
  - **KEY:** the pad that triggers the ducking (OFF or A01–D16). Left/right move one pad and L2/R2 one bank.
  - **REL:** with Y you switch to the release (60, 100, 150, 200, 250, 300, 400 or 500 ms).
  - Each hit of the key pad lowers the buses in about 2 ms and then they return to their level over the REL time. It depends on the key pad's hits, not its volume, and only affects pads routed to a bus.
- **Meters.** The top one shows L/R peaks and short-term loudness ("S −14.2", in LUFS). LIM lights up when the limiter is acting. Below each pad's volume bar there is a line with its level.

## Record and export

The RECORD page (FILE, F1) has three actions. All of them work on the pad selected in Perform, save a new PCM16 WAV in `samples/` without overwriting any file, and do not delete the pad's previous WAV.

| Action | Gamepad | Keyboard | Result |
|---|---|---|---|
| Resample | A | L | A starts and stops; at most 5 s of the master output, with FX. Saved to `samples/REC-NNN.wav`. |
| Skip-back | X (or Select+up in Perform) | I (or Shift+up in Perform) | The last 30 s of the master, with nothing to arm and without the leading silence. Saved to `samples/SKIP-NNN.wav`. If nothing played: "NOTHING PLAYED IN THE LAST 30 S". |
| Flatten pad (FLATTEN) | Y | J | Renders the pad as it sounds (region, pitch, reverse and profile) to `samples/FLAT-NNN.wav` and puts it in its place. Keeps loop, gate, choke and color. A looping pad gives one pass; the limit is 30 s, with the warning "CUT AT 30 S". It does not include the mixer or the master. |

- **Recover what you played (SEQ, RECALL).** If you played pads with the transport running and without REC, RECALL moves them into the edited pattern (see "Basic workflow", step 5).
- **Export the beat (Projects, R1 or F3).** Set a name with Y. SONG (or the edited pattern) is rendered once plus the tail to `exports/NOMBRE.wav`, PCM16 at 48 kHz, and the message shows its LUFS.

## Projects

- **Kits.** Y sets the name, X saves the kit and A opens the selected one. The kit stores samples, regions, profiles, pad colors, patterns, SONG, FX, mix, buses and sidechain.
- **Packages.** L1 (F4) creates `exports/NOMBRE.plkit`. The `.plkit` files you copy to `userdata/imports` appear as PKG; A imports them as a new kit.
- **Recovery.** Every 30 s, if there were changes, the session is saved to `recovery/` (three copies). They appear as AUTOSAVE (AUTO) and open with A.

## Settings

- **SETTINGS:** THEME (eight themes, live switching) and REC OFFSET (0–50 ms, latency compensation when recording). They are saved immediately.
- **SYSTEM, MIDI and POWER** (Select+right, Select+left and Select+down): system information, MIDI status (not included in 1.0) and battery.
- **SYSTEM monitor.** It updates once per second while the page is open:
  - **AUDIO LOAD:** average and peak audio callback load over the last second, and LATE, the blocks in that second that missed their deadline.
  - **MEMORY:** resident memory (RSS), kit MB and skip-back ring MB. On macOS, RSS is the peak and not the current value.
- **If the audio crackles,** raise `AUDIO_FRAMES` in `Pocket Lo-Fi.sh` from 256 to 512. The launcher also sets the `performance` CPU governor while the app runs (`CPU_GOVERNOR`).
