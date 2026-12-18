#!/bin/bash

# Путь к директории Ports на SD-карте Knulli
PORT_DIR="/userdata/roms/ports/noisebrick_drum"
cd "$PORT_DIR" || exit 1

# Создаем папки для пресетов и WAV-записей, если их еще нет
mkdir -p "$PORT_DIR/presets_drum"
mkdir -p "$PORT_DIR/records"

# Настройка переменных окружения SDL 1.2 для Anbernic RG35XX Plus
export SDL_VIDEODRIVER=fbcon
export SDL_FBDEV=/dev/fb0
export SDL_NOMOUSE=1
export SDL_AUDIODRIVER=alsa

# Переключаем процессор Allwinner H700 в режим performance (без троттлинга частоты)
if [ -f /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor ]; then
    OLD_GOV=$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor)
    echo performance > /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor
fi

# Запуск синтезатора
chmod +x ./noisebrick_drum
./noisebrick_drum > ./log.txt 2>&1

# Возвращаем исходный режим энергосбережения после выхода
if [ -n "$OLD_GOV" ]; then
    echo "$OLD_GOV" > /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor
fi

exit 0
