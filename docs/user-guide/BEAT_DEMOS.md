# Gamepad beat demos
*English · [Español](BEAT_DEMOS.es.md)*

Four complete sessions made **only with the virtual gamepad** on the real app (`pocket-lofi-e2e`, see `tests/e2e/README.md`), first rehearsed headless and then run live on macOS with real video and audio on 2026-11-30. In each case the kit saved live was identical, file by file, to the rehearsal's. The agent can't hear: peaks, clipping, NaN/Inf, channels and per-window RMS were measured; the musical judgment is the user's.

| Demo | Sounds | Music | Saved result |
|---|---|---|---|
| BEAT | 4 synthetic WAVs from `tools/make_test_samples.py` | Beat 001 from Design Kit v7 (DR-001): 90 BPM, swing 56, 2 bars | `userdata/beat-demo/kits/BEAT` |
| JAZZ | 15 synthesized sounds (`tools/demo/synth_lofi_kit.py`) | "Jazz Lo-Fi" recipe: A minor, 78 BPM, swing 59; Am9–Dm9–G13–Cmaj9; DR-010 | `userdata/lofi-jazz/kits/JAZZ` (3 patterns, SONG) |
| DUSTY | 16 VCSL sounds (CC0) processed with a lofi chain | "Dusty Boom Bap" recipe at 84 BPM, swing 58; Dm9–Gm9–C13–Fmaj9 | `userdata/vcsl/kits/DUSTY` (4 patterns, SONG) |
| SATIE | Satie's Gymnopédie No. 1 (public domain) chopped in the app, plus synthesized drums | Lofi flip at 82 BPM, swing 56; Gmaj7–Dmaj7 at −3 semitones; since SMP-02 also KEYS, HITS, RECALL, ducking, DJFX, ROLL and skip-back | `userdata/satie/kits/SATIE` (3 patterns, SONG, FX and mix) |

`userdata/` is outside git: the WAVs and kits are not versioned.

## DUSTY (the main demo)

**Source.** Versilian Community Sample Library, <https://github.com/sgossner/VCSL>, CC0 1.0 license confirmed through the GitHub API and in its `LICENSE`. Only 17 WAVs and the license (11 MB) were downloaded, listed with their blob SHA-1 and the pinned commit in `tools/demo/vcsl-files.tsv`. `tools/demo/fetch_vcsl.sh` downloads them again and verifies each file. Download authorized by the user.

**Preparation** (`tools/demo/prep_vcsl.py`). Mono, 48 kHz, PCM16; the silence before the attack is trimmed (the snare and hat recordings had ~9 ms), leaving 1 ms. Chords and bass by varispeed transposition from the nearest sample of the TX81Z FM piano (±2 semitones at most). Original lofi chain, no third-party code, inspired by a sampler's resampling workflow:

- wow 0.25 % at 0.5 Hz and flutter 0.06 % at 6.3 Hz on the Rhodes;
- 2-pole low-pass (3.8 kHz Rhodes, 0.7 kHz bass, 4.5–9.5 kHz drums);
- normalized `tanh` saturation;
- 12 bits and sample-and-hold at 24 kHz;
- original vinyl pad (filtered hiss and crackles, seed 404).

The processing is recorded in `PROVENANCE.txt` next to the WAVs. Pocket Lo-Fi has no real-time FX yet: the effect is baked into the samples; it is not turned on or off in the app.

**Pads.** A01 kick (cajón −2 st + orchestral bass drum as sub), A02 snare, A03 rim, A04 hat, A05 open hat, A06 shaker, A07–A10 Dm9 · Gm9 · C13 · Fmaj9, A11–A15 bass D · G · C · F · A, A16 vinyl.

**Patterns (4 bars, 84 BPM, swing 58).**

- PTN01 main: kick 1·8·11 (bar 4: 1·11·14), snare 5·13 with NUDGE +8, ghost notes, rims, eighth-note hats with 70/45 accents, shaker on 4·8·12·16, chord and bass (root and fifth) per bar, vinyl.
- PTN03 break: COPY of PTN01 without kick, bass or hats in bars 1–2.
- PTN02 intro: chords, vinyl and shaker; bass in bars 3–4; snare build-up.
- PTN04 outro: chords with velocity 80→50 and vinyl.
- SONG: PTN02 → PTN01 → PTN03 → PTN01 → PTN04, about 57 s.

**Rehearsal measurement.** Peak 0.81, no sample at ±1, no NaN/Inf, identical channels. RMS per second: intro −30 to −39 dB, main −17 to −21, break −28 to −32.

## SATIE (digging, chopping and mixing in the app, 2026-12-02)

Unlike the other demos, here the sample is chopped **inside Pocket Lo-Fi**, and the FX and EQ are also done in the app.

