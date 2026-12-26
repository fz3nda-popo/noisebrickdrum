#pragma once

#include "config.h"
#include "dsp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace nb {

// ============================================================================
// 6-КАНАЛЬНЫЙ ПОЛИМЕТРИЧЕСКИЙ СЕКВЕНСОР И УМНЫЙ СТИЛИЗОВАННЫЙ РАНДОМИЗАТОР
// ============================================================================
class DrumSequencer {
public:
    void init() {
        rng_.state = 0xD1B54A35u;
        playing_ = true;
        sampleAccum_ = 0.0;
        globalSixteenth_ = 0;
        channelStep_.fill(0);
        subTickCounter_.fill(0);
        subTicksTotal_.fill(0);
        subTickInterval_.fill(0.0);
        subTickAccum_.fill(0.0);
        liveHoldActive_ = false;
    }

    void setPlaying(bool play) {
        if (play && !playing_) {
            sampleAccum_ = 0.0;
            globalSixteenth_ = 0;
            channelStep_.fill(0);
            subTickCounter_.fill(0);
            subTicksTotal_.fill(0);
        }
        playing_ = play;
    }

    bool isPlaying() const { return playing_; }
    bool isLiveHoldActive() const { return liveHoldActive_; }

    int getCurrentStep(int ch) const {
        if (ch < 0 || ch >= NUM_CHANNELS) return 0;
        return channelStep_[static_cast<size_t>(ch)];
    }

    // Посэмпловый тик секвенсора (вызывается из audioCallback без аллокаций)
    inline void tickSample(const DrumPreset& preset, DrumEngine& engine) {
        if (!playing_) return;

        // Обработка активных ратчетов (x2 / x3 / x4 / x8)
        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            size_t idx = static_cast<size_t>(ch);
            if (subTickCounter_[idx] < subTicksTotal_[idx]) {
                subTickAccum_[idx] += 1.0;
                if (subTickAccum_[idx] >= subTickInterval_[idx]) {
                    subTickAccum_[idx] -= subTickInterval_[idx];
                    ++subTickCounter_[idx];
                    const ChannelParams& cp = preset.channels[idx];
                    float dec = 1.0f - 0.10f * static_cast<float>(subTickCounter_[idx]);
                    engine.triggerChannel(ch, cp, clampf(dec, 0.35f, 1.0f),
                                          subPitchOffset_[idx], subCutoffLock_[idx], subReverse_[idx]);
                }
            }
        }

        double samplesPerBeat = (60.0 / clampf(preset.bpm, MIN_BPM, MAX_BPM)) * static_cast<double>(SAMPLE_RATE);
        double baseSixteenth = samplesPerBeat * 0.25;
        bool isOddSixteenth = ((globalSixteenth_ & 1) == 1);
        double swingOffset = clampf(preset.swing, MIN_SWING, MAX_SWING) * 0.45 * baseSixteenth;
        double stepSamples = isOddSixteenth ? (baseSixteenth - swingOffset) : (baseSixteenth + swingOffset);
        stepSamples = std::max(256.0, stepSamples);

        sampleAccum_ += 1.0;
        if (sampleAccum_ < stepSamples) return;
        sampleAccum_ -= stepSamples;

        // В режиме STRICT каждые 4 такта (64 шестнадцатых) сбрасываем полиметрию на 0
        bool barCycleReset = (preset.randomizer.sync == ChannelSyncMode::STRICT) &&
                             (globalSixteenth_ > 0) &&
                             ((globalSixteenth_ % 64) == 0);

        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            size_t idx = static_cast<size_t>(ch);
            const ChannelParams& cp = preset.channels[idx];
            int len = std::clamp(cp.length, 1, MAX_STEPS);

            if (barCycleReset) {
                channelStep_[idx] = 0;
            }
            int stepIdx = channelStep_[idx] % len;
            fireStep(ch, cp, cp.steps[static_cast<size_t>(stepIdx)], stepSamples, engine);

