#pragma once

#include "config.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace nb {

constexpr float PI_F = 3.14159265358979323846f;

inline float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

inline float midiToHz(float midiNote) {
    return 440.0f * std::pow(2.0f, (midiNote - 69.0f) / 12.0f);
}

// ============================================================================
// БЫСТРЫЙ Xorshift32 ГЕНЕРАТОР ШУМА ДЛЯ DSP (ZERO-ALLOCATION)
// ============================================================================
struct FastRng {
    uint32_t state = 0x12345678u;

    inline uint32_t nextU32() {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = (x != 0u) ? x : 0x9E3779B9u;
        return state;
    }

    inline float nextUniform() {
        return static_cast<float>(nextU32() & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
    }

    inline float nextBipolar() {
        return nextUniform() * 2.0f - 1.0f;
    }
};

// ============================================================================
// 12dB/OCT STATE-VARIABLE FILTER (LP / BP / HP)
// ============================================================================
struct SvFilter {
    float low  = 0.0f;
    float band = 0.0f;

    inline void reset() {
        low = 0.0f;
        band = 0.0f;
    }

    inline float process(float in, float cutoffNorm, float resNorm, FilterMode mode) {
        float hz = 45.0f * std::pow(360.0f, clampf(cutoffNorm, 0.0f, 1.0f));
        float f = clampf(2.0f * std::sin(PI_F * hz / static_cast<float>(SAMPLE_RATE)), 0.002f, 0.85f);
        float q = clampf(1.0f - resNorm * 0.92f, 0.06f, 1.0f);

        low += f * band;
        float high = in - low - q * band;
        band += f * high;

        low  = clampf(low,  -6.0f, 6.0f);
        band = clampf(band, -6.0f, 6.0f);

        switch (mode) {
            case FilterMode::LP: return low;
            case FilterMode::BP: return band;
            case FilterMode::HP: return high;
            default:             return low;
        }
    }
};

// ============================================================================
// НЕЛИНЕЙНЫЕ ФОРМИРОВАТЕЛИ / ДИСТОРШН (6 РЕЖИМОВ)
// ============================================================================
struct DistProcessor {
    float holdSample = 0.0f;
    float holdPhase  = 0.0f;
    float ringPhase  = 0.0f;

    inline void reset() {
        holdSample = 0.0f;
        holdPhase  = 0.0f;
        ringPhase  = 0.0f;
    }

    inline float process(float in, DistMode mode, float driveNorm) {
        float d = clampf(driveNorm, 0.0f, 1.0f);
        if (d <= 0.002f) return in;

        switch (mode) {
            case DistMode::SOFT: {
                float gain = 1.0f + d * 7.0f;
                return std::tanh(in * gain);
            }
            case DistMode::HARD: {
                float gain = 1.0f + d * 10.0f;
                float x = in * gain;
                return clampf(x + 0.14f * d * x * x, -1.0f, 1.0f);
            }
            case DistMode::FOLD: {
                float x = in * (1.0f + d * 6.5f);
                return std::sin(x * 1.5707963f);
            }
            case DistMode::BITS: {
                float levels = 256.0f * std::pow(0.03f, d);
                levels = std::max(2.0f, levels);
                return std::round(in * levels) / levels;
            }
            case DistMode::SRAT: {
                float step = clampf(1.0f - d * 0.94f, 0.04f, 1.0f);
                holdPhase += step;
                if (holdPhase >= 1.0f) {
                    holdPhase -= 1.0f;
                    holdSample = in;
                }
                return holdSample;
            }
            case DistMode::RING: {
                float modHz = 55.0f + d * 1650.0f;
                ringPhase += modHz / static_cast<float>(SAMPLE_RATE);
                if (ringPhase >= 1.0f) ringPhase -= 1.0f;
                float car = std::sin(ringPhase * 2.0f * PI_F);
                return in * (1.0f - d) + (in * car * 1.6f) * d;
            }
            default:
                return in;
        }
    }
};

// ============================================================================
// ГОЛОС ОДНОГО КАНАЛА (14 ИСТОЧНИКОВ SRC + SHAPE + TAPE REVERSE + SVF)
// ============================================================================
class DrumVoice {
public:
    void init(uint32_t seed) {
        rng_.state = (seed != 0u) ? seed : 0xCAFEBABEu;
        reset();
    }