**Digging.** Erik Satie, *Gymnopédie No. 1*, performed by Robin Alciatore (Musopen, c. 2008), public domain according to [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:Erik_Satie_-_gymnopedies_-_la_1_ere._lent_et_douloureux.ogg). `tools/demo/fetch_satie.sh` downloads the OGG (3,696,351 bytes) and verifies its SHA-1 against the value published by Commons. Download authorized by the user.
- An onset and chroma analysis located the 4-bar intro in 3/4 (G bass + Gmaj7, D bass + Dmaj7, about 2.45 s per bar, ≈ 73 BPM) and the melody from 12.8 s.

**Samples.** `tools/demo/prep_satie.sh` makes two samples, because when the demo was made the app accepted WAVs of up to 10 s. Since ADR-035 it accepts 30 s, but both are kept so the CON-06 rehearsal stays comparable:
- `satie-intro.wav`: 9.83 s.
- `satie-melody.wav`: 5.0 s.
- Both mono, 48 kHz, peaking at −1.5 dBFS. They were PCM16; since SATIE v2 they are PCM24 (ADR-036).
- The drums (kick, snare, hat, open hat, rim) come from `synth_lofi_kit.py`.

**Chops in Chop**, all with PITCH −3 and the VINTAGE profile:

| Pad | Region |
|---|---|
| B02 | Gmaj7 (0.03–2.42 s of the intro) |
| B03 | Dmaj7 (2.42–4.95 s) |
| B04 | two-bar phrase (0.01–4.96 s of the melody) |
| B05–B10 | notes F#, A, G, F#, C#, B |

- The slices were placed on measured onsets within ±5 ms.
- With −3 semitones of varispeed, each 3/4 bar of Satie lasts almost one 4/4 bar at 82 BPM, so the chops stay in time without stretching.

**Sequence (82 BPM, swing 56, 4 bars):**
- PTN01 main: chords and phrase, kick 1·8·11, snare 5·13 with NUDGE +6, ghost notes, eighth-note hats with accents, open hat and rim.
- PTN02 flip: copy of PTN01 with Satie's notes rearranged into a new rhythm.
- PTN03 intro: copy without kick, snare or rim in bars 1–2.
- SONG: 03 → 01 → 02 → 01, about 47 s.

**FX (master):** VERB 15, VINYL 35, CRACKLE 25, TAPE 30, HISS 10, WOW 25, BITS 12, RATE /2, CUTOFF 87 (≈ 8 kHz), ISO HI −3 dB and GAIN +4 dB.

**MIX (per-channel EQ):**
- Low cut: snare 120 Hz, hats 300 Hz, rim 200 Hz and chops 80 Hz, to make room for the kick.
- Levels: hats −4/−5 dB, rim −3 dB, phrase −1 dB, notes −2 dB.
- Panning: hats R15, rim L20 and notes alternating L10/R10.

