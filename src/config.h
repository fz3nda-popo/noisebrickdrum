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

#ifdef TARGET_RG35XX_OG
constexpr int AUDIO_BUFFER_SIZE  = 1024;
#else
constexpr int AUDIO_BUFFER_SIZE  = 512;
#endif

constexpr int NUM_CHANNELS       = 4;
constexpr int MAX_STEPS          = 16;
constexpr int MAX_PRESETS        = 100;
constexpr int NUM_FACTORY_PRESETS = 5;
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
// МАППИНГ КНОПОК SDL 1.2
// ============================================================================
#ifdef TARGET_RG35XX_OG
enum JoyButton : uint8_t {
    JOY_A        = 0,
    JOY_B        = 1,
    JOY_X        = 2,
    JOY_Y        = 3,
    JOY_L1       = 4,
    JOY_R1       = 5,
    JOY_L2       = 6,
    JOY_R2       = 7,
    JOY_SELECT   = 8,
    JOY_START    = 9,
    JOY_MENU     = 10,
    JOY_VOL_UP   = 11,
    JOY_VOL_DOWN = 12
};
#else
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
#endif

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

// 4 яруса сквозной 2D-навигации крестовиной
enum class FocusZone : int {
    REVERB_KNOBS = 0, // Ярус 1: 4 крутилки мастер-реверберации
    SEQUENCER    = 1, // Ярус 2: 16 шагов секвенсора
    PAGE_TABS    = 2, // Ярус 3: 2 визуальные кнопки-вкладки страниц крутилок
    SYNTH_KNOBS  = 3  // Ярус 4: 8 крутилок настроек инструмента (2 ряда x 4)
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

constexpr const char* FACTORY_PRESET_NAMES[NUM_FACTORY_PRESETS] = {
    "ELECTRO", "DNB", "HIPHOP", "JAZZ", "TRIPHOP"
};

// ============================================================================
// ПАЛИТРЫ ИНТЕРФЕЙСА (СТРОГИЙ ИНДУСТРИАЛЬНЫЙ СТИЛЬ: СЕРЫЕ РАМКИ + ОРАНЖ + МЯТА)
// ============================================================================
struct ThemePalette {
    const char* name;
    uint32_t bg;            // Основной глубокий темный фон
    uint32_t panel;         // Фон панелей и блоков
    uint32_t panelDark;     // Углубленные ячейки / треки крутилок / активные темные кнопки
    uint32_t grid;          // Нейтральные серые линии разметки и неактивных рамок
    uint32_t borderLight;   // Светло-серый контур для контрастных элементов
    uint32_t textMain;      // Основной светлый текст
    uint32_t textDim;       // Приглушенный серый текст
    uint32_t accentOrange;  // Главный фирменный оранжевый акцент (заголовки, активные рамки и текст)
    uint32_t accentAmber;   // Вторичный теплый янтарный
    uint32_t mintBg;        // Темно-мятный фон всплывающей статусной плашки
    uint32_t mintAccent;    // Фирменный мятный цвет (#7EA88E) для оповещений
    uint32_t recActive;     // Индикатор записи WAV
};

constexpr int NUM_THEMES = 2;

constexpr ThemePalette THEMES[NUM_THEMES] = {
    // 0: ORION N5 (Темный графит + серые рамки + оранжевый акцент + мятные уведомления)
    {
        "ORION N5",
        0xFF141517, // bg
        0xFF1B1D21, // panel
        0xFF101113, // panelDark
        0xFF3A3E46, // grid (серые линии разметки и рамок)
        0xFF525762, // borderLight
        0xFFE4E6EB, // textMain
        0xFF7D828C, // textDim
        0xFFF26430, // accentOrange (оранжевый для заголовков, активных рамок и текста)
        0xFFE0823D, // accentAmber
        0xFF16221D, // mintBg (темно-мятная подложка оповещений)
        0xFF7EA88E, // mintAccent (фирменный мятный текст и рамка уведомлений)
        0xFFE53935  // recActive
    },
    // 1: MONO CHARCOAL (Контрастный тактический монохром с оранжево-мятными маркерами)
    {
        "MONO CHARCOAL",
        0xFF0F1012, // bg
        0xFF18191C, // panel
        0xFF0A0B0C, // panelDark
        0xFF34373D, // grid
        0xFF4D5159, // borderLight
        0xFFF0F0F0, // textMain
        0xFF767A82, // textDim
        0xFFFF7A45, // accentOrange
        0xFFB8B8B8, // accentAmber
        0xFF14211C, // mintBg
        0xFF88B89A, // mintAccent
        0xFFFF4444  // recActive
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
    { "FREE",    12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
    { "CHROM",   12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
    { "PHRYG",    7, { 0, 1, 3, 5, 7, 8, 10, 0, 0, 0, 0, 0 } },
    { "LOCRIAN",  7, { 0, 1, 3, 5, 6, 8, 10, 0, 0, 0, 0, 0 } },
    { "MIN.PENT", 5, { 0, 3, 5, 7, 10, 0, 0, 0, 0, 0, 0, 0 } },
    { "FIFTHS",   4, { 0, 7, 12, 19, 0, 0, 0, 0, 0, 0, 0, 0 } }
};

// ============================================================================
// СТРУКТУРЫ ДАННЫХ СЕКВЕНСОРА, КАНАЛОВ И ПРЕСЕТОВ
// ============================================================================
struct StepPLock {
    bool hasPitch    = false;
    float pitchOffset = 0.0f;

    bool hasCutoff   = false;
    float cutoff     = 0.5f;

    bool hasReverse  = false;
    bool tapeReverse = false;
};

struct StepData {
    bool active         = false;
    bool accent         = false;
    bool tapeReverse    = false;
    StepProb prob       = StepProb::PROB_100;
    RatchetMode ratchet = RatchetMode::R_X1;
    StepPLock plock;
};

struct ChannelParams {
    // --- Page 0: SYNTH & DESTROY ---
    SynthSource source   = SynthSource::FM_SUB;
    float pitch          = 48.0f;
    float shape          = 0.35f;
    float decay          = 0.30f;
    DistMode distMode    = DistMode::SOFT;
    float drive          = 0.15f;
    float cutoff         = 0.85f;
    float resonance      = 0.15f;
    FilterMode fltMode   = FilterMode::LP;

    // --- Page 1: RHYTHM & SPACE ---
    int length           = 16;
    RhythmAlgo algo      = RhythmAlgo::MAN;
    int euclidHits       = 4;
    int euclidOffset     = 0;
    int cellRule         = 30;
    RatchetMode ratchet  = RatchetMode::R_X1;
    float revStepProb    = 0.0f;
    float perlinAmt      = 0.0f;
    float revSend        = 0.15f;
    float pan            = 0.0f;
    float volume         = 0.80f;

    bool muted           = false;
    int scaleIndex       = 0;
    std::array<StepData, MAX_STEPS> steps{};
};

struct MasterReverbParams {
    float mix            = 0.25f;
    float size           = 0.65f;
    float cutoff         = 0.60f;
    float resonance      = 0.20f;
    FilterMode fltMode   = FilterMode::HP;
};

struct DrumPreset {
    bool isSaved         = false;
    float bpm            = DEFAULT_BPM;
    float swing          = 0.0f;
    MasterReverbParams reverb;
    std::array<ChannelParams, NUM_CHANNELS> channels;
};

} // namespace nb
