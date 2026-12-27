#!/bin/bash
# PORTMASTER: pinball-lounge.zip, Retro Console Pinball Lounge.sh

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

source $controlfolder/control.txt
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls

GAMEDIR="/$directory/ports/pinball-lounge"
ROMS="/$directory"

cd "$GAMEDIR" || exit 1
mkdir -p "$GAMEDIR/data" "$GAMEDIR/roms"
# the log of the last run is kept too: the speed counts are in it
[ -f log.txt ] && mv -f log.txt log-before.txt
exec > >(tee "$GAMEDIR/log.txt") 2>&1

echo "${CFW_NAME} ${CFW_VERSION}, ${DEVICE_NAME}, ${DEVICE_ARCH}, ${DISPLAY_WIDTH}x${DISPLAY_HEIGHT}, sticks: ${ANALOG_STICKS}"
uname -a
# only read: how the processor is set, to make sense of the speeds in this log
for f in scaling_governor scaling_cur_freq scaling_max_freq; do
  [ -r /sys/devices/system/cpu/cpu0/cpufreq/$f ] && echo "$f: $(cat /sys/devices/system/cpu/cpu0/cpufreq/$f)"
done
for f in governor cur_freq max_freq; do
  [ -r /sys/class/devfreq/ff400000.gpu/$f ] && echo "graphics $f: $(cat /sys/class/devfreq/ff400000.gpu/$f)"
done

export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
$ESUDO chmod +x "$GAMEDIR/pinball-lounge.${DEVICE_ARCH:-aarch64}"

pm_platform_helper "$GAMEDIR/pinball-lounge.${DEVICE_ARCH:-aarch64}"
# the player's own games: all of the port's folder, and those of the consoles' folders whose names say pinball
"$GAMEDIR/pinball-lounge.${DEVICE_ARCH:-aarch64}" -data "$GAMEDIR/data" -roms "$GAMEDIR/roms" \
  -look "$ROMS/gb" -look "$ROMS/gbc" -look "$ROMS/gba" -look "$ROMS/megadrive" -look "$ROMS/genesis" -look "$ROMS/md" -look "$ROMS/snes" -look "$ROMS/sfc"

pm_finish