The values come from lofi mixing guides ([LANDR](https://blog.landr.com/lo-fi-mixing), [Audient](https://audient.com/ko/tutorial/5-lo-fi-production-tips/), [Yamaha](https://hub.yamaha.com/proaudio/recording/how-to-create-lo-fi)), which don't agree with each other. They are a starting point to fine-tune by ear.

**Headless rehearsal measurement:**
- Peak 0.80, no NaN/Inf or clipping.
- RMS during the SONG around −17 dB; the intro without kick drops to −25 dB.
- Before the GAIN +4 dB; the final level was not measured.
- The kit saved live matches the rehearsal's file by file.

### SATIE v2: the SMP-02 features (2026-12-02)

The script was extended with the features from ADR-036 to ADR-039. The flip, the patterns, the FX chain and the EQ don't change; everything new is added on top:

- **PCM24.** `prep_satie.sh` writes both samples in 24 bit (same cuts and gains).
- **TAG.** Each pad group has a color: chords 1, phrase and notes 2, KEYS 3, HITS 4.
- **KEYS PENTA.** The B note (B10) on C01–C16 with minor pentatonic. With PITCH −3 it lands in G# minor, that is, B major pentatonic, from −15 to +21 semitones. It fits over Emaj7–Bmaj7.
- **MODE HITS.** The whole melody sample, sliced by onsets from D01 onward.
- **FLATTEN.** B04 (the phrase with PITCH −3 and VINTAGE) becomes `FLAT-001.wav`, with pitch 0 and a clean profile; it keeps TAG 2.
- **RECALL.** With PTN02 playing and REC off, the script plays a 12-eighth-note melody on bank C. Then, from SEQ, RECALL (nine X and A) puts it into PTN02 quantized, and it plays in the SONG.
- **Ducking.** Chops B02–B10 and keys C06–C12 go to bus A, with DUCK 50 %, SIDECHAIN A01 (kick) and a 250 ms release.
- **In the SONG:**
  - DJFX HALF TIME on the last bar of PTN02;
  - ROLL 1/16 on the hat (A03), as a drum roll, on the last two beats of bar 2 of the last PTN01;
  - TAPE STOP on the last beat. Start stops the transport before the chain returns to PTN03, and a held Start acts as panic, all with X still held (`down`/`up` command of the e2e driver).
- **SKIP-BACK.** The last 30 s of the master end up on A06 (`SKIP-001.wav`).
- **SYSTEM.** Capture of AUDIO LOAD and MEMORY before saving.

Estimated duration: rehearsal 7.2 min, `console` 7.8 min and `live` 10.2 min.

**Headless rehearsal** (macOS, `--audio-frames 1024`, fresh data folder). With the `disk` driver and 128-frame blocks, the audio ran 14.7 % faster than the real clock: RECALL recovered 11 notes, because the first one ended up more than one pass away from the last. With 1024 frames that driver runs almost in real time (−3.8 %). On the console and live, the clock is the audio device's.
- **Status messages:**
  - `PENTA KEYS ON C01-C16`;
  - `6 SLICES ASSIGNED TO D01-D06`: HITS found the six onsets of the melody. Their starts fall between 15 and 26 ms after the manual slices (D01 matches the start of the region);
  - `FLATTENED FLAT-001.WAV TO B04`;
  - `RECALLED 12 HITS TO PTN02`;
  - `RECORDED SKIP-001.WAV TO A06`;
  - `KIT SAVED`.
- **Saved kit:**
  - `pocket-lofi-kit 9` with colors 1–4;
  - `mixer` with `DUCK A01 250 50 0 0`;
  - `fx` with `djfx 6`;
  - PTN02 with 12 hits C06–C12;
  - source PCM24 samples, `FLAT-001.wav` and `SKIP-001.wav` (30 s).
- **Audio:**
  - no NaN/Inf;
  - one sample reaches 1.0 during the last PTN01, before the ROLL. It is the master limiter's ceiling: the chain drives GAIN +4 dB into it on purpose.
- **Report:**
  - callback p99 4 %, max 5 %, 0 late blocks;
  - `tools/analyze_report.py`: PASA (pass), with two warnings:
    - RSS from 56.6 to 72.6 MiB between quarters, due to the 30 s skip-back clip and the flattened sample entering the kit (11 MiB for the former);
    - one 16.85 ms frame in MIX with dummy video.

```sh
tools/demo/fetch_satie.sh userdata/satie/raw
tools/demo/prep_satie.sh userdata/satie/raw userdata/satie/samples
python3 -I tools/demo/session_satie.py live > /tmp/satie.txt
mkdir -p userdata/satie-live/samples && cp userdata/satie/samples/* userdata/satie-live/samples/  # carpeta nueva: ver nota
./build/desktop-release/pocket-lofi-e2e /tmp/satie.txt --data-root userdata/satie-live --theme dusty-jazz
```

**Use a fresh data folder on each run.** FLATTEN and SKIP-BACK write `FLAT-NNN.wav` and `SKIP-NNN.wav` to `samples/`. Those names sort before `satie-*.wav` in SELECT WAV, so on a second run the script would load the wrong WAVs into B01 and B11. The console rehearsal doesn't have this problem, because it copies the samples to a fresh folder each time.

The `console` mode of the same script is the port's automated rehearsal (CON-06, [port README](../../packaging/portmaster/README.md)).

## Reproduce

```sh
tools/demo/fetch_vcsl.sh userdata/vcsl/raw
python3 -I tools/demo/prep_vcsl.py userdata/vcsl/raw userdata/vcsl/samples
python3 -I tools/demo/session_dusty.py live > /tmp/dusty.txt
./build/desktop-release/pocket-lofi-e2e /tmp/dusty.txt --data-root userdata/vcsl
```

Headless with capture: add `SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=dusty.raw` and remove `live`. To listen to the saved kit:

```sh
./build/desktop-release/pocket-lofi --perform-dev --data-root userdata/vcsl --kit userdata/vcsl/kits/DUSTY --theme dusty-jazz
```

Shift+K opens SEQ; I six times reaches PTN; J opens SONG; Space plays.

JAZZ: `python3 -I tools/demo/synth_lofi_kit.py userdata/lofi-jazz/samples` and `tools/demo/session_jazz.py`. BEAT: `python3 -I tools/make_test_samples.py userdata/beat-demo/samples` and `tools/demo/session_beat001.py`.

## What this does not prove

Physical buttons, audio and performance on the RG35XX Pro; recorded human listening with the kit's rubric; per-WAV legal records with the kit's template (pending by user decision).
