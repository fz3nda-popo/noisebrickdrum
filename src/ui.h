#pragma once

#include "config.h"
#include "dsp.h"
#include "sequencer.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace nb {

// ============================================================================
// СОСТОЯНИЕ ИНТЕРФЕЙСА И НАВИГАЦИИ
// ============================================================================
struct UiState {
    int activeChannel   = 0;                    // 0..3
    int activePage      = 0;                    // 0 = SYNTH & DESTROY, 1 = RHYTHM, CHAOS & SPACE
    FocusArea focus     = FocusArea::SEQUENCER; // SEQUENCER или KNOBS
    int selectedStep    = 0;                    // 0..15
    int selectedKnob    = 0;                    // 0..7
    int themeIndex      = 0;                    // 0 = ORION N5, 1 = MONO CHARCOAL

    int presetIndex     = 0;                    // 0..99 (P01..P100)
    bool menuOpen       = false;                // Модальное меню пресетов и тем
    int menuCursor      = 0;                    // 0 = THEME, 1 = PRESET SLOT, 2 = SAVE, 3 = LOAD, 4 = INIT

    bool isRecording    = false;
    float cpuLoad       = 0.0f;                 // 0.0 .. 100.0 %
    int backlightPct    = 80;

    // Кольцевой буфер для мини-осциллографа в шапке
    std::array<float, SCOPE_SAMPLES> scopeBuf{};
    int scopeWriteIdx   = 0;

    // Строка статуса во всплывающем тосте (например, "SAVED P01", "CHAOS BLAST!")
    char statusToast[48]{};
    int toastTimerFrames = 0;

    void showToast(const char* msg, int frames = 90) {
        std::snprintf(statusToast, sizeof(statusToast), "%s", msg);
        toastTimerFrames = frames;
    }

    void pushScopeSample(float s) {
        scopeBuf[scopeWriteIdx_] = clampf(s, -1.0f, 1.0f);
        scopeWriteIdx_ = (scopeWriteIdx_ + 1) % SCOPE_SAMPLES;
    }

    int scopeWriteIdx_ = 0;
};

// ============================================================================
// ВСТРОЕННЫЙ ПИКСЕЛЬНЫЙ ШРИФТ FONT_5X7 (ASCII 32..95)
// ============================================================================
static constexpr uint8_t FONT_5X7[64][5] = {
    {0x00,0x00,0x00,0x00,0x00}, // ' ' (32)
    {0x00,0x00,0x5F,0x00,0x00}, // '!'
    {0x00,0x07,0x00,0x07,0x00}, // '"'
    {0x14,0x7F,0x14,0x7F,0x14}, // '#'
    {0x24,0x2A,0x7F,0x2A,0x12}, // '$'
    {0x23,0x13,0x08,0x64,0x62}, // '%'
    {0x36,0x49,0x55,0x22,0x50}, // '&'
    {0x00,0x05,0x03,0x00,0x00}, // '''
    {0x00,0x1C,0x22,0x41,0x00}, // '('
    {0x00,0x41,0x22,0x1C,0x00}, // ')'
    {0x14,0x08,0x3E,0x08,0x14}, // '*'
    {0x08,0x08,0x3E,0x08,0x08}, // '+'
    {0x00,0x50,0x30,0x00,0x00}, // ','
    {0x08,0x08,0x08,0x08,0x08}, // '-'
    {0x00,0x60,0x60,0x00,0x00}, // '.'
    {0x20,0x10,0x08,0x04,0x02}, // '/'
    {0x3E,0x51,0x49,0x45,0x3E}, // '0' (48)
    {0x00,0x42,0x7F,0x40,0x00}, // '1'
    {0x42,0x61,0x51,0x49,0x46}, // '2'
    {0x21,0x41,0x45,0x4B,0x31}, // '3'
    {0x18,0x14,0x12,0x7F,0x10}, // '4'
    {0x27,0x45,0x45,0x45,0x39}, // '5'
    {0x3C,0x4A,0x49,0x49,0x30}, // '6'
    {0x01,0x71,0x09,0x05,0x03}, // '7'
    {0x36,0x49,0x49,0x49,0x36}, // '8'
    {0x06,0x49,0x49,0x29,0x1E}, // '9'
    {0x00,0x36,0x36,0x00,0x00}, // ':'
    {0x00,0x56,0x36,0x00,0x00}, // ';'
    {0x08,0x14,0x22,0x41,0x00}, // '<'
    {0x14,0x14,0x14,0x14,0x14}, // '='
    {0x00,0x41,0x22,0x14,0x08}, // '>'
    {0x02,0x01,0x51,0x09,0x06}, // '?'
    {0x32,0x49,0x79,0x41,0x3E}, // '@' (64)
    {0x7E,0x11,0x11,0x11,0x7E}, // 'A'
    {0x7F,0x49,0x49,0x49,0x36}, // 'B'
    {0x3E,0x41,0x41,0x41,0x22}, // 'C'
    {0x7F,0x41,0x41,0x22,0x1C}, // 'D'
    {0x7F,0x49,0x49,0x49,0x41}, // 'E'
    {0x7F,0x09,0x09,0x09,0x01}, // 'F'
    {0x3E,0x41,0x49,0x49,0x7A}, // 'G'
    {0x7F,0x08,0x08,0x08,0x7F}, // 'H'
    {0x00,0x41,0x7F,0x41,0x00}, // 'I'
    {0x20,0x40,0x41,0x3F,0x01}, // 'J'
    {0x7F,0x08,0x14,0x22,0x41}, // 'K'
    {0x7F,0x40,0x40,0x40,0x40}, // 'L'
    {0x7F,0x02,0x0C,0x02,0x7F}, // 'M'
    {0x7F,0x04,0x08,0x10,0x7F}, // 'N'
    {0x3E,0x41,0x41,0x41,0x3E}, // 'O'
    {0x7F,0x09,0x09,0x09,0x06}, // 'P'
    {0x3E,0x41,0x51,0x21,0x5E}, // 'Q'
    {0x7F,0x09,0x19,0x29,0x46}, // 'R'
    {0x46,0x49,0x49,0x49,0x31}, // 'S'
    {0x01,0x01,0x7F,0x01,0x01}, // 'T'
    {0x3F,0x40,0x40,0x40,0x3F}, // 'U'
    {0x1F,0x20,0x40,0x20,0x1F}, // 'V'
    {0x3F,0x40,0x38,0x40,0x3F}, // 'W'
    {0x63,0x14,0x08,0x14,0x63}, // 'X'
    {0x07,0x08,0x70,0x08,0x07}, // 'Y'
    {0x61,0x51,0x49,0x45,0x43}, // 'Z'
    {0x00,0x7F,0x41,0x41,0x00}, // '['
    {0x02,0x04,0x08,0x10,0x20}, // '\'
    {0x00,0x41,0x41,0x7F,0x00}, // ']'
    {0x04,0x02,0x01,0x02,0x04}, // '^'
    {0x40,0x40,0x40,0x40,0x40}  // '_'
};

