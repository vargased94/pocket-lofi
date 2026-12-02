#!/bin/bash
# Builds the aarch64 binary and the PortMaster zip for muOS (RG35XX Pro).
#
# Run inside a Linux arm64 build machine with glibc 2.31 (Debian 11 bullseye),
# GCC 10+, CMake 3.21+, zip, python3, rsvg-convert and SDL2 2.32.10 installed in
# SDL2_PREFIX (headers and the library to link against; the console provides its
# own libSDL2-2.0.so.0 at run time). See packaging/portmaster/README.md.
#
# The automatic test run (CON-06, "Pocket Lo-Fi Ensayo.sh") travels with the port
# when the SATIE samples exist in SATIE_SAMPLES (default userdata/satie/samples;
# make them with tools/demo/fetch_satie.sh and tools/demo/prep_satie.sh).
#
# Usage: packaging/portmaster/build-port.sh   (from the repository root)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SDL2_PREFIX="${SDL2_PREFIX:-/opt/sdl2}"
SATIE_SAMPLES="${SATIE_SAMPLES:-$ROOT/userdata/satie/samples}"
BUILD="$ROOT/build/muos-aarch64"
OUT="$ROOT/build/portmaster"
STAGE="$OUT/stage"
PORT="$STAGE/pocketlofi"

[ "$(uname -m)" = "aarch64" ] || { echo "Run on an aarch64 build machine" >&2; exit 1; }

cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DSDL2_DIR="$SDL2_PREFIX/lib/cmake/SDL2" \
    -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc"
cmake --build "$BUILD" -j"$(nproc)"
(cd "$BUILD" && LD_LIBRARY_PATH="$SDL2_PREFIX/lib" ctest --output-on-failure)

rm -rf "$STAGE"
mkdir -p "$PORT/licenses" "$PORT/userdata/samples" "$PORT/userdata/kits" "$PORT/userdata/exports" "$PORT/userdata/imports"
cp "$ROOT/packaging/portmaster/Pocket Lo-Fi.sh" "$STAGE/"
chmod 755 "$STAGE/Pocket Lo-Fi.sh"
install -m 755 "$BUILD/pocket-lofi" "$PORT/pocket-lofi.aarch64"
strip "$PORT/pocket-lofi.aarch64"
# The port promises glibc 2.17 (aarch64 baseline); fail if a symbol needs more.
# perf-bench (PF-01) travels with the port to measure the render cost on the console.
mkdir -p "$PORT/tools"
install -m 755 "$BUILD/perf-bench" "$PORT/tools/perf-bench.aarch64"
strip "$PORT/tools/perf-bench.aarch64"
# The e2e driver (CON-06) runs the automatic test session and writes its report.
install -m 755 "$BUILD/pocket-lofi-e2e" "$PORT/tools/pocket-lofi-e2e.aarch64"
strip "$PORT/tools/pocket-lofi-e2e.aarch64"
for binary in "$PORT/pocket-lofi.aarch64" "$PORT/tools/perf-bench.aarch64" "$PORT/tools/pocket-lofi-e2e.aarch64"; do
    GLIBC_MAX="$(objdump -T "$binary" | grep -o 'GLIBC_[0-9.]*' | sort -V -u | tail -1)"
    [ "$GLIBC_MAX" = "GLIBC_2.17" ] || { echo "$binary needs $GLIBC_MAX; see src/core/glibc_compat.hpp" >&2; exit 1; }
done
cp "$ROOT/packaging/portmaster/port.json" "$ROOT/packaging/portmaster/gameinfo.xml" "$PORT/"
cp "$ROOT/packaging/portmaster/PORT_README.md" "$PORT/README.md"
cp "$ROOT/LICENSE" "$PORT/licenses/Pocket-Lo-Fi-MIT.txt"
cp "$ROOT/assets/fonts/DejaVu-LICENSE.txt" "$PORT/licenses/DejaVu-LICENSE.txt"
cp /usr/share/doc/libstdc++6/copyright "$PORT/licenses/libstdc++-copyright.txt"
cp "$SDL2_PREFIX/share/licenses/SDL2/LICENSE.txt" "$PORT/licenses/SDL2-zlib.txt" 2>/dev/null ||
    echo "SDL2 is provided by the system under the zlib license: https://www.libsdl.org/license.php" > "$PORT/licenses/SDL2-zlib.txt"
python3 -I "$ROOT/tools/make_test_samples.py" "$PORT/userdata/samples"
rsvg-convert -w 640 -h 480 "$ROOT/design/mockups/dusty-jazz/perform.svg" -o "$PORT/screenshot.png"

launchers=("Pocket Lo-Fi.sh")
if [ -f "$SATIE_SAMPLES/satie-intro.wav" ] && [ -f "$SATIE_SAMPLES/satie-melody.wav" ]; then
    mkdir -p "$PORT/ensayo/samples"
    for name in 01-kick 02-snare 03-hat 04-openhat 05-rim satie-intro satie-melody; do
        cp "$SATIE_SAMPLES/$name.wav" "$PORT/ensayo/samples/"
    done
    cp "$SATIE_SAMPLES/PROVENANCE.txt" "$PORT/ensayo/PROVENANCE.txt"
    python3 -I "$ROOT/tools/demo/session_satie.py" console > "$PORT/ensayo/ensayo.txt"
    cp "$ROOT/packaging/portmaster/Pocket Lo-Fi Ensayo.sh" "$STAGE/"
    chmod 755 "$STAGE/Pocket Lo-Fi Ensayo.sh"
    launchers+=("Pocket Lo-Fi Ensayo.sh")
else
    echo "WARNING: no SATIE samples in $SATIE_SAMPLES; the port is built without the automatic test run" >&2
fi

rm -f "$OUT/pocketlofi.zip"
(cd "$STAGE" && zip -q -r -X "$OUT/pocketlofi.zip" "${launchers[@]}" pocketlofi)
(cd "$OUT" && sha256sum pocketlofi.zip > pocketlofi.zip.sha256)
file "$PORT/pocket-lofi.aarch64"
cat "$OUT/pocketlofi.zip.sha256"
