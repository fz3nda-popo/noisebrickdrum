#pragma once

#include "config.h"
#include "dsp.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace nb {

// ============================================================================
// 1D ШУМ ПЕРЛИНА ДЛЯ ОРГАНИЧЕСКОЙ МОДУЛЯЦИИ И ГЕНЕРАЦИИ РИТМА
// ============================================================================
class Perlin1D {
public:
    void init(uint32_t seedVal) {
        FastRng rng;
        rng.seed(seedVal);
        for (int i = 0; i < 256; ++i) {
            perm_[i] = static_cast<uint8_t>(i);
        }
        for (int i = 255; i > 0; --i) {
            int j = static_cast<int>(rng.nextU32() % static_cast<uint32_t>(i + 1));
            std::swap(perm_[i], perm_[j]);
        }
        for (int i = 0; i < 256; ++i) {
            perm_[256 + i] = perm_[i];
        }
    }

    // Возвращает сглаженное значение в диапазоне [-1.0f, +1.0f]
    inline float noise(float x) const {
        int xi = static_cast<int>(std::floor(x)) & 255;
        float xf = x - std::floor(x);
        float u = xf * xf * xf * (xf * (xf * 6.0f - 15.0f) + 10.0f);

        float g1 = grad(perm_[xi], xf);
        float g2 = grad(perm_[xi + 1], xf - 1.0f);
        return lerpf(g1, g2, u) * 2.0f;
    }

private:
    static inline float grad(uint8_t hash, float x) {
        return ((hash & 1) == 0) ? x : -x;
    }

    std::array<uint8_t, 512> perm_{};
};

// ============================================================================
// ПОЛИМЕТРИЧЕСКИЙ СЕКВЕНСОР, ГЕНЕРАТОРЫ РИТМА И РАНДОМАЙЗЕРЫ
// ============================================================================
class DrumSequencer {
public:
    void init() {
        rng_.seed(0xA511E9B3u);
        perlin_.init(0x5EED1234u);
        playing_ = true;
        liveHoldActive_ = false;
        resetTransport();
    }

