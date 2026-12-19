#include "config.h"
#include "dsp.h"
#include "sequencer.h"
#include "ui.h"

#include <SDL/SDL.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sys/stat.h>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <direct.h>
#define NB_MKDIR(path) _mkdir(path)
#else
#define NB_MKDIR(path) mkdir(path, 0755)
#endif

namespace nb {

// ============================================================================
// LOCK-FREE КОЛЬЦЕВОЙ WAV-РЕКОРДЕР (44.1 kHz, 16-bit Stereo PCM)
// ============================================================================
class WavRecorder {
public:
    static constexpr size_t RING_SAMPLES = 44100 * 2 * 4;

    WavRecorder() : ring_(RING_SAMPLES, 0) {}

    ~WavRecorder() {
        stop();
    }

    bool start(char* outFileName, size_t outNameSize) {
        if (recording_.load()) return false;

        NB_MKDIR(RECORDS_DIR);

        char fullPath[128];
        char shortName[40];
        for (int idx = 1; idx <= 9999; ++idx) {
            std::snprintf(shortName, sizeof(shortName), "nb_drum_%04d.wav", idx);
            std::snprintf(fullPath, sizeof(fullPath), "%s/%s", RECORDS_DIR, shortName);
            FILE* test = std::fopen(fullPath, "rb");
            if (!test) {
                break;
            }
            std::fclose(test);
        }

        file_ = std::fopen(fullPath, "wb");
        if (!file_) return false;

        if (outFileName && outNameSize > 0) {
            std::snprintf(outFileName, outNameSize, "%s", shortName);
        }

        uint8_t header[44]{};
        std::fwrite(header, 1, 44, file_);

        writePos_.store(0);
        readPos_.store(0);
        dataBytesWritten_ = 0;
        recording_.store(true);

        writerThread_ = std::thread(&WavRecorder::writerLoop, this);
        return true;
    }

    void stop() {
        if (!recording_.load()) return;
        recording_.store(false);
        if (writerThread_.joinable()) {
            writerThread_.join();
        }
        if (file_) {
            writeWavHeader(file_, dataBytesWritten_);
            std::fclose(file_);
            file_ = nullptr;
        }
    }

    bool isRecording() const {
        return recording_.load();
    }

    inline void pushStereo(int16_t l, int16_t r) {
        if (!recording_.load(std::memory_order_relaxed)) return;

        size_t w = writePos_.load(std::memory_order_relaxed);
        size_t nextW = (w + 2) % RING_SAMPLES;
        if (nextW == readPos_.load(std::memory_order_acquire)) {
            return;
        }
        ring_[w] = l;
        ring_[w + 1] = r;
        writePos_.store(nextW, std::memory_order_release);
    }

private:
    void writerLoop() {
        int16_t chunk[2048];
        while (recording_.load(std::memory_order_acquire) ||
               readPos_.load(std::memory_order_acquire) != writePos_.load(std::memory_order_acquire)) {
            size_t r = readPos_.load(std::memory_order_relaxed);
            size_t w = writePos_.load(std::memory_order_acquire);

            size_t count = 0;
            while (r != w && count < 2048) {
                chunk[count++] = ring_[r];
                r = (r + 1) % RING_SAMPLES;
            }

            if (count > 0) {
                readPos_.store(r, std::memory_order_release);
                size_t bytes = count * sizeof(int16_t);
                std::fwrite(chunk, 1, bytes, file_);
                dataBytesWritten_ += static_cast<uint32_t>(bytes);
            } else {
                SDL_Delay(5);
            }
        }
    }

    static void writeWavHeader(FILE* f, uint32_t dataSize) {
        std::fseek(f, 0, SEEK_SET);
        uint32_t chunkSize = 36 + dataSize;
        uint16_t audioFormat = 1;
        uint16_t numChannels = 2;
        uint32_t sampleRate = SAMPLE_RATE;
        uint16_t bitsPerSample = 16;
        uint32_t byteRate = sampleRate * numChannels * (bitsPerSample / 8);
        uint16_t blockAlign = numChannels * (bitsPerSample / 8);
        uint32_t subchunk1Size = 16;

        std::fwrite("RIFF", 1, 4, f);
        std::fwrite(&chunkSize, 4, 1, f);
        std::fwrite("WAVE", 1, 4, f);
        std::fwrite(&fmtMarker(), 1, 4, f);
        std::fwrite(&subchunk1Size, 4, 1, f);
        std::fwrite(&audioFormat, 2, 1, f);
        std::fwrite(&numChannels, 2, 1, f);
        std::fwrite(&sampleRate, 4, 1, f);
        std::fwrite(&byteRate, 4, 1, f);
        std::fwrite(&blockAlign, 2, 1, f);
        std::fwrite(&bitsPerSample, 2, 1, f);
        std::fwrite("data", 1, 4, f);
        std::fwrite(&dataSize, 4, 1, f);
    }

    static const char (&fmtMarker())[5] {
        static constexpr char kFmt[5] = "fmt ";
        return kFmt;
    }

    std::vector<int16_t> ring_;
    std::atomic<size_t> writePos_{0};
    std::atomic<size_t> readPos_{0};
    std::atomic<bool> recording_{false};
    FILE* file_ = nullptr;
    uint32_t dataBytesWritten_ = 0;
    std::thread writerThread_;
};

// ============================================================================
// МОНИТОРИНГ CPU (/proc/stat) И УПРАВЛЕНИЕ ПОДСВЕТКОЙ (/sys/class/backlight)
// ============================================================================
class CpuMonitor {
public:
    float update() {
        FILE* f = std::fopen(PROC_STAT_PATH, "r");
        if (!f) return lastLoad_;

        unsigned long long user = 0, nice = 0, sys = 0, idle = 0, iowait = 0, irq = 0, softirq = 0;
        int parsed = std::fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu",
                                 &user, &nice, &sys, &idle, &iowait, &irq, &softirq);
        std::fclose(f);

        if (parsed >= 4) {
            unsigned long long totalIdle = idle + iowait;
            unsigned long long totalActive = user + nice + sys + irq + softirq;
            unsigned long long total = totalIdle + totalActive;

            if (prevTotal_ > 0 && total > prevTotal_) {
                unsigned long long diffTotal = total - prevTotal_;
                unsigned long long diffIdle = totalIdle - prevIdle_;
                lastLoad_ = clampf(100.0f * static_cast<float>(diffTotal - diffIdle) / static_cast<float>(diffTotal), 0.0f, 100.0f);
            }
            prevTotal_ = total;
            prevIdle_ = totalIdle;
        }
        return lastLoad_;
    }

private:
    unsigned long long prevTotal_ = 0;
    unsigned long long prevIdle_ = 0;
    float lastLoad_ = 0.0f;
};

class BacklightManager {
public:
    void init() {
        FILE* fm = std::fopen(MAX_BL_PATH, "r");
        if (fm) {
            int m = 255;
            if (std::fscanf(fm, "%d", &m) == 1 && m > 0) maxBrightness_ = m;
            std::fclose(fm);
        }

        FILE* fc = std::fopen(BACKLIGHT_PATH, "r");
        if (fc) {
            int c = maxBrightness_;
            if (std::fscanf(fc, "%d", &c) == 1) {
                currentPct_ = std::clamp((c * 100) / maxBrightness_, 10, 100);
            }
            std::fclose(fc);
        }
    }

    void adjust(int deltaPct) {
        currentPct_ = std::clamp(currentPct_ + deltaPct, 10, 100);
        int raw = (currentPct_ * maxBrightness_) / 100;
        FILE* f = std::fopen(BACKLIGHT_PATH, "w");
        if (f) {
            std::fprintf(f, "%d\n", raw);
            std::fclose(f);
        }
    }

    int getPercent() const { return currentPct_; }

private:
    int maxBrightness_ = 255;
    int currentPct_ = 80;
};

// ============================================================================
// СИНХРОНИЗАЦИЯ ЯЧЕЕК ПАМЯТИ ПАТТЕРНОВ M01..M16
// ============================================================================
inline void saveChannelsToSlot(DrumPreset& preset, int slotIdx, const char* customTag = nullptr, bool createIfEmpty = false) {
    if (slotIdx < 0 || slotIdx >= NUM_PATTERN_SLOTS) return;
    PatternSlot& sl = preset.slots[slotIdx];
    if (!sl.used && !createIfEmpty) return;
    sl.used = true;
    if (sl.repeats < 1 || sl.repeats > 16) sl.repeats = 2;
    sl.channels = preset.channels;
    if (customTag) {
        std::snprintf(sl.tag, sizeof(sl.tag), "%s", customTag);
    } else if (std::strcmp(sl.tag, "EMPTY") == 0 || sl.tag[0] == '\0') {
        std::snprintf(sl.tag, sizeof(sl.tag), "PAT%02d", slotIdx + 1);
    }
}


inline void loadSlotToChannels(DrumPreset& preset, int slotIdx) {
    if (slotIdx < 0 || slotIdx >= NUM_PATTERN_SLOTS) return;
    if (!preset.slots[slotIdx].used) return;
    preset.channels = preset.slots[slotIdx].channels;
}