    void reset() {
        active_ = false;
        envTime_ = 0.0f;
        envDur_ = 0.25f;
        velocity_ = 1.0f;
        pitchOffset_ = 0.0f;
        cutoffLock_ = -1.0f;
        phase_ = 0.0f;
        phase2_ = 0.0f;
        for (float& p : metalPhases_) p = 0.0f;
        chaosX_ = 0.37f;
        pink0_ = pink1_ = pink2_ = 0.0f;
        combBuf_.fill(0.0f);
        combIdx_ = 0;
        granBuf_.fill(0.0f);
        granWrite_ = 0;
        granRead_ = 0.0f;
        revActive_ = false;
        revLen_ = 0;
        revPos_ = 0;
        svf_.reset();
        formant2_.reset();
        dist_.reset();
        meter_ = 0.0f;
    }

    void trigger(const ChannelParams& cp,
                 float velocity,
                 float pitchOffset = 0.0f,
                 float cutoffLock = -1.0f,
                 bool tapeReverse = false) {
        velocity_ = clampf(velocity, 0.05f, 1.5f);
        pitchOffset_ = pitchOffset;
        cutoffLock_ = cutoffLock;
        envTime_ = 0.0f;
        envDur_ = 0.028f + clampf(cp.decay, 0.01f, 1.0f) * 0.62f;
        phase_ = 0.0f;
        phase2_ = 0.0f;
        chaosX_ = 0.23f + rng_.nextUniform() * 0.54f;
        revActive_ = false;
        active_ = true;
        meter_ = clampf(velocity_ * 0.9f, 0.2f, 1.0f);

        // Засеваем буфер для COMB (Karplus-Strong) при старте удара
        if (cp.source == SynthSource::COMB) {
            for (float& s : combBuf_) {
                s = rng_.nextBipolar() * 0.85f;
            }
            combIdx_ = 0;
        }

        // Буферизованный Tape Reverse (до 350 мс)
        if (tapeReverse) {
            int maxSamples = std::min(TAPE_REV_MAX_SAMPLES,
                                      static_cast<int>(envDur_ * static_cast<float>(SAMPLE_RATE)));
            maxSamples = std::max(64, maxSamples);
            for (int i = 0; i < maxSamples; ++i) {
                revBuf_[static_cast<size_t>(i)] = synthesizeRawSample(cp);
            }
            revLen_ = maxSamples;
            revPos_ = maxSamples - 1;
            revActive_ = true;
        }
    }

    inline float processSample(const ChannelParams& cp) {
        if (!active_) {
            meter_ *= 0.9985f;
            return 0.0f;
        }

        float s = 0.0f;
        if (revActive_) {
            s = revBuf_[static_cast<size_t>(revPos_)];
            --revPos_;
            if (revPos_ < 0) {
                revActive_ = false;
                active_ = false;
            }
        } else {
            s = synthesizeRawSample(cp);
        }

        float out = s * cp.volume;
        float absOut = std::fabs(out);
        if (absOut > meter_) meter_ = clampf(absOut, 0.0f, 1.0f);
        else meter_ *= 0.9985f;
        return out;
    }