    void resetTransport() {
        sampleCounter_ = 0.0;
        globalStepCount_ = 0;
        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            currentStep_[ch] = -1;
            ratchetsRemaining_[ch] = 0;
            ratchetIntervalSamples_[ch] = 0.0;
            ratchetTimer_[ch] = 0.0;
            cellState_[ch] = static_cast<uint16_t>(0x0180u ^ (ch * 0x2491u));
        }
        perlinPhase_ = 0.0f;
    }

    void setPlaying(bool play) {
        if (play && !playing_) {
            resetTransport();
        }
        playing_ = play;
    }

    bool isPlaying() const { return playing_; }
    bool isLiveHoldActive() const { return liveHoldActive_; }

    int getCurrentStep(int ch) const {
        if (ch < 0 || ch >= NUM_CHANNELS) return -1;
        return currentStep_[ch];
    }

    // Главный тик секвенсора (вызывается из аудио-коллбэка на каждый сэмпл)
    inline void tickSample(DrumPreset& preset, DrumEngine& engine) {
        if (!playing_) return;

        // Длительность одного 16-го шага в сэмплах
        float bpm = clampf(preset.bpm, MIN_BPM, MAX_BPM);
        double baseStepSamples = (60.0 / static_cast<double>(bpm) / 4.0) * static_cast<double>(SAMPLE_RATE);

        // Учет свинга на нечетных 16-х долях
        bool isOddStep = ((globalStepCount_ & 1) == 1);
        double swingOffset = isOddStep ? (baseStepSamples * static_cast<double>(clampf(preset.swing, 0.0f, MAX_SWING)) * 0.5)
                                       : -(baseStepSamples * static_cast<double>(clampf(preset.swing, 0.0f, MAX_SWING)) * 0.5);
        double currentStepDur = std::max(256.0, baseStepSamples + swingOffset);

        // Обработка суб-ударов (Ratchets) внутри текущего шага
        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            if (ratchetsRemaining_[ch] > 0) {
                ratchetTimer_[ch] += 1.0;
                if (ratchetTimer_[ch] >= ratchetIntervalSamples_[ch]) {
                    ratchetTimer_[ch] -= ratchetIntervalSamples_[ch];
                    --ratchetsRemaining_[ch];
                    triggerChannelStep(ch, preset, engine, currentStep_[ch], true);
                }
            }
        }

        // Переход на следующий 16-й шаг
        if (sampleCounter_ <= 0.0) {
            advanceAllChannels(preset, engine, baseStepSamples);
            sampleCounter_ += currentStepDur;
            ++globalStepCount_;
            perlinPhase_ += 0.22f;
        }
        sampleCounter_ -= 1.0;
    }

    // Применить выбранный алгоритм ритмизации (EUCLID / CELL-30 / PERLIN / CHAOS) к каналу
    void regenerateChannelPattern(ChannelParams& p, int chIndex) {
        int len = std::clamp(p.length, 1, MAX_STEPS);

        switch (p.algo) {
            case RhythmAlgo::MAN:
                // В ручном режиме шаги не перезаписываются автоматически
                break;

            case RhythmAlgo::EUCLID: {
                int hits = std::clamp(p.euclidHits, 0, len);
                int offset = ((p.euclidOffset % len) + len) % len;
                for (int s = 0; s < MAX_STEPS; ++s) {
                    p.steps[s].active = false;
                    p.steps[s].accent = false;
                    p.steps[s].prob = StepProb::PROB_100;
                    p.steps[s].ratchet = RatchetMode::R_X1;
                }
                if (hits > 0) {
                    int bucket = 0;
                    for (int i = 0; i < len; ++i) {
                        bucket += hits;
                        if (bucket >= len) {
                            bucket -= len;
                            int targetStep = (i + offset) % len;
                            p.steps[targetStep].active = true;
                            p.steps[targetStep].accent = (targetStep == 0 || (targetStep % 4 == 0));
                        }
                    }
                }
                break;
            }

            case RhythmAlgo::CELL_30: {
                // Инициализация начального зерна автомата и генерация 16 шагов
                if (cellState_[chIndex] == 0) {
                    cellState_[chIndex] = static_cast<uint16_t>(1u << (len / 2));
                }
                stepCellularAutomaton(chIndex, len, p.cellRule);
                uint16_t st = cellState_[chIndex];
                for (int s = 0; s < len; ++s) {
                    bool bit = ((st >> s) & 1u) != 0;
                    p.steps[s].active = bit;
                    p.steps[s].accent = bit && (((st >> ((s + 1) % len)) & 1u) == 0);
                    p.steps[s].prob = StepProb::PROB_100;
                }
                break;
            }

            case RhythmAlgo::PERLIN: {
                float baseX = perlinPhase_ + static_cast<float>(chIndex) * 7.31f;
                for (int s = 0; s < len; ++s) {
                    float n = perlin_.noise(baseX + static_cast<float>(s) * 0.38f);
                    p.steps[s].active = (n > -0.08f);
                    p.steps[s].accent = (n > 0.48f);
                    p.steps[s].tapeReverse = (n < -0.35f) && p.steps[s].active;
                    if (n > 0.65f) {
                        p.steps[s].ratchet = RatchetMode::R_X3;
                    } else if (n > 0.42f) {
                        p.steps[s].ratchet = RatchetMode::R_X2;
                    } else {
                        p.steps[s].ratchet = RatchetMode::R_X1;
                    }
                    p.steps[s].prob = (n > 0.15f) ? StepProb::PROB_100 : StepProb::PROB_75;
                }
                break;
            }

            case RhythmAlgo::CHAOS: {
                for (int s = 0; s < len; ++s) {
                    float r = rng_.nextUnipolar();
                    p.steps[s].active = (r < 0.58f);
                    p.steps[s].accent = (rng_.nextUnipolar() < 0.30f);
                    p.steps[s].tapeReverse = (rng_.nextUnipolar() < 0.25f);

                    float pr = rng_.nextUnipolar();
                    if (pr < 0.45f) p.steps[s].prob = StepProb::PROB_100;
                    else if (pr < 0.72f) p.steps[s].prob = StepProb::PROB_75;
                    else if (pr < 0.90f) p.steps[s].prob = StepProb::PROB_50;
                    else p.steps[s].prob = StepProb::PROB_MUTE;

                    float rr = rng_.nextUnipolar();
                    if (rr < 0.65f) p.steps[s].ratchet = RatchetMode::R_X1;
                    else if (rr < 0.82f) p.steps[s].ratchet = RatchetMode::R_X2;
                    else if (rr < 0.92f) p.steps[s].ratchet = RatchetMode::R_X4;
                    else p.steps[s].ratchet = RatchetMode::R_X8;
                }
                break;
            }

            default:
                break;
        }
    }

    // ========================================================================
    // 3-УРОВНЕВЫЙ РАНДОМАЙЗЕР + LIVE HOLD (L1 + R1)
    // ========================================================================

    // Уровень 1 (Select + A): Рандом ТОЛЬКО звука канала (ритм и P-Locks сохраняются)
    void randomizeChannelSound(ChannelParams& p, int chIndex) {
        p.source = static_cast<SynthSource>(rng_.nextU32() % static_cast<uint32_t>(SynthSource::COUNT));
        p.distMode = static_cast<DistMode>(rng_.nextU32() % static_cast<uint32_t>(DistMode::COUNT));
        p.fltMode = static_cast<FilterMode>(rng_.nextU32() % static_cast<uint32_t>(FilterMode::COUNT));

        // Учитываем роль канала для более музыкального и пробивного результата
        if (chIndex == 0) {
            // CH1 (KICK): фокус на низких частотах и плотной атаке
            p.pitch = lerpf(24.0f, 44.0f, rng_.nextUnipolar());
            p.shape = (rng_.nextUnipolar() < 0.82f) ? lerpf(0.25f, 0.95f, rng_.nextUnipolar())
                                                   : lerpf(-0.75f, -0.20f, rng_.nextUnipolar());
            p.decay = lerpf(0.18f, 0.65f, rng_.nextUnipolar());
            p.fltMode = FilterMode::LP;
            p.cutoff = lerpf(0.45f, 0.95f, rng_.nextUnipolar());
        } else if (chIndex == 1) {
            // CH2 (SNAR): резкие панчи, FM/шум, реверс-снэры
            p.pitch = lerpf(40.0f, 64.0f, rng_.nextUnipolar());
            p.shape = lerpf(-0.85f, 0.90f, rng_.nextUnipolar());
            p.decay = lerpf(0.12f, 0.55f, rng_.nextUnipolar());
            p.cutoff = lerpf(0.35f, 0.98f, rng_.nextUnipolar());
        } else if (chIndex == 2) {
            // CH3 (METL): металлические и модулированные тембры
            p.pitch = lerpf(48.0f, 84.0f, rng_.nextUnipolar());
            p.shape = lerpf(-0.90f, 0.85f, rng_.nextUnipolar());
            p.decay = lerpf(0.06f, 0.70f, rng_.nextUnipolar());
            p.cutoff = lerpf(0.30f, 1.0f, rng_.nextUnipolar());
        } else {
            // CH4 (NOIS): индустриальные текстуры, треск, плазма
            p.pitch = lerpf(32.0f, 92.0f, rng_.nextUnipolar());
            p.shape = lerpf(-1.0f, 1.0f, rng_.nextUnipolar());
            p.decay = lerpf(0.08f, 0.90f, rng_.nextUnipolar());
            p.cutoff = lerpf(0.20f, 1.0f, rng_.nextUnipolar());
        }

        p.drive = lerpf(0.08f, 0.88f, rng_.nextUnipolar());
        p.resonance = lerpf(0.05f, 0.78f, rng_.nextUnipolar());
        p.revSend = lerpf(0.0f, 0.65f, rng_.nextUnipolar());
    }

    // Уровень 2 (Select + Y): Полный умный рандом активного канала (звук + ритм + модуляция)
    void randomizeChannelFull(ChannelParams& p, int chIndex) {
        randomizeChannelSound(p, chIndex);

        // Случайный выбор алгоритма ритмизации
        p.algo = static_cast<RhythmAlgo>(1 + (rng_.nextU32() % (static_cast<uint32_t>(RhythmAlgo::COUNT) - 1)));
        p.euclidHits = 1 + static_cast<int>(rng_.nextU32() % static_cast<uint32_t>(std::max(1, p.length)));
        p.euclidOffset = static_cast<int>(rng_.nextU32() % static_cast<uint32_t>(std::max(1, p.length)));

        constexpr int rules[3] = { 30, 90, 110 };
        p.cellRule = rules[rng_.nextU32() % 3];

        p.revStepProb = (rng_.nextUnipolar() < 0.45f) ? lerpf(0.10f, 0.55f, rng_.nextUnipolar()) : 0.0f;
        p.perlinAmt = lerpf(0.0f, 0.85f, rng_.nextUnipolar());
        p.pan = (chIndex == 0) ? lerpf(-0.15f, 0.15f, rng_.nextUnipolar())
                               : lerpf(-0.75f, 0.75f, rng_.nextUnipolar());

        // Очистка старых P-Locks и генерация новых
        for (int s = 0; s < MAX_STEPS; ++s) {
            p.steps[s].plock = StepPLock{};
            p.steps[s].tapeReverse = false;
            p.steps[s].ratchet = RatchetMode::R_X1;
        }

        regenerateChannelPattern(p, chIndex);

        // Добавляем точечные P-Locks и реверсы на активные шаги
        for (int s = 0; s < p.length; ++s) {
            if (!p.steps[s].active) continue;
            if (rng_.nextUnipolar() < 0.28f) {
                p.steps[s].plock.hasPitch = true;
                p.steps[s].plock.pitchOffset = lerpf(-12.0f, 18.0f, rng_.nextUnipolar());
            }
            if (rng_.nextUnipolar() < 0.25f) {
                p.steps[s].plock.hasCutoff = true;
                p.steps[s].plock.cutoff = lerpf(0.15f, 0.95f, rng_.nextUnipolar());
            }
            if (rng_.nextUnipolar() < 0.20f) {
                p.steps[s].tapeReverse = true;
            }
        }
    }

    // Уровень 3 (Select + B): Глобальный хаос-взрыв (все 4 канала + полиметрия + реверб)
    void randomizeGlobalChaos(DrumPreset& preset) {
        constexpr int polyLengths[8] = { 16, 16, 15, 13, 12, 11, 9, 7 };

        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            ChannelParams& p = preset.channels[ch];
            p.muted = false;
            // CH1 чаще держит 16 шагов для грува, остальные уходят в полиметрию
            p.length = (ch == 0 && rng_.nextUnipolar() < 0.65f)
                       ? 16
                       : polyLengths[rng_.nextU32() % 8];
            randomizeChannelFull(p, ch);
        }

        preset.swing = (rng_.nextUnipolar() < 0.5f) ? lerpf(0.05f, 0.45f, rng_.nextUnipolar()) : 0.0f;
        preset.reverb.mix = lerpf(0.15f, 0.55f, rng_.nextUnipolar());
        preset.reverb.size = lerpf(0.35f, 0.92f, rng_.nextUnipolar());
        preset.reverb.cutoff = lerpf(0.25f, 0.90f, rng_.nextUnipolar());
        preset.reverb.resonance = lerpf(0.10f, 0.65f, rng_.nextUnipolar());
        preset.reverb.fltMode = static_cast<FilterMode>(rng_.nextU32() % static_cast<uint32_t>(FilterMode::COUNT));
        preset.isSaved = false;
    }

    // Live Hold (зажатие L1 + R1): временный режим максимального хаоса и глитч-дробей
    void beginLiveHold(DrumPreset& preset) {
        if (liveHoldActive_) return;
        holdSnapshot_ = preset;
        liveHoldActive_ = true;

        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            ChannelParams& p = preset.channels[ch];
            p.algo = RhythmAlgo::CHAOS;
            p.revStepProb = std::max(p.revStepProb, 0.45f);
            p.perlinAmt = std::max(p.perlinAmt, 0.75f);
            for (int s = 0; s < p.length; ++s) {
                if (rng_.nextUnipolar() < 0.65f) {
                    p.steps[s].active = true;
                }
                if (rng_.nextUnipolar() < 0.45f) {
                    p.steps[s].tapeReverse = true;
                }
                float r = rng_.nextUnipolar();
                if (r < 0.35f) p.steps[s].ratchet = RatchetMode::R_X2;
                else if (r < 0.65f) p.steps[s].ratchet = RatchetMode::R_X4;
                else if (r < 0.85f) p.steps[s].ratchet = RatchetMode::R_X8;
            }
        }
    }

    // Отпускание L1 + R1: мгновенный возврат паттерна в исходное состояние
    void endLiveHold(DrumPreset& preset) {
        if (!liveHoldActive_) return;
        preset = holdSnapshot_;
        liveHoldActive_ = false;
    }