// ============================================================================
// 5 ЗАВОДСКИХ ЖАНРОВЫХ ПРЕСЕТОВ (ELECTRO, DNB, HIPHOP, JAZZ, TRIPHOP)
// ============================================================================
void initFactoryPreset(int index, DrumPreset& preset, DrumSequencer& seq) {
    preset = DrumPreset{};
    preset.isSaved = false;
    preset.loopPlay = true;
    int genre = ((index >= 0 && index < NUM_FACTORY_PRESETS) ? index : 0);

    switch (genre) {
        case 0: { // P01: ELECTRO (128 BPM)
            preset.bpm = 128.0f;
            preset.swing = 0.06f;

            ChannelParams& c0 = preset.channels[0];
            c0.source = SynthSource::FM_SUB; c0.pitch = 34.0f; c0.shape = 0.68f; c0.decay = 0.34f;
            c0.distMode = DistMode::SOFT; c0.drive = 0.35f; c0.cutoff = 0.72f; c0.resonance = 0.22f;
            c0.fltMode = FilterMode::LP; c0.revSend = 0.04f; c0.volume = 0.90f;
            for (int s : {0, 4, 8, 12, 14}) { c0.steps[s].active = true; c0.steps[s].accent = (s == 0 || s == 8); }

            ChannelParams& c1 = preset.channels[1];
            c1.source = SynthSource::X_MOD; c1.pitch = 50.0f; c1.shape = 0.45f; c1.decay = 0.28f;
            c1.distMode = DistMode::HARD; c1.drive = 0.40f; c1.cutoff = 0.85f; c1.resonance = 0.25f;
            c1.fltMode = FilterMode::BP; c1.revSend = 0.28f; c1.volume = 0.82f;
            for (int s : {4, 12}) { c1.steps[s].active = true; c1.steps[s].accent = true; }
            c1.steps[15].active = true; c1.steps[15].tapeReverse = true;

            ChannelParams& c2 = preset.channels[2];
            c2.source = SynthSource::MTL_6; c2.pitch = 66.0f; c2.shape = 0.75f; c2.decay = 0.14f;
            c2.distMode = DistMode::FOLD; c2.drive = 0.30f; c2.cutoff = 0.80f; c2.resonance = 0.35f;
            c2.fltMode = FilterMode::HP; c2.length = 13; c2.algo = RhythmAlgo::EUCLID; c2.euclidHits = 5;
            c2.revSend = 0.22f; c2.pan = -0.25f; c2.volume = 0.72f;
            seq.regenerateChannelPattern(c2, 2);

            ChannelParams& c3 = preset.channels[3];
            c3.source = SynthSource::NOI_W; c3.pitch = 74.0f; c3.shape = 0.82f; c3.decay = 0.10f;
            c3.distMode = DistMode::BITS; c3.drive = 0.25f; c3.cutoff = 0.75f; c3.resonance = 0.20f;
            c3.fltMode = FilterMode::HP; c3.revSend = 0.18f; c3.pan = 0.25f; c3.volume = 0.70f;
            for (int s = 2; s < 16; s += 4) { c3.steps[s].active = true; c3.steps[s].accent = (s == 10); }
            break;
        }

        case 1: { // P02: DRUM N BASS (172 BPM)
            preset.bpm = 172.0f;
            preset.swing = 0.0f;

            ChannelParams& c0 = preset.channels[0];
            c0.source = SynthSource::FM_SUB; c0.pitch = 38.0f; c0.shape = 0.78f; c0.decay = 0.24f;
            c0.distMode = DistMode::HARD; c0.drive = 0.45f; c0.cutoff = 0.78f; c0.resonance = 0.25f;
            c0.revSend = 0.05f; c0.volume = 0.92f;
            for (int s : {0, 10}) { c0.steps[s].active = true; c0.steps[s].accent = true; }

            ChannelParams& c1 = preset.channels[1];
            c1.source = SynthSource::NOI_P; c1.pitch = 54.0f; c1.shape = 0.62f; c1.decay = 0.22f;
            c1.distMode = DistMode::HARD; c1.drive = 0.50f; c1.cutoff = 0.90f; c1.resonance = 0.30f;
            c1.fltMode = FilterMode::BP; c1.revSend = 0.24f; c1.volume = 0.88f;
            for (int s : {4, 12}) { c1.steps[s].active = true; c1.steps[s].accent = true; }
            c1.steps[7].active = true; c1.steps[7].prob = StepProb::PROB_75;
            c1.steps[9].active = true; c1.steps[9].prob = StepProb::PROB_75;
            c1.steps[15].active = true; c1.steps[15].ratchet = RatchetMode::R_X2;

            ChannelParams& c2 = preset.channels[2];
            c2.source = SynthSource::NOI_W; c2.pitch = 80.0f; c2.shape = 0.88f; c2.decay = 0.07f;
            c2.distMode = DistMode::SOFT; c2.drive = 0.20f; c2.cutoff = 0.85f; c2.fltMode = FilterMode::HP;
            c2.revSend = 0.15f; c2.pan = 0.20f; c2.volume = 0.72f;
            for (int s = 0; s < 16; s += 2) { c2.steps[s].active = true; c2.steps[s].accent = (s % 4 == 2); }
            c2.steps[14].ratchet = RatchetMode::R_X2;

            ChannelParams& c3 = preset.channels[3];
            c3.source = SynthSource::X_MOD; c3.pitch = 30.0f; c3.shape = -0.55f; c3.decay = 0.42f;
            c3.distMode = DistMode::FOLD; c3.drive = 0.55f; c3.cutoff = 0.55f; c3.resonance = 0.45f;
            c3.revSend = 0.35f; c3.pan = -0.20f; c3.volume = 0.74f;
            c3.steps[0].active = true; c3.steps[14].active = true; c3.steps[14].tapeReverse = true;
            break;
        }

        case 2: { // P03: HIPHOP / BOOM-BAP (92 BPM, SWING 38%)
            preset.bpm = 92.0f;
            preset.swing = 0.38f;

            ChannelParams& c0 = preset.channels[0];
            c0.source = SynthSource::FM_SUB; c0.pitch = 32.0f; c0.shape = 0.55f; c0.decay = 0.45f;
            c0.distMode = DistMode::SOFT; c0.drive = 0.42f; c0.cutoff = 0.58f; c0.resonance = 0.18f;
            c0.revSend = 0.03f; c0.volume = 0.94f;
            for (int s : {0, 3, 7, 10, 11}) { c0.steps[s].active = true; c0.steps[s].accent = (s == 0 || s == 10); }

            ChannelParams& c1 = preset.channels[1];
            c1.source = SynthSource::NOI_P; c1.pitch = 48.0f; c1.shape = 0.50f; c1.decay = 0.30f;
            c1.distMode = DistMode::BITS; c1.drive = 0.38f; c1.cutoff = 0.74f; c1.resonance = 0.22f;
            c1.revSend = 0.32f; c1.volume = 0.86f;
            for (int s : {4, 12}) { c1.steps[s].active = true; c1.steps[s].accent = true; }

            ChannelParams& c2 = preset.channels[2];
            c2.source = SynthSource::NOI_W; c2.pitch = 72.0f; c2.shape = 0.80f; c2.decay = 0.09f;
            c2.distMode = DistMode::BITS; c2.drive = 0.32f; c2.cutoff = 0.70f; c2.fltMode = FilterMode::HP;
            c2.revSend = 0.16f; c2.pan = -0.18f; c2.volume = 0.68f;
            for (int s = 0; s < 16; s += 2) { c2.steps[s].active = true; c2.steps[s].accent = (s % 4 == 0); }

            ChannelParams& c3 = preset.channels[3];
            c3.source = SynthSource::COMB; c3.pitch = 43.0f; c3.shape = 0.20f; c3.decay = 0.48f;
            c3.distMode = DistMode::SOFT; c3.drive = 0.25f; c3.cutoff = 0.50f; c3.resonance = 0.30f;
            c3.revSend = 0.35f; c3.pan = 0.22f; c3.volume = 0.70f;
            c3.steps[6].active = true; c3.steps[14].active = true;
            c3.steps[14].plock.hasPitch = true; c3.steps[14].plock.pitchOffset = -5.0f;
            break;
        }

        case 3: { // P04: EXPERIMENTAL JAZZ (116 BPM, SWING 45%, POLYMETRIC)
            preset.bpm = 116.0f;
            preset.swing = 0.45f;
            preset.reverb.mix = 0.32f;
            preset.reverb.size = 0.68f;

            ChannelParams& c0 = preset.channels[0];
            c0.source = SynthSource::COMB; c0.pitch = 36.0f; c0.shape = 0.35f; c0.decay = 0.42f;
            c0.distMode = DistMode::SOFT; c0.drive = 0.20f; c0.cutoff = 0.62f; c0.resonance = 0.25f;
            c0.scaleIndex = 4; c0.perlinAmt = 0.35f; c0.revSend = 0.18f; c0.volume = 0.85f;
            for (int s : {0, 6, 9, 14}) { c0.steps[s].active = true; c0.steps[s].accent = (s == 0 || s == 9); }

            ChannelParams& c1 = preset.channels[1];
            c1.source = SynthSource::NOI_P; c1.pitch = 56.0f; c1.shape = 0.40f; c1.decay = 0.26f;
            c1.distMode = DistMode::SOFT; c1.drive = 0.18f; c1.cutoff = 0.80f; c1.fltMode = FilterMode::BP;
            c1.revSend = 0.36f; c1.pan = -0.22f; c1.volume = 0.76f;
            for (int s : {3, 7, 11, 15}) { c1.steps[s].active = true; c1.steps[s].prob = StepProb::PROB_75; }
            c1.steps[12].active = true; c1.steps[12].accent = true;

            ChannelParams& c2 = preset.channels[2];
            c2.source = SynthSource::MTL_6; c2.pitch = 76.0f; c2.shape = 0.65f; c2.decay = 0.18f;
            c2.distMode = DistMode::SOFT; c2.drive = 0.15f; c2.cutoff = 0.88f; c2.fltMode = FilterMode::HP;
            c2.revSend = 0.30f; c2.pan = 0.28f; c2.volume = 0.72f;
            for (int s : {0, 4, 7, 8, 12, 15}) { c2.steps[s].active = true; c2.steps[s].accent = (s == 4 || s == 12); }

            ChannelParams& c3 = preset.channels[3];
            c3.source = SynthSource::GRAN; c3.pitch = 60.0f; c3.shape = -0.35f; c3.decay = 0.50f;
            c3.distMode = DistMode::RING; c3.drive = 0.22f; c3.cutoff = 0.65f; c3.length = 11;
            c3.algo = RhythmAlgo::EUCLID; c3.euclidHits = 4; c3.revSend = 0.45f; c3.volume = 0.66f;
            seq.regenerateChannelPattern(c3, 3);
            break;
        }

        case 4: { // P05: TRIPHOP / DOWNTEMPO (84 BPM)
            preset.bpm = 84.0f;
            preset.swing = 0.22f;
            preset.reverb.mix = 0.40f;
            preset.reverb.size = 0.82f;
            preset.reverb.cutoff = 0.48f;

            ChannelParams& c0 = preset.channels[0];
            c0.source = SynthSource::FM_SUB; c0.pitch = 30.0f; c0.shape = 0.48f; c0.decay = 0.58f;
            c0.distMode = DistMode::SOFT; c0.drive = 0.48f; c0.cutoff = 0.52f; c0.resonance = 0.20f;
            c0.revSend = 0.08f; c0.volume = 0.94f;
            for (int s : {0, 6, 10}) { c0.steps[s].active = true; c0.steps[s].accent = (s == 0); }

            ChannelParams& c1 = preset.channels[1];
            c1.source = SynthSource::NOI_P; c1.pitch = 46.0f; c1.shape = -0.25f; c1.decay = 0.46f;
            c1.distMode = DistMode::BITS; c1.drive = 0.44f; c1.cutoff = 0.68f; c1.resonance = 0.28f;
            c1.revSend = 0.48f; c1.volume = 0.85f;
            for (int s : {4, 12}) { c1.steps[s].active = true; c1.steps[s].accent = true; }
            c1.steps[11].active = true; c1.steps[11].tapeReverse = true;

            ChannelParams& c2 = preset.channels[2];
            c2.source = SynthSource::NOI_W; c2.pitch = 68.0f; c2.shape = 0.72f; c2.decay = 0.12f;
            c2.distMode = DistMode::SRAT; c2.drive = 0.35f; c2.cutoff = 0.66f; c2.fltMode = FilterMode::HP;
            c2.revSend = 0.28f; c2.pan = -0.24f; c2.volume = 0.66f;
            for (int s = 0; s < 16; s += 2) { c2.steps[s].active = true; c2.steps[s].prob = (s % 4 == 0) ? StepProb::PROB_100 : StepProb::PROB_75; }

            ChannelParams& c3 = preset.channels[3];
            c3.source = SynthSource::CHAOS; c3.pitch = 52.0f; c3.shape = -0.75f; c3.decay = 0.65f;
            c3.distMode = DistMode::SOFT; c3.drive = 0.35f; c3.cutoff = 0.45f; c3.resonance = 0.40f;
            c3.revSend = 0.55f; c3.pan = 0.24f; c3.volume = 0.68f;
            c3.steps[15].active = true; c3.steps[15].tapeReverse = true;
            break;
        }
    }

    // Сохраняем загруженный бит в первую ячейку M01
    preset.slots[0].repeats = 4;
    saveChannelsToSlot(preset, 0, "MAIN", true);
}

