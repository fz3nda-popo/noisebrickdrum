#pragma once

#include <cstdint>
#include <array>
#include <cmath>

namespace nb {

// ============================================================================
// АУДИО, ЭКРАН И СИСТЕМНЫЕ КОНСТАНТЫ (Anbernic RG35XX Plus / Allwinner H700)
// ============================================================================
constexpr int SCREEN_WIDTH       = 640;
constexpr int SCREEN_HEIGHT      = 480;
constexpr int SCREEN_BPP         = 32;
constexpr int TARGET_FPS         = 60;
constexpr int FRAME_DELAY_MS     = 1000 / TARGET_FPS;

constexpr int SAMPLE_RATE        = 44100;
constexpr int AUDIO_CHANNELS     = 2;
constexpr int AUDIO_BUFFER_SIZE  = 512;

constexpr int NUM_CHANNELS       = 4;
constexpr int MAX_STEPS          = 16;
constexpr int MAX_PRESETS        = 100;
constexpr int SCOPE_SAMPLES      = 64;

// Максимальная длина буфера Tape Reverse на один канал (350 мс при 44.1 kHz)
constexpr int TAPE_REV_MAX_SAMPLES = (SAMPLE_RATE * 350) / 1000; // 15435 сэмплов

// Ограничения темпа и свинга
constexpr float MIN_BPM          = 40.0f;
constexpr float MAX_BPM          = 260.0f;
constexpr float DEFAULT_BPM      = 128.0f;
constexpr float MIN_SWING        = 0.0f;
constexpr float MAX_SWING        = 0.75f;

// Системные пути для Knulli / Linux
constexpr const char* BACKLIGHT_PATH = "/sys/class/backlight/backlight/brightness";
constexpr const char* MAX_BL_PATH    = "/sys/class/backlight/backlight/max_brightness";
constexpr const char* PROC_STAT_PATH = "/proc/stat";
constexpr const char* PRESETS_DIR    = "./presets_drum";
constexpr const char* RECORDS_DIR    = "./records";

// ============================================================================
// МАППИНГ КНОПОК SDL 1.2 ДЛЯ ANBERNIC RG35XX PLUS
// ============================================================================
enum JoyButton : uint8_t {
    JOY_VOL_DOWN = 1,
    JOY_VOL_UP   = 2,
    JOY_A        = 3,
    JOY_B        = 4,
    JOY_Y        = 5,
    JOY_X        = 6,
    JOY_L1       = 7,
    JOY_R1       = 8,
    JOY_SELECT   = 9,
    JOY_START    = 10,
    JOY_MENU     = 11,
    JOY_L2       = 13,
    JOY_R2       = 14
};

// ============================================================================
// ПЕРЕЧИСЛЕНИЯ ПАРАМЕТРОВ СИНТЕЗА, ЭФФЕКТОВ И СЕКВЕНСОРА
// ============================================================================
enum class SynthSource : int {
    FM_SUB = 0, // Кросс-модулированный синус с фазовым фидбэком
    X_MOD,      // Перекрестная FM/AM модуляция с нелинейным сдвигом фазы
    MTL_6,      // Банк из 6 некратных металлических осцилляторов с дрейфом
    CHAOS,      // Логистический хаос-аттрактор x = r * x * (1 - x)
    NOI_W,      // Белый шум с регулируемой плотностью импульсов (Geiger)
    NOI_P,      // Розовый шум (3-полюсный фильтр) с резонансным всплеском
    COMB,       // Импульс шума через линию задержки (Карплус-Стронг)
    GRAN,       // Микро-гранулярный самоперезаписываемый буфер
    COUNT
};

enum class DistMode : int {
    SOFT = 0,   // Мягкая сатурация tanh
    HARD,       // Асимметричный жесткий клиппинг
    FOLD,       // Многокаскадный wavefolder sin(x * gain * 6)
    BITS,       // Bitcrusher (квантование разрядности)
    SRAT,       // Sample Rate Reducer (децимация частоты дискретизации)
    RING,       // Кольцевой модулятор с внутренним несущим осциллятором
    COUNT
};

enum class FilterMode : int {
    LP = 0,     // Low-Pass 12dB/oct SVF
    BP,         // Band-Pass 12dB/oct SVF
    HP,         // High-Pass 12dB/oct SVF
    COUNT
};

enum class RhythmAlgo : int {
    MAN = 0,    // Ручной ввод шагов
    EUCLID,     // Евклидово распределение ударов
    CELL_30,    // 1D Клеточный автомат (Rule 30 / 90 / 110)
    PERLIN,     // Генерация плотности и дробей по шуму Перлина
    CHAOS,      // Полный стохастический хаос на лету
    COUNT
};

enum class StepProb : int {
    PROB_100 = 0, // 100% срабатывание
    PROB_75,      // 75% вероятность
    PROB_50,      // 50% вероятность
    PROB_MUTE,    // 0% (шаг временно заглушен)
    COUNT
};

enum class RatchetMode : int {
    R_X1 = 0,
    R_X2,
    R_X3,
    R_X4,
    R_X8,
    COUNT
};

enum class FocusArea : int {
    SEQUENCER = 0,
    KNOBS     = 1
};

// Имена параметров для отображения в UI
constexpr const char* SOURCE_NAMES[static_cast<int>(SynthSource::COUNT)] = {
    "FM-SUB", "X-MOD", "MTL-6", "CHAOS", "NOI-W", "NOI-P", "COMB", "GRAN"
};

constexpr const char* DIST_NAMES[static_cast<int>(DistMode::COUNT)] = {
    "SOFT", "HARD", "FOLD", "BITS", "SRAT", "RING"
};

constexpr const char* FILTER_NAMES[static_cast<int>(FilterMode::COUNT)] = {
    "LP", "BP", "HP"
};

constexpr const char* ALGO_NAMES[static_cast<int>(RhythmAlgo::COUNT)] = {
    "MAN", "EUCLID", "CELL-30", "PERLIN", "CHAOS"
};

constexpr const char* PROB_NAMES[static_cast<int>(StepProb::COUNT)] = {
    "100%", "75%", "50%", "MUTE"
};

constexpr int RATCHET_COUNTS[static_cast<int>(RatchetMode::COUNT)] = {
    1, 2, 3, 4, 8
};

constexpr const char* RATCHET_NAMES[static_cast<int>(RatchetMode::COUNT)] = {
    "x1", "x2", "x3", "x4", "x8"
};

constexpr const char* CHANNEL_LABELS[NUM_CHANNELS] = {
    "1:KICK", "2:SNAR", "3:METL", "4:NOIS"
};

// ============================================================================
// ПАЛИТРЫ ИНТЕРФЕЙСА (NoiseBrick 2.0 Style: ARGB 0xAARRGGBB)
// ============================================================================
struct ThemePalette {
    const char* name;
    uint32_t bg;            // Основной фон экрана
    uint32_t panel;         // Фон панелей и блоков
    uint32_t panelDark;     // Углубленные элементы / треки крутилок
    uint32_t grid;          // Линии сетки и рамки
    uint32_t textMain;      // Основной яркий текст
    uint32_t textDim;       // Второстепенный приглушенный текст
    uint32_t chAccent[NUM_CHANNELS]; // Акцентные цвета каналов 1..4
    uint32_t revAccent;     // Акцент секции мастер-реверберации
    uint32_t recActive;     // Индикатор записи WAV
    uint32_t pLockFlag;     // Маркер P-Lock и реверса шага
};

constexpr int NUM_THEMES = 2;

constexpr ThemePalette THEMES[NUM_THEMES] = {
    // 0: ORION N5 (Фирменная индустриально-янтарная палитра NoiseBrick 2.0)
    {
        "ORION N5",
        0xFF151618, // bg
        0xFF1E2024, // panel
        0xFF111214, // panelDark
        0xFF363940, // grid
        0xFFE6E8EC, // textMain
        0xFF7D828C, // textDim
        {
            0xFFF26430, // CH1: Яркий терракотово-оранжевый
            0xFFE0823D, // CH2: Теплый янтарный
            0xFF7EA88E, // CH3: Индустриальный шалфей / окисленная медь
            0xFFBA5832  // CH4: Глубокий ржаво-красный
        },
        0xFF6A9FB5, // revAccent (Холодный стальной синий)
        0xFFE53935, // recActive
        0xFFFFD54F  // pLockFlag
    },
    // 1: MONO CHARCOAL (Контрастный тактический монохром)
    {
        "MONO CHARCOAL",
        0xFF101112, // bg
        0xFF1A1B1D, // panel
        0xFF0B0C0D, // panelDark
        0xFF323438, // grid
        0xFFF2F2F2, // textMain
        0xFF75787E, // textDim
        {
            0xFFFFFFFF, // CH1: Чистый белый
            0xFFCCCCCC, // CH2: Светло-серый
            0xFFA6A6A6, // CH3: Средний серый
            0xFF858585  // CH4: Графитовый серый
        },
        0xFFB8B8B8, // revAccent
        0xFFFF4444, // recActive
        0xFFE0E0E0  // pLockFlag
    }
};

// ============================================================================
// МУЗЫКАЛЬНЫЕ ШКАЛЫ (ПОЛУТОНЫ ОТ БАЗОВОЙ НОТЫ ДЛЯ КВАНТИЗАЦИИ ПИТЧА)
// ============================================================================
struct ScaleDef {
    const char* name;
    int length;
    int notes[12];
};

constexpr int NUM_SCALES = 6;

constexpr ScaleDef SCALES[NUM_SCALES] = {
    { "FREE",    12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } }, // Непрерывный питч
    { "CHROM",   12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } }, // Хроматическая сетка
    { "PHRYG",    7, { 0, 1, 3, 5, 7, 8, 10, 0, 0, 0, 0, 0 } },  // Фригийская (dark industrial)
    { "LOCRIAN",  7, { 0, 1, 3, 5, 6, 8, 10, 0, 0, 0, 0, 0 } },  // Локрийская (диссонансная)
    { "MIN.PENT", 5, { 0, 3, 5, 7, 10, 0, 0, 0, 0, 0, 0, 0 } },  // Минорная пентатоника
    { "FIFTHS",   4, { 0, 7, 12, 19, 0, 0, 0, 0, 0, 0, 0, 0 } }  // Квинты и октавы (для бочки/томов)
};

