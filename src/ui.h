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
// СОСТОЯНИЕ ИНТЕРФЕЙСА, НАВИГАЦИИ И СИСТЕМНОГО МЕНЮ
// ============================================================================
struct UiState {
    int activeChannel     = 0;                    // 0..3
    int activePage        = 0;                    // 0 = SYNTH & DESTROY, 1 = RHYTHM & SPACE
    FocusZone focus       = FocusZone::SEQUENCER; // Текущий ярус фокуса
    int selectedRevKnob   = 0;                    // 0..3 (ярус REVERB_KNOBS)
    int selectedStep      = 0;                    // 0..15 (ярус SEQUENCER)
    int selectedTab       = 0;                    // 0..1 (ярус PAGE_TABS)
    int selectedKnob      = 0;                    // 0..7 (ярус SYNTH_KNOBS)
    int themeIndex        = 0;                    // 0 = ORION N5, 1 = MONO CHARCOAL

    // Управление пресетами P01..P100
    int presetIndex       = 0;
    int menuSlotCursor    = 0;
    std::array<bool, MAX_PRESETS> slotHasFile{};
    bool overwriteConfirm = false;

    // Основное всплывающее меню (10 пунктов)
    static constexpr int MENU_ITEM_COUNT = 10;
    bool menuOpen         = false;
    int menuCursor        = 0;

    bool isRecording      = false;
    char currentWavName[40]{};
    float cpuLoad         = 0.0f;
    int backlightPct      = 80;

    // Кольцевой буфер мини-осциллографа
    std::array<float, SCOPE_SAMPLES> scopeBuf{};
    int scopeWriteIdx_    = 0;

    // Всплывающее мятное уведомление в футере
    char statusToast[64]{};
    int toastTimerFrames  = 0;
    bool toastIsWarning   = false;

    void showToast(const char* msg, int frames = 120, bool warning = false) {
        std::snprintf(statusToast, sizeof(statusToast), "%s", msg);
        toastTimerFrames = frames;
        toastIsWarning = warning;
    }

    void pushScopeSample(float s) {
        scopeBuf[scopeWriteIdx_] = clampf(s, -1.0f, 1.0f);
        scopeWriteIdx_ = (scopeWriteIdx_ + 1) % SCOPE_SAMPLES;
    }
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
    void render(uint32_t* pixels,
                int pitchPixels,
                const DrumPreset& preset,
                const DrumEngine& engine,
                const DrumSequencer& seq,
                UiState& ui) {
        pixels_ = pixels;
        pitch_ = pitchPixels;
        const ThemePalette& th = THEMES[ui.themeIndex % NUM_THEMES];

        // 1. Матово-черный основной фон (#0E0F11)
        fillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, th.bg);

        // 2. Верхняя панель (y: 0..34)
        renderTopBar(preset, ui, th);

        // 3. Ярус 1: Вкладки каналов и блок реверберации (y: 38..106)
        renderChannelsAndReverbBar(preset, engine, ui, th);

        // 4. Ярус 2: 4 обзорных трека + сетка 16 шагов секвенсора (y: 111..208)
        renderSequencerZone(preset, seq, ui, th);

        // 5. Ярусы 3 и 4: Визуальные вкладки страниц + селекторы и компактные крутилки (y: 213..452)
        renderKnobsZone(preset, ui, th);

        // 6. Модальное окно основного меню (если открыто)
        if (ui.menuOpen) {
            renderMenuModal(preset, ui, th);
        }

        // 7. Футер по центру + мятные всплывающие уведомления (y: 456..479)
        renderFooter(seq, ui, th);

#ifdef TARGET_RG35XX_OG
        for (int y = 0; y < SCREEN_HEIGHT / 2; ++y) {
            uint32_t* topRow = pixels_ + y * pitch_;
            uint32_t* botRow = pixels_ + (SCREEN_HEIGHT - 1 - y) * pitch_;
            for (int x = 0; x < SCREEN_WIDTH; ++x) {
                std::swap(topRow[x], botRow[SCREEN_WIDTH - 1 - x]);
            }
        }
#endif
    }