// ============================================================================
// ПРОГРАММНЫЙ UI-РЕНДЕРЕР NOISEBRICK DRUM (640x480 ARGB8888)
// ============================================================================
class DrumRenderer {
public:
    // Главная функция отрисовки кадра в буфер пикселей SDL_Surface (640x480)
    void render(uint32_t* pixels,
                int pitchPixels,
                const DrumPreset& preset,
                const DrumEngine& engine,
                const DrumSequencer& seq,
                UiState& ui) {
        pixels_ = pixels;
        pitch_ = pitchPixels;
        const ThemePalette& th = THEMES[ui.themeIndex % NUM_THEMES];

        // 1. Заливка основного фона
        fillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, th.bg);

        // 2. Верхняя панель (y: 0..34)
        renderTopBar(preset, ui, th);

        // 3. Панель вкладок каналов и мастер-реверберации (y: 38..106)
        renderChannelsAndReverbBar(preset, engine, ui, th);

        // 4. Центральная зона: 4 полиметрических трека + крупная сетка 16 шагов (y: 112..210)
        renderSequencerZone(preset, seq, ui, th);

        // 5. Нижняя зона: 2 ряда по 4 дуговые крутилки (y: 216..452)
        renderKnobsZone(preset, ui, th);

        // 6. Футер с подсказками и индикаторами состояния (y: 456..479)
        renderFooter(seq, ui, th);

        // 7. Модальное окно меню (если открыто кнопкой Menu)
        if (ui.menuOpen) {
            renderMenuModal(preset, ui, th);
        }
    }

