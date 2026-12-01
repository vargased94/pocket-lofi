#!/bin/bash
# Downloads the 18 CC0 files of the Versilian Community Sample Library (VCSL) used
# by the DUSTY demo, pinned to one repository commit, and verifies each file
# against its git blob SHA-1. The audio is not committed to this repository.
#
# Usage: tools/demo/fetch_vcsl.sh OUTPUT_DIR      (for example userdata/vcsl/raw)
# Source: https://github.com/sgossner/VCSL (CC0 1.0)
set -euo pipefail

out="${1:?Usage: fetch_vcsl.sh OUTPUT_DIR}"
list="$(cd "$(dirname "$0")" && pwd)/vcsl-files.tsv"
commit="$(sed -n 's/.*(commit \([0-9a-f]*\)).*/\1/p' "$list" | head -n 1)"
mkdir -p "$out"

failed=0
while IFS=$'\t' read -r blob size repofile; do
    [ -z "$blob" ] || [ "${blob:0:1}" = "#" ] && continue
    name="${repofile##*/}"
    encoded="$(python3 -I -c 'import sys, urllib.parse; print(urllib.parse.quote(sys.argv[1]))' "$repofile")"
    curl -sfL "https://raw.githubusercontent.com/sgossner/VCSL/$commit/$encoded" -o "$out/$name"
    if [ "$(git hash-object "$out/$name")" = "$blob" ]; then
        echo "ok   $size  $name"
    else
        echo "FAIL $name (hash mismatch)" >&2
        failed=1
    fi
done < "$list"
exit "$failed"
