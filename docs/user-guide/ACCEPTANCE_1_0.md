# 1.0 acceptance on the console
*English · [Español](ACCEPTANCE_1_0.es.md)*

0.9 is complete on desktop. 1.0 is accepted on the RG35XX Pro with muOS, using the zip from `build/portmaster/pocketlofi.zip` (installation in `packaging/portmaster/README.md`). For each item, record: result (yes/no), notes and, if applicable, `log.txt`.

## Boot and hardware (S0-01, S0-04, S0-07)

1. The app starts from Ports and `log.txt` records firmware, kernel, glibc, `AUDIO … Hz … f` and resolution.
2. Screen at 640 × 480, with no flicker or cropping.
3. Each button responds as described in the manual: Y X B A, L1 L2 R1 R2, D-pad, Select, Start and Menu. Record any mapping difference.
4. Menu goes back and quits from Perform.

## Audio and performance (S0-08)

5. A 4-bar pattern with 16 pads playing for 30 minutes, with VINYL, DELAY, VERB and MIX active: no dropouts or crackles. If it crackles, try `AUDIO_FRAMES` at 512 (the launcher uses 256 with the `performance` governor) and record the value that stays stable.
6. Measure rendering with `ports/pocketlofi/tools/perf-bench.aarch64 128 10` over SSH (repeat with 256 and 512). Criterion: p99 below 50 % of the chosen block's deadline.
7. Latency: record a few hits with REC and compare them with the grid. If there is a delay, adjust REC OFFSET in SETTINGS until they land in place and record the value.

## Full musical workflow

8. Assign WAVs to pads, trim in Chop with PRF VINTAGE and play the slices.
9. Program two patterns, chain them in SONG and apply GROOVE HEAVY.
10. Record live with REC over the transport.
11. FX: load the DUSTY SOUL preset; hold X with DJFX STUT 1/16 over the beat.
12. MIX: lower the hats, pan, cut the lows of the chords and send the drum pads to bus A with DRIVE.
13. Resample: record 4 s of the master in RECORD and play it from the pad.
14. Export the beat with R1 in Projects; copy the WAV to a computer and listen to it. Compare its LUFS with those in the message.

## Storage

15. Save the kit, turn the console off, turn it on and open the kit: it sounds the same, with FX and mix.
16. Package the kit (L1), copy the `.plkit` to `imports/` of another installation (or the same one), import it and open it.
17. Recovery: edit, wait more than 30 s, close the app without saving and open the most recent AUTOSAVE.
18. Record the save time of large kits on the SD card.

## Closing

19. All items at "yes" → 1.0 accepted. Record the results in `PROJECT_STATUS.md` (S0-01, S0-04, S0-07, S0-08) and close the milestone gates.