// ============================================================================
// СТРУКТУРЫ ДАННЫХ СЕКВЕНСОРА, КАНАЛОВ И ПРЕСЕТОВ
// ============================================================================

// Индивидуальные блокировки параметров на конкретный шаг (P-Locks)
struct StepPLock {
    bool hasPitch    = false;
    float pitchOffset = 0.0f; // Смещение в полутонах (-24.0 .. +24.0)

    bool hasCutoff   = false;
    float cutoff     = 0.5f;  // Нормализованный срез (0.0 .. 1.0)

    bool hasReverse  = false;
    bool tapeReverse = false; // Принудительный буферный реверс на этом шаге
};

// Данные одного шага секвенсора
struct StepData {
    bool active         = false;
    bool accent         = false;
    bool tapeReverse    = false; // Глобальный флаг реверса удара на шаге
    StepProb prob       = StepProb::PROB_100;
    RatchetMode ratchet = RatchetMode::R_X1;
    StepPLock plock;
};

// Полный набор параметров одного из 4 каналов
struct ChannelParams {
    // --- Page 0: SYNTH & DESTROY ---
    SynthSource source   = SynthSource::FM_SUB;
    float pitch          = 48.0f;  // Базовая нота MIDI (12.0 .. 96.0)
    float shape          = 0.35f;  // Огибающая (-1.0 реверс .. +1.0 резкий удар)
    float decay          = 0.30f;  // Длительность затухания (0.01 .. 1.0)
    DistMode distMode    = DistMode::SOFT;
    float drive          = 0.15f;  // Усиление дисторшна (0.0 .. 1.0)
    float cutoff         = 0.85f;  // Частота среза SVF (0.0 .. 1.0)
    float resonance      = 0.15f;  // Резонанс SVF (0.0 .. 0.95)
    FilterMode fltMode   = FilterMode::LP;