private:
    uint32_t* pixels_ = nullptr;
    int pitch_ = SCREEN_WIDTH;

    // ------------------------------------------------------------------------
    // БАЗОВЫЕ ГРАФИЧЕСКИЕ ПРИМИТИВЫ
    // ------------------------------------------------------------------------
    inline void putPixel(int x, int y, uint32_t color) {
        if (static_cast<unsigned>(x) < static_cast<unsigned>(SCREEN_WIDTH) &&
            static_cast<unsigned>(y) < static_cast<unsigned>(SCREEN_HEIGHT)) {
            pixels_[y * pitch_ + x] = color;
        }
    }

    void fillRect(int x, int y, int w, int h, uint32_t color) {
        int x0 = std::max(0, x);
        int y0 = std::max(0, y);
        int x1 = std::min(SCREEN_WIDTH, x + w);
        int y1 = std::min(SCREEN_HEIGHT, y + h);
        for (int py = y0; py < y1; ++py) {
            uint32_t* row = pixels_ + py * pitch_;
            for (int px = x0; px < x1; ++px) {
                row[px] = color;
            }
        }
    }

    void drawRect(int x, int y, int w, int h, uint32_t color) {
        fillRect(x, y, w, 1, color);
        fillRect(x, y + h - 1, w, 1, color);
        fillRect(x, y, 1, h, color);
        fillRect(x + w - 1, y, 1, h, color);
    }

    void drawLine(int x0, int y0, int x1, int y1, uint32_t color) {
        int dx = std::abs(x1 - x0);
        int sx = (x0 < x1) ? 1 : -1;
        int dy = -std::abs(y1 - y0);
        int sy = (y0 < y1) ? 1 : -1;
        int err = dx + dy;

        while (true) {
            putPixel(x0, y0, color);
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * err;
            if (e2 >= dy) {
                err += dy;
                x0 += sx;
            }
            if (e2 <= dx) {
                err += dx;
                y0 += sy;
            }
        }
    }

    // Фирменная толстая дуговая крутилка NoiseBrick 2.0 (bgArc)
    void drawBgArc(int cx, int cy, int radius, int thickness, float startDeg, float endDeg, uint32_t color) {
        if (endDeg < startDeg) return;
        float stepDeg = 1.8f;
        int rInner = radius - thickness;
        for (float deg = startDeg; deg <= endDeg; deg += stepDeg) {
            float rad = deg * (PI_F / 180.0f);
            float cs = std::cos(rad);
            float sn = std::sin(rad);
            for (int r = rInner; r <= radius; ++r) {
                int px = cx + static_cast<int>(std::round(cs * static_cast<float>(r)));
                int py = cy + static_cast<int>(std::round(sn * static_cast<float>(r)));
                putPixel(px, py, color);
            }
        }
    }

    // Отрисовка полной крутилки с заголовком, дугой, указателем и значением
    void drawKnob(int cx, int cy, int radius,
                  const char* label,
                  const char* valueStr,
                  float normVal,
                  bool bipolar,
                  bool selected,
                  uint32_t accentColor,
                  const ThemePalette& th) {
        normVal = clampf(normVal, 0.0f, 1.0f);

        // Подсветка рамки выбранной крутилки
        if (selected) {
            drawRect(cx - radius - 14, cy - radius - 15, (radius + 14) * 2, (radius + 17) * 2, accentColor);
        }

        // Углы дуги: от 135° (левый низ) до 405° (правый низ) = 270° хода
        constexpr float startDeg = 135.0f;
        constexpr float spanDeg  = 270.0f;
        constexpr float endDeg   = startDeg + spanDeg;

        // Фоновая трек-дуга
        drawBgArc(cx, cy, radius, 4, startDeg, endDeg, th.panelDark);

        // Активная цветная дуга
        float valDeg = startDeg + normVal * spanDeg;
        if (bipolar) {
            float centerDeg = startDeg + spanDeg * 0.5f;
            if (valDeg >= centerDeg) {
                drawBgArc(cx, cy, radius, 4, centerDeg, valDeg, accentColor);
            } else {
                drawBgArc(cx, cy, radius, 4, valDeg, centerDeg, accentColor);
            }
        } else {
            drawBgArc(cx, cy, radius, 4, startDeg, valDeg, accentColor);
        }

        // Стрелка-указатель от центра к ободу
        float rad = valDeg * (PI_F / 180.0f);
        int tipX = cx + static_cast<int>(std::round(std::cos(rad) * static_cast<float>(radius - 5)));
        int tipY = cy + static_cast<int>(std::round(std::sin(rad) * static_cast<float>(radius - 5)));
        drawLine(cx, cy, tipX, tipY, selected ? th.textMain : accentColor);

        // Подпись сверху и значение снизу
        drawTextCentered(cx, cy - radius - 11, label, 1, selected ? th.textMain : th.textDim);
        drawTextCentered(cx, cy + radius + 5, valueStr, 1, selected ? accentColor : th.textMain);
    }

    void drawChar(int x, int y, char c, int scale, uint32_t color) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - ('a' - 'A'));
        }
        int idx = static_cast<int>(c) - 32;
        if (idx < 0 || idx >= 64) idx = 0;

        for (int col = 0; col < 5; ++col) {
            uint8_t bits = FONT_5X7[idx][col];
            for (int row = 0; row < 7; ++row) {
                if ((bits >> row) & 1u) {
                    if (scale == 1) {
                        putPixel(x + col, y + row, color);
                    } else {
                        fillRect(x + col * scale, y + row * scale, scale, scale, color);
                    }
                }
            }
        }
    }

    void drawText(int x, int y, const char* str, int scale, uint32_t color) {
        int curX = x;
        for (const char* p = str; *p != '\0'; ++p) {
            drawChar(curX, y, *p, scale, color);
            curX += 6 * scale;
        }
    }

    void drawTextCentered(int cx, int y, const char* str, int scale, uint32_t color) {
        int len = static_cast<int>(std::strlen(str));
        int totalW = len * 6 * scale - scale;
        drawText(cx - totalW / 2, y, str, scale, color);
    }

    // ------------------------------------------------------------------------
    // 1. ВЕРХНЯЯ ПАНЕЛЬ (y: 0..34)
    // ------------------------------------------------------------------------
    void renderTopBar(const DrumPreset& preset, const UiState& ui, const ThemePalette& th) {
        fillRect(0, 0, SCREEN_WIDTH, 34, th.panel);
        fillRect(0, 34, SCREEN_WIDTH, 1, th.grid);

        uint32_t chCol = th.chAccent[ui.activeChannel];

        // Логотип проекта
        drawText(8, 7, "NOISEBRICK", 1, th.textMain);
        drawText(8, 19, "DRUM 4CH", 1, chCol);

        // Номер пресета P01..P100
        char pBuf[16];
        std::snprintf(pBuf, sizeof(pBuf), "P%02d%c", ui.presetIndex + 1, preset.isSaved ? '*' : ' ');
        fillRect(84, 6, 46, 22, th.panelDark);
        drawRect(84, 6, 46, 22, th.grid);
        drawText(90, 13, pBuf, 1, th.textMain);

        // Индикатор записи WAV
        if (ui.isRecording) {
            fillRect(138, 6, 42, 22, th.recActive);
            drawText(144, 13, "REC", 1, 0xFFFFFFFF);
        } else {
            fillRect(138, 6, 42, 22, th.panelDark);
            drawRect(138, 6, 42, 22, th.grid);
            drawText(144, 13, "WAV", 1, th.textDim);
        }

        // Крупно BPM
        char bpmBuf[24];
        std::snprintf(bpmBuf, sizeof(bpmBuf), "BPM:%3d", static_cast<int>(std::round(preset.bpm)));
        drawText(192, 10, bpmBuf, 2, th.textMain);

        // Крупно SWING
        char swgBuf[24];
        std::snprintf(swgBuf, sizeof(swgBuf), "SWG:%2d%%", static_cast<int>(std::round(preset.swing * 100.0f)));
        drawText(290, 10, swgBuf, 2, chCol);

        // Мини-осциллограф (x: 394..544, y: 4..30)
        constexpr int scopeX = 394;
        constexpr int scopeY = 4;
        constexpr int scopeW = 148;
        constexpr int scopeH = 26;
        fillRect(scopeX, scopeY, scopeW, scopeH, th.panelDark);
        drawRect(scopeX, scopeY, scopeW, scopeH, th.grid);

        int midY = scopeY + scopeH / 2;
        int prevX = scopeX + 2;
        int prevY = midY;
        for (int i = 0; i < SCOPE_SAMPLES; ++i) {
            int idx = (ui.scopeWriteIdx_ + i) % SCOPE_SAMPLES;
            float s = ui.scopeBuf[idx];
            int px = scopeX + 2 + (i * (scopeW - 4)) / (SCOPE_SAMPLES - 1);
            int py = midY - static_cast<int>(s * static_cast<float>(scopeH / 2 - 2));
            if (i > 0) {
                drawLine(prevX, prevY, px, py, chCol);
            }
            prevX = px;
            prevY = py;
        }

        // Загрузка CPU и уровень подсветки справа
        char cpuBuf[24];
        std::snprintf(cpuBuf, sizeof(cpuBuf), "CPU:%2d%%", static_cast<int>(std::round(ui.cpuLoad)));
        drawText(552, 7, cpuBuf, 1, (ui.cpuLoad > 80.0f) ? th.recActive : th.textMain);

        char blBuf[24];
        std::snprintf(blBuf, sizeof(blBuf), "BL:%3d%%", ui.backlightPct);
        drawText(552, 19, blBuf, 1, th.textDim);
    }

    // ------------------------------------------------------------------------
    // 2. ПАНЕЛЬ ВКЛАДОК КАНАЛОВ И МАСТЕР-РЕВЕРБЕРАЦИИ (y: 38..106)
    // ------------------------------------------------------------------------
    void renderChannelsAndReverbBar(const DrumPreset& preset,
                                    const DrumEngine& engine,
                                    const UiState& ui,
                                    const ThemePalette& th) {
        // Слева: 4 вкладки каналов (x: 6..358, y: 38..106)
        constexpr int tabW = 84;
        constexpr int tabH = 66;
        constexpr int tabGap = 4;

        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            int tx = 6 + ch * (tabW + tabGap);
            int ty = 39;
            bool isSelected = (ui.activeChannel == ch);
            uint32_t acc = th.chAccent[ch];
            const ChannelParams& cp = preset.channels[ch];

            fillRect(tx, ty, tabW, tabH, isSelected ? th.panel : th.panelDark);
            drawRect(tx, ty, tabW, tabH, isSelected ? acc : th.grid);
            if (isSelected) {
                fillRect(tx, ty, tabW, 3, acc);
            }

            // Имя канала [1:KICK] и источник синтеза
            drawText(tx + 6, ty + 8, CHANNEL_LABELS[ch], 1, isSelected ? th.textMain : th.textDim);
            drawText(tx + 6, ty + 20, SOURCE_NAMES[static_cast<int>(cp.source)], 1, acc);

            // Индикатор MUTE или полиметрической длины
            if (cp.muted) {
                fillRect(tx + 6, ty + 33, 42, 11, th.recActive);
                drawText(tx + 12, ty + 35, "MUTE", 1, 0xFFFFFFFF);
            } else {
                char lenBuf[16];
                std::snprintf(lenBuf, sizeof(lenBuf), "LEN:%02d", cp.length);
                drawText(tx + 6, ty + 35, lenBuf, 1, th.textDim);
            }

            // Визуальный VU-бар триггера канала внизу вкладки
            float trig = engine.getTriggerLevel(ch);
            int barW = static_cast<int>(trig * static_cast<float>(tabW - 12));
            fillRect(tx + 6, ty + 52, tabW - 12, 6, th.bg);
            if (barW > 0) {
                fillRect(tx + 6, ty + 52, barW, 6, acc);
            }
        }

        // Справа: Панель общей реверберации (x: 362..634, y: 39..105)
        constexpr int revX = 362;
        constexpr int revY = 39;
        constexpr int revW = 272;
        constexpr int revH = 66;
        fillRect(revX, revY, revW, revH, th.panel);
        drawRect(revX, revY, revW, revH, th.grid);

        const MasterReverbParams& rv = preset.reverb;
        char vMix[12], vSize[12], vFlt[12];
        std::snprintf(vMix, sizeof(vMix), "%d%%", static_cast<int>(std::round(rv.mix * 100.0f)));
        std::snprintf(vSize, sizeof(vSize), "%d%%", static_cast<int>(std::round(rv.size * 100.0f)));
        std::snprintf(vFlt, sizeof(vFlt), "%d%%", static_cast<int>(std::round(rv.cutoff * 100.0f)));

        float fltModeNorm = static_cast<float>(rv.fltMode) / static_cast<float>(static_cast<int>(FilterMode::COUNT) - 1);

        drawKnob(revX + 35,  revY + 34, 15, "REV MIX",  vMix,  rv.mix,    false, false, th.revAccent, th);
        drawKnob(revX + 102, revY + 34, 15, "REV SIZE", vSize, rv.size,   false, false, th.revAccent, th);
        drawKnob(revX + 169, revY + 34, 15, "REV FLT",  vFlt,  rv.cutoff, false, false, th.revAccent, th);
        drawKnob(revX + 236, revY + 34, 15, "FLT MODE", FILTER_NAMES[static_cast<int>(rv.fltMode)], fltModeNorm, false, false, th.revAccent, th);
    }

    // ------------------------------------------------------------------------
    // 3. ЦЕНТРАЛЬНАЯ ЗОНА: ОБЗОР ПОЛИМЕТРИИ И СЕТКА 16 ШАГОВ (y: 112..210)
    // ------------------------------------------------------------------------
    void renderSequencerZone(const DrumPreset& preset,
                             const DrumSequencer& seq,
                             const UiState& ui,
                             const ThemePalette& th) {
        constexpr int zoneX = 6;
        constexpr int zoneY = 111;
        constexpr int zoneW = 628;
        constexpr int zoneH = 100;

        bool seqFocused = (ui.focus == FocusArea::SEQUENCER);
        uint32_t activeAcc = th.chAccent[ui.activeChannel];

        fillRect(zoneX, zoneY, zoneW, zoneH, th.panel);
        drawRect(zoneX, zoneY, zoneW, zoneH, seqFocused ? activeAcc : th.grid);

        // Верхняя часть (y: 115..143): 4 тонкие обзорные полиметрические полоски всех каналов
        constexpr int stripStartX = 14;
        constexpr int stripW = 612;
        constexpr int cellStepW = stripW / MAX_STEPS; // 38 px на шаг

        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            int sy = 115 + ch * 7;
            const ChannelParams& cp = preset.channels[ch];
            int playStep = seq.getCurrentStep(ch);
            uint32_t cAcc = th.chAccent[ch];

            for (int s = 0; s < MAX_STEPS; ++s) {
                int sx = stripStartX + s * cellStepW;
                if (s >= cp.length) {
                    // Шаги за пределами полиметрической длины дорожки
                    fillRect(sx + 1, sy, cellStepW - 3, 5, th.bg);
                } else if (s == playStep && seq.isPlaying()) {
                    fillRect(sx + 1, sy, cellStepW - 3, 5, th.textMain);
                } else if (cp.steps[s].active) {
                    fillRect(sx + 1, sy, cellStepW - 3, 5, cp.muted ? th.textDim : cAcc);
                } else {
                    fillRect(sx + 1, sy, cellStepW - 3, 5, th.panelDark);
                }
            }
        }

        // Нижняя часть (y: 147..206): крупная сетка из 16 шагов активного канала
        const ChannelParams& curCh = preset.channels[ui.activeChannel];
        int playHead = seq.getCurrentStep(ui.activeChannel);

        for (int s = 0; s < MAX_STEPS; ++s) {
            int bx = stripStartX + s * cellStepW;
            int by = 147;
            int bw = cellStepW - 3;
            int bh = 58;

            const StepData& st = curCh.steps[s];
            bool inRange = (s < curCh.length);
            bool isCursor = (ui.selectedStep == s);
            bool isPlayingNow = (s == playHead && seq.isPlaying());

            // Фон ячейки шага
            uint32_t bgCol = inRange ? th.panelDark : th.bg;
            if (st.active && inRange) {
                bgCol = st.accent ? activeAcc : th.grid;
            }
            fillRect(bx, by, bw, bh, bgCol);

            // Индикатор бегущей головки воспроизведения сверху ячейки
            if (isPlayingNow && inRange) {
                fillRect(bx, by, bw, 4, th.textMain);
            }

            // Рамка курсора выбранного шага
            if (isCursor) {
                drawRect(bx, by, bw, bh, seqFocused ? th.textMain : activeAcc);
                if (seqFocused) {
                    drawRect(bx + 1, by + 1, bw - 2, bh - 2, th.textMain);
                }
            } else {
                drawRect(bx, by, bw, bh, inRange ? th.grid : th.panelDark);
            }

            // Номер шага (01..16)
            char numBuf[4];
            std::snprintf(numBuf, sizeof(numBuf), "%02d", s + 1);
            uint32_t txtCol = (st.active && st.accent && inRange) ? th.bg : (inRange ? th.textMain : th.textDim);
            drawText(bx + 4, by + 7, numBuf, 1, txtCol);

            // Маркеры атрибутов шага:
            // Вероятность (100% / 75% / 50% / MUTE)
            if (st.active && inRange) {
                const char* pShort = "100";
                if (st.prob == StepProb::PROB_75) pShort = "75%";
                else if (st.prob == StepProb::PROB_50) pShort = "50%";
                else if (st.prob == StepProb::PROB_MUTE) pShort = "MUT";
                drawText(bx + 4, by + 19, pShort, 1, txtCol);
            }

            // Флаг буферного реверса шага ("R")
            if (st.tapeReverse || (st.plock.hasReverse && st.plock.tapeReverse)) {
                fillRect(bx + 4, by + 31, 11, 10, th.pLockFlag);
                drawText(bx + 7, by + 32, "R", 1, th.bg);
            }

            // Флаг ратчета шага ("x2".."x8")
            if (st.ratchet != RatchetMode::R_X1) {
                drawText(bx + 18, by + 32, RATCHET_NAMES[static_cast<int>(st.ratchet)], 1, txtCol);
            }

            // Маркер наличия P-Lock ("P") в правом нижнем углу шага
            if (st.plock.hasPitch || st.plock.hasCutoff || st.plock.hasReverse) {
                fillRect(bx + bw - 13, by + bh - 13, 10, 10, th.pLockFlag);
                drawText(bx + bw - 10, by + bh - 12, "P", 1, th.bg);
            }
        }
    }

    // ------------------------------------------------------------------------
    // 4. НИЖНЯЯ ЗОНА: 2 РЯДА ПО 4 ДУГОВЫЕ КРУТИЛКИ (y: 216..452)
    // ------------------------------------------------------------------------
    void renderKnobsZone(const DrumPreset& preset, const UiState& ui, const ThemePalette& th) {
        constexpr int zoneX = 6;
        constexpr int zoneY = 216;
        constexpr int zoneW = 628;
        constexpr int zoneH = 236;

        bool knobsFocused = (ui.focus == FocusArea::KNOBS);
        uint32_t acc = th.chAccent[ui.activeChannel];
        const ChannelParams& cp = preset.channels[ui.activeChannel];

        fillRect(zoneX, zoneY, zoneW, zoneH, th.panel);
        drawRect(zoneX, zoneY, zoneW, zoneH, knobsFocused ? acc : th.grid);

        // Заголовок активной страницы крутилок
        if (ui.activePage == 0) {
            drawText(16, 222, "PAGE 1/2 : SYNTH & DESTROY", 1, acc);
        } else {
            drawText(16, 222, "PAGE 2/2 : RHYTHM, CHAOS & SPACE", 1, acc);
        }

        // Индикатор шкалы канала справа в заголовке крутилок
        char scBuf[32];
        std::snprintf(scBuf, sizeof(scBuf), "SCALE:%s", SCALES[cp.scaleIndex % NUM_SCALES].name);
        drawText(510, 222, scBuf, 1, th.textDim);

        // Координаты центров 8 крутилок (2 ряда по 4)
        constexpr int colX[4] = { 92, 244, 396, 548 };
        constexpr int rowY[2] = { 284, 394 };
        constexpr int knobR   = 28;

        if (ui.activePage == 0) {
            // --- PAGE 0: SRC, PITCH, SHAPE, DECAY / DIST, DRIVE, CUTOFF, RES/FLT ---
            char vPitch[16], vShape[16], vDecay[16], vDrive[16], vCut[16], vRes[16];
            std::snprintf(vPitch, sizeof(vPitch), "%.1f", cp.pitch);
            std::snprintf(vShape, sizeof(vShape), "%+d%%", static_cast<int>(std::round(cp.shape * 100.0f)));
            std::snprintf(vDecay, sizeof(vDecay), "%d%%", static_cast<int>(std::round(cp.decay * 100.0f)));
            std::snprintf(vDrive, sizeof(vDrive), "%d%%", static_cast<int>(std::round(cp.drive * 100.0f)));
            std::snprintf(vCut,   sizeof(vCut),   "%d%%", static_cast<int>(std::round(cp.cutoff * 100.0f)));
            std::snprintf(vRes,   sizeof(vRes),   "%s %d%%", FILTER_NAMES[static_cast<int>(cp.fltMode)], static_cast<int>(std::round(cp.resonance * 100.0f)));

            float nSrc   = static_cast<float>(cp.source) / static_cast<float>(static_cast<int>(SynthSource::COUNT) - 1);
            float nPitch = (cp.pitch - 12.0f) / (96.0f - 12.0f);
            float nShape = (cp.shape + 1.0f) * 0.5f;
            float nDist  = static_cast<float>(cp.distMode) / static_cast<float>(static_cast<int>(DistMode::COUNT) - 1);

            drawKnob(colX[0], rowY[0], knobR, "SRC",     SOURCE_NAMES[static_cast<int>(cp.source)], nSrc,   false, knobsFocused && ui.selectedKnob == 0, acc, th);
            drawKnob(colX[1], rowY[0], knobR, "PITCH",   vPitch, nPitch, false, knobsFocused && ui.selectedKnob == 1, acc, th);
            drawKnob(colX[2], rowY[0], knobR, "SHAPE",   vShape, nShape, true,  knobsFocused && ui.selectedKnob == 2, acc, th);
            drawKnob(colX[3], rowY[0], knobR, "DECAY",   vDecay, cp.decay, false, knobsFocused && ui.selectedKnob == 3, acc, th);

            drawKnob(colX[0], rowY[1], knobR, "DIST",    DIST_NAMES[static_cast<int>(cp.distMode)], nDist, false, knobsFocused && ui.selectedKnob == 4, acc, th);
            drawKnob(colX[1], rowY[1], knobR, "DRIVE",   vDrive, cp.drive,     false, knobsFocused && ui.selectedKnob == 5, acc, th);
            drawKnob(colX[2], rowY[1], knobR, "CUTOFF",  vCut,   cp.cutoff,    false, knobsFocused && ui.selectedKnob == 6, acc, th);
            drawKnob(colX[3], rowY[1], knobR, "RES/FLT", vRes,   cp.resonance, false, knobsFocused && ui.selectedKnob == 7, acc, th);
        } else {
            // --- PAGE 1: LEN, ALGO, RATCHET, REV.STEP / PERLIN, REV SND, PAN, VOL ---
            char vLen[16], vRevSt[16], vPerl[16], vRevSnd[16], vPan[16], vVol[16];
            std::snprintf(vLen,    sizeof(vLen),    "%d",   cp.length);
            std::snprintf(vRevSt,  sizeof(vRevSt),  "%d%%", static_cast<int>(std::round(cp.revStepProb * 100.0f)));
            std::snprintf(vPerl,   sizeof(vPerl),   "%d%%", static_cast<int>(std::round(cp.perlinAmt * 100.0f)));
            std::snprintf(vRevSnd, sizeof(vRevSnd), "%d%%", static_cast<int>(std::round(cp.revSend * 100.0f)));
            std::snprintf(vPan,    sizeof(vPan),    "%+d",  static_cast<int>(std::round(cp.pan * 100.0f)));
            std::snprintf(vVol,    sizeof(vVol),    "%d%%", static_cast<int>(std::round(cp.volume * 100.0f)));

            float nLen   = static_cast<float>(cp.length - 1) / static_cast<float>(MAX_STEPS - 1);
            float nAlgo  = static_cast<float>(cp.algo) / static_cast<float>(static_cast<int>(RhythmAlgo::COUNT) - 1);
            float nRatch = static_cast<float>(cp.ratchet) / static_cast<float>(static_cast<int>(RatchetMode::COUNT) - 1);
            float nPan   = (cp.pan + 1.0f) * 0.5f;

            drawKnob(colX[0], rowY[0], knobR, "LEN",      vLen, nLen, false, knobsFocused && ui.selectedKnob == 0, acc, th);
            drawKnob(colX[1], rowY[0], knobR, "ALGO",     ALGO_NAMES[static_cast<int>(cp.algo)], nAlgo, false, knobsFocused && ui.selectedKnob == 1, acc, th);
            drawKnob(colX[2], rowY[0], knobR, "RATCHET",  RATCHET_NAMES[static_cast<int>(cp.ratchet)], nRatch, false, knobsFocused && ui.selectedKnob == 2, acc, th);
            drawKnob(colX[3], rowY[0], knobR, "REV.STEP", vRevSt, cp.revStepProb, false, knobsFocused && ui.selectedKnob == 3, acc, th);

            drawKnob(colX[0], rowY[1], knobR, "PERLIN",   vPerl,   cp.perlinAmt, false, knobsFocused && ui.selectedKnob == 4, acc, th);
            drawKnob(colX[1], rowY[1], knobR, "REV SND",  vRevSnd, cp.revSend,   false, knobsFocused && ui.selectedKnob == 5, acc, th);
            drawKnob(colX[2], rowY[1], knobR, "PAN",      vPan,    nPan,         true,  knobsFocused && ui.selectedKnob == 6, acc, th);
            drawKnob(colX[3], rowY[1], knobR, "VOL",      vVol,    cp.volume,    false, knobsFocused && ui.selectedKnob == 7, acc, th);
        }
    }

    // ------------------------------------------------------------------------
    // 5. ФУТЕР С ПОДСКАЗКАМИ И СТАТУСОМ (y: 456..479)
    // ------------------------------------------------------------------------
    void renderFooter(const DrumSequencer& seq, UiState& ui, const ThemePalette& th) {
        fillRect(0, 456, SCREEN_WIDTH, 24, th.panel);
        fillRect(0, 456, SCREEN_WIDTH, 1, th.grid);

        if (seq.isLiveHoldActive()) {
            fillRect(6, 459, 628, 18, th.recActive);
            drawTextCentered(SCREEN_WIDTH / 2, 464, "LIVE CHAOS HOLD ACTIVE (RELEASE L1+R1 TO RESTORE)", 1, 0xFFFFFFFF);
            return;
        }

        if (ui.toastTimerFrames > 0) {
            --ui.toastTimerFrames;
            drawText(10, 464, ui.statusToast, 1, th.pLockFlag);
            return;
        }

        if (ui.focus == FocusArea::SEQUENCER) {
            drawText(8, 464, "[A]STEP [B]ACC [B+L2/R2]PLOCK [L2/R2]PROB [Y]PAGE [SEL+Y/A/B]RND", 1, th.textDim);
        } else {
            drawText(8, 464, "[L2/R2]EDIT [B+L2/R2]FINE [X]MUTE [Y]PAGE [L1+R1]HOLD [SEL+X]REC", 1, th.textDim);
        }
    }

    // ------------------------------------------------------------------------
    // 6. МОДАЛЬНОЕ МЕНЮ ПО КНОПКЕ MENU (ТЕМА И ПРЕСЕТЫ P01..P100)
    // ------------------------------------------------------------------------
    void renderMenuModal(const DrumPreset& preset, const UiState& ui, const ThemePalette& th) {
        constexpr int mw = 340;
        constexpr int mh = 180;
        constexpr int mx = (SCREEN_WIDTH - mw) / 2;
        constexpr int my = (SCREEN_HEIGHT - mh) / 2;

        fillRect(mx, my, mw, mh, th.panel);
        drawRect(mx, my, mw, mh, th.chAccent[ui.activeChannel]);
        drawRect(mx + 2, my + 2, mw - 4, mh - 4, th.grid);

        drawTextCentered(SCREEN_WIDTH / 2, my + 12, "NOISEBRICK DRUM - SYSTEM MENU", 1, th.textMain);
        fillRect(mx + 12, my + 26, mw - 24, 1, th.grid);

        char line0[48], line1[48];
        std::snprintf(line0, sizeof(line0), "THEME       : %s", th.name);
        std::snprintf(line1, sizeof(line1), "PRESET SLOT : P%02d %s", ui.presetIndex + 1, preset.isSaved ? "[SAVED]" : "[EMPTY]");

        const char* items[5] = {
            line0,
            line1,
            "SAVE PRESET TO DISK",
            "LOAD PRESET FROM DISK",
            "INIT DEFAULT PATTERN"
        };

        for (int i = 0; i < 5; ++i) {
            int iy = my + 38 + i * 22;
            bool sel = (ui.menuCursor == i);
            if (sel) {
                fillRect(mx + 16, iy - 3, mw - 32, 16, th.chAccent[ui.activeChannel]);
            }
            drawText(mx + 24, iy, items[i], 1, sel ? th.bg : th.textMain);
        }

        drawTextCentered(SCREEN_WIDTH / 2, my + mh - 18, "[UP/DN]SELECT  [L/R/A]APPLY  [MENU/B]CLOSE", 1, th.textDim);
    }
};

} // namespace nb