    float getMeter() const { return meter_; }

private:
    inline float synthesizeRawSample(const ChannelParams& cp) {
        float tNorm = envTime_ / std::max(0.005f, envDur_);
        if (tNorm >= 1.0f) {
            active_ = false;
            return 0.0f;
        }
        envTime_ += 1.0f / static_cast<float>(SAMPLE_RATE);

        float shape = clampf(cp.shape, -1.0f, 1.0f);
        float ampEnv = 0.0f;
        float pitchEnv = 0.0f;
        if (shape >= 0.0f) {
            float curve = 1.4f + shape * 4.2f;
            ampEnv = std::pow(1.0f - tNorm, curve);
            pitchEnv = std::pow(1.0f - tNorm, 3.0f) * (12.0f + shape * 26.0f);
        } else {
            float rev = -shape;
            float curve = 1.2f + rev * 3.8f;
            ampEnv = std::pow(tNorm, curve) * (1.0f - std::pow(tNorm, 18.0f));
            pitchEnv = tNorm * rev * 14.0f;
        }

        float baseHz = clampf(midiToHz(cp.pitch + pitchOffset_ + pitchEnv), 24.0f, 14000.0f);
        float dt = baseHz / static_cast<float>(SAMPLE_RATE);
        float raw = 0.0f;

        switch (cp.source) {
            case SynthSource::FM_SUB: {
                phase_ += dt;
                if (phase_ >= 1.0f) phase_ -= 1.0f;
                float modIdx = (0.35f + std::fabs(shape) * 3.2f) * ampEnv;
                float fb = std::sin(phase_ * 2.0f * PI_F + modIdx * lastFm_);
                lastFm_ = fb;
                raw = fb;
                break;
            }
            case SynthSource::X_MOD: {
                phase_ += dt;
                phase2_ += dt * (1.4142135f + std::fabs(shape) * 1.9f);
                if (phase_ >= 1.0f) phase_ -= 1.0f;
                if (phase2_ >= 1.0f) phase2_ -= 1.0f;
                float a = std::sin(phase_ * 2.0f * PI_F);
                float b = std::sin(phase2_ * 2.0f * PI_F + a * (1.5f + std::fabs(shape) * 2.5f));
                raw = 0.6f * a + 0.6f * b;
                break;
            }
            case SynthSource::MTL_6: {
                static constexpr float ratios[6] = { 1.0f, 1.342f, 1.719f, 2.281f, 2.913f, 3.627f };
                float sum = 0.0f;
                for (int k = 0; k < 6; ++k) {
                    metalPhases_[k] += dt * ratios[k] * (1.0f + shape * 0.04f * static_cast<float>(k));
                    if (metalPhases_[k] >= 1.0f) metalPhases_[k] -= 1.0f;
                    sum += (metalPhases_[k] < 0.5f) ? 1.0f : -1.0f;
                }
                raw = sum * (1.0f / 6.0f);
                break;
            }
            case SynthSource::CHAOS: {
                float r = 3.58f + clampf(std::fabs(shape), 0.0f, 1.0f) * 0.41f;
                chaosHold_ += clampf(dt * 12.0f, 0.02f, 1.0f);
                if (chaosHold_ >= 1.0f) {
                    chaosHold_ -= 1.0f;
                    chaosX_ = clampf(r * chaosX_ * (1.0f - chaosX_), 0.001f, 0.999f);
                }
                raw = chaosX_ * 2.0f - 1.0f;
                break;
            }
            case SynthSource::NOI_W: {
                float thresh = 0.08f + (1.0f - std::fabs(shape)) * 0.92f;
                float n = rng_.nextBipolar();
                raw = (rng_.nextUniform() <= thresh) ? n : 0.0f;
                break;
            }
            case SynthSource::NOI_P: {
                float w = rng_.nextBipolar();
                pink0_ = 0.997f * pink0_ + w * 0.029f;
                pink1_ = 0.985f * pink1_ + w * 0.032f;
                pink2_ = 0.950f * pink2_ + w * 0.048f;
                phase_ += dt * 2.0f;
                if (phase_ >= 1.0f) phase_ -= 1.0f;
                raw = (pink0_ + pink1_ + pink2_ + w * 0.18f) * 2.1f +
                      std::sin(phase_ * 2.0f * PI_F) * (1.0f - tNorm) * 0.45f;
                break;
            }
            case SynthSource::COMB: {
                int delayLen = std::clamp(static_cast<int>(static_cast<float>(SAMPLE_RATE) / baseHz),
                                          8, static_cast<int>(combBuf_.size()) - 1);
                int readIdx = (combIdx_ + static_cast<int>(combBuf_.size()) - delayLen) % static_cast<int>(combBuf_.size());
                int readPrev = (readIdx + static_cast<int>(combBuf_.size()) - 1) % static_cast<int>(combBuf_.size());
                float damped = 0.5f * (combBuf_[static_cast<size_t>(readIdx)] + combBuf_[static_cast<size_t>(readPrev)]);
                float fb = 0.92f + std::fabs(shape) * 0.068f;
                combBuf_[static_cast<size_t>(combIdx_)] = damped * fb;
                combIdx_ = (combIdx_ + 1) % static_cast<int>(combBuf_.size());
                raw = damped * 1.4f;
                break;
            }
            case SynthSource::GRAN: {
                phase_ += dt;
                if (phase_ >= 1.0f) phase_ -= 1.0f;
                float seed = std::sin(phase_ * 2.0f * PI_F) * 0.6f + rng_.nextBipolar() * 0.4f;
                granBuf_[static_cast<size_t>(granWrite_)] = seed;
                granWrite_ = (granWrite_ + 1) % static_cast<int>(granBuf_.size());
                granRead_ += 0.5f + std::fabs(shape) * 2.4f;
                while (granRead_ >= static_cast<float>(granBuf_.size())) {
                    granRead_ -= static_cast<float>(granBuf_.size());
                }
                raw = granBuf_[static_cast<size_t>(granRead_)];
                break;
            }
            case SynthSource::PD_SYN: {
                // Phase Distortion в духе Casio CZ
                phase_ += dt;
                if (phase_ >= 1.0f) phase_ -= 1.0f;
                float knee = clampf(0.08f + (0.5f - std::fabs(shape) * 0.44f), 0.04f, 0.5f);
                float warped = (phase_ < knee)
                    ? (0.5f * phase_ / knee)
                    : (0.5f + 0.5f * (phase_ - knee) / (1.0f - knee));
                raw = std::sin(warped * 2.0f * PI_F);
                break;
            }
            case SynthSource::WV_TBL: {
                // Непрерывный морфинг sine -> tri -> saw -> pulse от SHAPE
                phase_ += dt;
                if (phase_ >= 1.0f) phase_ -= 1.0f;
                float m = clampf((shape + 1.0f) * 0.5f, 0.0f, 1.0f) * 3.0f;
                float s0 = std::sin(phase_ * 2.0f * PI_F);
                float s1 = 4.0f * std::fabs(phase_ - 0.5f) - 1.0f;
                float s2 = 2.0f * phase_ - 1.0f;
                float s3 = (phase_ < 0.35f) ? 1.0f : -1.0f;
                if (m < 1.0f) raw = s0 + (s1 - s0) * m;
                else if (m < 2.0f) raw = s1 + (s2 - s1) * (m - 1.0f);
                else raw = s2 + (s3 - s2) * (m - 2.0f);
                break;
            }
            case SynthSource::CLK_BP: {
                // Короткий импульс через узкий резонансный полосовой фильтр
                float excite = (envTime_ < 0.0022f) ? (1.0f - envTime_ / 0.0022f) : (rng_.nextBipolar() * 0.04f);
                float resNorm = clampf(0.65f + std::fabs(shape) * 0.31f, 0.4f, 0.96f);
                raw = formant2_.process(excite * 3.0f, clampf(cp.pitch / 96.0f, 0.1f, 0.95f), resNorm, FilterMode::BP);
                break;
            }
            case SynthSource::SUB_SQ: {
                // Плотное сочетание суб-синуса и синхронизированного прямоугольника
                phase_ += dt;
                phase2_ += dt * (2.0f + std::fabs(shape) * 2.5f);
                if (phase_ >= 1.0f) {
                    phase_ -= 1.0f;
                    phase2_ = 0.0f; // Hard sync
                }
                if (phase2_ >= 1.0f) phase2_ -= 1.0f;
                float sub = std::sin(phase_ * 2.0f * PI_F);
                float sq = (phase2_ < 0.5f) ? 0.65f : -0.65f;
                raw = sub * 0.65f + sq * 0.5f;
                break;
            }
            case SynthSource::SPK_NS: {
                // Редкие биполярные спайки (пружины / индустриальный треск)
                float density = 0.004f + std::fabs(shape) * 0.045f;
                float spike = (rng_.nextUniform() < density) ? rng_.nextBipolar() * 2.2f : 0.0f;
                phase_ += dt;
                if (phase_ >= 1.0f) phase_ -= 1.0f;
                raw = spike + std::sin(phase_ * 2.0f * PI_F) * 0.25f * (1.0f - tNorm);
                break;
            }
            case SynthSource::FORMNT: {
                // Двойной формантный резонатор с гласным сдвигом от SHAPE
                phase_ += dt;
                if (phase_ >= 1.0f) phase_ -= 1.0f;
                float saw = 2.0f * phase_ - 1.0f;
                float vowel = clampf((shape + 1.0f) * 0.5f, 0.0f, 1.0f);
                float f1 = clampf(0.28f + vowel * 0.34f, 0.15f, 0.88f);
                float f2 = clampf(0.62f - vowel * 0.22f, 0.25f, 0.92f);
                float r1 = svf_.process(saw, f1, 0.80f, FilterMode::BP);
                float r2 = formant2_.process(saw, f2, 0.78f, FilterMode::BP);
                return (r1 + r2) * 1.15f * ampEnv * velocity_;
            }
            default:
                raw = 0.0f;
                break;
        }

        float envSig = raw * ampEnv * velocity_;
        float driven = dist_.process(envSig, cp.distMode, cp.drive);
        float cut = (cutoffLock_ >= 0.0f) ? cutoffLock_ : cp.cutoff;
        return svf_.process(driven, cut, cp.resonance, cp.fltMode);
    }