// ============================================================================
// РАБОТА С ФАЙЛАМИ ПРЕСЕТОВ НА ДИСКЕ (P01..P100)
// ============================================================================
bool checkPresetExistsOnDisk(int slotIndex) {
    char path[128];
    std::snprintf(path, sizeof(path), "%s/preset_%03d.bin", PRESETS_DIR, slotIndex + 1);
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    std::fclose(f);
    return true;
}

void scanAllPresetSlots(UiState& ui) {
    for (int i = 0; i < MAX_PRESETS; ++i) {
        ui.slotHasFile[i] = checkPresetExistsOnDisk(i);
    }
}

bool savePresetToDisk(int slotIndex, DrumPreset& preset, UiState& ui) {
    NB_MKDIR(PRESETS_DIR);
    saveChannelsToSlot(preset, ui.playingSlot);
    char path[128];
    std::snprintf(path, sizeof(path), "%s/preset_%03d.bin", PRESETS_DIR, slotIndex + 1);
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    preset.isSaved = true;
    size_t written = std::fwrite(&preset, sizeof(DrumPreset), 1, f);
    std::fclose(f);
    if (written == 1) {
        ui.slotHasFile[slotIndex] = true;
        return true;
    }
    return false;
}

bool loadPresetFromDisk(int slotIndex, DrumPreset& preset) {
    char path[128];
    std::snprintf(path, sizeof(path), "%s/preset_%03d.bin", PRESETS_DIR, slotIndex + 1);
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    DrumPreset loaded;
    size_t read = std::fread(&loaded, sizeof(DrumPreset), 1, f);
    std::fclose(f);
    if (read == 1) {
        preset = loaded;
        preset.isSaved = true;
        return true;
    }
    return false;
}
// ============================================================================
// ГЛОБАЛЬНЫЙ КОНТЕКСТ ПРИЛОЖЕНИЯ И АУДИО-КОЛЛБЭК SDL 1.2
// ============================================================================
struct AppContext {
    DrumPreset preset;
    DrumEngine engine;
    DrumSequencer sequencer;
    DrumRenderer renderer;
    UiState ui;
    WavRecorder recorder;
    CpuMonitor cpuMon;
    BacklightManager backlight;

    bool btnSelect = false;
    bool btnA      = false;
    bool btnB      = false;
    bool btnL1     = false;
    bool btnR1     = false;
    bool btnL2     = false;
    bool btnR2     = false;
    bool hatUp     = false;
    bool hatDown   = false;
    bool hatLeft   = false;
    bool hatRight  = false;
    bool running   = true;

    int knobHoldDir    = 0;
    int knobHoldFrames = 0;
    int navHoldFrames  = 0;
    int prevStepCh0    = 0;
};

void audioCallback(void* userdata, Uint8* stream, int lenBytes) {
    auto* app = static_cast<AppContext*>(userdata);
    auto* out = reinterpret_cast<int16_t*>(stream);
    int numFrames = lenBytes / (sizeof(int16_t) * AUDIO_CHANNELS);

    int scopeDecim = 0;
    for (int i = 0; i < numFrames; ++i) {
        app->sequencer.tickSample(app->preset, app->engine);

        // Отслеживание конца такта на CH1 для цепочки паттернов при LOOP:OFF
        if (app->sequencer.isPlaying()) {
            int curStep = app->sequencer.getCurrentStep(0);
            if (curStep == 0 && app->prevStepCh0 != 0) {
                if (!app->preset.loopPlay) {
                    int pSlot = app->ui.playingSlot;
                    int reps = std::max(1, app->preset.slots[pSlot].repeats);
                    if (app->ui.barInSlot < reps) {
                        ++app->ui.barInSlot;
                    } else {
                        saveChannelsToSlot(app->preset, pSlot);
                        app->ui.barInSlot = 1;
                        for (int off = 1; off <= NUM_PATTERN_SLOTS; ++off) {
                            int next = (pSlot + off) % NUM_PATTERN_SLOTS;
                            if (app->preset.slots[next].used) {
                                app->ui.playingSlot = next;
                                loadSlotToChannels(app->preset, next);
                                break;
                            }
                        }
                    }
                }
            }
            app->prevStepCh0 = curStep;
        }

        float l = 0.0f;
        float r = 0.0f;
        app->engine.processSample(app->preset, l, r);

        int16_t sL = static_cast<int16_t>(clampf(l, -1.0f, 1.0f) * 32760.0f);
        int16_t sR = static_cast<int16_t>(clampf(r, -1.0f, 1.0f) * 32760.0f);

        out[i * 2]     = sL;
        out[i * 2 + 1] = sR;

        app->recorder.pushStereo(sL, sR);

        if (++scopeDecim >= 8) {
            scopeDecim = 0;
            app->ui.pushScopeSample((l + r) * 0.5f);
        }
    }
}

