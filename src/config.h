#pragma once

#include <array>
#include <cmath>
#include <cstdint>

namespace nb {

// ============================================================================
// АУДИО, ЭКРАН И СИСТЕМНЫЕ КОНСТАНТЫ (Anbernic RG35XX Plus / Allwinner H700)
// ============================================================================
constexpr int SCREEN_WIDTH        = 640;
constexpr int SCREEN_HEIGHT       = 480;
constexpr int SCREEN_BPP          = 32;
constexpr int TARGET_FPS          = 60;
constexpr int FRAME_DELAY_MS      = 1000 / TARGET_FPS;

constexpr int SAMPLE_RATE         = 44100;
constexpr int AUDIO_CHANNELS      = 2;

#ifdef TARGET_RG35XX_OG
constexpr int AUDIO_BUFFER_SIZE   = 1024;
#else
constexpr int AUDIO_BUFFER_SIZE   = 512;
#endif

constexpr int NUM_CHANNELS        = 6;
constexpr int MAX_STEPS           = 16;
constexpr int NUM_PATTERN_SLOTS   = 16;
constexpr int MAX_PRESETS         = 100;
constexpr int NUM_FACTORY_PRESETS = 5;
constexpr int SCOPE_SAMPLES       = 64;

// Заголовок версии бинарного файла пресета (защита от несовместимых старых 4CH дампов)
constexpr uint32_t PRESET_FILE_MAGIC   = 0x4E424436u; // "NBD6"
constexpr uint16_t PRESET_FILE_VERSION = 2;

// Максимальная длина буфера Tape Reverse на один канал (350 мс при 44.1 kHz)
constexpr int TAPE_REV_MAX_SAMPLES = (SAMPLE_RATE * 350) / 1000;

// Ограничения темпа и свинга
constexpr float MIN_BPM           = 40.0f;
constexpr float MAX_BPM           = 260.0f;
constexpr float DEFAULT_BPM       = 128.0f;
constexpr float MIN_SWING         = 0.0f;
constexpr float MAX_SWING         = 0.75f;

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
// ПЕРЕЧИСЛЕНИЯ ПАРАМЕТРОВ СИНТЕЗА, ЭФФЕКТОВ, СЕКВЕНСОРА И РАНДОМИЗАТОРА
// ============================================================================
enum class SynthSource : int {
    FM_SUB = 0,
    X_MOD,
    MTL_6,
    CHAOS,
    NOI_W,
    NOI_P,
    COMB,
    GRAN,
    PD_SYN,
    WV_TBL,
    CLK_BP,
    SUB_SQ,
    SPK_NS,
    FORMNT,
    COUNT
};

enum class DistMode : int {
    SOFT = 0,
    HARD,
    FOLD,
    BITS,
    SRAT,
    RING,
    COUNT
};

enum class FilterMode : int {
    LP = 0,
    BP,
    HP,
    COUNT
};

enum class RhythmAlgo : int {
    MAN = 0,
    EUCLID,
    CELL_30,
    PERLIN,
    CHAOS,
    COUNT
};

enum class StepProb : int {
    PROB_100 = 0,
    PROB_75,
    PROB_50,
    PROB_MUTE,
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

// Стили глобальной умной рандомизации
enum class RandomStyle : int {
    FULL_RANDOM = 0,
    EDM,
    NOISE,
    EXPERIMENTAL,
    STRANGE_BEATS,
    COUNT
};

// Синхронизация каналов и сброс полиметрии при генерации
enum class ChannelSyncMode : int {
    OFF = 0,
    GROOVE,
    STRICT,
    COUNT
};

// Фикс алгоритма ритма для глобального рандомизатора
enum class AlgoLockMode : int {
    AUTO = 0,     // Стиль сам выбирает алгоритм
    KEEP_CURRENT, // Не менять текущий алгоритм канала
    FIX_MAN,
    FIX_EUCLID,
    FIX_CELL30,
    FIX_PERLIN,
    FIX_CHAOS,
    COUNT
};

// Сетка / шаг разрешённых позиций для рандомизации шагов
enum class RandomStepGrid : int {
    ALL_16 = 0,
    GRID_8TH,     // Шаги 1, 3, 5, 7, 9, 11, 13, 15
    OFFBEATS,     // Слабые доли 3, 7, 11, 15 (и соседние акценты)
    EVERY_2,      // Шаг 2 (0, 2, 4, ...)
    EVERY_3,      // Шаг 3 (0, 3, 6, 9, 12, 15)
    EVERY_4,      // Шаг 4 (0, 4, 8, 12)
    ODD_STEPS,    // Нечётные индексы (1, 3, 5, 7, 9, 11, 13, 15)
    COUNT
};

// Ярусы сквозной 2D-навигации крестовиной
enum class FocusZone : int {
    REVERB_KNOBS    = 0, // Ярус 1: 4 элемента мастер-реверберации
    SEQUENCER       = 1, // Ярус 2: 16 шагов секвенсора
    PAGE_TABS       = 2, // Ярус 3: 2 вкладки (16 Controls / Pattern Slots)
    SYNTH_KNOBS     = 3, // Ярус 4: сетка 2x8 (вкладка 1) или сетка 4x4 ячеек M01..M16 (вкладка 2)
    PATTERN_ACTIONS = 4  // Ярус 5 (на вкладке 2): COPY / PASTE / NEW / CLEAR / REPS / LOOP
};

constexpr const char* SOURCE_NAMES[static_cast<int>(SynthSource::COUNT)] = {
    "FM-SUB", "X-MOD",  "MTL-6",  "CHAOS",  "NOI-W",  "NOI-P",  "COMB",
    "GRAN",   "PD-SYN", "WV-TBL", "CLK-BP", "SUB-SQ", "SPK-NS", "FORMNT"
};

constexpr const char* DIST_NAMES[static_cast<int>(DistMode::COUNT)] = {
    "SOFT", "HARD", "FOLD", "BITS", "SRAT", "RING"
};

constexpr const char* FILTER_NAMES[static_cast<int>(FilterMode::COUNT)] = {
    "LP", "BP", "HP"
};

constexpr const char* ALGO_NAMES[static_cast<int>(RhythmAlgo::COUNT)] = {
    "MAN", "EUCLID", "CELL30", "PERLIN", "CHAOS"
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
    "1:KICK", "2:SNAR", "3:METL", "4:NOIS", "5:PERC", "6:BASS"
};

constexpr const char* CHANNEL_SHORT_LABELS[NUM_CHANNELS] = {
    "1:KCK", "2:SNR", "3:MTL", "4:NOI", "5:PRC", "6:BSS"
};

constexpr const char* FACTORY_PRESET_NAMES[NUM_FACTORY_PRESETS] = {
    "ELECTRO", "DNB", "HIPHOP", "JAZZ", "TRIPHOP"
};

constexpr const char* RANDOM_STYLE_NAMES[static_cast<int>(RandomStyle::COUNT)] = {
    "FULL RANDOM", "EDM", "NOISE", "EXPERIMENTAL", "STRANGE BEATS"
};

constexpr const char* SYNC_MODE_NAMES[static_cast<int>(ChannelSyncMode::COUNT)] = {
    "OFF", "GROOVE", "STRICT"
};

constexpr const char* ALGO_LOCK_NAMES[static_cast<int>(AlgoLockMode::COUNT)] = {
    "AUTO", "KEEP CUR", "MAN", "EUCLID", "CELL30", "PERLIN", "CHAOS"
};

constexpr const char* STEP_GRID_NAMES[static_cast<int>(RandomStepGrid::COUNT)] = {
    "ALL 1/16", "1/8 GRID", "OFFBEATS", "STEP x2", "STEP x3", "STEP x4", "ODD ONLY"
};

// Глобальные настройки умного рандомизатора (страница 2 системного меню)
struct RandomizerConfig {
    RandomStyle style       = RandomStyle::EDM;
    ChannelSyncMode sync    = ChannelSyncMode::GROOVE;
    AlgoLockMode algoLock   = AlgoLockMode::AUTO;
    RandomStepGrid stepGrid = RandomStepGrid::ALL_16;
    int stepOffset          = 0; // 0..3 сдвиг пользовательского шага сетки