            channelStep_[idx] = (stepIdx + 1) % len;
        }

        ++globalSixteenth_;
    }

    // Временный перформанс-режим Live Chaos Hold (L1 + R1) — реверберацию не трогает
    void beginLiveHold(DrumPreset& preset) {
        if (liveHoldActive_) return;
        savedChannels_ = preset.channels;
        liveHoldActive_ = true;

        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            ChannelParams& cp = preset.channels[static_cast<size_t>(ch)];
            for (int s = 0; s < cp.length; ++s) {
                StepData& st = cp.steps[static_cast<size_t>(s)];
                if (st.active && rng_.nextUniform() < 0.55f) {
                    st.ratchet = (rng_.nextUniform() < 0.5f) ? RatchetMode::R_X4 : RatchetMode::R_X8;
                    st.tapeReverse = (rng_.nextUniform() < 0.45f);
                } else if (!st.active && rng_.nextUniform() < 0.28f) {
                    st.active = true;
                    st.ratchet = RatchetMode::R_X2;
                }
            }
        }
    }

    void endLiveHold(DrumPreset& preset) {
        if (!liveHoldActive_) return;
        preset.channels = savedChannels_;
        liveHoldActive_ = false;
    }

    // Генерация ритма для одного канала по выбранному алгоритму
    void regenerateChannelPattern(ChannelParams& cp, int chIndex) {
        int len = std::clamp(cp.length, 1, MAX_STEPS);
        for (int s = 0; s < MAX_STEPS; ++s) {
            cp.steps[static_cast<size_t>(s)].active = false;
            cp.steps[static_cast<size_t>(s)].accent = false;
            cp.steps[static_cast<size_t>(s)].tapeReverse = false;
            cp.steps[static_cast<size_t>(s)].ratchet = RatchetMode::R_X1;
            cp.steps[static_cast<size_t>(s)].prob = StepProb::PROB_100;
        }

        switch (cp.algo) {
            case RhythmAlgo::MAN:
                break;

            case RhythmAlgo::EUCLID: {
                int hits = std::clamp(cp.euclidHits, 1, len);
                int off = ((cp.euclidOffset % len) + len) % len;
                int bucket = 0;
                for (int i = 0; i < len; ++i) {
                    bucket += hits;
                    if (bucket >= len) {
                        bucket -= len;
                        int pos = (i + off) % len;
                        cp.steps[static_cast<size_t>(pos)].active = true;
                        cp.steps[static_cast<size_t>(pos)].accent = (pos == 0 || (pos % 4 == 0));
                    }
                }
                break;
            }

            case RhythmAlgo::CELL_30: {
                uint16_t state = static_cast<uint16_t>(0x0101u << (chIndex % 4));
                int rule = std::clamp(cp.cellRule, 1, 254);
                for (int iter = 0; iter <= chIndex; ++iter) {
                    uint16_t nextState = 0;
                    for (int i = 0; i < len; ++i) {
                        int l = (state >> ((i + len - 1) % len)) & 1;
                        int c = (state >> i) & 1;
                        int r = (state >> ((i + 1) % len)) & 1;
                        int pat = (l << 2) | (c << 1) | r;
                        if ((rule >> pat) & 1) {
                            nextState |= static_cast<uint16_t>(1u << i);
                        }
                    }
                    state = (nextState != 0u) ? nextState : 0x0011u;
                }
                for (int s = 0; s < len; ++s) {
                    if ((state >> s) & 1u) {
                        cp.steps[static_cast<size_t>(s)].active = true;
                        cp.steps[static_cast<size_t>(s)].accent = (s % 4 == 0);
                    }
                }
                break;
            }

            case RhythmAlgo::PERLIN: {
                float phase = rng_.nextUniform() * 6.28318f;
                float freq = 0.55f + static_cast<float>(chIndex) * 0.21f;
                for (int s = 0; s < len; ++s) {
                    float v = 0.5f + 0.35f * std::sin(phase + static_cast<float>(s) * freq)
                                   + 0.15f * std::cos(phase * 1.7f - static_cast<float>(s) * freq * 1.9f);
                    if (v > 0.62f) {
                        cp.steps[static_cast<size_t>(s)].active = true;
                        cp.steps[static_cast<size_t>(s)].accent = (v > 0.84f);
                        cp.steps[static_cast<size_t>(s)].prob = (v > 0.72f) ? StepProb::PROB_100 : StepProb::PROB_75;
                    }
                }
                break;
            }

            case RhythmAlgo::CHAOS: {
                float x = 0.21f + rng_.nextUniform() * 0.57f;
                for (int s = 0; s < len; ++s) {
                    x = clampf(3.91f * x * (1.0f - x), 0.01f, 0.99f);
                    if (x > 0.58f) {
                        cp.steps[static_cast<size_t>(s)].active = true;
                        cp.steps[static_cast<size_t>(s)].accent = (x > 0.85f);
                        if (x > 0.90f) cp.steps[static_cast<size_t>(s)].ratchet = RatchetMode::R_X2;
                    }
                }
                break;
            }

            default:
                break;
        }
    }

    // Рандомизация только синтеза и характера звука одного канала (реверберация не трогается)
    void randomizeChannelSound(ChannelParams& cp, int chIndex, const RandomizerConfig& cfg) {
        if (!cfg.lockSource) {
            cp.source = pickSourceForChannel(chIndex, cfg.style);
        }
        if (!cfg.lockPitchScale) {
            cp.pitch = pickPitchForChannel(chIndex, cfg.style, cp.scaleIndex);
        }
        if (!cfg.lockSynthDist) {
            randomizeSynthAndDistForStyle(cp, chIndex, cfg.style);
        }
        if (!cfg.lockSpace) {
            randomizeSpaceForChannel(cp, chIndex, cfg.style);
        }
    }

    void randomizeChannelSound(ChannelParams& cp, int chIndex) {
        RandomizerConfig def;
        randomizeChannelSound(cp, chIndex, def);
    }

    // Полная рандомизация одного канала с учётом глобальных настроек
    void randomizeChannelFull(ChannelParams& cp, int chIndex, const RandomizerConfig& cfg,
                              const std::array<bool, MAX_STEPS>* kickMask = nullptr,
                              const std::array<bool, MAX_STEPS>* snareMask = nullptr) {
        randomizeChannelSound(cp, chIndex, cfg);

        if (!cfg.lockLength) {
            cp.length = pickLengthForChannel(chIndex, cfg.style, cfg.sync);
        }
        if (cfg.lockRhythm) return;

        cp.algo = resolveAlgo(cp.algo, chIndex, cfg);
        buildChannelRhythmStyled(cp, chIndex, cfg, kickMask, snareMask);
    }

    void randomizeChannelFull(ChannelParams& cp, int chIndex) {
        RandomizerConfig def;
        randomizeChannelFull(cp, chIndex, def);
    }

    // Глобальный умный генератор всех 6 каналов (preset.reverb НИКОГДА не изменяется)
    void randomizeGlobalChaos(DrumPreset& preset) {
        const RandomizerConfig& cfg = preset.randomizer;

        // 1. Общий темп, свинг и музыкальная шкала (если не на замке)
        if (!cfg.lockBpmSwing) {
            switch (cfg.style) {
                case RandomStyle::FULL_RANDOM:
                    preset.bpm = std::round(70.0f + rng_.nextUniform() * 115.0f);
                    preset.swing = std::round(rng_.nextUniform() * 0.55f * 100.0f) / 100.0f;
                    break;
                case RandomStyle::EDM:
                    preset.bpm = std::round(122.0f + rng_.nextUniform() * 20.0f);
                    preset.swing = std::round((rng_.nextUniform() * 0.14f) * 100.0f) / 100.0f;
                    break;
                case RandomStyle::NOISE:
                    preset.bpm = std::round(96.0f + rng_.nextUniform() * 64.0f);
                    preset.swing = std::round((rng_.nextUniform() * 0.22f) * 100.0f) / 100.0f;
                    break;
                case RandomStyle::EXPERIMENTAL:
                    preset.bpm = std::round(88.0f + rng_.nextUniform() * 58.0f);
                    preset.swing = std::round((0.08f + rng_.nextUniform() * 0.34f) * 100.0f) / 100.0f;
                    break;
                case RandomStyle::STRANGE_BEATS:
                    preset.bpm = std::round(84.0f + rng_.nextUniform() * 52.0f);
                    preset.swing = std::round((0.24f + rng_.nextUniform() * 0.36f) * 100.0f) / 100.0f;
                    break;
                default:
                    break;
            }
        }

        int sharedScale = 2 + static_cast<int>(rng_.nextU32() % (NUM_SCALES - 2)); // PHRYG..FIFTHS
        if (!cfg.lockPitchScale) {
            for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
                preset.channels[static_cast<size_t>(ch)].scaleIndex =
                    (cfg.style == RandomStyle::FULL_RANDOM) ? 0 : sharedScale;
            }
        }

        // 2. Сначала строим опорный фундамент: CH1 (KICK) и CH2 (SNAR)
        std::array<bool, MAX_STEPS> kickMask{};
        std::array<bool, MAX_STEPS> snareMask{};

        randomizeChannelFull(preset.channels[0], 0, cfg, nullptr, nullptr);
        for (int s = 0; s < MAX_STEPS; ++s) {
            kickMask[static_cast<size_t>(s)] = preset.channels[0].steps[static_cast<size_t>(s)].active;
        }

        randomizeChannelFull(preset.channels[1], 1, cfg, &kickMask, nullptr);
        for (int s = 0; s < MAX_STEPS; ++s) {
            snareMask[static_cast<size_t>(s)] = preset.channels[1].steps[static_cast<size_t>(s)].active;
        }

        // 3. Остальные 4 канала (METL, NOIS, PERC, BASS) строятся в диалоге с KICK и SNAR
        for (int ch = 2; ch < NUM_CHANNELS; ++ch) {
            randomizeChannelFull(preset.channels[static_cast<size_t>(ch)], ch, cfg, &kickMask, &snareMask);
        }
    }

