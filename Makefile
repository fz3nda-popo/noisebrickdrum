# ============================================================================
# Makefile для NoiseBrick Drum (4CH) — Anbernic RG35XX Plus (Knulli / SDL 1.2)
# ============================================================================

TARGET       := noisebrick_drum
SRC          := main.cpp
HEADERS      := src/config.h src/dsp.h src/sequencer.h src/ui.h

# Кросс-компилятор для Allwinner H700 (ARM64 Cortex-A53)
CROSS_PREFIX ?= aarch64-linux-gnu-
CXX          := $(CROSS_PREFIX)g++

# Флаги оптимизации под Cortex-A53 + путь поиска заголовков (-Isrc)
CXXFLAGS     := -std=c++17 -O3 -Wall -Wextra -march=armv8-a+crc -mtune=cortex-a53 -Isrc
LDFLAGS      := -lSDL -lpthread

# Директория сборки пакета для SD-карты
DIST_DIR     := dist

.PHONY: all desktop package clean

all: $(TARGET)

$(TARGET): $(SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(SRC) -o $(TARGET) $(LDFLAGS)

# Сборка для локального тестирования на Linux x86_64
desktop: $(SRC) $(HEADERS)
	g++ -std=c++17 -O2 -Wall -Wextra -Isrc $(SRC) -o $(TARGET)_desktop -lSDL -lpthread

# Упаковка готового релиза для копирования в /userdata/roms/ports/
package: $(TARGET)
	mkdir -p $(DIST_DIR)/noisebrick_drum/presets_drum
	mkdir -p $(DIST_DIR)/noisebrick_drum/records
	cp $(TARGET) $(DIST_DIR)/noisebrick_drum/
	cp "NoiseBrick Drum.sh" $(DIST_DIR)/
	chmod +x $(DIST_DIR)/noisebrick_drum/$(TARGET)
	chmod +x $(DIST_DIR)/"NoiseBrick Drum.sh"

clean:
	rm -f $(TARGET) $(TARGET)_desktop
	rm -rf $(DIST_DIR)