// ============================================================================
// ЗАПИСЬ WAV
// ============================================================================
void toggleWavRecording(AppContext& app) {
    char toastBuf[64];
    if (app.recorder.isRecording()) {
        app.recorder.stop();
        app.ui.isRecording = false;
        std::snprintf(toastBuf, sizeof(toastBuf), "WAV SAVED: %s", app.ui.currentWavName);
        app.ui.showToast(toastBuf, 150, false);
    } else {
        if (app.recorder.start(app.ui.currentWavName, sizeof(app.ui.currentWavName))) {
            app.ui.isRecording = true;
            std::snprintf(toastBuf, sizeof(toastBuf), "WAV REC STARTED -> %s", app.ui.currentWavName);
            app.ui.showToast(toastBuf, 150, false);
        } else {
            app.ui.showToast("WAV REC ERROR: CANNOT WRITE FILE", 150, true);
        }
    }
}

// ============================================================================
// ДЕЙСТВИЯ НИЖНЕЙ ПАНЕЛИ ЯЧЕЕК ПАМЯТИ (COPY / PASTE / NEW / CLEAR / REPS / LOOP)
// ============================================================================
void executePatternAction(AppContext& app, int actionIdx) {
    int idx = app.ui.activeSlot;
    PatternSlot& sl = app.preset.slots[idx];
    char msg[64];

    switch (actionIdx) {
        case 0: // COPY
            if (idx == app.ui.playingSlot) {
                saveChannelsToSlot(app.preset, idx);
            }
            app.ui.clipboardSlot = idx;
            app.ui.clearConfirmSlot = -1;
            std::snprintf(msg, sizeof(msg), "COPIED PATTERN M%02d TO CLIPBOARD", idx + 1);
            app.ui.showToast(msg, 120, false);
            break;

        case 1: { // PASTE
            app.ui.clearConfirmSlot = -1;
            int srcIdx = app.ui.clipboardSlot;
            if (srcIdx < 0 || srcIdx >= NUM_PATTERN_SLOTS) {
                app.ui.showToast("CLIPBOARD EMPTY - COPY A SLOT FIRST", 120, true);
                break;
            }
            SDL_LockAudio();
            sl.used = true;
            sl.repeats = std::clamp(app.preset.slots[srcIdx].repeats, 1, 16);
            sl.channels = app.preset.slots[srcIdx].channels;
            std::snprintf(sl.tag, sizeof(sl.tag), "CPY%02d", srcIdx + 1);
            if (idx == app.ui.playingSlot) {
                app.preset.channels = sl.channels;
            }
            SDL_UnlockAudio();
            std::snprintf(msg, sizeof(msg), "PASTED M%02d -> M%02d", srcIdx + 1, idx + 1);
            app.ui.showToast(msg, 120, false);
            break;
        }

        case 2: // NEW (пустой паттерн в выбранной ячейке)
            app.ui.clearConfirmSlot = -1;
            SDL_LockAudio();
            saveChannelsToSlot(app.preset, app.ui.playingSlot);
            sl.used = true;
            sl.repeats = 2;
            std::snprintf(sl.tag, sizeof(sl.tag), "USER");
            for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
                sl.channels[ch] = app.preset.channels[ch];
                for (int s = 0; s < MAX_STEPS; ++s) {
                    sl.channels[ch].steps[s] = StepData{};
                }
            }
            app.ui.playingSlot = idx;
            app.ui.barInSlot = 1;
            app.preset.channels = sl.channels;
            SDL_UnlockAudio();
            std::snprintf(msg, sizeof(msg), "CREATED EMPTY PATTERN IN M%02d", idx + 1);
            app.ui.showToast(msg, 120, false);
            break;

        case 3: // CLEAR (с двухшаговым подтверждением)
            if (app.ui.clearConfirmSlot != idx) {
                app.ui.clearConfirmSlot = idx;
                app.ui.clearConfirmTimer = 220;
                std::snprintf(msg, sizeof(msg), "CLEAR M%02d? PRESS [A] AGAIN TO CONFIRM", idx + 1);
                app.ui.showToast(msg, 220, true);
            } else {
                app.ui.clearConfirmSlot = -1;
                app.ui.clearConfirmTimer = 0;
                SDL_LockAudio();
                sl.used = false;
                sl.repeats = 1;
                std::snprintf(sl.tag, sizeof(sl.tag), "EMPTY");
                for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
                    for (int s = 0; s < MAX_STEPS; ++s) {
                        sl.channels[ch].steps[s] = StepData{};
                    }
                }
                if (idx == app.ui.playingSlot) {
                    app.preset.channels = sl.channels;
                }
                SDL_UnlockAudio();
                std::snprintf(msg, sizeof(msg), "CLEARED PATTERN SLOT M%02d", idx + 1);
                app.ui.showToast(msg, 120, false);
            }
            break;

        case 4: // REPS (x1..x16)
            app.ui.clearConfirmSlot = -1;
            sl.repeats = (sl.repeats % 16) + 1;
            std::snprintf(msg, sizeof(msg), "M%02d PLAY COUNT: x%d", idx + 1, sl.repeats);
            app.ui.showToast(msg, 95, false);
            break;

        case 5: // LOOP PLAY ON / OFF
            app.ui.clearConfirmSlot = -1;
            SDL_LockAudio();
            app.preset.loopPlay = !app.preset.loopPlay;
            app.ui.barInSlot = 1;
            SDL_UnlockAudio();
            if (app.preset.loopPlay) {
                app.ui.showToast("LOOP PLAY: ON (CYCLING ACTIVE SLOT)", 120, false);
            } else {
                app.ui.showToast("LOOP PLAY: OFF (PLAYING FULL CHAIN)", 120, false);
            }
            break;
    }
}

// ============================================================================
// РЕГУЛИРОВКА РЕВЕРБА И ВСЕХ 16 ЭЛЕМЕНТОВ КАНАЛА (СЕТКА 2x8)
// ============================================================================
void adjustReverbKnob(AppContext& app, int dir, bool fine) {
    MasterReverbParams& rv = app.preset.reverb;
    float step = fine ? 0.01f : 0.03f;

    switch (app.ui.selectedRevKnob) {
        case 0:
            rv.mix = clampf(rv.mix + static_cast<float>(dir) * step, 0.0f, 1.0f);
            break;
        case 1:
            rv.size = clampf(rv.size + static_cast<float>(dir) * step, 0.05f, 0.98f);
            break;
        case 2:
            rv.cutoff = clampf(rv.cutoff + static_cast<float>(dir) * step, 0.0f, 1.0f);
            break;
        case 3: {
            int m = (static_cast<int>(rv.fltMode) + dir + static_cast<int>(FilterMode::COUNT)) % static_cast<int>(FilterMode::COUNT);
            rv.fltMode = static_cast<FilterMode>(m);
            break;
        }
    }
}

