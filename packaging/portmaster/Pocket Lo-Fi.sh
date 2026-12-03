#!/bin/bash
# Pocket Lo-Fi launcher for PortMaster on aarch64 firmwares (target: muOS on RG35XX Pro).
# Structure follows the PortMaster launcher conventions; see packaging/portmaster/README.md.

# Audio block in frames: 128, 256, 512 or 1024. 256 (5.3 ms at 48 kHz) ran without
# underruns on the RG35XX Pro (CON-08). If the sound crackles, raise it to 512
# (10.7 ms); 128 lowers latency but missed deadlines on the console.
AUDIO_FRAMES=256

# CPU frequency governor while the app runs. On the RG35XX Pro the default
# (schedutil) made the audio callback miss its deadline (CON-08); performance keeps
# the cores at full speed. The previous governor comes back on exit. Leave it empty
# to keep the firmware's choice.
CPU_GOVERNOR=performance

# Face buttons (ADR-040): labels when the firmware's SDL mapping follows the printed
# letters (A on the right, as on muOS for the RG35XX Pro); positions when SDL A is the
# bottom button. If A and B feel swapped, change it.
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
mkdir -p "$CONFDIR" "$GAMEDIR/userdata/samples" "$GAMEDIR/userdata/kits"
cd "$GAMEDIR" || exit 1

> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1
echo "Pocket Lo-Fi: CFW=$CFW_NAME arch=$DEVICE_ARCH display=${DISPLAY_WIDTH}x${DISPLAY_HEIGHT}"
uname -a
ldd --version 2>&1 | head -n 1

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
echo "CPU governor: $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null || echo unknown)"

# SDL preferences (window position) stay inside the port folder.
export XDG_DATA_HOME="$CONFDIR"
export LD_LIBRARY_PATH="$GAMEDIR/libs.${DEVICE_ARCH}:$LD_LIBRARY_PATH"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"

# No gptokeyb: Pocket Lo-Fi reads the controller through SDL GameController, and
# gptokeyb's Select+Start exit would collide with Select+Start (arm REC).
# Menu goes back one screen and quits from Perform.
pm_platform_helper "$GAMEDIR/pocket-lofi.${DEVICE_ARCH}"
./pocket-lofi.${DEVICE_ARCH} --perform-dev --data-root "$GAMEDIR/userdata" --theme dusty-jazz \
    --audio-frames "$AUDIO_FRAMES" --face-buttons "$FACE_BUTTONS"
restore_governors
pm_finish
