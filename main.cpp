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

namespace nb {

// ============================================================================
// LOCK-FREE КОЛЬЦЕВОЙ WAV-РЕКОРДЕР (44.1 kHz, 16-bit Stereo PCM)
// ============================================================================
class WavRecorder {
public:
    static constexpr size_t RING_SAMPLES = 44100 * 2 * 4; // 4 секунды стерео-буфера

    WavRecorder() : ring_(RING_SAMPLES, 0) {}

    ~WavRecorder() {
        stop();
    }

    bool start() {
        if (recording_.load()) return false;

        mkdir(RECORDS_DIR, 0755);

        char path[128];
        for (int idx = 1; idx <= 9999; ++idx) {
            std::snprintf(path, sizeof(path), "%s/nb_drum_%04d.wav", RECORDS_DIR, idx);
            FILE* test = std::fopen(path, "rb");
            if (!test) {
                break;
            }
            std::fclose(test);
        }

        file_ = std::fopen(path, "wb");
        if (!file_) return false;

        // Резервируем 44 байта под заголовок RIFF/WAVE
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

    // Вызывается строго из аудио-коллбэка (без блокировок и аллокаций)
    inline void pushStereo(int16_t l, int16_t r) {
        if (!recording_.load(std::memory_order_relaxed)) return;

        size_t w = writePos_.load(std::memory_order_relaxed);
        size_t nextW = (w + 2) % RING_SAMPLES;
        if (nextW == readPos_.load(std::memory_order_acquire)) {
            return; // Буфер переполнен, пропускаем сэмпл без блокировки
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
        uint16_t audioFormat = 1; // PCM
        uint16_t numChannels = 2;
        uint32_t sampleRate = SAMPLE_RATE;
        uint16_t bitsPerSample = 16;
        uint32_t byteRate = sampleRate * numChannels * (bitsPerSample / 8);
        uint16_t blockAlign = numChannels * (bitsPerSample / 8);
        uint32_t subchunk1Size = 16;

        std::fwrite("RIFF", 1, 4, f);
        std::fwrite(&chunkSize, 4, 1, f);
        std::fwrite("WAVE", 1, 4, f);
        std::fwrite("fmt ", 1, 4, f);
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
// ИНИЦИАЛИЗАЦИЯ СТАРТОВОГО ПАТТЕРНА И РАБОТА С ПРЕСЕТАМИ НА ДИСКЕ
// ============================================================================
void initDefaultPreset(DrumPreset& preset) {
    preset = DrumPreset{};
    preset.bpm = DEFAULT_BPM;
    preset.swing = 0.08f;

    // CH1: Индустриальная бочка (FM-SUB)
    {
        ChannelParams& c = preset.channels[0];
        c.source = SynthSource::FM_SUB;
        c.pitch = 34.0f;
        c.shape = 0.65f;
        c.decay = 0.34f;
        c.distMode = DistMode::SOFT;
        c.drive = 0.35f;
        c.cutoff = 0.72f;
        c.resonance = 0.22f;
        c.fltMode = FilterMode::LP;
        c.revSend = 0.05f;
        c.volume = 0.90f;
        for (int s : {0, 4, 8, 12, 14}) {
            c.steps[s].active = true;
            c.steps[s].accent = (s == 0 || s == 8);
        }
    }

    // CH2: Резкий FM/Noise снэр (X-MOD)
    {
        ChannelParams& c = preset.channels[1];
        c.source = SynthSource::X_MOD;
        c.pitch = 50.0f;
        c.shape = 0.45f;
        c.decay = 0.28f;
        c.distMode = DistMode::HARD;
        c.drive = 0.40f;
        c.cutoff = 0.85f;
        c.resonance = 0.25f;
        c.fltMode = FilterMode::BP;
        c.revSend = 0.28f;
        c.volume = 0.82f;
        for (int s : {4, 12}) {
            c.steps[s].active = true;
            c.steps[s].accent = true;
        }
        c.steps[15].active = true;
        c.steps[15].tapeReverse = true;
    }

    // CH3: Металлический перкуссионный полиметр (MTL-6, LEN 13)
    {
        ChannelParams& c = preset.channels[2];
        c.source = SynthSource::MTL_6;
        c.pitch = 66.0f;
        c.shape = 0.75f;
        c.decay = 0.14f;
        c.distMode = DistMode::FOLD;
        c.drive = 0.30f;
        c.cutoff = 0.80f;
        c.resonance = 0.35f;
        c.fltMode = FilterMode::HP;
        c.length = 13;
        c.algo = RhythmAlgo::EUCLID;
        c.euclidHits = 5;
        c.revSend = 0.22f;
        c.pan = -0.25f;
        c.volume = 0.72f;
    }

    // CH4: Индустриальный хаос-хэт/шум (NOI-W)
    {
        ChannelParams& c = preset.channels[3];
        c.source = SynthSource::NOI_W;
        c.pitch = 74.0f;
        c.shape = 0.82f;
        c.decay = 0.10f;
        c.distMode = DistMode::BITS;
        c.drive = 0.25f;
        c.cutoff = 0.75f;
        c.resonance = 0.20f;
        c.fltMode = FilterMode::HP;
        c.revSend = 0.18f;
        c.pan = 0.25f;
        c.volume = 0.70f;
        for (int s = 2; s < 16; s += 4) {
            c.steps[s].active = true;
            c.steps[s].accent = (s == 10);
        }
    }
}

bool savePresetToDisk(int slotIndex, DrumPreset& preset) {
    mkdir(PRESETS_DIR, 0755);
    char path[128];
    std::snprintf(path, sizeof(path), "%s/preset_%03d.bin", PRESETS_DIR, slotIndex + 1);
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    preset.isSaved = true;
    size_t written = std::fwrite(&preset, sizeof(DrumPreset), 1, f);
    std::fclose(f);
    return written == 1;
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

    // Состояния зажатых модификаторов
    bool btnSelect = false;
    bool btnB      = false;
    bool btnL1     = false;
    bool btnR1     = false;
    bool btnL2     = false;
    bool btnR2     = false;
    bool running   = true;
};

void audioCallback(void* userdata, Uint8* stream, int lenBytes) {
    auto* app = static_cast<AppContext*>(userdata);
    auto* out = reinterpret_cast<int16_t*>(stream);
    int numFrames = lenBytes / (sizeof(int16_t) * AUDIO_CHANNELS);

    int scopeDecim = 0;
    for (int i = 0; i < numFrames; ++i) {
        app->sequencer.tickSample(app->preset, app->engine);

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
// РЕДАКТИРОВАНИЕ ПАРАМЕТРОВ КРУТИЛОК И ШАГОВ
// ============================================================================
void adjustActiveKnob(AppContext& app, int dir, bool fine) {
    ChannelParams& cp = app.preset.channels[app.ui.activeChannel];
    float stepF = fine ? 0.01f : 0.05f;
    int knob = app.ui.selectedKnob;

    if (app.ui.activePage == 0) {
        switch (knob) {
            case 0: { // SRC
                int v = (static_cast<int>(cp.source) + dir + static_cast<int>(SynthSource::COUNT)) % static_cast<int>(SynthSource::COUNT);
                cp.source = static_cast<SynthSource>(v);
                break;
            }
            case 1: // PITCH
                cp.pitch = clampf(cp.pitch + static_cast<float>(dir) * (fine ? 0.25f : 1.0f), 12.0f, 96.0f);
                break;
            case 2: // SHAPE (-1.0 .. +1.0)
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
            case 6: // CUTOFF
                cp.cutoff = clampf(cp.cutoff + static_cast<float>(dir) * stepF, 0.0f, 1.0f);
                break;
            case 7: // RES/FLT (B + L2/R2 меняет режим LP/BP/HP, иначе резонанс)
                if (fine) {
                    int m = (static_cast<int>(cp.fltMode) + dir + static_cast<int>(FilterMode::COUNT)) % static_cast<int>(FilterMode::COUNT);
                    cp.fltMode = static_cast<FilterMode>(m);
                } else {
                    cp.resonance = clampf(cp.resonance + static_cast<float>(dir) * 0.05f, 0.0f, 0.95f);
                }
                break;
        }
    } else {
        switch (knob) {
            case 0: // LEN (1..16)
                cp.length = std::clamp(cp.length + dir, 1, MAX_STEPS);
                if (cp.algo != RhythmAlgo::MAN) {
                    app.sequencer.regenerateChannelPattern(cp, app.ui.activeChannel);
                }
                break;
            case 1: { // ALGO
                int v = (static_cast<int>(cp.algo) + dir + static_cast<int>(RhythmAlgo::COUNT)) % static_cast<int>(RhythmAlgo::COUNT);
                cp.algo = static_cast<RhythmAlgo>(v);
                app.sequencer.regenerateChannelPattern(cp, app.ui.activeChannel);
                break;
            }
            case 2: { // RATCHET
                int v = (static_cast<int>(cp.ratchet) + dir + static_cast<int>(RatchetMode::COUNT)) % static_cast<int>(RatchetMode::COUNT);
                cp.ratchet = static_cast<RatchetMode>(v);
                break;
            }
            case 3: // REV.STEP
                cp.revStepProb = clampf(cp.revStepProb + static_cast<float>(dir) * stepF, 0.0f, 1.0f);
                break;
            case 4: // PERLIN
                cp.perlinAmt = clampf(cp.perlinAmt + static_cast<float>(dir) * stepF, 0.0f, 1.0f);
                break;
            case 5: // REV SND
                cp.revSend = clampf(cp.revSend + static_cast<float>(dir) * stepF, 0.0f, 1.0f);
                break;
            case 6: // PAN
                cp.pan = clampf(cp.pan + static_cast<float>(dir) * stepF * 2.0f, -1.0f, 1.0f);
                break;
            case 7: // VOL
                cp.volume = clampf(cp.volume + static_cast<float>(dir) * stepF, 0.0f, 1.0f);
                break;
        }
    }
}

void handleDirectionInput(AppContext& app, int dx, int dy) {
    // Модальное меню
    if (app.ui.menuOpen) {
        if (dy != 0) {
            app.ui.menuCursor = (app.ui.menuCursor + dy + 5) % 5;
        }
        if (dx != 0) {
            if (app.ui.menuCursor == 0) {
                app.ui.themeIndex = (app.ui.themeIndex + dx + NUM_THEMES) % NUM_THEMES;
            } else if (app.ui.menuCursor == 1) {
                app.ui.presetIndex = (app.ui.presetIndex + dx + MAX_PRESETS) % MAX_PRESETS;
                loadPresetFromDisk(app.ui.presetIndex, app.preset);
            }
        }
        return;
    }

    // Select + D-Pad: редактирование BPM (±1 по Up/Down, ±10 по Left/Right)
    if (app.btnSelect) {
        if (dy != 0) {
            app.preset.bpm = clampf(app.preset.bpm - static_cast<float>(dy) * 1.0f, MIN_BPM, MAX_BPM);
        }
        if (dx != 0) {
            app.preset.bpm = clampf(app.preset.bpm + static_cast<float>(dx) * 10.0f, MIN_BPM, MAX_BPM);
        }
        return;
    }

    // Навигация между СЕКВЕНСОРОМ и КРУТИЛКАМИ
    if (app.ui.focus == FocusArea::SEQUENCER) {
        if (dx != 0) {
            app.ui.selectedStep = (app.ui.selectedStep + dx + MAX_STEPS) % MAX_STEPS;
        }
        if (dy > 0) {
            app.ui.focus = FocusArea::KNOBS;
            app.ui.selectedKnob = std::clamp(app.ui.selectedStep / 4, 0, 3);
        }
    } else {
        if (dx != 0) {
            int row = app.ui.selectedKnob / 4;
            int col = (app.ui.selectedKnob % 4 + dx + 4) % 4;
            app.ui.selectedKnob = row * 4 + col;
        }
        if (dy < 0) {
            if (app.ui.selectedKnob >= 4) {
                app.ui.selectedKnob -= 4;
            } else {
                app.ui.focus = FocusArea::SEQUENCER;
            }
        } else if (dy > 0 && app.ui.selectedKnob < 4) {
            app.ui.selectedKnob += 4;
        }
    }
}

void handleButtonDown(AppContext& app, uint8_t btn) {
    if (btn == JOY_SELECT) { app.btnSelect = true; return; }
    if (btn == JOY_B)      { app.btnB = true; }
    if (btn == JOY_L1)     { app.btnL1 = true; }
    if (btn == JOY_R1)     { app.btnR1 = true; }
    if (btn == JOY_L2)     { app.btnL2 = true; }
    if (btn == JOY_R2)     { app.btnR2 = true; }

    // Аппаратные кнопки громкости/яркости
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

    // Открытие / закрытие системного меню
    if (btn == JOY_MENU) {
        app.ui.menuOpen = !app.ui.menuOpen;
        return;
    }

    // Обработка действий внутри системного меню
    if (app.ui.menuOpen) {
        if (btn == JOY_B) {
            app.ui.menuOpen = false;
        } else if (btn == JOY_A) {
            if (app.ui.menuCursor == 0) {
                app.ui.themeIndex = (app.ui.themeIndex + 1) % NUM_THEMES;
            } else if (app.ui.menuCursor == 2) {
                if (savePresetToDisk(app.ui.presetIndex, app.preset)) {
                    app.ui.showToast("PRESET SAVED!");
                }
                app.ui.menuOpen = false;
            } else if (app.ui.menuCursor == 3) {
                if (loadPresetFromDisk(app.ui.presetIndex, app.preset)) {
                    app.ui.showToast("PRESET LOADED!");
                } else {
                    app.ui.showToast("SLOT EMPTY");
                }
                app.ui.menuOpen = false;
            } else if (app.ui.menuCursor == 4) {
                initDefaultPreset(app.preset);
                app.ui.showToast("INITIALIZED DEFAULT");
                app.ui.menuOpen = false;
            }
        }
        return;
    }

    // Проверка комбинации Live Chaos Hold (зажатие L1 + R1)
    if (app.btnL1 && app.btnR1) {
        SDL_LockAudio();
        app.sequencer.beginLiveHold(app.preset);
        SDL_UnlockAudio();
        return;
    }

    // Комбинации с зажатым SELECT
    if (app.btnSelect) {
        if (btn == JOY_Y) {
            SDL_LockAudio();
            app.sequencer.randomizeChannelFull(app.preset.channels[app.ui.activeChannel], app.ui.activeChannel);
            SDL_UnlockAudio();
            app.ui.showToast("RND: CHANNEL FULL");
        } else if (btn == JOY_A) {
            SDL_LockAudio();
            app.sequencer.randomizeChannelSound(app.preset.channels[app.ui.activeChannel], app.ui.activeChannel);
            SDL_UnlockAudio();
            app.ui.showToast("RND: CHANNEL SOUND");
        } else if (btn == JOY_B) {
            SDL_LockAudio();
            app.sequencer.randomizeGlobalChaos(app.preset);
            SDL_UnlockAudio();
            app.ui.showToast("GLOBAL CHAOS BLAST!");
        } else if (btn == JOY_L1) {
            app.preset.reverb.mix = clampf(app.preset.reverb.mix - 0.05f, 0.0f, 1.0f);
        } else if (btn == JOY_R1) {
            app.preset.reverb.mix = clampf(app.preset.reverb.mix + 0.05f, 0.0f, 1.0f);
        } else if (btn == JOY_L2) {
            app.preset.reverb.cutoff = clampf(app.preset.reverb.cutoff - 0.05f, 0.0f, 1.0f);
        } else if (btn == JOY_R2) {
            app.preset.reverb.cutoff = clampf(app.preset.reverb.cutoff + 0.05f, 0.0f, 1.0f);
        } else if (btn == JOY_X) {
            if (app.recorder.isRecording()) {
                app.recorder.stop();
                app.ui.isRecording = false;
                app.ui.showToast("WAV SAVED TO ./records");
            } else if (app.recorder.start()) {
                app.ui.isRecording = true;
                app.ui.showToast("REC STARTED (44.1kHz)");
            }
        }
        return;
    }

    // Обычные нажатия кнопок
    ChannelParams& cp = app.preset.channels[app.ui.activeChannel];
    StepData& step = cp.steps[app.ui.selectedStep];

    switch (btn) {
        case JOY_START:
            SDL_LockAudio();
            app.sequencer.setPlaying(!app.sequencer.isPlaying());
            SDL_UnlockAudio();
            break;

        case JOY_L1:
            app.ui.activeChannel = (app.ui.activeChannel + NUM_CHANNELS - 1) % NUM_CHANNELS;
            break;

        case JOY_R1:
            app.ui.activeChannel = (app.ui.activeChannel + 1) % NUM_CHANNELS;
            break;

        case JOY_X:
            cp.muted = !cp.muted;
            break;

        case JOY_Y:
            app.ui.activePage = 1 - app.ui.activePage;
            break;

        case JOY_A:
            if (app.ui.focus == FocusArea::SEQUENCER) {
                step.active = !step.active;
                if (step.active) {
                    SDL_LockAudio();
                    app.engine.triggerChannel(app.ui.activeChannel, cp, step.accent ? 1.32f : 1.0f);
                    SDL_UnlockAudio();
                }
            } else {
                // Ручной триггер канала при фокусе на крутилках
                SDL_LockAudio();
                app.engine.triggerChannel(app.ui.activeChannel, cp, 1.0f);
                SDL_UnlockAudio();
            }
            break;

        case JOY_B:
            if (app.ui.focus == FocusArea::SEQUENCER && step.active) {
                step.accent = !step.accent;
            }
            break;

        case JOY_L2:
        case JOY_R2: {
            int dir = (btn == JOY_R2) ? 1 : -1;
            SDL_LockAudio();
            if (app.ui.focus == FocusArea::SEQUENCER) {
                if (app.btnB) {
                    // B + L2/R2: запись P-Lock на шаг (сдвиг питча + включение реверса при уходе в минус)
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
                    app.ui.showToast("STEP P-LOCK WRITTEN");
                } else {
                    // L2/R2 на шаге: изменение вероятности 100% -> 75% -> 50% -> MUTE
                    int p = (static_cast<int>(step.prob) + dir + static_cast<int>(StepProb::COUNT)) % static_cast<int>(StepProb::COUNT);
                    step.prob = static_cast<StepProb>(p);
                }
            } else {
                adjustActiveKnob(app, dir, app.btnB);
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
    if (btn == JOY_B)      app.btnB = false;
    if (btn == JOY_L1)     app.btnL1 = false;
    if (btn == JOY_R1)     app.btnR1 = false;
    if (btn == JOY_L2)     app.btnL2 = false;
    if (btn == JOY_R2)     app.btnR2 = false;

    // Отпускание L1 или R1 мгновенно возвращает паттерн из Live Chaos Hold
    if ((!app.btnL1 || !app.btnR1) && app.sequencer.isLiveHoldActive()) {
        SDL_LockAudio();
        app.sequencer.endLiveHold(app.preset);
        SDL_UnlockAudio();
        app.ui.showToast("PATTERN RESTORED");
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
    nb::initDefaultPreset(app.preset);

    // Если есть сохраненный пресет P01 — загружаем его автоматически
    nb::loadPresetFromDisk(0, app.preset);

    // Генерируем начальный евклидов паттерн для CH3
    app.sequencer.regenerateChannelPattern(app.preset.channels[2], 2);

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

                case SDL_JOYHATMOTION:
                    if (ev.jhat.value & SDL_HAT_UP)    nb::handleDirectionInput(app, 0, -1);
                    if (ev.jhat.value & SDL_HAT_DOWN)  nb::handleDirectionInput(app, 0, 1);
                    if (ev.jhat.value & SDL_HAT_LEFT)  nb::handleDirectionInput(app, -1, 0);
                    if (ev.jhat.value & SDL_HAT_RIGHT) nb::handleDirectionInput(app, 1, 0);
                    break;

                // Дублирование на клавиатуру для удобного тестирования на ПК
                case SDL_KEYDOWN:
                    switch (ev.key.keysym.sym) {
                        case SDLK_ESCAPE: app.running = false; break;
                        case SDLK_UP:     nb::handleDirectionInput(app, 0, -1); break;
                        case SDLK_DOWN:   nb::handleDirectionInput(app, 0, 1); break;
                        case SDLK_LEFT:   nb::handleDirectionInput(app, -1, 0); break;
                        case SDLK_RIGHT:  nb::handleDirectionInput(app, 1, 0); break;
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

        // Обновление статистики CPU раз в 500 мс
        if (frameStart - lastCpuTick >= 500) {
            app.ui.cpuLoad = app.cpuMon.update();
            lastCpuTick = frameStart;
        }

        // Отрисовка кадра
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