private:
    void advanceAllChannels(DrumPreset& preset, DrumEngine& engine, double baseStepSamples) {
        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            ChannelParams& p = preset.channels[ch];
            int len = std::clamp(p.length, 1, MAX_STEPS);

            int nextStep = (currentStep_[ch] + 1) % len;
            currentStep_[ch] = nextStep;

            // Если это начало нового цикла полиметрического канала — эволюционируем генераторы
            if (nextStep == 0) {
                if (p.algo == RhythmAlgo::CELL_30) {
                    stepCellularAutomaton(ch, len, p.cellRule);
                    uint16_t st = cellState_[ch];
                    for (int s = 0; s < len; ++s) {
                        bool bit = ((st >> s) & 1u) != 0;
                        p.steps[s].active = bit;
                        p.steps[s].accent = bit && (((st >> ((s + 1) % len)) & 1u) == 0);
                    }
                } else if (p.algo == RhythmAlgo::CHAOS) {
                    regenerateChannelPattern(p, ch);
                }
            }

            const StepData& step = p.steps[nextStep];
            if (!step.active) continue;

            // Проверка вероятности срабатывания шага
            if (!checkStepProbability(step.prob)) continue;

            // Определение количества ратчетов (максимум из глобального на канал и шагового)
            int chRatch = RATCHET_COUNTS[static_cast<int>(p.ratchet)];
            int stRatch = RATCHET_COUNTS[static_cast<int>(step.ratchet)];
            int totalHits = std::max(chRatch, stRatch);

            // Первый удар звучит сразу на доле шага
            triggerChannelStep(ch, preset, engine, nextStep, false);

            // Планирование остальных суб-ударов внутри длительности одного 16-го шага
            if (totalHits > 1) {
                ratchetsRemaining_[ch] = totalHits - 1;
                ratchetIntervalSamples_[ch] = baseStepSamples / static_cast<double>(totalHits);
                ratchetTimer_[ch] = 0.0;
            } else {
                ratchetsRemaining_[ch] = 0;
            }
        }
    }

    void triggerChannelStep(int ch,
                            const DrumPreset& preset,
                            DrumEngine& engine,
                            int stepIdx,
                            bool isRatchetSubHit) {
        if (stepIdx < 0 || stepIdx >= MAX_STEPS) return;
        const ChannelParams& p = preset.channels[ch];
        const StepData& step = p.steps[stepIdx];

        // Базовый акцент + легкое затухание громкости на быстрых суб-дробах
        float accentGain = step.accent ? 1.32f : 1.0f;
        if (isRatchetSubHit) {
            accentGain *= 0.85f;
        }

        // Расчет смещения питча от P-Lock и модуляции шумом Перлина
        float pitchOffset = 0.0f;
        if (step.plock.hasPitch) {
            pitchOffset += step.plock.pitchOffset;
        }
        if (p.perlinAmt > 0.001f) {
            float pn = perlin_.noise(perlinPhase_ + static_cast<float>(ch) * 3.1f + static_cast<float>(stepIdx) * 0.45f);
            pitchOffset += pn * p.perlinAmt * 14.0f;
        }

        // Квантизация питча по выбранной музыкальной шкале (если шкала != FREE)
        if (p.scaleIndex > 0 && p.scaleIndex < NUM_SCALES) {
            pitchOffset = quantizePitchOffset(p.pitch, pitchOffset, SCALES[p.scaleIndex]);
        }

        // Расчет среза фильтра с учетом P-Lock и шума Перлина
        bool useOverrideCutoff = step.plock.hasCutoff || (p.perlinAmt > 0.001f);
        float targetCutoff = step.plock.hasCutoff ? step.plock.cutoff : p.cutoff;
        if (p.perlinAmt > 0.001f) {
            float pnFlt = perlin_.noise(perlinPhase_ * 1.3f + static_cast<float>(ch) * 9.7f);
            targetCutoff = clampf(targetCutoff + pnFlt * p.perlinAmt * 0.35f, 0.02f, 0.99f);
        }

        // Определение буферного Tape Reverse на шаг (флаг шага, P-Lock или вероятность)
        bool doReverse = step.tapeReverse;
        if (step.plock.hasReverse) {
            doReverse = step.plock.tapeReverse;
        } else if (!doReverse && p.revStepProb > 0.001f) {
            doReverse = (rng_.nextUnipolar() < p.revStepProb);
        }

        engine.triggerChannel(ch, p, accentGain, pitchOffset, targetCutoff, useOverrideCutoff, doReverse);
    }

    bool checkStepProbability(StepProb prob) {
        switch (prob) {
            case StepProb::PROB_100:  return true;
            case StepProb::PROB_75:   return rng_.nextUnipolar() < 0.75f;
            case StepProb::PROB_50:   return rng_.nextUnipolar() < 0.50f;
            case StepProb::PROB_MUTE: return false;
            default:                  return true;
        }
    }

    // Эволюция 1D клеточного автомата (Правила 30, 90, 110)
    void stepCellularAutomaton(int ch, int len, int rule) {
        uint16_t cur = cellState_[ch];
        uint16_t next = 0;
        for (int i = 0; i < len; ++i) {
            int leftIdx  = (i - 1 + len) % len;
            int rightIdx = (i + 1) % len;
            int left  = (cur >> leftIdx) & 1u;
            int self  = (cur >> i) & 1u;
            int right = (cur >> rightIdx) & 1u;
            int pattern = (left << 2) | (self << 1) | right;
            if (((rule >> pattern) & 1) != 0) {
                next |= static_cast<uint16_t>(1u << i);
            }
        }
        // Защита от полного вырождения автомата в нули
        if (next == 0) {
            next = static_cast<uint16_t>(1u << (rng_.nextU32() % static_cast<uint32_t>(len)));
        }
        cellState_[ch] = next;
    }

    static float quantizePitchOffset(float baseMidi, float offsetSemis, const ScaleDef& scale) {
        float target = baseMidi + offsetSemis;
        int noteInt = static_cast<int>(std::round(target));
        int octave = noteInt / 12;
        int semitone = ((noteInt % 12) + 12) % 12;

        int bestNote = scale.notes[0];
        int minDiff = 99;
        for (int i = 0; i < scale.length; ++i) {
            int diff = std::abs(semitone - scale.notes[i]);
            if (diff < minDiff) {
                minDiff = diff;
                bestNote = scale.notes[i];
            }
        }
        float quantizedMidi = static_cast<float>(octave * 12 + bestNote);
        return quantizedMidi - baseMidi;
    }

    FastRng rng_;
    Perlin1D perlin_;

    bool playing_ = true;
    double sampleCounter_ = 0.0;
    uint64_t globalStepCount_ = 0;
    float perlinPhase_ = 0.0f;

    std::array<int, NUM_CHANNELS> currentStep_{};
    std::array<int, NUM_CHANNELS> ratchetsRemaining_{};
    std::array<double, NUM_CHANNELS> ratchetIntervalSamples_{};
    std::array<double, NUM_CHANNELS> ratchetTimer_{};
    std::array<uint16_t, NUM_CHANNELS> cellState_{};

    bool liveHoldActive_ = false;
    DrumPreset holdSnapshot_;
};

} // namespace nb