    // --- Page 1: RHYTHM, CHAOS & SPACE ---
    int length           = 16;     // Полиметрическая длина дорожки (1 .. 16)
    RhythmAlgo algo      = RhythmAlgo::MAN;
    int euclidHits       = 4;      // Количество ударов для алгоритма EUCLID
    int euclidOffset     = 0;      // Сдвиг паттерна для алгоритма EUCLID
    int cellRule         = 30;     // Правило клеточного автомата (30, 90, 110)
    RatchetMode ratchet  = RatchetMode::R_X1; // Базовая дробь канала
    float revStepProb    = 0.0f;   // Вероятность авто-реверса ударов (0.0 .. 1.0)
    float perlinAmt      = 0.0f;   // Глубина модуляции шумом Перлина (0.0 .. 1.0)
    float revSend        = 0.15f;  // Посыл на общую реверберацию (0.0 .. 1.0)
    float pan            = 0.0f;   // Панорама (-1.0 Left .. +1.0 Right)
    float volume         = 0.80f;  // Громкость канала (0.0 .. 1.0)

    // Служебные состояния канала
    bool muted           = false;
    int scaleIndex       = 0;      // Индекс шкалы из SCALES
    std::array<StepData, MAX_STEPS> steps{};
};

// Параметры общей стерео-реверберации с пост-фильтром
struct MasterReverbParams {
    float mix            = 0.25f;  // Dry/Wet реверберации (0.0 .. 1.0)
    float size           = 0.65f;  // Размер комнаты / длина хвоста (0.05 .. 0.98)
    float cutoff         = 0.60f;  // Срез пост-фильтра SVF на хвосте (0.0 .. 1.0)
    float resonance      = 0.20f;  // Резонанс пост-фильтра хвоста (0.0 .. 0.90)
    FilterMode fltMode   = FilterMode::HP; // Режим пост-фильтра (LP / BP / HP)
};

// Полный снимок состояния для сохранения в пресет P01..P100 или Live Hold
struct DrumPreset {
    bool isSaved         = false;  // Отображает звездочку * рядом с номером пресета
    float bpm            = DEFAULT_BPM;
    float swing          = 0.0f;
    MasterReverbParams reverb;
    std::array<ChannelParams, NUM_CHANNELS> channels;
};

} // namespace nb