    FastRng rng_;
    SvFilter svf_;
    SvFilter formant2_;
    DistProcessor dist_;

    bool active_ = false;
    float envTime_ = 0.0f;
    float envDur_ = 0.25f;
    float velocity_ = 1.0f;
    float pitchOffset_ = 0.0f;
    float cutoffLock_ = -1.0f;

    float phase_ = 0.0f;
    float phase2_ = 0.0f;
    float lastFm_ = 0.0f;
    std::array<float, 6> metalPhases_{};
    float chaosX_ = 0.37f;
    float chaosHold_ = 0.0f;
    float pink0_ = 0.0f;
    float pink1_ = 0.0f;
    float pink2_ = 0.0f;

    std::array<float, 2048> combBuf_{};
    int combIdx_ = 0;

    std::array<float, 1024> granBuf_{};
    int granWrite_ = 0;
    float granRead_ = 0.0f;

    std::array<float, TAPE_REV_MAX_SAMPLES> revBuf_{};
    int revLen_ = 0;
    int revPos_ = 0;
    bool revActive_ = false;

    float meter_ = 0.0f;
};

// ============================================================================
// ГЛОБАЛЬНЫЙ СТЕРЕО-РЕВЕРБЕРАТОР (4 COMB + 2 ALLPASS + POST-SVF)
// ============================================================================
class StereoReverb {
public:
    void init() {
        combL1_.fill(0.0f); combL2_.fill(0.0f); combL3_.fill(0.0f); combL4_.fill(0.0f);
        combR1_.fill(0.0f); combR2_.fill(0.0f); combR3_.fill(0.0f); combR4_.fill(0.0f);
        apL1_.fill(0.0f); apL2_.fill(0.0f);
        apR1_.fill(0.0f); apR2_.fill(0.0f);
        postL_.reset();
        postR_.reset();
    }