void adjustSynthKnob(AppContext& app, int dir, bool fine) {
    ChannelParams& cp = app.preset.channels[app.ui.activeChannel];
    float stepF = fine ? 0.01f : 0.03f;
    int idx = app.ui.selectedKnob;

    switch (idx) {
        case 0: { // SRC
            int v = (static_cast<int>(cp.source) + dir + static_cast<int>(SynthSource::COUNT)) % static_cast<int>(SynthSource::COUNT);
            cp.source = static_cast<SynthSource>(v);
            break;
        }
        case 1: // PITCH
            cp.pitch = clampf(cp.pitch + static_cast<float>(dir) * (fine ? 0.25f : 1.0f), 12.0f, 96.0f);
            break;
        case 2: // SHAPE
            cp.shape = clampf(cp.shape + static_cast<float>(dir) * stepF * 2.0f, -1.0f, 1.0f);
            break;
        case 3: // DECAY
            cp.decay = clampf(cp.decay + static_cast<float>(dir) * stepF, 0.01f, 1.0f);
            break;
        case 4: { // DIST
            int v = (static_cast<int>(cp.distMode) + dir + static_cast<int>(DistMode::COUNT)) % static_cast<int>(DistMode::COUNT);
            cp.distMode = static_cast<DistMode>(v);
            break;
        }
        case 5: // DRIVE
            cp.drive = clampf(cp.drive + static_cast<float>(dir) * stepF, 0.0f, 1.0f);
            break;
        case 6: // CUTOF
            cp.cutoff = clampf(cp.cutoff + static_cast<float>(dir) * stepF, 0.0f, 1.0f);
            break;
        case 7: // RES / FLT
            if (fine) {
                int m = (static_cast<int>(cp.fltMode) + dir + static_cast<int>(FilterMode::COUNT)) % static_cast<int>(FilterMode::COUNT);
                cp.fltMode = static_cast<FilterMode>(m);
            } else {
                cp.resonance = clampf(cp.resonance + static_cast<float>(dir) * stepF, 0.0f, 0.95f);
            }
            break;
        case 8: // LEN
            cp.length = std::clamp(cp.length + dir, 1, MAX_STEPS);
            if (cp.algo != RhythmAlgo::MAN) {
                app.sequencer.regenerateChannelPattern(cp, app.ui.activeChannel);
            }
            break;
        case 9: { // ALGO
            int v = (static_cast<int>(cp.algo) + dir + static_cast<int>(RhythmAlgo::COUNT)) % static_cast<int>(RhythmAlgo::COUNT);
            cp.algo = static_cast<RhythmAlgo>(v);
            app.sequencer.regenerateChannelPattern(cp, app.ui.activeChannel);
            char msg[64];
            std::snprintf(msg, sizeof(msg), "%s: PATTERN GENERATED (%s)",
                          CHANNEL_LABELS[app.ui.activeChannel], ALGO_NAMES[v]);
            app.ui.showToast(msg, 110, false);
            break;
        }
        case 10: { // RATCH
            int v = (static_cast<int>(cp.ratchet) + dir + static_cast<int>(RatchetMode::COUNT)) % static_cast<int>(RatchetMode::COUNT);
            cp.ratchet = static_cast<RatchetMode>(v);
            break;
        }
        case 11: // REV.S
            cp.revStepProb = clampf(cp.revStepProb + static_cast<float>(dir) * stepF, 0.0f, 1.0f);
            break;
        case 12: // PERLN
            cp.perlinAmt = clampf(cp.perlinAmt + static_cast<float>(dir) * stepF, 0.0f, 1.0f);
            break;
        case 13: // R.SND
            cp.revSend = clampf(cp.revSend + static_cast<float>(dir) * stepF, 0.0f, 1.0f);
            break;
        case 14: // PAN
            cp.pan = clampf(cp.pan + static_cast<float>(dir) * stepF * 2.0f, -1.0f, 1.0f);
            break;
        case 15: // VOL
            cp.volume = clampf(cp.volume + static_cast<float>(dir) * stepF, 0.0f, 1.0f);
            break;
    }

    saveChannelsToSlot(app.preset, app.ui.playingSlot);
}

// ============================================================================
// СКВОЗНАЯ 2D-НАВИГАЦИЯ КРЕСТОВИНОЙ ПО ВСЕМ ЯРУСАМ ЭКРАНА
// ============================================================================
void handleDirectionInput(AppContext& app, int dx, int dy) {
    if (app.ui.menuOpen) {
        if (dy != 0) {
            app.ui.menuCursor = (app.ui.menuCursor + dy + UiState::MENU_ITEM_COUNT) % UiState::MENU_ITEM_COUNT;
            app.ui.overwriteConfirm = false;
        }
        if (dx != 0) {
            app.ui.overwriteConfirm = false;
            if (app.ui.menuCursor == 0) {
                app.ui.themeIndex = (app.ui.themeIndex + dx + NUM_THEMES) % NUM_THEMES;
                char msg[48];
                std::snprintf(msg, sizeof(msg), "THEME: %s", THEMES[app.ui.themeIndex].name);
                app.ui.showToast(msg, 90, false);
            } else if (app.ui.menuCursor == 1) {
                app.ui.menuSlotCursor = (app.ui.menuSlotCursor + dx + MAX_PRESETS) % MAX_PRESETS;
            }
        }
        return;
    }

    // Select + D-Pad: Up/Down = BPM (±1), Left/Right = SWING (±1%)
    if (app.btnSelect) {
        char msg[48];
        if (dy != 0) {
            app.preset.bpm = clampf(app.preset.bpm - static_cast<float>(dy) * 1.0f, MIN_BPM, MAX_BPM);
            std::snprintf(msg, sizeof(msg), "BPM: %d", static_cast<int>(std::round(app.preset.bpm)));
            app.ui.showToast(msg, 75, false);
        }
        if (dx != 0) {
            app.preset.swing = clampf(app.preset.swing + static_cast<float>(dx) * 0.01f, MIN_SWING, MAX_SWING);
            std::snprintf(msg, sizeof(msg), "SWING: %d%%", static_cast<int>(std::round(app.preset.swing * 100.0f)));
            app.ui.showToast(msg, 75, false);
        }
        return;
    }

    if (dx != 0 && app.ui.focus == FocusZone::SEQUENCER && app.btnB) {
        ChannelParams& cp = app.preset.channels[app.ui.activeChannel];
        StepData& step = cp.steps[app.ui.selectedStep];
        SDL_LockAudio();
        step.active = true;
        step.plock.hasPitch = true;
        step.plock.pitchOffset = clampf(step.plock.pitchOffset + static_cast<float>(dx) * 2.0f, -24.0f, 24.0f);
        if (step.plock.pitchOffset <= -12.0f) {
            step.plock.hasReverse = true;
            step.plock.tapeReverse = true;
        } else {
            step.plock.hasReverse = false;
            step.plock.tapeReverse = false;
        }
        saveChannelsToSlot(app.preset, app.ui.playingSlot);
        SDL_UnlockAudio();
        char msg[64];
        std::snprintf(msg, sizeof(msg), "STEP %02d: P-LOCK SAVED (PITCH %+d)",
                      app.ui.selectedStep + 1, static_cast<int>(step.plock.pitchOffset));
        app.ui.showToast(msg, 110, false);
        return;
    }

    if (dx != 0 && app.ui.activePage == 0 &&
        (app.ui.focus == FocusZone::SYNTH_KNOBS || app.ui.focus == FocusZone::REVERB_KNOBS) && app.btnA) {
        SDL_LockAudio();
        if (app.ui.focus == FocusZone::REVERB_KNOBS) {
            adjustReverbKnob(app, dx, app.btnB);
        } else {
            adjustSynthKnob(app, dx, app.btnB);
        }
        SDL_UnlockAudio();
        return;
    }

    app.ui.clearConfirmSlot = -1;

    switch (app.ui.focus) {
        case FocusZone::REVERB_KNOBS:
            if (dx != 0) {
                app.ui.selectedRevKnob = (app.ui.selectedRevKnob + dx + 4) % 4;
            }
            if (dy > 0) {
                app.ui.focus = FocusZone::SEQUENCER;
                app.ui.selectedStep = std::clamp(8 + app.ui.selectedRevKnob * 2, 0, MAX_STEPS - 1);
            }
            break;

        case FocusZone::SEQUENCER:
            if (dx != 0) {
                app.ui.selectedStep = (app.ui.selectedStep + dx + MAX_STEPS) % MAX_STEPS;
            }
            if (dy < 0) {
                app.ui.focus = FocusZone::REVERB_KNOBS;
                app.ui.selectedRevKnob = std::clamp((app.ui.selectedStep - 8) / 2, 0, 3);
            } else if (dy > 0) {
                app.ui.focus = FocusZone::PAGE_TABS;
                app.ui.selectedTab = app.ui.activePage;
            }
            break;

        case FocusZone::PAGE_TABS:
            if (dx != 0) {
                app.ui.selectedTab = 1 - app.ui.selectedTab;
                app.ui.activePage = app.ui.selectedTab;
            }
            if (dy < 0) {
                app.ui.focus = FocusZone::SEQUENCER;
            } else if (dy > 0) {
                app.ui.focus = FocusZone::SYNTH_KNOBS;
            }
            break;

        case FocusZone::SYNTH_KNOBS:
            if (app.ui.activePage == 0) {
                // Сетка 2x8 (индексы 0..15)
                if (dx != 0) {
                    int row = app.ui.selectedKnob / 8;
                    int col = (app.ui.selectedKnob % 8 + dx + 8) % 8;
                    app.ui.selectedKnob = row * 8 + col;
                }
                if (dy < 0) {
                    if (app.ui.selectedKnob >= 8) {
                        app.ui.selectedKnob -= 8;
                    } else {
                        app.ui.focus = FocusZone::PAGE_TABS;
                        app.ui.selectedTab = app.ui.activePage;
                    }
                } else if (dy > 0 && app.ui.selectedKnob < 8) {
                    app.ui.selectedKnob += 8;
                }
            } else {
                // Сетка 4x4 ячеек памяти M01..M16
                int row = app.ui.selectedSlot / 4;
                int col = app.ui.selectedSlot % 4;
                if (dx != 0) {
                    col = (col + dx + 4) % 4;
                    app.ui.selectedSlot = row * 4 + col;
                }
                if (dy < 0) {
                    if (row > 0) {
                        app.ui.selectedSlot = (row - 1) * 4 + col;
                    } else {
                        app.ui.focus = FocusZone::PAGE_TABS;
                        app.ui.selectedTab = app.ui.activePage;
                    }
                } else if (dy > 0) {
                    if (row < 3) {
                        app.ui.selectedSlot = (row + 1) * 4 + col;
                    } else {
                        app.ui.focus = FocusZone::PATTERN_ACTIONS;
                    }
                }
            }
            break;

        case FocusZone::PATTERN_ACTIONS:
            if (dx != 0) {
                app.ui.selectedAction = (app.ui.selectedAction + dx + 6) % 6;
            }
            if (dy < 0) {
                app.ui.focus = FocusZone::SYNTH_KNOBS;
            }
            break;
    }
}