private:
    uint32_t* pixels_ = nullptr;
    int pitch_ = SCREEN_WIDTH;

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

    // Компактная дуговая крутилка (фон не меняется, при выделении — белая обводка и белый текст)
    void drawKnob(int cx, int cy, int radius,
                  int boxHalfW, int boxTopPad, int boxBotPad,
                  const char* label,
                  const char* valueStr,
                  float normVal,
                  bool bipolar,
                  bool selected,
                  const ThemePalette& th) {
        normVal = clampf(normVal, 0.0f, 1.0f);

        int bx = cx - boxHalfW;
        int by = cy - radius - boxTopPad;
        int bw = boxHalfW * 2;
        int bh = radius * 2 + boxTopPad + boxBotPad;

        if (selected) {
            drawRect(bx, by, bw, bh, th.textMain);
        }

        constexpr float startDeg = 135.0f;
        constexpr float spanDeg  = 270.0f;
        constexpr float endDeg   = startDeg + spanDeg;

        // Фоновая трек-дуга
        drawBgArc(cx, cy, radius, 3, startDeg, endDeg, th.grid);

        // Активная дуга (оранжевая)
        float valDeg = startDeg + normVal * spanDeg;
        uint32_t arcCol = selected ? th.accentOrange : th.accentAmber;
        if (bipolar) {
            float centerDeg = startDeg + spanDeg * 0.5f;
            if (valDeg >= centerDeg) {
                drawBgArc(cx, cy, radius, 3, centerDeg, valDeg, arcCol);
            } else {
                drawBgArc(cx, cy, radius, 3, valDeg, centerDeg, arcCol);
            }
        } else {
            drawBgArc(cx, cy, radius, 3, startDeg, valDeg, arcCol);
        }

        // Указатель от центра к ободу
        float rad = valDeg * (PI_F / 180.0f);
        int tipX = cx + static_cast<int>(std::round(std::cos(rad) * static_cast<float>(radius - 4)));
        int tipY = cy + static_cast<int>(std::round(std::sin(rad) * static_cast<float>(radius - 4)));
        drawLine(cx, cy, tipX, tipY, selected ? th.textMain : th.accentOrange);

        // Заголовок сверху и значение снизу
        drawTextCentered(cx, cy - radius - 14, label, 1, selected ? th.textMain : th.textDim);
        drawTextCentered(cx, cy + radius + 7, valueStr, 1, selected ? th.textMain : th.textDim);
    }

    // Окошко-селектор дискретных значений в стиле VOIDMATH (как SOURCE / CHORD / FLT_TYP)
    void drawSelectorBox(int cx, int cy, int radius,
                         int boxHalfW, int boxTopPad, int boxBotPad,
                         int innerW, int innerH,
                         const char* label,
                         const char* valueStr,
                         const char* subHint,
                         bool selected,
                         const ThemePalette& th) {
        int bx = cx - boxHalfW;
        int by = cy - radius - boxTopPad;
        int bw = boxHalfW * 2;
        int bh = radius * 2 + boxTopPad + boxBotPad;

        // Внешняя белая обводка при выделении курсором (без смены фона ячейки)
        if (selected) {
            drawRect(bx, by, bw, bh, th.textMain);
        }

        // Заголовок сверху
        drawTextCentered(cx, cy - radius - 14, label, 1, selected ? th.textMain : th.textDim);

        // Внутренний прямоугольник селектора с оранжевым текстом по центру
        int ix = cx - innerW / 2;
        int iy = cy - innerH / 2;
        fillRect(ix, iy, innerW, innerH, th.panelDark);
        drawRect(ix, iy, innerW, innerH, selected ? th.borderLight : th.grid);
        drawTextCentered(cx, iy + (innerH - 7) / 2, valueStr, 1, th.accentOrange);

        // Подсказка снизу (L1 / R1)
        drawTextCentered(cx, cy + radius + 7, subHint, 1, selected ? th.textMain : th.textDim);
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
        if (len == 0) return;
        int totalW = len * 6 * scale - scale;
        drawText(cx - totalW / 2, y, str, scale, color);
    }

    // ------------------------------------------------------------------------
    // 1. ВЕРХНЯЯ ПАНЕЛЬ (y: 0..34)
    // ------------------------------------------------------------------------
    void renderTopBar(const DrumPreset& preset, const UiState& ui, const ThemePalette& th) {
        fillRect(0, 0, SCREEN_WIDTH, 34, th.panel);
        fillRect(0, 34, SCREEN_WIDTH, 1, th.grid);

        drawText(8, 7, "NOISEBRICK", 1, th.textMain);
        drawText(8, 19, "DRUM 4CH", 1, th.textDim);

        char pBuf[24];
        bool saved = ui.slotHasFile[ui.presetIndex];
        if (!saved && ui.presetIndex < NUM_FACTORY_PRESETS) {
            std::snprintf(pBuf, sizeof(pBuf), "P%02d:%s", ui.presetIndex + 1, FACTORY_PRESET_NAMES[ui.presetIndex]);
        } else {
            std::snprintf(pBuf, sizeof(pBuf), "P%02d%c", ui.presetIndex + 1, saved ? '*' : ' ');
        }
        fillRect(76, 6, 74, 22, th.panelDark);
        drawRect(76, 6, 74, 22, th.grid);
        drawTextCentered(113, 13, pBuf, 1, saved ? th.mintAccent : th.accentOrange);

        if (ui.isRecording) {
            fillRect(156, 6, 36, 22, th.panelDark);
            drawRect(156, 6, 36, 22, th.recActive);
            drawTextCentered(174, 13, "REC", 1, th.recActive);
        } else {
            fillRect(156, 6, 36, 22, th.panelDark);
            drawRect(156, 6, 36, 22, th.grid);
            drawTextCentered(174, 13, "WAV", 1, th.textDim);
        }

        char bpmBuf[24];
        std::snprintf(bpmBuf, sizeof(bpmBuf), "BPM:%3d", static_cast<int>(std::round(preset.bpm)));
        drawText(202, 10, bpmBuf, 2, th.textMain);

        char swgBuf[24];
        std::snprintf(swgBuf, sizeof(swgBuf), "SWG:%2d%%", static_cast<int>(std::round(preset.swing * 100.0f)));
        drawText(298, 10, swgBuf, 2, th.accentOrange);

        constexpr int scopeX = 400;
        constexpr int scopeY = 4;
        constexpr int scopeW = 142;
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
                drawLine(prevX, prevY, px, py, th.accentOrange);
            }
            prevX = px;
            prevY = py;
        }

        char cpuBuf[24];
        std::snprintf(cpuBuf, sizeof(cpuBuf), "CPU:%2d%%", static_cast<int>(std::round(ui.cpuLoad)));
        drawText(552, 7, cpuBuf, 1, (ui.cpuLoad > 80.0f) ? th.recActive : th.textMain);

        char blBuf[24];
        std::snprintf(blBuf, sizeof(blBuf), "BL:%3d%%", ui.backlightPct);
        drawText(552, 19, blBuf, 1, th.textDim);
    }

    // ------------------------------------------------------------------------
    // 2. ЯРУС 1: ВКЛАДКИ КАНАЛОВ И БЛОК РЕВЕРБЕРАЦИИ (y: 38..106)
    // ------------------------------------------------------------------------
    void renderChannelsAndReverbBar(const DrumPreset& preset,
                                    const DrumEngine& engine,
                                    const UiState& ui,
                                    const ThemePalette& th) {
        constexpr int tabW = 84;
        constexpr int tabH = 66;
        constexpr int tabGap = 4;

        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            int tx = 6 + ch * (tabW + tabGap);
            int ty = 39;
            bool isSelected = (ui.activeChannel == ch);
            const ChannelParams& cp = preset.channels[ch];

            fillRect(tx, ty, tabW, tabH, isSelected ? th.panelDark : th.panel);
            drawRect(tx, ty, tabW, tabH, isSelected ? th.mintAccent : th.grid);

            drawText(tx + 6, ty + 8, CHANNEL_LABELS[ch], 1, isSelected ? th.mintAccent : th.textDim);
            drawText(tx + 6, ty + 20, SOURCE_NAMES[static_cast<int>(cp.source)], 1, isSelected ? th.textMain : th.textDim);

            if (cp.muted) {
                fillRect(tx + 6, ty + 33, 42, 11, th.panelDark);
                drawRect(tx + 6, ty + 33, 42, 11, th.recActive);
                drawText(tx + 12, ty + 35, "MUTE", 1, th.recActive);
            } else {
                char lenBuf[16];
                std::snprintf(lenBuf, sizeof(lenBuf), "LEN:%02d", cp.length);
                drawText(tx + 6, ty + 35, lenBuf, 1, th.textDim);
            }

            float trig = engine.getTriggerLevel(ch);
            int barW = static_cast<int>(trig * static_cast<float>(tabW - 12));
            fillRect(tx + 6, ty + 52, tabW - 12, 6, th.bg);
            drawRect(tx + 6, ty + 52, tabW - 12, 6, th.grid);
            if (barW > 2) {
                fillRect(tx + 7, ty + 53, barW - 2, 4, isSelected ? th.mintAccent : th.accentOrange);
            }
        }

        // Справа: Ярус 1 — Блок реверберации (3 компактных крутилки + 1 окошко-селектор FLT MODE)
        constexpr int revX = 362;
        constexpr int revY = 39;
        constexpr int revW = 272;
        constexpr int revH = 66;
        bool revFocused = (ui.focus == FocusZone::REVERB_KNOBS);

        fillRect(revX, revY, revW, revH, th.panel);
        drawRect(revX, revY, revW, revH, revFocused ? th.borderLight : th.grid);

        const MasterReverbParams& rv = preset.reverb;
        char vMix[12], vSize[12], vFlt[12];
        std::snprintf(vMix, sizeof(vMix), "%d%%", static_cast<int>(std::round(rv.mix * 100.0f)));
        std::snprintf(vSize, sizeof(vSize), "%d%%", static_cast<int>(std::round(rv.size * 100.0f)));
        std::snprintf(vFlt, sizeof(vFlt), "%d%%", static_cast<int>(std::round(rv.cutoff * 100.0f)));

        constexpr int rCols[4] = { revX + 35, revX + 102, revX + 169, revX + 236 };
        drawKnob(rCols[0], revY + 34, 13, 30, 17, 17, "REV MIX",  vMix,  rv.mix,    false, revFocused && ui.selectedRevKnob == 0, th);
        drawKnob(rCols[1], revY + 34, 13, 30, 17, 17, "REV SIZE", vSize, rv.size,   false, revFocused && ui.selectedRevKnob == 1, th);
        drawKnob(rCols[2], revY + 34, 13, 30, 17, 17, "REV FLT",  vFlt,  rv.cutoff, false, revFocused && ui.selectedRevKnob == 2, th);
        drawSelectorBox(rCols[3], revY + 34, 13, 30, 17, 17, 46, 18, "FLT MODE",
                        FILTER_NAMES[static_cast<int>(rv.fltMode)], "L1/R1",
                        revFocused && ui.selectedRevKnob == 3, th);
    }

    // ------------------------------------------------------------------------
    // 3. ЯРУС 2: ОБЗОР ПОЛИМЕТРИИ И СЕТКА 16 ШАГОВ СЕКВЕНСОРА (y: 111..208)
    // ------------------------------------------------------------------------
    void renderSequencerZone(const DrumPreset& preset,
                             const DrumSequencer& seq,
                             const UiState& ui,
                             const ThemePalette& th) {
        constexpr int zoneX = 6;
        constexpr int zoneY = 111;
        constexpr int zoneW = 628;
        constexpr int zoneH = 97;

        bool seqFocused = (ui.focus == FocusZone::SEQUENCER);

        fillRect(zoneX, zoneY, zoneW, zoneH, th.panel);
        drawRect(zoneX, zoneY, zoneW, zoneH, seqFocused ? th.borderLight : th.grid);

        constexpr int stripStartX = 14;
        constexpr int stripW = 612;
        constexpr int cellStepW = stripW / MAX_STEPS;

        // Верхняя часть: 4 обзорные полоски полиметрии
        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            int sy = 115 + ch * 7;
            const ChannelParams& cp = preset.channels[ch];
            int playStep = seq.getCurrentStep(ch);

            for (int s = 0; s < MAX_STEPS; ++s) {
                int sx = stripStartX + s * cellStepW;
                if (s >= cp.length) {
                    fillRect(sx + 1, sy, cellStepW - 3, 5, th.bg);
                } else if (s == playStep && seq.isPlaying()) {
                    fillRect(sx + 1, sy, cellStepW - 3, 5, th.mintAccent);
                } else if (cp.steps[s].active) {
                    fillRect(sx + 1, sy, cellStepW - 3, 5, cp.muted ? th.textDim : (cp.steps[s].accent ? th.textMain : th.borderLight));
                } else {
                    fillRect(sx + 1, sy, cellStepW - 3, 5, th.panelDark);
                }
            }
        }

        // Нижняя часть: 16 шагов активного канала
        // Обычная нота — серый (th.grid), акцентная — светло-серый (th.borderLight)
        // Невыделенные ноты имеют одинаковую серую обводку (th.grid), выделенная курсором — белая обводка (th.textMain)
        const ChannelParams& curCh = preset.channels[ui.activeChannel];
        int playHead = seq.getCurrentStep(ui.activeChannel);

        for (int s = 0; s < MAX_STEPS; ++s) {
            int bx = stripStartX + s * cellStepW;
            int by = 146;
            int bw = cellStepW - 3;
            int bh = 56;

            const StepData& st = curCh.steps[s];
            bool inRange = (s < curCh.length);
            bool isCursor = (ui.selectedStep == s);
            bool isPlayingNow = (s == playHead && seq.isPlaying());

            uint32_t cellBg = th.bg;
            if (inRange) {
                if (st.active) {
                    cellBg = st.accent ? th.borderLight : th.grid;
                } else {
                    cellBg = th.panelDark;
                }
            }
            fillRect(bx, by, bw, bh, cellBg);

            // Полоска бегущей головки воспроизведения сверху
            if (isPlayingNow && inRange) {
                fillRect(bx + 1, by + 1, bw - 2, 3, th.mintAccent);
            }

            // Одинаковая серая обводка у всех невыделенных нот, белая обводка у курсора
            uint32_t borderCol = (isCursor && seqFocused) ? th.textMain : th.grid;
            drawRect(bx, by, bw, bh, borderCol);

            // Контрастный цвет шрифта на простой и акцентной ноте
            uint32_t textCol = th.textDim;
            if (inRange && st.active) {
                textCol = st.accent ? th.bg : th.textMain;
            }

            // Номер шага
            char numBuf[4];
            std::snprintf(numBuf, sizeof(numBuf), "%02d", s + 1);
            drawText(bx + 4, by + 7, numBuf, 1, textCol);

            // Вероятность
            if (st.active && inRange) {
                const char* pShort = "100";
                if (st.prob == StepProb::PROB_75) pShort = "75%";
                else if (st.prob == StepProb::PROB_50) pShort = "50%";
                else if (st.prob == StepProb::PROB_MUTE) pShort = "MUT";
                drawText(bx + 4, by + 19, pShort, 1, textCol);
            }

            // Маркер реверса "R"
            if (st.tapeReverse || (st.plock.hasReverse && st.plock.tapeReverse)) {
                fillRect(bx + 4, by + 31, 11, 10, th.panelDark);
                drawRect(bx + 4, by + 31, 11, 10, th.mintAccent);
                drawText(bx + 7, by + 32, "R", 1, th.mintAccent);
            }

            // Маркер ратчета
            if (st.ratchet != RatchetMode::R_X1) {
                drawText(bx + 18, by + 32, RATCHET_NAMES[static_cast<int>(st.ratchet)], 1, textCol);
            }

            // Маркер P-Lock "P"
            if (st.plock.hasPitch || st.plock.hasCutoff || st.plock.hasReverse) {
                fillRect(bx + bw - 13, by + bh - 13, 10, 10, th.panelDark);
                drawRect(bx + bw - 13, by + bh - 13, 10, 10, th.mintAccent);
                drawText(bx + bw - 10, by + bh - 12, "P", 1, th.mintAccent);
            }
        }
    }

    // ------------------------------------------------------------------------
    // 4. ЯРУСЫ 3 И 4: ВИЗУАЛЬНЫЕ ВКЛАДКИ + СЕЛЕКТОРЫ И КОМПАКТНЫЕ КРУТИЛКИ
    // ------------------------------------------------------------------------
    void renderKnobsZone(const DrumPreset& preset, const UiState& ui, const ThemePalette& th) {
        constexpr int zoneX = 6;
        constexpr int zoneY = 213;
        constexpr int zoneW = 628;
        constexpr int zoneH = 239;

        bool tabsFocused  = (ui.focus == FocusZone::PAGE_TABS);
        bool knobsFocused = (ui.focus == FocusZone::SYNTH_KNOBS);
        const ChannelParams& cp = preset.channels[ui.activeChannel];

        fillRect(zoneX, zoneY, zoneW, zoneH, th.panel);
        drawRect(zoneX, zoneY, zoneW, zoneH, (tabsFocused || knobsFocused) ? th.borderLight : th.grid);

        // --- Ярус 3: Две визуальные кнопки-вкладки над настройками инструмента ---
        constexpr int tabY = 218;
        constexpr int tabH = 20;
        constexpr int tabW = 240;

        const char* tabLabels[2] = {
            "1. SYNTH & DESTROY",
            "2. RHYTHM & SPACE"
        };

        for (int t = 0; t < 2; ++t) {
            int tx = 14 + t * (tabW + 8);
            bool isCurrentPage = (ui.activePage == t);
            bool isTabCursor   = (tabsFocused && ui.selectedTab == t);

            fillRect(tx, tabY, tabW, tabH, isCurrentPage ? th.panelDark : th.panel);
            uint32_t borderCol = isCurrentPage ? th.accentOrange : th.grid;
            if (isTabCursor) {
                borderCol = th.textMain;
            }
            drawRect(tx, tabY, tabW, tabH, borderCol);

            drawTextCentered(tx + tabW / 2, tabY + 6, tabLabels[t], 1, isCurrentPage ? th.accentOrange : th.textDim);
        }

        char scBuf[32];
        std::snprintf(scBuf, sizeof(scBuf), "SCALE:%s", SCALES[cp.scaleIndex % NUM_SCALES].name);
        drawText(518, 224, scBuf, 1, th.textDim);

        fillRect(zoneX + 1, 242, zoneW - 2, 1, th.grid);

        // --- Ярус 4: 2 ряда по 4 элемента с ровными отступами (крутилки уменьшены на 30% -> R = 19) ---
        constexpr int colX[4]   = { 92, 244, 396, 548 };
        constexpr int rowY[2]   = { 296, 400 };
        constexpr int knobR     = 19; // Уменьшенный на ~30% радиус (было 27)
        constexpr int boxHalfW  = 58;
        constexpr int boxTopPad = 21;
        constexpr int boxBotPad = 21;
        constexpr int selInnerW = 72;
        constexpr int selInnerH = 22;

        if (ui.activePage == 0) {
            char vPitch[16], vShape[16], vDecay[16], vDrive[16], vCut[16], vRes[16];
            std::snprintf(vPitch, sizeof(vPitch), "%.1f", cp.pitch);
            std::snprintf(vShape, sizeof(vShape), "%+d%%", static_cast<int>(std::round(cp.shape * 100.0f)));
            std::snprintf(vDecay, sizeof(vDecay), "%d%%", static_cast<int>(std::round(cp.decay * 100.0f)));
            std::snprintf(vDrive, sizeof(vDrive), "%d%%", static_cast<int>(std::round(cp.drive * 100.0f)));
            std::snprintf(vCut,   sizeof(vCut),   "%d%%", static_cast<int>(std::round(cp.cutoff * 100.0f)));
            std::snprintf(vRes,   sizeof(vRes),   "%s %d%%", FILTER_NAMES[static_cast<int>(cp.fltMode)], static_cast<int>(std::round(cp.resonance * 100.0f)));

            float nPitch = (cp.pitch - 12.0f) / (96.0f - 12.0f);
            float nShape = (cp.shape + 1.0f) * 0.5f;

            // Ряд 1: [SRC selector]  (PITCH)  (SHAPE)  (DECAY)
            drawSelectorBox(colX[0], rowY[0], knobR, boxHalfW, boxTopPad, boxBotPad, selInnerW, selInnerH,
                            "SRC", SOURCE_NAMES[static_cast<int>(cp.source)], "L1 / R1",
                            knobsFocused && ui.selectedKnob == 0, th);
            drawKnob(colX[1], rowY[0], knobR, boxHalfW, boxTopPad, boxBotPad, "PITCH",   vPitch, nPitch, false, knobsFocused && ui.selectedKnob == 1, th);
            drawKnob(colX[2], rowY[0], knobR, boxHalfW, boxTopPad, boxBotPad, "SHAPE",   vShape, nShape, true,  knobsFocused && ui.selectedKnob == 2, th);
            drawKnob(colX[3], rowY[0], knobR, boxHalfW, boxTopPad, boxBotPad, "DECAY",   vDecay, cp.decay, false, knobsFocused && ui.selectedKnob == 3, th);

            // Ряд 2: [DIST selector]  (DRIVE)  (CUTOFF)  (RES/FLT)
            drawSelectorBox(colX[0], rowY[1], knobR, boxHalfW, boxTopPad, boxBotPad, selInnerW, selInnerH,
                            "DIST", DIST_NAMES[static_cast<int>(cp.distMode)], "L1 / R1",
                            knobsFocused && ui.selectedKnob == 4, th);
            drawKnob(colX[1], rowY[1], knobR, boxHalfW, boxTopPad, boxBotPad, "DRIVE",   vDrive, cp.drive,     false, knobsFocused && ui.selectedKnob == 5, th);
            drawKnob(colX[2], rowY[1], knobR, boxHalfW, boxTopPad, boxBotPad, "CUTOFF",  vCut,   cp.cutoff,    false, knobsFocused && ui.selectedKnob == 6, th);
            drawKnob(colX[3], rowY[1], knobR, boxHalfW, boxTopPad, boxBotPad, "RES/FLT", vRes,   cp.resonance, false, knobsFocused && ui.selectedKnob == 7, th);
        } else {
            char vLen[16], vRevSt[16], vPerl[16], vRevSnd[16], vPan[16], vVol[16];
            std::snprintf(vLen,    sizeof(vLen),    "%d",   cp.length);
            std::snprintf(vRevSt,  sizeof(vRevSt),  "%d%%", static_cast<int>(std::round(cp.revStepProb * 100.0f)));
            std::snprintf(vPerl,   sizeof(vPerl),   "%d%%", static_cast<int>(std::round(cp.perlinAmt * 100.0f)));
            std::snprintf(vRevSnd, sizeof(vRevSnd), "%d%%", static_cast<int>(std::round(cp.revSend * 100.0f)));
            std::snprintf(vPan,    sizeof(vPan),    "%+d",  static_cast<int>(std::round(cp.pan * 100.0f)));
            std::snprintf(vVol,    sizeof(vVol),    "%d%%", static_cast<int>(std::round(cp.volume * 100.0f)));

            float nLen = static_cast<float>(cp.length - 1) / static_cast<float>(MAX_STEPS - 1);
            float nPan = (cp.pan + 1.0f) * 0.5f;

            // Ряд 1: (LEN)  [ALGO selector]  [RATCHET selector]  (REV.STEP)
            drawKnob(colX[0], rowY[0], knobR, boxHalfW, boxTopPad, boxBotPad, "LEN", vLen, nLen, false, knobsFocused && ui.selectedKnob == 0, th);
            drawSelectorBox(colX[1], rowY[0], knobR, boxHalfW, boxTopPad, boxBotPad, selInnerW, selInnerH,
                            "ALGO", ALGO_NAMES[static_cast<int>(cp.algo)], "L1 / R1",
                            knobsFocused && ui.selectedKnob == 1, th);
            drawSelectorBox(colX[2], rowY[0], knobR, boxHalfW, boxTopPad, boxBotPad, selInnerW, selInnerH,
                            "RATCHET", RATCHET_NAMES[static_cast<int>(cp.ratchet)], "L1 / R1",
                            knobsFocused && ui.selectedKnob == 2, th);
            drawKnob(colX[3], rowY[0], knobR, boxHalfW, boxTopPad, boxBotPad, "REV.STEP", vRevSt, cp.revStepProb, false, knobsFocused && ui.selectedKnob == 3, th);

            // Ряд 2: (PERLIN)  (REV SND)  (PAN)  (VOL)
            drawKnob(colX[0], rowY[1], knobR, boxHalfW, boxTopPad, boxBotPad, "PERLIN",  vPerl,   cp.perlinAmt, false, knobsFocused && ui.selectedKnob == 4, th);
            drawKnob(colX[1], rowY[1], knobR, boxHalfW, boxTopPad, boxBotPad, "REV SND", vRevSnd, cp.revSend,   false, knobsFocused && ui.selectedKnob == 5, th);
            drawKnob(colX[2], rowY[1], knobR, boxHalfW, boxTopPad, boxBotPad, "PAN",     vPan,    nPan,         true,  knobsFocused && ui.selectedKnob == 6, th);
            drawKnob(colX[3], rowY[1], knobR, boxHalfW, boxTopPad, boxBotPad, "VOL",     vVol,    cp.volume,    false, knobsFocused && ui.selectedKnob == 7, th);
        }
    }

    // ------------------------------------------------------------------------
    // 5. ФУТЕР ПО ЦЕНТРУ + МЯТНЫЕ ВСПЛЫВАЮЩИЕ УВЕДОМЛЕНИЯ (y: 456..479)
    // ------------------------------------------------------------------------
    void renderFooter(const DrumSequencer& seq, UiState& ui, const ThemePalette& th) {
        fillRect(0, 456, SCREEN_WIDTH, 24, th.panel);
        fillRect(0, 456, SCREEN_WIDTH, 1, th.grid);

        if (seq.isLiveHoldActive()) {
            fillRect(6, 458, 628, 20, th.mintBg);
            drawRect(6, 458, 628, 20, th.mintAccent);
            drawTextCentered(SCREEN_WIDTH / 2, 464, "LIVE CHAOS HOLD ACTIVE - RELEASE L1+R1 TO RESTORE", 1, th.mintAccent);
            return;
        }

        if (ui.toastTimerFrames > 0) {
            --ui.toastTimerFrames;
            fillRect(6, 458, 628, 20, th.mintBg);
            bool showBorder = true;
            if (ui.toastIsWarning && ((ui.toastTimerFrames / 10) % 2 == 1)) {
                showBorder = false;
            }
            if (showBorder) {
                drawRect(6, 458, 628, 20, th.mintAccent);
            }
            drawTextCentered(SCREEN_WIDTH / 2, 464, ui.statusToast, 1, th.mintAccent);
            return;
        }

        if (ui.menuOpen) {
            drawTextCentered(SCREEN_WIDTH / 2, 464, "[UP/DN] MOVE   [L/R] CHANGE   [A] CONFIRM   [B/MENU] CLOSE", 1, th.textDim);
            return;
        }

        switch (ui.focus) {
            case FocusZone::REVERB_KNOBS:
                drawTextCentered(SCREEN_WIDTH / 2, 464, "[L1/R1] EDIT REVERB   [L2/R2] CH 1..4   [DN] SEQUENCER   [MENU] OPTIONS", 1, th.textDim);
                break;
            case FocusZone::SEQUENCER:
                drawTextCentered(SCREEN_WIDTH / 2, 464, "[A] STEP   [B] ACCENT   [B+L1/R1] P-LOCK   [L1/R1] PROB   [L2/R2] CH   [MENU] OPTIONS", 1, th.textDim);
                break;
            case FocusZone::PAGE_TABS:
                drawTextCentered(SCREEN_WIDTH / 2, 464, "[L/R or A] SWITCH PAGE   [L2/R2] CH 1..4   [DN] CONTROLS   [MENU] OPTIONS", 1, th.textDim);
                break;
            case FocusZone::SYNTH_KNOBS:
                drawTextCentered(SCREEN_WIDTH / 2, 464, "[L1/R1 or A+L/R] EDIT   [B+L1/R1] FINE/FLT   [A] TRIG   [X] MUTE   [MENU] OPTIONS", 1, th.textDim);
                break;
        }
    }

    // ------------------------------------------------------------------------
    // 6. ОСНОВНОЕ ВСПЛЫВАЮЩЕЕ МЕНЮ (10 ПУНКТОВ)
    // ------------------------------------------------------------------------
    void renderMenuModal(const DrumPreset& preset, const UiState& ui, const ThemePalette& th) {
        (void)preset;
        constexpr int mw = 420;
        constexpr int mh = 286;
        constexpr int mx = (SCREEN_WIDTH - mw) / 2;
        constexpr int my = (SCREEN_HEIGHT - mh) / 2 - 8;

        fillRect(mx, my, mw, mh, th.panel);
        drawRect(mx, my, mw, mh, th.borderLight);
        drawRect(mx + 2, my + 2, mw - 4, mh - 4, th.grid);

        drawTextCentered(SCREEN_WIDTH / 2, my + 11, "NOISEBRICK DRUM - SYSTEM MENU", 1, th.textMain);
        fillRect(mx + 12, my + 24, mw - 24, 1, th.grid);

        char lineTheme[56];
        std::snprintf(lineTheme, sizeof(lineTheme), "THEME             : < %s >", th.name);

        char lineSlot[64];
        bool hasFile = ui.slotHasFile[ui.menuSlotCursor];
        if (hasFile) {
            std::snprintf(lineSlot, sizeof(lineSlot), "PRESET SLOT       : < P%02d* [USER SAVED] >", ui.menuSlotCursor + 1);
        } else if (ui.menuSlotCursor < NUM_FACTORY_PRESETS) {
            std::snprintf(lineSlot, sizeof(lineSlot), "PRESET SLOT       : < P%02d  [%s] >", ui.menuSlotCursor + 1, FACTORY_PRESET_NAMES[ui.menuSlotCursor]);
        } else {
            std::snprintf(lineSlot, sizeof(lineSlot), "PRESET SLOT       : < P%02d  [EMPTY] >", ui.menuSlotCursor + 1);
        }

        char lineWav[56];
        if (ui.isRecording) {
            std::snprintf(lineWav, sizeof(lineWav), "WAV RECORDING     : [ STOP REC (%s) ]", ui.currentWavName);
        } else {
            std::snprintf(lineWav, sizeof(lineWav), "WAV RECORDING     : [ START REC 44.1kHz ]");
        }

        const char* items[UiState::MENU_ITEM_COUNT] = {
            lineTheme,
            lineSlot,
            "LOAD PRESET FROM SLOT",
            hasFile ? "SAVE PRESET (OVERWRITE P-SLOT*)" : "SAVE PRESET TO SLOT",
            lineWav,
            "RND: CHANNEL SOUND ONLY",
            "RND: CHANNEL FULL (SOUND + RHYTHM)",
            "RND: GLOBAL CHAOS BLAST (ALL 4CH)",
            "RESET TO DEFAULT PRESET",
            "EXIT TO KNULLI"
        };

        for (int i = 0; i < UiState::MENU_ITEM_COUNT; ++i) {
            int iy = my + 32 + i * 24;
            bool sel = (ui.menuCursor == i);

            if (i == 4 || i == 5 || i == 8) {
                fillRect(mx + 16, iy - 3, mw - 32, 1, th.grid);
            }

            if (sel) {
                fillRect(mx + 14, iy - 1, mw - 28, 19, th.panelDark);
                drawRect(mx + 14, iy - 1, mw - 28, 19, th.mintAccent);
            }

            uint32_t col = sel ? th.mintAccent : th.textMain;
            if (!sel && i == 4 && ui.isRecording) {
                col = th.recActive;
            }
            drawText(mx + 22, iy + 5, items[i], 1, col);
        }
    }
};

} // namespace nb
