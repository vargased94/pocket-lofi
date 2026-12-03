#!/bin/bash
# Pocket Lo-Fi automatic test run (CON-06) for PortMaster on aarch64 firmwares
# (target: muOS on RG35XX Pro). It plays the SATIE session by itself (about eight
# minutes: samples, chops, sequencer, FX, mix, SONG, save and 40 pad hits) and
# writes a report. DO NOT TOUCH THE CONTROLS while it runs: the test drives the
# built-in pad. Results go to ports/pocketlofi/ensayos/DATE-TIME/:
#   informe.txt  steps, pages, status messages, audio callback load and frame cost
#                per second, memory, input-to-audio latency and a summary
#   log.txt      firmware, kernel, glibc, CPU and the program output
#   screenshots/ and kits/SATIE: what the session made
# See packaging/portmaster/README.md.

# Audio block, CPU governor and face buttons, as in Pocket Lo-Fi.sh.
AUDIO_FRAMES=256
CPU_GOVERNOR=performance
FACE_BUTTONS=labels

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}

if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source "$controlfolder/control.txt"
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls

GAMEDIR="/$directory/ports/pocketlofi"
CONFDIR="$GAMEDIR/conf"
RUN="$GAMEDIR/ensayos/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$CONFDIR" "$RUN"
cd "$GAMEDIR" || exit 1
# Each run starts from a fresh data folder, so the save of SATIE never collides.
cp -R "$GAMEDIR/ensayo/samples" "$RUN/samples"

exec > >(tee "$RUN/log.txt") 2>&1
# Save every core's governor before changing any: the cores may share one policy.
saved_governors=()
if [ -n "$CPU_GOVERNOR" ]; then
  for gov in /sys/devices/system/cpu/cpu[0-9]*/cpufreq/scaling_governor; do
    [ -w "$gov" ] && grep -qw "$CPU_GOVERNOR" "${gov%/*}/scaling_available_governors" 2>/dev/null &&
      saved_governors+=("$gov=$(cat "$gov")")
  done
  for entry in "${saved_governors[@]}"; do echo "$CPU_GOVERNOR" > "${entry%%=*}"; done
fi
restore_governors() {
  for entry in "${saved_governors[@]}"; do echo "${entry#*=}" > "${entry%%=*}" 2>/dev/null; done
}
echo "Pocket Lo-Fi ensayo: CFW=$CFW_NAME arch=$DEVICE_ARCH display=${DISPLAY_WIDTH}x${DISPLAY_HEIGHT} frames=$AUDIO_FRAMES"
uname -a
ldd --version 2>&1 | head -n 1
grep -m 1 -i -E "model name|hardware" /proc/cpuinfo
for cpu in /sys/devices/system/cpu/cpu[0-9]*/cpufreq; do
  [ -d "$cpu" ] && echo "${cpu%/cpufreq}: governor=$(cat "$cpu/scaling_governor" 2>/dev/null) cur_khz=$(cat "$cpu/scaling_cur_freq" 2>/dev/null) max_khz=$(cat "$cpu/scaling_max_freq" 2>/dev/null)"
done
free 2>/dev/null | head -n 2

export XDG_DATA_HOME="$CONFDIR"
export LD_LIBRARY_PATH="$GAMEDIR/libs.${DEVICE_ARCH}:$LD_LIBRARY_PATH"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"

pm_platform_helper "$GAMEDIR/tools/pocket-lofi-e2e.${DEVICE_ARCH}"
./tools/pocket-lofi-e2e.${DEVICE_ARCH} ensayo/ensayo.txt --data-root "$RUN" --theme dusty-jazz \
    --latency-probe --audio-frames "$AUDIO_FRAMES" \
    --face-buttons "$FACE_BUTTONS" --report "$RUN/informe.txt"
echo "exit status $?"
restore_governors
sync
pm_finish
