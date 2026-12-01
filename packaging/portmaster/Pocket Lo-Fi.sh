#!/bin/bash
# Pocket Lo-Fi launcher for PortMaster on aarch64 firmwares (target: muOS on RG35XX Pro).
# Structure follows the PortMaster launcher conventions; see packaging/portmaster/README.md.

# Audio block in frames: 128, 256, 512 or 1024. If the sound crackles, raise it
# (256, then 512). Larger blocks add latency: 512 frames are 10.7 ms at 48 kHz.
AUDIO_FRAMES=128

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

# SDL preferences (window position) stay inside the port folder.
export XDG_DATA_HOME="$CONFDIR"
export LD_LIBRARY_PATH="$GAMEDIR/libs.${DEVICE_ARCH}:$LD_LIBRARY_PATH"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"

# No gptokeyb: Pocket Lo-Fi reads the controller through SDL GameController, and
# gptokeyb's Select+Start exit would collide with Select+Start (arm REC).
# Menu goes back one screen and quits from Perform.
pm_platform_helper "$GAMEDIR/pocket-lofi.${DEVICE_ARCH}"
./pocket-lofi.${DEVICE_ARCH} --perform-dev --data-root "$GAMEDIR/userdata" --theme dusty-jazz \
    --audio-frames "$AUDIO_FRAMES"
pm_finish