// ============================================================================
// ОБРАБОТКА НАЖАТИЯ И УДЕРЖАНИЯ КНОПОК
// ============================================================================
void handleButtonDown(AppContext& app, uint8_t btn) {
    if (btn == JOY_SELECT) { app.btnSelect = true; return; }
    if (btn == JOY_A)      { app.btnA = true; }
    if (btn == JOY_B)      { app.btnB = true; }
    if (btn == JOY_L1)     { app.btnL1 = true; }
    if (btn == JOY_R1)     { app.btnR1 = true; }
    if (btn == JOY_L2)     { app.btnL2 = true; }
    if (btn == JOY_R2)     { app.btnR2 = true; }

    if (btn == JOY_VOL_UP) {
        app.backlight.adjust(10);
        app.ui.backlightPct = app.backlight.getPercent();
        return;
    }
    if (btn == JOY_VOL_DOWN) {
        app.backlight.adjust(-10);
        app.ui.backlightPct = app.backlight.getPercent();
        return;
    }

    if (app.btnSelect && btn == JOY_START) {
        app.running = false;
        return;
    }

    if (btn == JOY_MENU) {
        app.ui.menuOpen = !app.ui.menuOpen;
        app.ui.overwriteConfirm = false;
        if (app.ui.menuOpen) {
            app.ui.menuSlotCursor = app.ui.presetIndex;
            scanAllPresetSlots(app.ui);
        }
        return;
    }

    if (app.ui.menuOpen) {
        if (btn == JOY_B) {
            app.ui.menuOpen = false;
            app.ui.overwriteConfirm = false;
        } else if (btn == JOY_A) {
            int slot = app.ui.menuSlotCursor;
            char msg[64];

            switch (app.ui.menuCursor) {
                case 0:
                    app.ui.themeIndex = (app.ui.themeIndex + 1) % NUM_THEMES;
                    std::snprintf(msg, sizeof(msg), "THEME: %s", THEMES[app.ui.themeIndex].name);
                    app.ui.showToast(msg, 90, false);
                    break;

                case 1:
                    app.ui.menuSlotCursor = (app.ui.menuSlotCursor + 1) % MAX_PRESETS;
                    app.ui.overwriteConfirm = false;
                    break;

                case 2: {
                    app.ui.overwriteConfirm = false;
                    SDL_LockAudio();
                    bool ok = loadPresetFromDisk(slot, app.preset);
                    if (!ok && slot < NUM_FACTORY_PRESETS) {
                        initFactoryPreset(slot, app.preset, app.sequencer);
                        ok = true;
                    }
                    if (ok) {
                        app.ui.playingSlot = 0;
                        app.ui.selectedSlot = 0;
                        app.ui.barInSlot = 1;
                    }
                    SDL_UnlockAudio();

                    if (ok) {
                        app.ui.presetIndex = slot;
                        if (app.ui.slotHasFile[slot]) {
                            std::snprintf(msg, sizeof(msg), "LOADED PRESET P%02d*", slot + 1);
                        } else {
                            std::snprintf(msg, sizeof(msg), "LOADED FACTORY P%02d [%s]", slot + 1, FACTORY_PRESET_NAMES[slot]);
                        }
                        app.ui.showToast(msg, 120, false);
                        app.ui.menuOpen = false;
                    } else {
                        std::snprintf(msg, sizeof(msg), "SLOT P%02d IS EMPTY", slot + 1);
                        app.ui.showToast(msg, 110, true);
                    }
                    break;
                }

                case 3: {
                    if (app.ui.slotHasFile[slot] && !app.ui.overwriteConfirm) {
                        app.ui.overwriteConfirm = true;
                        std::snprintf(msg, sizeof(msg), "OVERWRITE SLOT P%02d*? PRESS [A] AGAIN TO CONFIRM", slot + 1);
                        app.ui.showToast(msg, 240, true);
                    } else {
                        bool wasOverwrite = app.ui.slotHasFile[slot];
                        if (savePresetToDisk(slot, app.preset, app.ui)) {
                            app.ui.presetIndex = slot;
                            app.ui.overwriteConfirm = false;
                            if (wasOverwrite) {
                                std::snprintf(msg, sizeof(msg), "OVERWRITTEN SLOT P%02d*", slot + 1);
                            } else {
                                std::snprintf(msg, sizeof(msg), "SAVED TO SLOT P%02d*", slot + 1);
                            }
                            app.ui.showToast(msg, 130, false);
                            app.ui.menuOpen = false;
                        } else {
                            app.ui.showToast("SAVE ERROR: CHECK SD CARD", 130, true);
                        }
                    }
                    break;
                }

                case 4:
                    toggleWavRecording(app);
                    app.ui.menuOpen = false;
                    break;

                case 5:
                    SDL_LockAudio();
                    app.sequencer.randomizeChannelSound(app.preset.channels[app.ui.activeChannel], app.ui.activeChannel);
                    saveChannelsToSlot(app.preset, app.ui.playingSlot);
                    SDL_UnlockAudio();
                    std::snprintf(msg, sizeof(msg), "%s: SYNTH & DESTROY RANDOMIZED", CHANNEL_LABELS[app.ui.activeChannel]);
                    app.ui.showToast(msg, 120, false);
                    app.ui.menuOpen = false;
                    break;

                case 6:
                    SDL_LockAudio();
                    app.sequencer.randomizeChannelFull(app.preset.channels[app.ui.activeChannel], app.ui.activeChannel);
                    saveChannelsToSlot(app.preset, app.ui.playingSlot);
                    SDL_UnlockAudio();
                    std::snprintf(msg, sizeof(msg), "%s: FULL CHANNEL & RHYTHM RANDOMIZED", CHANNEL_LABELS[app.ui.activeChannel]);
                    app.ui.showToast(msg, 120, false);
                    app.ui.menuOpen = false;
                    break;

                case 7:
                    SDL_LockAudio();
                    app.sequencer.randomizeGlobalChaos(app.preset);
                    saveChannelsToSlot(app.preset, app.ui.playingSlot);
                    SDL_UnlockAudio();
                    app.ui.showToast("GLOBAL CHAOS BLAST! ALL 4 CHANNELS REBUILT", 130, false);
                    app.ui.menuOpen = false;
                    break;

                case 8:
                    SDL_LockAudio();
                    initFactoryPreset(app.ui.presetIndex, app.preset, app.sequencer);
                    app.ui.playingSlot = 0;
                    app.ui.selectedSlot = 0;
                    app.ui.barInSlot = 1;
                    SDL_UnlockAudio();
                    if (app.ui.presetIndex < NUM_FACTORY_PRESETS) {
                        std::snprintf(msg, sizeof(msg), "RESET TO DEFAULT P%02d [%s]",
                                      app.ui.presetIndex + 1, FACTORY_PRESET_NAMES[app.ui.presetIndex]);
                    } else {
                        std::snprintf(msg, sizeof(msg), "RESET TO DEFAULT PATTERN [ELECTRO]");
                    }
                    app.ui.showToast(msg, 130, false);
                    app.ui.menuOpen = false;
                    break;

                case 9:
                    app.running = false;
                    break;
            }
        }
        return;
    }

    if (app.btnL1 && app.btnR1) {
        SDL_LockAudio();
        app.sequencer.beginLiveHold(app.preset);
        SDL_UnlockAudio();
        return;
    }

    if (app.btnSelect) {
        char msg[64];
        if (btn == JOY_Y) {
            SDL_LockAudio();
            app.sequencer.randomizeChannelFull(app.preset.channels[app.ui.activeChannel], app.ui.activeChannel);
            saveChannelsToSlot(app.preset, app.ui.playingSlot);
            SDL_UnlockAudio();
            std::snprintf(msg, sizeof(msg), "%s: FULL CHANNEL & RHYTHM RANDOMIZED", CHANNEL_LABELS[app.ui.activeChannel]);
            app.ui.showToast(msg, 120, false);
        } else if (btn == JOY_A) {
            SDL_LockAudio();
            app.sequencer.randomizeChannelSound(app.preset.channels[app.ui.activeChannel], app.ui.activeChannel);
            saveChannelsToSlot(app.preset, app.ui.playingSlot);
            SDL_UnlockAudio();
            std::snprintf(msg, sizeof(msg), "%s: SYNTH & DESTROY RANDOMIZED", CHANNEL_LABELS[app.ui.activeChannel]);
            app.ui.showToast(msg, 120, false);
        } else if (btn == JOY_B) {
            SDL_LockAudio();
            app.sequencer.randomizeGlobalChaos(app.preset);
            saveChannelsToSlot(app.preset, app.ui.playingSlot);
            SDL_UnlockAudio();
            app.ui.showToast("GLOBAL CHAOS BLAST! ALL 4 CHANNELS REBUILT", 130, false);
        } else if (btn == JOY_X) {
            toggleWavRecording(app);
        }
        return;
    }

    ChannelParams& cp = app.preset.channels[app.ui.activeChannel];
    StepData& step = cp.steps[app.ui.selectedStep];

    switch (btn) {
        case JOY_START:
            SDL_LockAudio();
            if (!app.sequencer.isPlaying()) {
                app.ui.barInSlot = 1;
                if (!app.preset.loopPlay) {
                    // В режиме трека начинаем с первой заполненной ячейки
                    for (int s = 0; s < NUM_PATTERN_SLOTS; ++s) {
                        if (app.preset.slots[s].used) {
                            app.ui.playingSlot = s;
                            loadSlotToChannels(app.preset, s);
                            break;
                        }
                    }
                }
                app.sequencer.setPlaying(true);
            } else {
                app.sequencer.setPlaying(false);
            }
            SDL_UnlockAudio();
            break;

        case JOY_L2:
            app.ui.activeChannel = (app.ui.activeChannel + NUM_CHANNELS - 1) % NUM_CHANNELS;
            break;

        case JOY_R2:
            app.ui.activeChannel = (app.ui.activeChannel + 1) % NUM_CHANNELS;
            break;

        case JOY_X: {
            cp.muted = !cp.muted;
            saveChannelsToSlot(app.preset, app.ui.playingSlot);
            char msg[48];
            std::snprintf(msg, sizeof(msg), "%s: %s", CHANNEL_LABELS[app.ui.activeChannel], cp.muted ? "MUTED" : "UNMUTED");
            app.ui.showToast(msg, 80, false);
            break;
        }

        case JOY_Y:
            app.ui.activePage = 1 - app.ui.activePage;
            app.ui.selectedTab = app.ui.activePage;
            if (app.ui.focus == FocusZone::PATTERN_ACTIONS && app.ui.activePage == 0) {
                app.ui.focus = FocusZone::SYNTH_KNOBS;
            }
            break;

        case JOY_A:
            if (app.ui.focus == FocusZone::SEQUENCER) {
                step.active = !step.active;
                saveChannelsToSlot(app.preset, app.ui.playingSlot);
                if (step.active) {
                    SDL_LockAudio();
                    app.engine.triggerChannel(app.ui.activeChannel, cp, step.accent ? 1.32f : 1.0f);
                    SDL_UnlockAudio();
                }
            } else if (app.ui.focus == FocusZone::PAGE_TABS) {
                app.ui.activePage = app.ui.selectedTab;
            } else if (app.ui.activePage == 1 && app.ui.focus == FocusZone::SYNTH_KNOBS) {
                int sIdx = app.ui.selectedSlot;
                app.ui.activeSlot = sIdx;
                app.ui.clearConfirmSlot = -1;
                if (app.preset.slots[sIdx].used) {
                    SDL_LockAudio();
                    saveChannelsToSlot(app.preset, app.ui.playingSlot);
                    app.ui.playingSlot = sIdx;
                    app.ui.barInSlot = 1;
                    loadSlotToChannels(app.preset, sIdx);
                    SDL_UnlockAudio();
                    char msg[48];
                    std::snprintf(msg, sizeof(msg), "SELECTED PATTERN: M%02d", sIdx + 1);
                    app.ui.showToast(msg, 100, false);
                } else {
                    executePatternAction(app, 2);
                }
            } else if (app.ui.activePage == 1 && app.ui.focus == FocusZone::PATTERN_ACTIONS) {
                executePatternAction(app, app.ui.selectedAction);
            } else {
                SDL_LockAudio();
                app.engine.triggerChannel(app.ui.activeChannel, cp, 1.0f);
                SDL_UnlockAudio();
            }
            break;

        case JOY_B:

            if (app.ui.focus == FocusZone::SEQUENCER && step.active) {
                step.accent = !step.accent;
                saveChannelsToSlot(app.preset, app.ui.playingSlot);
            }
            break;

        case JOY_L1:
        case JOY_R1: {
            int dir = (btn == JOY_R1) ? 1 : -1;
            app.knobHoldDir = dir;
            app.knobHoldFrames = 0;

            SDL_LockAudio();
            if (app.ui.focus == FocusZone::SEQUENCER) {
                if (app.btnB) {
                    step.active = true;
                    step.plock.hasPitch = true;
                    step.plock.pitchOffset = clampf(step.plock.pitchOffset + static_cast<float>(dir) * 2.0f, -24.0f, 24.0f);
                    if (step.plock.pitchOffset <= -12.0f) {
                        step.plock.hasReverse = true;
                        step.plock.tapeReverse = true;
                    } else {
                        step.plock.hasReverse = false;
                        step.plock.tapeReverse = false;
                    }
                    saveChannelsToSlot(app.preset, app.ui.playingSlot);
                    char msg[64];
                    std::snprintf(msg, sizeof(msg), "STEP %02d: P-LOCK SAVED (PITCH %+d)",
                                  app.ui.selectedStep + 1, static_cast<int>(step.plock.pitchOffset));
                    app.ui.showToast(msg, 110, false);
                } else {
                    int p = (static_cast<int>(step.prob) + dir + static_cast<int>(StepProb::COUNT)) % static_cast<int>(StepProb::COUNT);
                    step.prob = static_cast<StepProb>(p);
                    saveChannelsToSlot(app.preset, app.ui.playingSlot);
                }
            } else if (app.ui.focus == FocusZone::REVERB_KNOBS) {
                adjustReverbKnob(app, dir, app.btnB);
            } else if (app.ui.activePage == 0 && app.ui.focus == FocusZone::SYNTH_KNOBS) {
                adjustSynthKnob(app, dir, app.btnB);
            } else if (app.ui.activePage == 1 && (app.ui.focus == FocusZone::SYNTH_KNOBS || app.ui.focus == FocusZone::PATTERN_ACTIONS)) {
                PatternSlot& sl = app.preset.slots[app.ui.activeSlot];
                sl.repeats = std::clamp(sl.repeats + dir, 1, 16);
                char msg[48];
                std::snprintf(msg, sizeof(msg), "M%02d PLAY COUNT: x%d", app.ui.activeSlot + 1, sl.repeats);
                app.ui.showToast(msg, 85, false);

            } else if (app.ui.focus == FocusZone::PAGE_TABS) {
                app.ui.selectedTab = 1 - app.ui.selectedTab;
                app.ui.activePage = app.ui.selectedTab;
            }
            SDL_UnlockAudio();
            break;
        }

        default:
            break;
    }
}