private:
    inline void fireStep(int ch,
                         const ChannelParams& cp,
                         const StepData& st,
                         double stepSamples,
                         DrumEngine& engine) {
        size_t idx = static_cast<size_t>(ch);
        subTickCounter_[idx] = 0;
        subTicksTotal_[idx] = 0;

        if (!st.active) return;

        float passRoll = rng_.nextUniform();
        if (st.prob == StepProb::PROB_MUTE) return;
        if (st.prob == StepProb::PROB_50 && passRoll > 0.50f) return;
        if (st.prob == StepProb::PROB_75 && passRoll > 0.75f) return;

        float pitchOff = st.plock.hasPitch ? st.plock.pitchOffset : 0.0f;
        if (cp.perlinAmt > 0.01f) {
            float drift = rng_.nextBipolar() * cp.perlinAmt * 7.0f;
            pitchOff += quantizeToScale(drift, cp.scaleIndex);
        }

        float cutLock = st.plock.hasCutoff ? st.plock.cutoff : -1.0f;
        bool rev = st.tapeReverse || (st.plock.hasReverse && st.plock.tapeReverse);
        if (!rev && cp.revStepProb > 0.01f && rng_.nextUniform() < cp.revStepProb) {
            rev = true;
        }

        float vel = st.accent ? 1.32f : 1.0f;
        engine.triggerChannel(ch, cp, vel, pitchOff, cutLock, rev);

        RatchetMode rm = (st.ratchet != RatchetMode::R_X1) ? st.ratchet : cp.ratchet;
        int count = RATCHET_COUNTS[static_cast<int>(rm)];
        if (count > 1) {
            subTicksTotal_[idx] = count - 1;
            subTickCounter_[idx] = 0;
            subTickInterval_[idx] = std::max(64.0, stepSamples / static_cast<double>(count));
            subTickAccum_[idx] = 0.0;
            subPitchOffset_[idx] = pitchOff;
            subCutoffLock_[idx] = cutLock;
            subReverse_[idx] = rev;
        }
    }

    static float quantizeToScale(float semitones, int scaleIndex) {
        if (scaleIndex <= 0 || scaleIndex >= NUM_SCALES) return semitones;
        const ScaleDef& sc = SCALES[scaleIndex];
        int rounded = static_cast<int>(std::round(semitones));
        int oct = (rounded >= 0) ? (rounded / 12) : ((rounded - 11) / 12);
        int deg = rounded - oct * 12;
        int best = sc.notes[0];
        int bestDist = 99;
        for (int i = 0; i < sc.length; ++i) {
            int d = std::abs(sc.notes[i] - deg);
            if (d < bestDist) {
                bestDist = d;
                best = sc.notes[i];
            }
        }
        return static_cast<float>(oct * 12 + best);
    }

    static bool isStepAllowedByGrid(int s, RandomStepGrid grid, int offset) {
        int off = ((offset % 4) + 4) % 4;
        switch (grid) {
            case RandomStepGrid::ALL_16:    return true;
            case RandomStepGrid::GRID_8TH:  return ((s - off + MAX_STEPS) % 2) == 0;
            case RandomStepGrid::OFFBEATS:  return ((s % 4) == ((2 + off) % 4));
            case RandomStepGrid::EVERY_2:   return ((s - off + MAX_STEPS) % 2) == 0;
            case RandomStepGrid::EVERY_3:   return ((s - off + MAX_STEPS) % 3) == 0;
            case RandomStepGrid::EVERY_4:   return ((s - off + MAX_STEPS) % 4) == 0;
            case RandomStepGrid::ODD_STEPS: return (s % 2) == 1;
            default:                        return true;
        }
    }

    RhythmAlgo resolveAlgo(RhythmAlgo current, int chIndex, const RandomizerConfig& cfg) {
        switch (cfg.algoLock) {
            case AlgoLockMode::KEEP_CURRENT: return current;
            case AlgoLockMode::FIX_MAN:      return RhythmAlgo::MAN;
            case AlgoLockMode::FIX_EUCLID:   return RhythmAlgo::EUCLID;
            case AlgoLockMode::FIX_CELL30:   return RhythmAlgo::CELL_30;
            case AlgoLockMode::FIX_PERLIN:   return RhythmAlgo::PERLIN;
            case AlgoLockMode::FIX_CHAOS:    return RhythmAlgo::CHAOS;
            case AlgoLockMode::AUTO:
            default:
                break;
        }

        switch (cfg.style) {
            case RandomStyle::FULL_RANDOM:
                return static_cast<RhythmAlgo>(rng_.nextU32() % static_cast<uint32_t>(RhythmAlgo::COUNT));
            case RandomStyle::EDM:
                return (chIndex == 2 || chIndex == 4) ? RhythmAlgo::EUCLID : RhythmAlgo::MAN;
            case RandomStyle::NOISE:
                return (chIndex % 2 == 0) ? RhythmAlgo::CELL_30 : RhythmAlgo::CHAOS;
            case RandomStyle::EXPERIMENTAL:
                return (chIndex == 0) ? RhythmAlgo::EUCLID
                     : ((chIndex % 2 == 1) ? RhythmAlgo::PERLIN : RhythmAlgo::CELL_30);
            case RandomStyle::STRANGE_BEATS:
                return (chIndex == 0 || chIndex == 1) ? RhythmAlgo::EUCLID : RhythmAlgo::CHAOS;
            default:
                return RhythmAlgo::MAN;
        }
    }

    SynthSource pickSourceForChannel(int chIndex, RandomStyle style) {
        if (style == RandomStyle::FULL_RANDOM) {
            return static_cast<SynthSource>(rng_.nextU32() % static_cast<uint32_t>(SynthSource::COUNT));
        }
        if (style == RandomStyle::NOISE) {
            static constexpr SynthSource pool[6] = {
                SynthSource::CHAOS, SynthSource::NOI_W, SynthSource::NOI_P,
                SynthSource::SPK_NS, SynthSource::GRAN, SynthSource::MTL_6
            };
            return pool[rng_.nextU32() % 6];
        }
        switch (chIndex) {
            case 0: { // KICK
                static constexpr SynthSource pool[3] = { SynthSource::FM_SUB, SynthSource::PD_SYN, SynthSource::SUB_SQ };
                return pool[rng_.nextU32() % 3];
            }
            case 1: { // SNAR
                static constexpr SynthSource pool[4] = { SynthSource::X_MOD, SynthSource::NOI_P, SynthSource::CLK_BP, SynthSource::FM_SUB };
                return pool[rng_.nextU32() % 4];
            }
            case 2: { // METL
                static constexpr SynthSource pool[4] = { SynthSource::MTL_6, SynthSource::NOI_W, SynthSource::CLK_BP, SynthSource::SPK_NS };
                return pool[rng_.nextU32() % 4];
            }
            case 3: { // NOIS
                static constexpr SynthSource pool[4] = { SynthSource::NOI_W, SynthSource::NOI_P, SynthSource::CHAOS, SynthSource::GRAN };
                return pool[rng_.nextU32() % 4];
            }
            case 4: { // PERC
                static constexpr SynthSource pool[4] = { SynthSource::FORMNT, SynthSource::COMB, SynthSource::PD_SYN, SynthSource::CLK_BP };
                return pool[rng_.nextU32() % 4];
            }
            default: { // BASS
                static constexpr SynthSource pool[4] = { SynthSource::SUB_SQ, SynthSource::WV_TBL, SynthSource::PD_SYN, SynthSource::COMB };
                return pool[rng_.nextU32() % 4];
            }
        }
    }

    float pickPitchForChannel(int chIndex, RandomStyle style, int scaleIndex) {
        float raw = 48.0f;
        if (style == RandomStyle::FULL_RANDOM) {
            raw = 22.0f + rng_.nextUniform() * 64.0f;
        } else {
            switch (chIndex) {
                case 0: raw = 30.0f + rng_.nextUniform() * 10.0f; break; // KICK
                case 1: raw = 46.0f + rng_.nextUniform() * 12.0f; break; // SNAR
                case 2: raw = 66.0f + rng_.nextUniform() * 18.0f; break; // METL
                case 3: raw = 56.0f + rng_.nextUniform() * 24.0f; break; // NOIS
                case 4: raw = 50.0f + rng_.nextUniform() * 20.0f; break; // PERC
                default: raw = 28.0f + rng_.nextUniform() * 14.0f; break; // BASS
            }
        }
        return clampf(quantizeToScale(raw, scaleIndex), 18.0f, 92.0f);
    }

    void randomizeSynthAndDistForStyle(ChannelParams& cp, int chIndex, RandomStyle style) {
        if (style == RandomStyle::NOISE) {
            cp.shape = rng_.nextBipolar();
            cp.decay = 0.16f + rng_.nextUniform() * 0.62f;
            static constexpr DistMode dPool[4] = { DistMode::FOLD, DistMode::BITS, DistMode::SRAT, DistMode::RING };
            cp.distMode = dPool[rng_.nextU32() % 4];
            cp.drive = 0.42f + rng_.nextUniform() * 0.55f;
            cp.cutoff = 0.35f + rng_.nextUniform() * 0.62f;
            cp.resonance = 0.25f + rng_.nextUniform() * 0.58f;
            cp.fltMode = static_cast<FilterMode>(rng_.nextU32() % 3);
            return;
        }

        if (style == RandomStyle::EDM) {
            cp.shape = 0.25f + rng_.nextUniform() * 0.60f;
            cp.decay = (chIndex == 2) ? (0.06f + rng_.nextUniform() * 0.14f)
                     : ((chIndex == 0 || chIndex == 5) ? (0.24f + rng_.nextUniform() * 0.22f)
                                                       : (0.14f + rng_.nextUniform() * 0.24f));
            cp.distMode = (rng_.nextUniform() < 0.6f) ? DistMode::SOFT : DistMode::HARD;
            cp.drive = 0.12f + rng_.nextUniform() * 0.32f;
            cp.cutoff = (chIndex == 0 || chIndex == 5) ? (0.48f + rng_.nextUniform() * 0.30f)
                                                       : (0.65f + rng_.nextUniform() * 0.32f);
            cp.resonance = 0.12f + rng_.nextUniform() * 0.28f;
            cp.fltMode = (chIndex == 2 || chIndex == 3) ? FilterMode::HP
                       : ((chIndex == 1) ? FilterMode::BP : FilterMode::LP);
            return;
        }

        cp.shape = rng_.nextBipolar() * ((style == RandomStyle::EXPERIMENTAL) ? 0.95f : 0.80f);
        cp.decay = 0.08f + rng_.nextUniform() * 0.54f;
        cp.distMode = static_cast<DistMode>(rng_.nextU32() % static_cast<uint32_t>(DistMode::COUNT));
        cp.drive = 0.12f + rng_.nextUniform() * 0.62f;
        cp.cutoff = 0.32f + rng_.nextUniform() * 0.65f;
        cp.resonance = 0.12f + rng_.nextUniform() * 0.55f;
        cp.fltMode = static_cast<FilterMode>(rng_.nextU32() % 3);
    }

    void randomizeSpaceForChannel(ChannelParams& cp, int chIndex, RandomStyle style) {
        if (style == RandomStyle::FULL_RANDOM) {
            cp.revSend = rng_.nextUniform() * 0.65f;
            cp.pan = rng_.nextBipolar() * 0.75f;
            cp.volume = 0.55f + rng_.nextUniform() * 0.40f;
            return;
        }
        // Бас и бочка держатся ближе к центру и не тонут в ревербе
        if (chIndex == 0 || chIndex == 5) {
            cp.pan = rng_.nextBipolar() * 0.08f;
            cp.revSend = (style == RandomStyle::NOISE) ? 0.18f : (rng_.nextUniform() * 0.08f);
            cp.volume = 0.84f + rng_.nextUniform() * 0.12f;
        } else {
            cp.pan = rng_.nextBipolar() * 0.58f;
            cp.revSend = 0.12f + rng_.nextUniform() * 0.36f;
            cp.volume = 0.62f + rng_.nextUniform() * 0.26f;
        }
    }

    int pickLengthForChannel(int chIndex, RandomStyle style, ChannelSyncMode sync) {
        if (style == RandomStyle::EDM || sync == ChannelSyncMode::STRICT) {
            if (chIndex <= 1 || chIndex == 5) return 16;
            static constexpr int tightLens[3] = { 16, 16, 12 };
            return tightLens[rng_.nextU32() % 3];
        }
        if (style == RandomStyle::EXPERIMENTAL) {
            static constexpr int polyLens[5] = { 11, 12, 13, 15, 16 };
            return (chIndex == 0) ? 16 : polyLens[rng_.nextU32() % 5];
        }
        if (style == RandomStyle::STRANGE_BEATS) {
            static constexpr int oddLens[4] = { 10, 12, 14, 16 };
            return oddLens[rng_.nextU32() % 4];
        }
        return 12 + static_cast<int>(rng_.nextU32() % 5);
    }

    void buildChannelRhythmStyled(ChannelParams& cp,
                                  int chIndex,
                                  const RandomizerConfig& cfg,
                                  const std::array<bool, MAX_STEPS>* kickMask,
                                  const std::array<bool, MAX_STEPS>* snareMask) {
        int len = std::clamp(cp.length, 1, MAX_STEPS);
        cp.euclidHits = std::clamp(2 + static_cast<int>(rng_.nextU32() % std::max(1, len / 2)), 1, len);
        cp.euclidOffset = static_cast<int>(rng_.nextU32() % len);
        cp.cellRule = 30 + static_cast<int>(rng_.nextU32() % 96);
        cp.ratchet = RatchetMode::R_X1;
        cp.revStepProb = (cfg.style == RandomStyle::NOISE || cfg.style == RandomStyle::EXPERIMENTAL)
            ? (rng_.nextUniform() * 0.25f) : 0.0f;
        cp.perlinAmt = (chIndex == 4 || chIndex == 5) ? (0.10f + rng_.nextUniform() * 0.35f) : 0.0f;

        if (cp.algo != RhythmAlgo::MAN) {
            regenerateChannelPattern(cp, chIndex);
        } else {
            for (int s = 0; s < MAX_STEPS; ++s) {
                cp.steps[static_cast<size_t>(s)] = StepData{};
            }
            if (cfg.style == RandomStyle::EDM) {
                if (chIndex == 0) {
                    for (int s = 0; s < len; s += 4) {
                        cp.steps[static_cast<size_t>(s)].active = true;
                        cp.steps[static_cast<size_t>(s)].accent = (s == 0 || s == 8);
                    }
                    if (rng_.nextUniform() < 0.55f && len >= 15) {
                        cp.steps[14].active = true;
                    }
                } else if (chIndex == 1) {
                    if (len > 4)  { cp.steps[4].active = true;  cp.steps[4].accent = true; }
                    if (len > 12) { cp.steps[12].active = true; cp.steps[12].accent = true; }
                    if (len > 15 && rng_.nextUniform() < 0.45f) {
                        cp.steps[15].active = true;
                        cp.steps[15].ratchet = RatchetMode::R_X2;
                    }
                } else if (chIndex == 5) {
                    for (int s = 2; s < len; s += 4) {
                        cp.steps[static_cast<size_t>(s)].active = true;
                        cp.steps[static_cast<size_t>(s)].accent = (s == 2 || s == 10);
                    }
                } else {
                    for (int s = 0; s < len; ++s) {
                        if (rng_.nextUniform() < 0.30f) {
                            cp.steps[static_cast<size_t>(s)].active = true;
                        }
                    }
                }
            } else {
                float density = (cfg.style == RandomStyle::NOISE) ? 0.42f
                              : ((cfg.style == RandomStyle::STRANGE_BEATS) ? 0.34f : 0.36f);
                for (int s = 0; s < len; ++s) {
                    if (rng_.nextUniform() < density) {
                        StepData& st = cp.steps[static_cast<size_t>(s)];
                        st.active = true;
                        st.accent = (s % 4 == 0) || (rng_.nextUniform() < 0.25f);
                        if (cfg.style == RandomStyle::STRANGE_BEATS && rng_.nextUniform() < 0.22f) {
                            st.ratchet = (rng_.nextUniform() < 0.5f) ? RatchetMode::R_X2 : RatchetMode::R_X3;
                        }
                        if ((cfg.style == RandomStyle::NOISE || cfg.style == RandomStyle::EXPERIMENTAL) &&
                            rng_.nextUniform() < 0.20f) {
                            st.tapeReverse = true;
                        }
                    }
                }
            }
        }

        // Применяем глобальную сетку разрешённых шагов (stepGrid + stepOffset)
        if (cfg.stepGrid != RandomStepGrid::ALL_16) {
            int anyActive = 0;
            for (int s = 0; s < len; ++s) {
                if (!isStepAllowedByGrid(s, cfg.stepGrid, cfg.stepOffset)) {
                    cp.steps[static_cast<size_t>(s)].active = false;
                } else if (cp.steps[static_cast<size_t>(s)].active) {
                    ++anyActive;
                }
            }
            if (anyActive == 0) {
                for (int s = 0; s < len; ++s) {
                    if (isStepAllowedByGrid(s, cfg.stepGrid, cfg.stepOffset)) {
                        cp.steps[static_cast<size_t>(s)].active = true;
                        break;
                    }
                }
            }
        }

        // Умная синхронизация между каналами (call-and-response вместо каши)
        if (cfg.sync != ChannelSyncMode::OFF && cfg.style != RandomStyle::FULL_RANDOM) {
            bool strict = (cfg.sync == ChannelSyncMode::STRICT);
            if (chIndex == 1 && kickMask) {
                // Снейр не наслаивается на все удары бочки (кроме редкого акцента в GROOVE)
                for (int s = 0; s < len; ++s) {
                    if ((*kickMask)[static_cast<size_t>(s)] && cp.steps[static_cast<size_t>(s)].active) {
                        if (strict || (s % 4 != 0)) {
                            cp.steps[static_cast<size_t>(s)].active = false;
                        }
                    }
                }
            } else if ((chIndex == 3 || chIndex == 4) && kickMask && snareMask) {
                // Перкуссия и шум заполняют свободные «карманы» между KICK и SNAR
                for (int s = 0; s < len; ++s) {
                    bool busy = (*kickMask)[static_cast<size_t>(s)] || (*snareMask)[static_cast<size_t>(s)];
                    if (busy && cp.steps[static_cast<size_t>(s)].active && (strict || rng_.nextUniform() < 0.72f)) {
                        cp.steps[static_cast<size_t>(s)].active = false;
                    }
                }
            } else if (chIndex == 5 && kickMask && strict) {
                // Бас в STRICT-режиме отвечает в паузах бочки
                for (int s = 0; s < len; ++s) {
                    if ((*kickMask)[static_cast<size_t>(s)] && cp.steps[static_cast<size_t>(s)].active) {
                        cp.steps[static_cast<size_t>(s)].active = false;
                    }
                }
            }
        }
    }

    FastRng rng_;
    bool playing_ = true;
    double sampleAccum_ = 0.0;
    uint32_t globalSixteenth_ = 0;

    std::array<int, NUM_CHANNELS> channelStep_{};
    std::array<int, NUM_CHANNELS> subTickCounter_{};
    std::array<int, NUM_CHANNELS> subTicksTotal_{};
    std::array<double, NUM_CHANNELS> subTickInterval_{};
    std::array<double, NUM_CHANNELS> subTickAccum_{};
    std::array<float, NUM_CHANNELS> subPitchOffset_{};
    std::array<float, NUM_CHANNELS> subCutoffLock_{};
    std::array<bool, NUM_CHANNELS> subReverse_{};

    bool liveHoldActive_ = false;
    std::array<ChannelParams, NUM_CHANNELS> savedChannels_{};
};

} // namespace nb
