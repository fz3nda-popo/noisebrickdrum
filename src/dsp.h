#pragma once

#include "config.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace nb {

// ============================================================================
// МАТЕМАТИЧЕСКИЕ УТИЛИТЫ И БЫСТРЫЙ ГСЧ ДЛЯ REAL-TIME DSP (Allwinner H700)
// ============================================================================
constexpr float PI_F      = 3.14159265358979323846f;
constexpr float TWO_PI_F  = 6.28318530717958647692f;
constexpr float INV_SR_F  = 1.0f / static_cast<float>(SAMPLE_RATE);

inline float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float midiToFreq(float midiNote) {
    return 440.0f * std::pow(2.0f, (midiNote - 69.0f) * (1.0f / 12.0f));
}

// Быстрый детерминированный xorshift32 без аллокаций и блокировок
struct FastRng {
    uint32_t state = 0x1337BEEFu;

    void seed(uint32_t s) {
        state = (s == 0) ? 0x1337BEEFu : s;
    }

    inline uint32_t nextU32() {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }

    // Возвращает число в диапазоне [0.0f, 1.0f]
    inline float nextUnipolar() {
        return static_cast<float>(nextU32() & 0x00FFFFFF) * (1.0f / 16777215.0f);
    }

    // Возвращает число в диапазоне [-1.0f, +1.0f]
    inline float nextBipolar() {
        return nextUnipolar() * 2.0f - 1.0f;
    }
};