void handleButtonUp(AppContext& app, uint8_t btn) {
    if (btn == JOY_SELECT) app.btnSelect = false;
    if (btn == JOY_A)      app.btnA = false;
    if (btn == JOY_B)      app.btnB = false;
    if (btn == JOY_L1)     { app.btnL1 = false; if (app.knobHoldDir < 0) app.knobHoldDir = 0; }
    if (btn == JOY_R1)     { app.btnR1 = false; if (app.knobHoldDir > 0) app.knobHoldDir = 0; }
    if (btn == JOY_L2)     app.btnL2 = false;
    if (btn == JOY_R2)     app.btnR2 = false;

    if ((!app.btnL1 || !app.btnR1) && app.sequencer.isLiveHoldActive()) {
        SDL_LockAudio();
        app.sequencer.endLiveHold(app.preset);
        SDL_UnlockAudio();
        app.ui.showToast("ORIGINAL PATTERN RESTORED", 110, false);
    }
}

// Запрет автопролистывания на окошках-селекторах (SRC, DIST, ALGO, RATCH, FLT MODE)
bool isCurrentControlDiscreteSelector(const AppContext& app) {
    if (app.ui.focus == FocusZone::REVERB_KNOBS) {
        return app.ui.selectedRevKnob == 3;
    }
    if (app.ui.activePage == 0 && app.ui.focus == FocusZone::SYNTH_KNOBS) {
        int i = app.ui.selectedKnob;
        return (i == 0 || i == 4 || i == 9 || i == 10);
    }
    return false;
}

void updateContinuousKnobTurn(AppContext& app) {
    if (app.ui.menuOpen || app.btnSelect || app.ui.activePage == 1) return;

    if (isCurrentControlDiscreteSelector(app)) {
        app.knobHoldFrames = 0;
        return;
    }

    int dir = app.knobHoldDir;
    if (dir == 0 && app.btnA && (app.hatLeft || app.hatRight)) {
        dir = app.hatRight ? 1 : -1;
    }

    if (dir == 0) {
        app.knobHoldFrames = 0;
        return;
    }

    ++app.knobHoldFrames;
    if (app.knobHoldFrames < 10 || (app.knobHoldFrames % 2) != 0) {
        return;
    }

    SDL_LockAudio();
    if (app.ui.focus == FocusZone::REVERB_KNOBS) {
        adjustReverbKnob(app, dir, app.btnB);
    } else if (app.ui.focus == FocusZone::SYNTH_KNOBS) {
        adjustSynthKnob(app, dir, app.btnB);
    }
    SDL_UnlockAudio();
}