    inline void process(float inL, float inR, const MasterReverbParams& p, float& outL, float& outR) {
        float mix = clampf(p.mix, 0.0f, 1.0f);
        if (mix <= 0.001f) {
            outL = inL;
            outR = inR;
            return;
        }

        float fb = clampf(0.45f + p.size * 0.48f, 0.45f, 0.94f);
        float wetL = stepComb(combL1_, iL1_, inL, fb)
                   + stepComb(combL2_, iL2_, inL, fb)
                   + stepComb(combL3_, iL3_, inL, fb)
                   + stepComb(combL4_, iL4_, inL, fb);
        float wetR = stepComb(combR1_, iR1_, inR, fb)
                   + stepComb(combR2_, iR2_, inR, fb)
                   + stepComb(combR3_, iR3_, inR, fb)
                   + stepComb(combR4_, iR4_, inR, fb);

        wetL = stepAllpass(apL1_, aL1_, wetL * 0.25f, 0.5f);
        wetL = stepAllpass(apL2_, aL2_, wetL, 0.5f);
        wetR = stepAllpass(apR1_, aR1_, wetR * 0.25f, 0.5f);
        wetR = stepAllpass(apR2_, aR2_, wetR, 0.5f);

        wetL = postL_.process(wetL, p.cutoff, p.resonance, p.fltMode);
        wetR = postR_.process(wetR, p.cutoff, p.resonance, p.fltMode);

        outL = inL * (1.0f - mix * 0.45f) + wetL * mix;
        outR = inR * (1.0f - mix * 0.45f) + wetR * mix;
    }

private:
    template <size_t N>
    static inline float stepComb(std::array<float, N>& buf, size_t& idx, float in, float fb) {
        float y = buf[idx];
        buf[idx] = in + y * fb;
        idx = (idx + 1) % N;
        return y;
    }

