#!/bin/bash
# Downloads the public-domain recording dug for the SATIE demo and verifies its
# SHA-1 against the value Wikimedia Commons publishes. The audio is not committed
# to this repository.
#
# Usage: tools/demo/fetch_satie.sh OUTPUT_DIR      (for example userdata/satie/raw)
# Source: Erik Satie, Gymnopedie No. 1, played by Robin Alciatore (Musopen, c. 2008),
# public domain: https://commons.wikimedia.org/wiki/File:Erik_Satie_-_gymnopedies_-_la_1_ere._lent_et_douloureux.ogg
set -euo pipefail

out="${1:?Usage: fetch_satie.sh OUTPUT_DIR}"
url="https://upload.wikimedia.org/wikipedia/commons/9/90/Erik_Satie_-_gymnopedies_-_la_1_ere._lent_et_douloureux.ogg"
sha1="96b2343c81047abd9723488d8540b5a2af688233"
size=3696351
file="$out/satie-gymnopedie1.ogg"
mkdir -p "$out"

curl -sfL -A "pocket-lofi-demo/1.0" "$url" -o "$file"
actual="$( (command -v sha1sum >/dev/null && sha1sum "$file" || shasum -a 1 "$file") | cut -d' ' -f1)"
if [ "$actual" = "$sha1" ] && [ "$(wc -c < "$file" | tr -d ' ')" = "$size" ]; then
    echo "ok   $size  ${file##*/}"
else
    echo "FAIL ${file##*/} (expected SHA-1 $sha1, got $actual)" >&2
    exit 1
fi