// Мягкий ограничитель для защиты от переполнения и клиппинга
inline float softClip(float x) {
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// ============================================================================
// STATE VARIABLE FILTER (SVF: LP / BP / HP) СО СГЛАЖИВАНИЕМ ПАРАМЕТРОВ
// ============================================================================
class SvfFilter {
public:
    void reset() {
        ic1eq_ = 0.0f;
        ic2eq_ = 0.0f;
        smoothCutoff_ = 0.5f;
        smoothRes_ = 0.1f;
    }

    // Cytomic SVF (устойчив при высокой частоте среза и резонансе)
    inline float process(float input, float targetCutoff, float targetRes, FilterMode mode) {
        // Сглаживание коэффициентов от щелчков при модуляции и P-Locks
        smoothCutoff_ += 0.015f * (clampf(targetCutoff, 0.0f, 1.0f) - smoothCutoff_);
        smoothRes_    += 0.015f * (clampf(targetRes, 0.0f, 0.96f) - smoothRes_);

        // Экспоненциальная шкала частоты: 24 Гц .. 18500 Гц
        float freq = 24.0f * std::pow(770.0f, smoothCutoff_);
        freq = clampf(freq, 20.0f, SAMPLE_RATE * 0.45f);

        float g = std::tan(PI_F * freq * INV_SR_F);
        float k = 2.0f * (1.0f - smoothRes_ * 0.94f);
        float a1 = 1.0f / (1.0f + g * (g + k));
        float a2 = g * a1;
        float a3 = g * a2;

        float v3 = input - ic2eq_;
        float v1 = a1 * ic1eq_ + a2 * v3;
        float v2 = ic2eq_ + a2 * ic1eq_ + a3 * v3;

        ic1eq_ = 2.0f * v1 - ic1eq_;
        ic2eq_ = 2.0f * v2 - ic2eq_;

        // Защита от денормалов
        if (std::abs(ic1eq_) < 1e-15f) ic1eq_ = 0.0f;
        if (std::abs(ic2eq_) < 1e-15f) ic2eq_ = 0.0f;

        switch (mode) {
            case FilterMode::LP: return v2;
            case FilterMode::BP: return v1;
            case FilterMode::HP: return input - k * v1 - v2;
            default:             return v2;
        }
    }

private:
    float ic1eq_ = 0.0f;
    float ic2eq_ = 0.0f;
    float smoothCutoff_ = 0.5f;
    float smoothRes_ = 0.1f;
};

// ============================================================================
// ЭКСПЕРИМЕНТАЛЬНЫЙ СИНТЕЗАТОР ОДНОГО ДРАМ-КАНАЛА
// ============================================================================
class DrumVoice {
public:
    static constexpr int COMB_BUF_SIZE = 2048; // до ~21 Гц
    static constexpr int GRAN_BUF_SIZE = 4096; // ~93 мс самоперезаписываемый буфер

    void init(int channelIndex) {
        channelIdx_ = channelIndex;
        rng_.seed(0x9E3779B9u ^ static_cast<uint32_t>(channelIndex * 7919 + 17));
        resetState();
    }

    void resetState() {
        active_ = false;
        envPos_ = 0.0f;
        envDurSamples_ = 1.0f;
        phase1_ = 0.0f;
        phase2_ = 0.0f;
        fbSample_ = 0.0f;
        chaosX_ = 0.37f;
        pinkB0_ = pinkB1_ = pinkB2_ = 0.0f;
        combBuf_.fill(0.0f);
        combWriteIdx_ = 0;
        granBuf_.fill(0.0f);
        granWriteIdx_ = 0;
        granReadPos_ = 0.0f;
        sratCounter_ = 0;
        sratHold_ = 0.0f;
        ringPhase_ = 0.0f;
        tapeBuf_.fill(0.0f);
        tapeActive_ = false;
        tapeLen_ = 0;
        tapeReadIdx_ = 0;
        filter_.reset();
    }

    // Запуск удара с учетом акцента, P-Locks, модуляции Перлина и флага Tape Reverse
    void trigger(const ChannelParams& p,
                 float accentGain,
                 float pitchOffsetSemis,
                 float overrideCutoff,
                 bool useOverrideCutoff,
                 bool doTapeReverse) {
        currentPitch_ = clampf(p.pitch + pitchOffsetSemis, 12.0f, 108.0f);
        currentCutoff_ = useOverrideCutoff ? overrideCutoff : p.cutoff;
        currentAccent_ = accentGain;
        currentShape_ = clampf(p.shape, -1.0f, 1.0f);

        // Длительность удара от 18 мс до 950 мс (для Tape Reverse ограничиваем 350 мс)
        float maxSec = doTapeReverse ? 0.345f : 0.95f;
        float durSec = lerpf(0.018f, maxSec, clampf(p.decay, 0.0f, 1.0f));
        envDurSamples_ = std::max(64.0f, durSec * static_cast<float>(SAMPLE_RATE));
        envPos_ = 0.0f;
        active_ = true;

        // Инициализация генераторов в момент удара
        phase1_ = 0.0f;
        phase2_ = 0.0f;
        fbSample_ = 0.0f;
        chaosX_ = 0.25f + rng_.nextUnipolar() * 0.5f;
        sratCounter_ = 0;
        sratHold_ = 0.0f;

        // Возбуждение линии задержки для COMB (Карплус-Стронг)
        if (p.source == SynthSource::COMB) {
            float freq = midiToFreq(currentPitch_);
            int delaySamples = static_cast<int>(clampf(static_cast<float>(SAMPLE_RATE) / freq, 4.0f, static_cast<float>(COMB_BUF_SIZE - 2)));
            for (int i = 0; i < delaySamples; ++i) {
                int idx = (combWriteIdx_ - i + COMB_BUF_SIZE) % COMB_BUF_SIZE;
                combBuf_[idx] = rng_.nextBipolar() * 0.9f;
            }
        }

        // Подпитка гранулярного буфера свежим импульсом
        if (p.source == SynthSource::GRAN) {
            for (int i = 0; i < 256; ++i) {
                int idx = (granWriteIdx_ + i) % GRAN_BUF_SIZE;
                granBuf_[idx] = lerpf(granBuf_[idx], rng_.nextBipolar(), 0.65f);
            }
        }

        // Если активен буферный Tape Reverse на шаг — заранее рендерим удар в буфер
        // и запускаем чтение с конца в начало
        tapeActive_ = false;
        if (doTapeReverse) {
            int renderLen = std::min(static_cast<int>(envDurSamples_), TAPE_REV_MAX_SAMPLES);
            for (int i = 0; i < renderLen; ++i) {
                tapeBuf_[i] = renderRawSample(p);
            }
            active_ = false; // Основной генератор отработал в буфер
            tapeActive_ = true;
            tapeLen_ = renderLen;
            tapeReadIdx_ = renderLen - 1;
        }
    }

    inline bool isPlaying() const {
        return active_ || tapeActive_;
    }

    // Генерация одного сэмпла канала (Mono -> возвращается для панорамирования и посыла)
    inline float process(const ChannelParams& p) {
        if (p.muted) {
            // Продолжаем продвигать огибающую втихую, чтобы при unmute не было зависших хвостов
            if (active_) {
                envPos_ += 1.0f;
                if (envPos_ >= envDurSamples_) active_ = false;
            }
            if (tapeActive_) {
                if (--tapeReadIdx_ < 0) tapeActive_ = false;
            }
            return 0.0f;
        }

        if (tapeActive_) {
            float s = tapeBuf_[tapeReadIdx_];
            // Микро-фэйд на краях реверс-буфера против щелчков
            int posFromStart = (tapeLen_ - 1) - tapeReadIdx_;
            if (posFromStart < 24) {
                s *= static_cast<float>(posFromStart) / 24.0f;
            } else if (tapeReadIdx_ < 16) {
                s *= static_cast<float>(tapeReadIdx_) / 16.0f;
            }
            if (--tapeReadIdx_ < 0) {
                tapeActive_ = false;
            }
            return s * p.volume;
        }

        if (!active_) {
            return 0.0f;
        }

        return renderRawSample(p) * p.volume;
    }

private:
    // Внутренний расчет одного сэмпла: Осциллятор -> Огибающая SHAPE -> Дисторшн -> SVF
    inline float renderRawSample(const ChannelParams& p) {
        float t = envPos_ / envDurSamples_; // 0.0 .. 1.0
        envPos_ += 1.0f;
        if (envPos_ >= envDurSamples_) {
            active_ = false;
        }

        // Расчет огибающей громкости и модуляции питча/фильтра от SHAPE (-1 .. +1)
        float ampEnv = 0.0f;
        float pitchModSemis = 0.0f;
        float filterMod = 0.0f;

        if (currentShape_ >= 0.0f) {
            // Прямой удар: мгновенная атака, экспоненциальный спад и питч-дроп
            float curve = lerpf(1.2f, 5.5f, currentShape_);
            ampEnv = std::exp(-t * curve) * (1.0f - t);
            // Резкий щелчок и падение частоты в первые 15% длительности
            float punch = std::exp(-t * lerpf(8.0f, 36.0f, currentShape_));
            pitchModSemis = punch * lerpf(4.0f, 34.0f, currentShape_);
            filterMod = punch * currentShape_ * 0.35f;
        } else {
            // Реверсивная огибающая (SHAPE < 0): плавное всасывание вверх и жесткий обрыв
            float revAmount = -currentShape_;
            float curve = lerpf(1.5f, 4.8f, revAmount);
            // Быстрый рост к t = 0.96 и мгновенный срез в последние 4%
            if (t < 0.96f) {
                float u = t / 0.96f;
                ampEnv = std::pow(u, curve);
            } else {
                ampEnv = (1.0f - t) / 0.04f;
            }
            pitchModSemis = lerpf(-12.0f, 18.0f * revAmount, std::pow(t, 2.0f));
            filterMod = (std::pow(t, 2.0f) - 0.5f) * revAmount * 0.45f;
        }

        float freq = midiToFreq(clampf(currentPitch_ + pitchModSemis, 10.0f, 115.0f));
        float osc = generateSource(p.source, freq, p.drive, t);

        float sig = osc * ampEnv * currentAccent_;

        // Применение одного из 6 режимов дисторшна
        sig = applyDistortion(sig, p.distMode, p.drive, freq);

        // Применение SVF фильтра канала
        float modCutoff = clampf(currentCutoff_ + filterMod, 0.0f, 1.0f);
        sig = filter_.process(sig, modCutoff, p.resonance, p.fltMode);

        return softClip(sig);
    }

    inline float generateSource(SynthSource src, float freq, float drive, float envT) {
        float inc = freq * INV_SR_F;

        switch (src) {
            case SynthSource::FM_SUB: {
                // Кросс-модулированный синус с фазовым фидбэком
                float fbAmt = lerpf(0.15f, 1.45f, drive);
                float modIdx = lerpf(0.8f, 5.5f, drive) * (1.0f - envT * 0.6f);
                phase2_ += inc * 1.5f;
                if (phase2_ >= 1.0f) phase2_ -= 1.0f;
                float mod = std::sin(TWO_PI_F * phase2_ + fbSample_ * fbAmt);
                phase1_ += inc;
                if (phase1_ >= 1.0f) phase1_ -= 1.0f;
                float out = std::sin(TWO_PI_F * phase1_ + mod * modIdx);
                fbSample_ = out;
                return out;
            }

            case SynthSource::X_MOD: {
                // Два осциллятора в перекрестной FM/AM модуляции с нелинейным сдвигом
                float ratio = 1.4142135f + drive * 1.732f; // Некратное иррациональное соотношение
                float modDepth = lerpf(0.5f, 3.8f, drive);
                float s1 = std::sin(TWO_PI_F * phase1_);
                float s2 = std::sin(TWO_PI_F * phase2_ + s1 * modDepth);
                phase1_ += inc * (1.0f + s2 * 0.35f * drive);
                phase2_ += inc * ratio * (1.0f + s1 * 0.25f);
                phase1_ -= std::floor(phase1_);
                phase2_ -= std::floor(phase2_);
                return (s1 * 0.6f + s2 * 0.4f) * (1.0f + 0.5f * s1 * s2);
            }

            case SynthSource::MTL_6: {
                // Банк из 6 некратных металлических осцилляторов (TR-808 / FM-перкуссия)
                constexpr float ratios[6] = { 1.0f, 1.483f, 1.932f, 2.541f, 3.187f, 4.129f };
                float sum = 0.0f;
                for (int i = 0; i < 6; ++i) {
                    // Легкий дрейф частоты от drive
                    float drift = 1.0f + drive * 0.03f * ((i % 2 == 0) ? 1.0f : -1.0f);
                    mtlPhases_[i] += inc * ratios[i] * drift;
                    if (mtlPhases_[i] >= 1.0f) mtlPhases_[i] -= 1.0f;
                    // Жесткий импульсно-прямоугольный спектр для металла
                    float sq = (mtlPhases_[i] < (0.5f - drive * 0.25f)) ? 1.0f : -1.0f;
                    sum += sq;
                }
                return sum * (1.0f / 6.0f);
            }

            case SynthSource::CHAOS: {
                // Логистический хаос-аттрактор x = r * x * (1 - x)
                // Параметр r в зоне бифуркаций и турбулентности: 3.57 .. 3.999
                float r = lerpf(3.58f, 3.998f, clampf(drive * 0.7f + (1.0f - envT) * 0.3f, 0.0f, 1.0f));
                // Частота обновления аттрактора привязана к питчу
                phase1_ += inc * 8.0f;
                if (phase1_ >= 1.0f) {
                    phase1_ -= 1.0f;
                    chaosX_ = r * chaosX_ * (1.0f - chaosX_);
                    chaosX_ = clampf(chaosX_, 0.001f, 0.999f);
                }
                return (chaosX_ * 2.0f - 1.0f);
            }

            case SynthSource::NOI_W: {
                // Белый шум с регулируемой плотностью импульсов (Geiger crackle)
                float density = lerpf(0.04f, 1.0f, clampf(0.15f + drive * 0.85f, 0.0f, 1.0f));
                float u = rng_.nextUnipolar();
                if (u < density) {
                    return rng_.nextBipolar();
                }
                return 0.0f;
            }

            case SynthSource::NOI_P: {
                // Розовый шум (3-полюсный фильтр Полa Келлета) + резонансный всплеск
                float white = rng_.nextBipolar();
                pinkB0_ = 0.99765f * pinkB0_ + white * 0.0990460f;
                pinkB1_ = 0.96300f * pinkB1_ + white * 0.2965164f;
                pinkB2_ = 0.57000f * pinkB2_ + white * 1.0526913f;
                float pink = (pinkB0_ + pinkB1_ + pinkB2_ + white * 0.1848f) * 0.22f;

                // Резонансный синусоидальный пинг на частоте канала
                phase1_ += inc;
                if (phase1_ >= 1.0f) phase1_ -= 1.0f;
                float body = std::sin(TWO_PI_F * phase1_) * std::exp(-envT * 10.0f);
                return clampf(pink + body * 0.65f, -1.0f, 1.0f);
            }

            case SynthSource::COMB: {
                // Карплус-Стронг: импульс шума через короткую линию задержки с фидбэком
                float delaySamples = clampf(static_cast<float>(SAMPLE_RATE) / freq, 4.0f, static_cast<float>(COMB_BUF_SIZE - 2));
                int dInt = static_cast<int>(delaySamples);
                float frac = delaySamples - static_cast<float>(dInt);

                int idxA = (combWriteIdx_ - dInt + COMB_BUF_SIZE) % COMB_BUF_SIZE;
                int idxB = (idxA - 1 + COMB_BUF_SIZE) % COMB_BUF_SIZE;
                float delayed = lerpf(combBuf_[idxA], combBuf_[idxB], frac);

                // Низкочастотное демпфирование в петле обратной связи
                float fb = lerpf(0.92f, 0.994f, 1.0f - drive * 0.4f);
                float filtered = 0.5f * (delayed + fbSample_) * fb;
                fbSample_ = filtered;

                combBuf_[combWriteIdx_] = filtered;
                combWriteIdx_ = (combWriteIdx_ + 1) % COMB_BUF_SIZE;
                return delayed;
            }

            case SynthSource::GRAN: {
                // Микро-гранулярный самоперезаписываемый буфер
                float grainSpeed = lerpf(0.25f, 2.5f, freq / 523.25f);
                granReadPos_ += grainSpeed;
                if (granReadPos_ >= static_cast<float>(GRAN_BUF_SIZE)) {
                    granReadPos_ -= static_cast<float>(GRAN_BUF_SIZE);
                }

                int r0 = static_cast<int>(granReadPos_);
                int r1 = (r0 + 1) % GRAN_BUF_SIZE;
                float frac = granReadPos_ - static_cast<float>(r0);
                float sample = lerpf(granBuf_[r0], granBuf_[r1], frac);

                // Самоперезапись с обратной связью и инъекцией микро-шума
                float fb = lerpf(0.65f, 0.96f, drive);
                float inject = (rng_.nextUnipolar() < 0.08f) ? rng_.nextBipolar() * 0.5f : 0.0f;
                granBuf_[granWriteIdx_] = softClip(sample * fb + inject);
                granWriteIdx_ = (granWriteIdx_ + 1) % GRAN_BUF_SIZE;

                return sample;
            }

            default:
                return 0.0f;
        }
    }

    inline float applyDistortion(float x, DistMode mode, float drive, float freq) {
        if (drive <= 0.001f && mode != DistMode::RING) {
            return x;
        }

        switch (mode) {
            case DistMode::SOFT: {
                float gain = 1.0f + drive * 9.0f;
                return std::tanh(x * gain);
            }

            case DistMode::HARD: {
                // Асимметричный клиппинг с четными гармониками
                float gain = 1.0f + drive * 12.0f;
                float v = x * gain + drive * 0.25f;
                return clampf(v, -0.85f, 1.0f);
            }

            case DistMode::FOLD: {
                // Многокаскадный wavefolder sin(x * gain * 6)
                float gain = 1.0f + drive * 2.5f;
                return std::sin(x * gain * 6.0f);
            }

            case DistMode::BITS: {
                // Bitcrusher: снижение разрядности от 16 бит до ~2 бит
                float bits = lerpf(12.0f, 2.0f, drive);
                float steps = std::pow(2.0f, bits);
                return std::round(x * steps) / steps;
            }

            case DistMode::SRAT: {
                // Sample Rate Reducer: удержание выборки до 48 сэмплов
                int holdSamples = 1 + static_cast<int>(drive * drive * 48.0f);
                if (sratCounter_ <= 0) {
                    sratHold_ = x;
                    sratCounter_ = holdSamples;
                }
                --sratCounter_;
                return sratHold_;
            }

            case DistMode::RING: {
                // Кольцевой модулятор с несущей на некратной частоте
                float modFreq = freq * 1.6180339f + 45.0f;
                ringPhase_ += modFreq * INV_SR_F;
                if (ringPhase_ >= 1.0f) ringPhase_ -= 1.0f;
                float carrier = std::sin(TWO_PI_F * ringPhase_);
                return lerpf(x, x * carrier * 1.4f, drive);
            }

            default:
                return x;
        }
    }

    int channelIdx_ = 0;
    FastRng rng_;

    bool active_ = false;
    float envPos_ = 0.0f;
    float envDurSamples_ = 1.0f;

    float currentPitch_ = 48.0f;
    float currentCutoff_ = 0.8f;
    float currentAccent_ = 1.0f;
    float currentShape_ = 0.35f;

    // Состояния осцилляторов
    float phase1_ = 0.0f;
    float phase2_ = 0.0f;
    float fbSample_ = 0.0f;
    std::array<float, 6> mtlPhases_{};
    float chaosX_ = 0.37f;
    float pinkB0_ = 0.0f, pinkB1_ = 0.0f, pinkB2_ = 0.0f;

    // Comb-буфер
    std::array<float, COMB_BUF_SIZE> combBuf_{};
    int combWriteIdx_ = 0;

    // Granular-буфер
    std::array<float, GRAN_BUF_SIZE> granBuf_{};
    int granWriteIdx_ = 0;
    float granReadPos_ = 0.0f;

    // Состояния дисторшна
    int sratCounter_ = 0;
    float sratHold_ = 0.0f;
    float ringPhase_ = 0.0f;

    // Буфер Tape Reverse на шаг
    std::array<float, TAPE_REV_MAX_SAMPLES> tapeBuf_{};
    bool tapeActive_ = false;
    int tapeLen_ = 0;
    int tapeReadIdx_ = 0;

    SvfFilter filter_;
};

// ============================================================================
// ОБЩАЯ СТЕРЕО-РЕВЕРБЕРАЦИЯ (4 COMB + 2 ALLPASS С МОДУЛЯЦИЕЙ) + ПОСТ-ФИЛЬТР SVF
// ============================================================================
class StereoReverb {
public:
    static constexpr int NUM_COMBS    = 4;
    static constexpr int NUM_ALLPASS  = 2;
    static constexpr int MAX_COMB_LEN = 2400;
    static constexpr int MAX_AP_LEN   = 800;

    void init() {
        // Несоизмеримые длины задержек (в сэмплах при 44.1 kHz) + стерео-сдвиг
        constexpr int baseCombL[NUM_COMBS] = { 1557, 1617, 1491, 1422 };
        constexpr int baseCombR[NUM_COMBS] = { 1580, 1640, 1514, 1445 };
        constexpr int baseApL[NUM_ALLPASS] = { 556, 441 };
        constexpr int baseApR[NUM_ALLPASS] = { 579, 464 };

        for (int i = 0; i < NUM_COMBS; ++i) {
            combLenL_[i] = baseCombL[i];
            combLenR_[i] = baseCombR[i];
            combBufL_[i].fill(0.0f);
            combBufR_[i].fill(0.0f);
            combIdxL_[i] = 0;
            combIdxR_[i] = 0;
            combFilterStoreL_[i] = 0.0f;
            combFilterStoreR_[i] = 0.0f;
        }

        for (int i = 0; i < NUM_ALLPASS; ++i) {
            apLenL_[i] = baseApL[i];
            apLenR_[i] = baseApR[i];
            apBufL_[i].fill(0.0f);
            apBufR_[i].fill(0.0f);
            apIdxL_[i] = 0;
            apIdxR_[i] = 0;
        }

        lfoPhase_ = 0.0f;
        postFilterL_.reset();
        postFilterR_.reset();
    }

    // Принимает накопленный посыл sendL / sendR и смешивает с сухим сигналом dryL / dryR
    inline void process(float dryL, float dryR,
                        float sendL, float sendR,
                        const MasterReverbParams& params,
                        float& outL, float& outR) {
        if (params.mix <= 0.001f) {
            outL = dryL;
            outR = dryR;
            return;
        }

        // Медленный LFO для модуляции хвоста (устраняет металлический звон)
        lfoPhase_ += 0.65f * INV_SR_F;
        if (lfoPhase_ >= 1.0f) lfoPhase_ -= 1.0f;
        float lfo = std::sin(TWO_PI_F * lfoPhase_) * 3.5f;

        float feedback = lerpf(0.45f, 0.94f, clampf(params.size, 0.0f, 1.0f));
        float damp = 0.25f;

        float accL = 0.0f;
        float accR = 0.0f;

        // 4 параллельных гребенчатых фильтра на каждый канал
        for (int i = 0; i < NUM_COMBS; ++i) {
            // Left Comb
            {
                int len = combLenL_[i];
                int readPos = (combIdxL_[i] - len + MAX_COMB_LEN) % MAX_COMB_LEN;
                float out = combBufL_[i][readPos];
                combFilterStoreL_[i] = out * (1.0f - damp) + combFilterStoreL_[i] * damp;
                combBufL_[i][combIdxL_[i]] = sendL + combFilterStoreL_[i] * feedback;
                combIdxL_[i] = (combIdxL_[i] + 1) % MAX_COMB_LEN;
                accL += out;
            }
            // Right Comb (с легкой модуляцией длины на первом тапе)
            {
                int modOffset = (i == 0) ? static_cast<int>(lfo) : 0;
                int len = combLenR_[i] + modOffset;
                int readPos = (combIdxR_[i] - len + MAX_COMB_LEN) % MAX_COMB_LEN;
                float out = combBufR_[i][readPos];
                combFilterStoreR_[i] = out * (1.0f - damp) + combFilterStoreR_[i] * damp;
                combBufR_[i][combIdxR_[i]] = sendR + combFilterStoreR_[i] * feedback;
                combIdxR_[i] = (combIdxR_[i] + 1) % MAX_COMB_LEN;
                accR += out;
            }
        }

        accL *= 0.25f;
        accR *= 0.25f;

        // 2 последовательных всепропускающих фильтра (диффузия)
        constexpr float apGain = 0.5f;
        for (int i = 0; i < NUM_ALLPASS; ++i) {
            // Left Allpass
            {
                int readPos = (apIdxL_[i] - apLenL_[i] + MAX_AP_LEN) % MAX_AP_LEN;
                float bufOut = apBufL_[i][readPos];
                float in = accL;
                accL = -in + bufOut;
                apBufL_[i][apIdxL_[i]] = in + bufOut * apGain;
                apIdxL_[i] = (apIdxL_[i] + 1) % MAX_AP_LEN;
            }
            // Right Allpass
            {
                int readPos = (apIdxR_[i] - apLenR_[i] + MAX_AP_LEN) % MAX_AP_LEN;
                float bufOut = apBufR_[i][readPos];
                float in = accR;
                accR = -in + bufOut;
                apBufR_[i][apIdxR_[i]] = in + bufOut * apGain;
                apIdxR_[i] = (apIdxR_[i] + 1) % MAX_AP_LEN;
            }
        }

        // Пост-фильтр SVF на мокрый сигнал хвоста (LP / BP / HP)
        accL = postFilterL_.process(accL, params.cutoff, params.resonance, params.fltMode);
        accR = postFilterR_.process(accR, params.cutoff, params.resonance, params.fltMode);

        float wet = clampf(params.mix, 0.0f, 1.0f);
        outL = dryL + accL * wet * 1.35f;
        outR = dryR + accR * wet * 1.35f;
    }

private:
    std::array<std::array<float, MAX_COMB_LEN>, NUM_COMBS> combBufL_{};
    std::array<std::array<float, MAX_COMB_LEN>, NUM_COMBS> combBufR_{};
    int combLenL_[NUM_COMBS]{};
    int combLenR_[NUM_COMBS]{};
    int combIdxL_[NUM_COMBS]{};
    int combIdxR_[NUM_COMBS]{};
    float combFilterStoreL_[NUM_COMBS]{};
    float combFilterStoreR_[NUM_COMBS]{};

    std::array<std::array<float, MAX_AP_LEN>, NUM_ALLPASS> apBufL_{};
    std::array<std::array<float, MAX_AP_LEN>, NUM_ALLPASS> apBufR_{};
    int apLenL_[NUM_ALLPASS]{};
    int apLenR_[NUM_ALLPASS]{};
    int apIdxL_[NUM_ALLPASS]{};
    int apIdxR_[NUM_ALLPASS]{};

    float lfoPhase_ = 0.0f;
    SvfFilter postFilterL_;
    SvfFilter postFilterR_;
};

// ============================================================================
// МАСТЕР-ДВИЖОК (4 ГОЛОСА + ПАНОРАМА + ПОСЫЛЫ + СТЕРЕО-РЕВЕРБ + ЛИМИТЕР)
// ============================================================================
class DrumEngine {
public:
    void init() {
        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            voices_[ch].init(ch);
            trigVisual_[ch] = 0.0f;
        }
        reverb_.init();
    }

    void triggerChannel(int ch,
                        const ChannelParams& p,
                        float accentGain = 1.0f,
                        float pitchOffsetSemis = 0.0f,
                        float overrideCutoff = 0.5f,
                        bool useOverrideCutoff = false,
                        bool doTapeReverse = false) {
        if (ch < 0 || ch >= NUM_CHANNELS) return;
        voices_[ch].trigger(p, accentGain, pitchOffsetSemis, overrideCutoff, useOverrideCutoff, doTapeReverse);
        trigVisual_[ch] = 1.0f;
    }

    // Рендеринг одного стерео-сэмпла со всех 4 каналов и общей реверберации
    inline void processSample(const DrumPreset& preset, float& outL, float& outR) {
        float dryL = 0.0f;
        float dryR = 0.0f;
        float sendL = 0.0f;
        float sendR = 0.0f;

        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            const ChannelParams& p = preset.channels[ch];
            float mono = voices_[ch].process(p);

            // Затухание визуального индикатора триггера для UI (~80 мс)
            if (trigVisual_[ch] > 0.0f) {
                trigVisual_[ch] = std::max(0.0f, trigVisual_[ch] - 0.00028f);
            }

            if (mono == 0.0f) continue;

            // Закон постоянной мощности для стерео-панорамы (-1.0 .. +1.0)
            float panNorm = (clampf(p.pan, -1.0f, 1.0f) + 1.0f) * 0.5f;
            float angle = panNorm * (PI_F * 0.5f);
            float gainL = std::cos(angle);
            float gainR = std::sin(angle);

            float chL = mono * gainL;
            float chR = mono * gainR;

            dryL += chL;
            dryR += chR;

            float sendAmt = clampf(p.revSend, 0.0f, 1.0f);
            sendL += chL * sendAmt;
            sendR += chR * sendAmt;
        }

        float mixL = 0.0f;
        float mixR = 0.0f;
        reverb_.process(dryL, dryR, sendL, sendR, preset.reverb, mixL, mixR);

        // Мягкий мастер-сатуратор / лимитер
        outL = softClip(mixL * 0.85f);
        outR = softClip(mixR * 0.85f);
    }

    float getTriggerLevel(int ch) const {
        if (ch < 0 || ch >= NUM_CHANNELS) return 0.0f;
        return trigVisual_[ch];
    }

private:
    std::array<DrumVoice, NUM_CHANNELS> voices_;
    StereoReverb reverb_;
    std::array<float, NUM_CHANNELS> trigVisual_{};
};

} // namespace nb