    template <size_t N>
    static inline float stepAllpass(std::array<float, N>& buf, size_t& idx, float in, float g) {
        float b = buf[idx];
        float out = -in + b;
        buf[idx] = in + b * g;
        idx = (idx + 1) % N;
        return out;
    }

    std::array<float, 1116> combL1_{}; std::array<float, 1188> combL2_{};
    std::array<float, 1277> combL3_{}; std::array<float, 1356> combL4_{};
    std::array<float, 1139> combR1_{}; std::array<float, 1211> combR2_{};
    std::array<float, 1300> combR3_{}; std::array<float, 1379> combR4_{};
    std::array<float, 556>  apL1_{};   std::array<float, 441>  apL2_{};
    std::array<float, 579>  apR1_{};   std::array<float, 464>  apR2_{};

    size_t iL1_ = 0, iL2_ = 0, iL3_ = 0, iL4_ = 0;
    size_t iR1_ = 0, iR2_ = 0, iR3_ = 0, iR4_ = 0;
    size_t aL1_ = 0, aL2_ = 0, aR1_ = 0, aR2_ = 0;

    SvFilter postL_;
    SvFilter postR_;
};

// ============================================================================
// 6-КАНАЛЬНЫЙ ДВИЖОК СИНТЕЗА
// ============================================================================
class DrumEngine {
public:
    void init() {
        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            voices_[static_cast<size_t>(ch)].init(0xA511E9B3u + static_cast<uint32_t>(ch) * 2654435761u);
        }
        reverb_.init();
    }

    void triggerChannel(int ch,
                        const ChannelParams& cp,
                        float velocity,
                        float pitchOffset = 0.0f,
                        float cutoffLock = -1.0f,
                        bool tapeReverse = false) {
        if (ch < 0 || ch >= NUM_CHANNELS) return;
        voices_[static_cast<size_t>(ch)].trigger(cp, velocity, pitchOffset, cutoffLock, tapeReverse);
    }

    inline void processSample(const DrumPreset& preset, float& outL, float& outR) {
        float dryL = 0.0f;
        float dryR = 0.0f;
        float revL = 0.0f;
        float revR = 0.0f;

        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            const ChannelParams& cp = preset.channels[static_cast<size_t>(ch)];
            float sig = voices_[static_cast<size_t>(ch)].processSample(cp);
            if (cp.muted) continue;

            float pan = clampf(cp.pan, -1.0f, 1.0f);
            float gL = std::sqrt(0.5f * (1.0f - pan));
            float gR = std::sqrt(0.5f * (1.0f + pan));

            float sL = sig * gL;
            float sR = sig * gR;
            dryL += sL;
            dryR += sR;

            float send = clampf(cp.revSend, 0.0f, 1.0f);
            revL += sL * send;
            revR += sR * send;
        }

        float wetL = 0.0f;
        float wetR = 0.0f;
        reverb_.process(revL, revR, preset.reverb, wetL, wetR);

        outL = std::tanh((dryL + wetL) * 0.72f);
        outR = std::tanh((dryR + wetR) * 0.72f);
    }

    float getTriggerLevel(int ch) const {
        if (ch < 0 || ch >= NUM_CHANNELS) return 0.0f;
        return voices_[static_cast<size_t>(ch)].getMeter();
    }

private:
    std::array<DrumVoice, NUM_CHANNELS> voices_{};
    StereoReverb reverb_;
};

} // namespace nb
