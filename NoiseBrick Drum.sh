#!/bin/bash

PORT_DIR="/userdata/roms/ports/noisebrick_drum"
cd "$PORT_DIR" || exit 1

mkdir -p "$PORT_DIR/presets_drum"
mkdir -p "$PORT_DIR/records"

# Убираем fbcon — Knulli использует DRM/KMS через sdl12-compat
unset SDL_VIDEODRIVER
unset SDL_FBDEV
unset SDL_AUDIODRIVER
export SDL_NOMOUSE=1

# Если в Knulli запущен Sway/Wayland или нужен DRM-бэкенд для sdl12-compat:
export SDL12COMPAT_USE_GAMECONTROLLERS=1

# Переключаем CPU Allwinner H700 в режим максимальной производительности
if [ -f /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor ]; then
    OLD_GOV=$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor)
    echo performance > /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor
fi

chmod +x ./noisebrick_drum
./noisebrick_drum > ./log.txt 2>&1

if [ -n "$OLD_GOV" ]; then
    echo "$OLD_GOV" > /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor
fi

exit 0