    // Замки (true = НЕ менять при рандомизации)
    bool lockBpmSwing       = false;
    bool lockPitchScale     = false;
    bool lockSource         = false;
    bool lockSynthDist      = false;
    bool lockSpace          = false;
    bool lockLength         = false;
    bool lockRhythm         = false;
};

// ============================================================================
// ПАЛИТРЫ ИНТЕРФЕЙСА
// ============================================================================
struct ThemePalette {
    const char* name;
    uint32_t bg;
    uint32_t panel;
    uint32_t panelDark;
    uint32_t grid;
    uint32_t borderLight;
    uint32_t textMain;
    uint32_t textDim;
    uint32_t accentOrange;
    uint32_t accentAmber;
    uint32_t mintBg;
    uint32_t mintAccent;
    uint32_t recActive;
};

constexpr int NUM_THEMES = 2;

constexpr ThemePalette THEMES[NUM_THEMES] = {
    {
        "ORION N5",
        0xFF0E0F11, // bg
        0xFF16181C, // panel
        0xFF0B0C0E, // panelDark
        0xFF383C45, // grid
        0xFF585E6B, // borderLight
        0xFFEAECEF, // textMain
        0xFF7E8490, // textDim
        0xFFFF6B2B, // accentOrange
        0xFFD97736, // accentAmber
        0xFF12241D, // mintBg
        0xFF68C296, // mintAccent
        0xFFE53935  // recActive
    },
    {
        "MONO CHARCOAL",
        0xFF0A0B0C,
        0xFF131417,
        0xFF070809,
        0xFF32353C,
        0xFF50545E,
        0xFFF2F2F2,
        0xFF757982,
        0xFFFF7A3D,
        0xFF9EA3AD,
        0xFF10201A,
        0xFF74CCA0,
        0xFFFF4444
    }
};

// ============================================================================
// МУЗЫКАЛЬНЫЕ ШКАЛЫ
// ============================================================================
struct ScaleDef {
    const char* name;
    int length;
    int notes[12];
};

constexpr int NUM_SCALES = 6;

constexpr ScaleDef SCALES[NUM_SCALES] = {
    { "FREE",     12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
    { "CHROM",    12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
    { "PHRYG",     7, { 0, 1, 3, 5, 7, 8, 10, 0, 0, 0, 0, 0 } },
    { "LOCRIAN",   7, { 0, 1, 3, 5, 6, 8, 10, 0, 0, 0, 0, 0 } },
    { "MIN.PENT",  5, { 0, 3, 5, 7, 10, 0, 0, 0, 0, 0, 0, 0 } },
    { "FIFTHS",    4, { 0, 7, 12, 19, 0, 0, 0, 0, 0, 0, 0, 0 } }
};

// ============================================================================
// СТРУКТУРЫ ДАННЫХ СЕКВЕНСОРА, ЯЧЕЕК ПАМЯТИ И ПРЕСЕТОВ
// ============================================================================
struct StepPLock {
    bool hasPitch     = false;
    float pitchOffset = 0.0f;

    bool hasCutoff    = false;
    float cutoff      = 0.5f;

    bool hasReverse   = false;
    bool tapeReverse  = false;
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
    // --- Верхний ряд (0..7): SYNTH & DESTROY ---
    SynthSource source   = SynthSource::FM_SUB;
    float pitch          = 48.0f;
    float shape          = 0.35f;
    float decay          = 0.30f;
    DistMode distMode    = DistMode::SOFT;
    float drive          = 0.15f;
    float cutoff         = 0.85f;
    float resonance      = 0.15f;
    FilterMode fltMode   = FilterMode::LP;

    // --- Нижний ряд (8..15): RHYTHM & SPACE ---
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

struct PatternSlot {
    bool used    = false;
    int repeats  = 2; // 1..16 проходов в режиме трека (LOOP:OFF)
    char tag[8]{ 'E', 'M', 'P', 'T', 'Y', '\0', '\0', '\0' };
    std::array<ChannelParams, NUM_CHANNELS> channels{};
};

struct MasterReverbParams {
    float mix          = 0.25f;
    float size         = 0.65f;
    float cutoff       = 0.60f;
    float resonance    = 0.20f;
    FilterMode fltMode = FilterMode::HP;
};

struct DrumPreset {
    bool isSaved  = false;
    bool loopPlay = true; // true = циклический луп активной ячейки, false = цепочка по Start
    float bpm     = DEFAULT_BPM;
    float swing   = 0.0f;
    MasterReverbParams reverb;
    RandomizerConfig randomizer;
    std::array<ChannelParams, NUM_CHANNELS> channels;
    std::array<PatternSlot, NUM_PATTERN_SLOTS> slots{};
};

struct PresetFileHeader {
    uint32_t magic   = PRESET_FILE_MAGIC;
    uint16_t version = PRESET_FILE_VERSION;
    uint16_t size    = static_cast<uint16_t>(sizeof(DrumPreset));
};

} // namespace nb