void updateContinuousDpadNav(AppContext& app) {
    if (app.ui.menuOpen || app.btnA || app.btnB) {
        app.navHoldFrames = 0;
        return;
    }

    int dx = app.hatLeft ? -1 : (app.hatRight ? 1 : 0);
    int dy = app.hatUp   ? -1 : (app.hatDown  ? 1 : 0);

    // Select + D-Pad: Up/Down = BPM, Left/Right = SWING (с двухступенчатым ускорением)
    if (app.btnSelect) {
        if (dx == 0 && dy == 0) {
            app.navHoldFrames = 0;
            return;
        }

        ++app.navHoldFrames;
        if (app.navHoldFrames < 15 || ((app.navHoldFrames - 15) % 3) != 0) {
            return;
        }

        bool turbo = (app.navHoldFrames >= 50);
        char msg[48];

        if (dy != 0) {
            float stepBpm = turbo ? 5.0f : 1.0f;
            app.preset.bpm = clampf(app.preset.bpm - static_cast<float>(dy) * stepBpm, MIN_BPM, MAX_BPM);
            std::snprintf(msg, sizeof(msg), "BPM: %d", static_cast<int>(std::round(app.preset.bpm)));
            app.ui.showToast(msg, 75, false);
        }
        if (dx != 0) {
            float stepSwg = turbo ? 0.03f : 0.01f;
            app.preset.swing = clampf(app.preset.swing + static_cast<float>(dx) * stepSwg, MIN_SWING, MAX_SWING);
            std::snprintf(msg, sizeof(msg), "SWING: %d%%", static_cast<int>(std::round(app.preset.swing * 100.0f)));
            app.ui.showToast(msg, 75, false);
        }
        return;
    }

    if (dx == 0 || app.ui.focus != FocusZone::SEQUENCER) {
        app.navHoldFrames = 0;
        return;
    }

    ++app.navHoldFrames;
    if (app.navHoldFrames >= 13 && ((app.navHoldFrames - 13) % 5) == 0) {
        nb::handleDirectionInput(app, dx, 0);
    }
}

} // namespace nb

// ============================================================================
// ТОЧКА ВХОДА (MAIN LOOP 60 FPS ДЛЯ ANBERNIC RG35XX PLUS)
// ============================================================================
int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK) < 0) {
        std::fprintf(stderr, "SDL_Init error: %s\n", SDL_GetError());
        return 1;
    }

    SDL_ShowCursor(SDL_DISABLE);
    SDL_Surface* screen = SDL_SetVideoMode(nb::SCREEN_WIDTH, nb::SCREEN_HEIGHT, nb::SCREEN_BPP, SDL_SWSURFACE);
    if (!screen) {
        std::fprintf(stderr, "SDL_SetVideoMode error: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_Joystick* joy = nullptr;
    if (SDL_NumJoysticks() > 0) {
        joy = SDL_JoystickOpen(0);
    }

    nb::AppContext app;
    app.engine.init();
    app.sequencer.init();
    app.backlight.init();
    app.ui.backlightPct = app.backlight.getPercent();
    nb::scanAllPresetSlots(app.ui);

    if (!nb::loadPresetFromDisk(0, app.preset)) {
        nb::initFactoryPreset(0, app.preset, app.sequencer);
    }

    SDL_AudioSpec desired{};
    desired.freq     = nb::SAMPLE_RATE;
    desired.format   = AUDIO_S16SYS;
    desired.channels = nb::AUDIO_CHANNELS;
    desired.samples  = nb::AUDIO_BUFFER_SIZE;
    desired.callback = nb::audioCallback;
    desired.userdata = &app;

    if (SDL_OpenAudio(&desired, nullptr) < 0) {
        std::fprintf(stderr, "SDL_OpenAudio error: %s\n", SDL_GetError());
        if (joy) SDL_JoystickClose(joy);
        SDL_Quit();
        return 1;
    }

    SDL_PauseAudio(0);

    uint32_t lastCpuTick = SDL_GetTicks();
    SDL_Event ev;

    while (app.running) {
        uint32_t frameStart = SDL_GetTicks();

        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
                case SDL_QUIT:
                    app.running = false;
                    break;

                case SDL_JOYBUTTONDOWN:
                    nb::handleButtonDown(app, ev.jbutton.button);
                    break;

                case SDL_JOYBUTTONUP:
                    nb::handleButtonUp(app, ev.jbutton.button);
                    break;

                case SDL_JOYHATMOTION: {
                    app.hatUp    = (ev.jhat.value & SDL_HAT_UP) != 0;
                    app.hatDown  = (ev.jhat.value & SDL_HAT_DOWN) != 0;
                    app.hatLeft  = (ev.jhat.value & SDL_HAT_LEFT) != 0;
                    app.hatRight = (ev.jhat.value & SDL_HAT_RIGHT) != 0;
                    app.navHoldFrames = 0;
                    if (app.hatUp)    nb::handleDirectionInput(app, 0, -1);
                    if (app.hatDown)  nb::handleDirectionInput(app, 0, 1);
                    if (app.hatLeft)  nb::handleDirectionInput(app, -1, 0);
                    if (app.hatRight) nb::handleDirectionInput(app, 1, 0);
                    break;
                }

                case SDL_KEYDOWN:
                    switch (ev.key.keysym.sym) {
                        case SDLK_ESCAPE: app.running = false; break;
                        case SDLK_UP:     app.hatUp = true; app.navHoldFrames = 0; nb::handleDirectionInput(app, 0, -1); break;
                        case SDLK_DOWN:   app.hatDown = true; app.navHoldFrames = 0; nb::handleDirectionInput(app, 0, 1); break;
                        case SDLK_LEFT:   app.hatLeft = true; app.navHoldFrames = 0; nb::handleDirectionInput(app, -1, 0); break;
                        case SDLK_RIGHT:  app.hatRight = true; app.navHoldFrames = 0; nb::handleDirectionInput(app, 1, 0); break;
                        case SDLK_z:      nb::handleButtonDown(app, nb::JOY_A); break;
                        case SDLK_x:      nb::handleButtonDown(app, nb::JOY_B); break;
                        case SDLK_a:      nb::handleButtonDown(app, nb::JOY_Y); break;
                        case SDLK_s:      nb::handleButtonDown(app, nb::JOY_X); break;
                        case SDLK_q:      nb::handleButtonDown(app, nb::JOY_L1); break;
                        case SDLK_w:      nb::handleButtonDown(app, nb::JOY_R1); break;
                        case SDLK_1:      nb::handleButtonDown(app, nb::JOY_L2); break;
                        case SDLK_2:      nb::handleButtonDown(app, nb::JOY_R2); break;
                        case SDLK_RETURN: nb::handleButtonDown(app, nb::JOY_START); break;
                        case SDLK_RSHIFT:
                        case SDLK_LSHIFT: nb::handleButtonDown(app, nb::JOY_SELECT); break;
                        case SDLK_m:      nb::handleButtonDown(app, nb::JOY_MENU); break;
                        default: break;
                    }
                    break;

                case SDL_KEYUP:
                    switch (ev.key.keysym.sym) {
                        case SDLK_UP:     app.hatUp = false; break;
                        case SDLK_DOWN:   app.hatDown = false; break;
                        case SDLK_LEFT:   app.hatLeft = false; break;
                        case SDLK_RIGHT:  app.hatRight = false; break;
                        case SDLK_z:      nb::handleButtonUp(app, nb::JOY_A); break;
                        case SDLK_x:      nb::handleButtonUp(app, nb::JOY_B); break;
                        case SDLK_q:      nb::handleButtonUp(app, nb::JOY_L1); break;
                        case SDLK_w:      nb::handleButtonUp(app, nb::JOY_R1); break;
                        case SDLK_1:      nb::handleButtonUp(app, nb::JOY_L2); break;
                        case SDLK_2:      nb::handleButtonUp(app, nb::JOY_R2); break;
                        case SDLK_RSHIFT:
                        case SDLK_LSHIFT: nb::handleButtonUp(app, nb::JOY_SELECT); break;
                        default: break;
                    }
                    break;

                default:
                    break;
            }
        }

        nb::updateContinuousKnobTurn(app);
        nb::updateContinuousDpadNav(app);

        if (frameStart - lastCpuTick >= 500) {
            app.ui.cpuLoad = app.cpuMon.update();
            lastCpuTick = frameStart;
        }

        if (SDL_MUSTLOCK(screen)) SDL_LockSurface(screen);
        app.renderer.render(static_cast<uint32_t*>(screen->pixels),
                            screen->pitch / 4,
                            app.preset,
                            app.engine,
                            app.sequencer,
                            app.ui);
        if (SDL_MUSTLOCK(screen)) SDL_UnlockSurface(screen);
        SDL_Flip(screen);

        uint32_t frameElapsed = SDL_GetTicks() - frameStart;
        if (frameElapsed < nb::FRAME_DELAY_MS) {
            SDL_Delay(nb::FRAME_DELAY_MS - frameElapsed);
        }
    }

    SDL_CloseAudio();
    app.recorder.stop();
    if (joy) SDL_JoystickClose(joy);
    SDL_Quit();

    return 0;
}
