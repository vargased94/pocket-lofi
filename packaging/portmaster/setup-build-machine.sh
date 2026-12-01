#!/bin/bash
# Prepares the Debian 11 (bullseye) arm64 build machine used by build-port.sh.
# Run as root inside that machine, from the repository root:
#   orb create --arch arm64 debian:bullseye plf-build
#   orb -m plf-build -u root packaging/portmaster/setup-build-machine.sh
#
# Installs build-essential, CMake from bullseye-backports, zip, python3,
# rsvg-convert, binutils and file from archive.debian.org, then builds the
# official SDL2 release (checked against its sha256) into SDL2_PREFIX. That SDL2
# is only linked against; the console provides its own libSDL2-2.0.so.0.
set -euo pipefail

SDL_VERSION=2.32.10
SDL_SHA256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
SDL2_PREFIX="${SDL2_PREFIX:-/opt/sdl2}"

[ "$(uname -m)" = "aarch64" ] || { echo "Run on an aarch64 build machine" >&2; exit 1; }
. /etc/os-release
[ "${VERSION_CODENAME:-}" = "bullseye" ] || { echo "Needs Debian 11 (bullseye) for glibc 2.31" >&2; exit 1; }

# Bullseye left the main mirrors; its archive has no fresh Release dates.
cat > /etc/apt/sources.list <<'EOF'
deb http://archive.debian.org/debian bullseye main
deb http://archive.debian.org/debian-security bullseye-security main
deb http://archive.debian.org/debian bullseye-backports main
EOF
echo 'Acquire::Check-Valid-Until "false";' > /etc/apt/apt.conf.d/99pocket-lofi-archive
apt-get update
DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential zip python3 librsvg2-bin binutils file curl ca-certificates
DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends -t bullseye-backports cmake

if [ ! -f "$SDL2_PREFIX/lib/cmake/SDL2/SDL2Config.cmake" ]; then
    work="$(mktemp -d)"
    trap 'rm -rf "$work"' EXIT
    curl -fsSL -o "$work/SDL2.tar.gz" "https://www.libsdl.org/release/SDL2-$SDL_VERSION.tar.gz"
    echo "$SDL_SHA256  $work/SDL2.tar.gz" | sha256sum -c -
    tar -xzf "$work/SDL2.tar.gz" -C "$work"
    cmake -S "$work/SDL2-$SDL_VERSION" -B "$work/build" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$SDL2_PREFIX" -DSDL_STATIC=OFF -DSDL_TEST=OFF
    cmake --build "$work/build" -j"$(nproc)"
    cmake --install "$work/build"
fi

gcc --version | head -1
cmake --version | head -1
ldd --version | head -1
ls "$SDL2_PREFIX/lib/cmake/SDL2/SDL2Config.cmake"
