#!/bin/bash
# Prepares the SATIE demo samples: two "samplings" of the dug record (cut in two
# when the app took WAVs up to 10 s; kept so CON-06 stays comparable) and five
# drums synthesized from scratch. Writes PROVENANCE.txt next to the WAVs. Needs ffmpeg and python3.
#
#   satie-intro.wav   2.97 s to 12.80 s of the record: four bars of Gmaj7 / Dmaj7
#   satie-melody.wav  12.80 s to 17.80 s: the first two bars of the melody
#   01-kick ... 05-rim.wav from tools/demo/synth_lofi_kit.py
# Both digs: mono, 48 kHz, PCM24 (ADR-036), peak -1.5 dBFS (+18.6 dB and +14 dB),
# 50 ms fade-out.
#
# Usage: tools/demo/prep_satie.sh RAW_DIR OUTPUT_DIR   (RAW_DIR from fetch_satie.sh)
set -euo pipefail

raw="${1:?Usage: prep_satie.sh RAW_DIR OUTPUT_DIR}"
out="${2:?Usage: prep_satie.sh RAW_DIR OUTPUT_DIR}"
demo="$(cd "$(dirname "$0")" && pwd)"
source="$raw/satie-gymnopedie1.ogg"
[ -f "$source" ] || { echo "Missing $source; run tools/demo/fetch_satie.sh first" >&2; exit 1; }
mkdir -p "$out"

cut() { # start duration gain fade-start output
    ffmpeg -hide_banner -loglevel error -y -ss "$1" -t "$2" -i "$source" -ac 1 -ar 48000 \
        -af "volume=$3,afade=t=out:st=$4:d=0.05" -c:a pcm_s24le "$out/$5"
}
cut 2.97 9.83 18.6dB 9.78 satie-intro.wav
cut 12.80 5.0 14dB 4.95 satie-melody.wav

drums="$(mktemp -d)"
trap 'rm -rf "$drums"' EXIT
python3 -I "$demo/synth_lofi_kit.py" "$drums"
for name in 01-kick 02-snare 03-hat 04-openhat 05-rim; do
    cp "$drums/$name.wav" "$out/"
done

cat > "$out/PROVENANCE.txt" <<'TEXT'
Pocket Lo-Fi - SATIE demo samples

satie-intro.wav, satie-melody.wav
  Work: Erik Satie, Gymnopedie No. 1 "Lent et douloureux" (1888).
  Performer: Robin Alciatore, via Musopen (c. 2008).
  Source: https://commons.wikimedia.org/wiki/File:Erik_Satie_-_gymnopedies_-_la_1_ere._lent_et_douloureux.ogg
  License: public domain (Wikimedia Commons). SHA-1 96b2343c81047abd9723488d8540b5a2af688233.
  intro: 2.97-12.80 s of the record (+18.6 dB); melody: 12.80-17.80 s (+14 dB).
  ffmpeg: mono, 48 kHz, PCM24, peak -1.5 dBFS, 50 ms fade-out. No other processing.

01-kick.wav ... 05-rim.wav
  Synthesized from scratch with tools/demo/synth_lofi_kit.py (no third-party audio).
TEXT
ls -l "$out"
