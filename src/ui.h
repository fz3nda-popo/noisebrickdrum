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
// СОСТОЯНИЕ ИНТЕРФЕЙСА, НАВИГАЦИИ, ЯЧЕЕК ПАТТЕРНОВ И 2-СТРАНИЧНОГО МЕНЮ
// ============================================================================
struct UiState {
    int activeChannel     = 0;                    // 0..5 (6 каналов)
    int activePage        = 0;                    // 0 = ALL 16 CONTROLS, 1 = PATTERN SLOTS (16)
    FocusZone focus       = FocusZone::SEQUENCER; // Текущий ярус фокуса
    int selectedRevKnob   = 0;                    // 0..3 (ярус REVERB_KNOBS)
    int selectedStep      = 0;                    // 0..15 (ярус SEQUENCER)
    int selectedTab       = 0;                    // 0..1 (ярус PAGE_TABS)
    int selectedKnob      = 0;                    // 0..15 (ярус SYNTH_KNOBS: 2x8 или 4x4)
    int selectedAction    = 0;                    // 0..5 (ярус PATTERN_ACTIONS)
    int themeIndex        = 0;                    // 0 = ORION N5, 1 = MONO CHARCOAL

    // Состояние ячеек памяти паттернов M01..M16
    int selectedSlot      = 0;                    // Курсор крестовины на сетке M01..M16 (белая рамка)
    int activeSlot        = 0;                    // Выбранный по [A] слот для COPY/PASTE/NEW/CLEAR/REPS
    int playingSlot       = 0;                    // Ячейка, которая играет сейчас (оранжевый контур)
    int barInSlot         = 1;                    // Текущий проход повтора (1..repeats)
    int clipboardSlot     = -1;                   // -1 = буфер обмена пуст, 0..15 = скопированная ячейка
    int clearConfirmSlot  = -1;                   // Индекс ячейки, ожидающей повторного нажатия для CLEAR
    int clearConfirmTimer = 0;

    // Управление банковскими пресетами P01..P100
    int presetIndex       = 0;
    int menuSlotCursor    = 0;
    std::array<bool, MAX_PRESETS> slotHasFile{};
    bool overwriteConfirm = false;

    // Двухстраничное системное меню: страница 0 = SYSTEM, страница 1 = RANDOMIZER
    static constexpr int SYSTEM_MENU_COUNT = 10;
    static constexpr int RANDOM_MENU_COUNT = 12;
    bool menuOpen         = false;
    int menuPage          = 0;                    // 0 = SYSTEM, 1 = RANDOMIZER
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
        scopeBuf[static_cast<size_t>(scopeWriteIdx_)] = clampf(s, -1.0f, 1.0f);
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
    {0x24,0x2A,0x7F,0x2A,0x12}, // '\$'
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
// ПРОГРАММНЫЙ UI-РЕНДЕРЕР NOISEBRICK DRUM 6CH (640x480 ARGB8888)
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

        fillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, th.bg);
        renderTopBar(preset, ui, th);
        renderChannelsAndReverbBar(preset, engine, ui, th);
        renderSequencerZone(preset, seq, ui, th);
        renderLowerZone(preset, seq, ui, th);

        if (ui.menuOpen) {
            renderMenuModal(preset, ui, th);
        }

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

    void drawKnob(int cx, int cy, int radius,
                  int boxW, int boxH,
                  const char* label,
                  const char* valueStr,
                  float normVal,
                  bool bipolar,
                  bool selected,
                  const ThemePalette& th) {
        normVal = clampf(normVal, 0.0f, 1.0f);

        if (selected) {
            drawRect(cx - boxW / 2, cy - boxH / 2, boxW, boxH, th.textMain);
        }

        constexpr float startDeg = 135.0f;
        constexpr float spanDeg  = 270.0f;
        constexpr float endDeg   = startDeg + spanDeg;

        drawBgArc(cx, cy, radius, 3, startDeg, endDeg, th.grid);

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

        float rad = valDeg * (PI_F / 180.0f);
        int tipX = cx + static_cast<int>(std::round(std::cos(rad) * static_cast<float>(radius - 4)));
        int tipY = cy + static_cast<int>(std::round(std::sin(rad) * static_cast<float>(radius - 4)));
        drawLine(cx, cy, tipX, tipY, selected ? th.textMain : th.accentOrange);

        drawTextCentered(cx, cy - radius - 14, label, 1, selected ? th.textMain : th.textDim);
        drawTextCentered(cx, cy + radius + 7, valueStr, 1, selected ? th.textMain : th.textDim);
    }

    void drawSelectorBox(int cx, int cy, int radius,
                         int boxW, int boxH,
                         int innerW, int innerH,
                         const char* label,
                         const char* valueStr,
                         const char* subHint,
                         bool selected,
                         const ThemePalette& th) {
        if (selected) {
            drawRect(cx - boxW / 2, cy - boxH / 2, boxW, boxH, th.textMain);
        }

        drawTextCentered(cx, cy - radius - 14, label, 1, selected ? th.textMain : th.textDim);

        int ix = cx - innerW / 2;
        int iy = cy - innerH / 2;
        fillRect(ix, iy, innerW, innerH, th.panelDark);
        drawRect(ix, iy, innerW, innerH, selected ? th.borderLight : th.grid);
        drawTextCentered(cx, iy + (innerH - 7) / 2, valueStr, 1, th.accentOrange);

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
        drawText(8, 19, "DRUM 6CH", 1, th.textDim);

        const PatternSlot& pSlot = preset.slots[static_cast<size_t>(ui.playingSlot)];
        char pBuf[24];
        if (preset.loopPlay) {
            std::snprintf(pBuf, sizeof(pBuf), "M%02d LOOP", ui.playingSlot + 1);
        } else {
            std::snprintf(pBuf, sizeof(pBuf), "M%02d %d/%d", ui.playingSlot + 1, ui.barInSlot, pSlot.repeats);
        }
        fillRect(76, 6, 74, 22, th.panelDark);
        drawRect(76, 6, 74, 22, preset.loopPlay ? th.mintAccent : th.accentOrange);
        drawTextCentered(113, 13, pBuf, 1, preset.loopPlay ? th.mintAccent : th.accentOrange);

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
            float s = ui.scopeBuf[static_cast<size_t>(idx)];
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
    // 2. ЯРУС 1: 6 КАРТОЧЕК КАНАЛОВ (x: 6..351) И РУЧНОЙ РЕВЕРБ (x: 362..634)
    // ------------------------------------------------------------------------
    void renderChannelsAndReverbBar(const DrumPreset& preset,
                                    const DrumEngine& engine,
                                    const UiState& ui,
                                    const ThemePalette& th) {
        // 6 * 55 + 5 * 3 = 345 px (x: 6..351)
        constexpr int tabW = 55;
        constexpr int tabH = 66;
        constexpr int tabGap = 3;

        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            int tx = 6 + ch * (tabW + tabGap);
            int ty = 39;
            bool isSelected = (ui.activeChannel == ch);
            const ChannelParams& cp = preset.channels[static_cast<size_t>(ch)];

            fillRect(tx, ty, tabW, tabH, isSelected ? th.panelDark : th.panel);
            drawRect(tx, ty, tabW, tabH, isSelected ? th.mintAccent : th.grid);

            drawText(tx + 4, ty + 8, CHANNEL_SHORT_LABELS[ch], 1, isSelected ? th.mintAccent : th.textDim);
            drawText(tx + 4, ty + 20, SOURCE_NAMES[static_cast<int>(cp.source)], 1, isSelected ? th.textMain : th.textDim);

            if (cp.muted) {
                fillRect(tx + 4, ty + 33, 34, 11, th.panelDark);
                drawRect(tx + 4, ty + 33, 34, 11, th.recActive);
                drawText(tx + 8, ty + 35, "MUTE", 1, th.recActive);
            } else {
                char lenBuf[12];
                std::snprintf(lenBuf, sizeof(lenBuf), "L:%02d", cp.length);
                drawText(tx + 4, ty + 35, lenBuf, 1, th.textDim);
            }

            float trig = engine.getTriggerLevel(ch);
            int barW = static_cast<int>(trig * static_cast<float>(tabW - 10));
            fillRect(tx + 5, ty + 52, tabW - 10, 6, th.bg);
            drawRect(tx + 5, ty + 52, tabW - 10, 6, th.grid);
            if (barW > 2) {
                fillRect(tx + 6, ty + 53, barW - 2, 4, isSelected ? th.mintAccent : th.accentOrange);
            }
        }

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
        drawKnob(rCols[0], revY + 34, 13, 62, 58, "REV MIX",  vMix,  rv.mix,    false, revFocused && ui.selectedRevKnob == 0, th);
        drawKnob(rCols[1], revY + 34, 13, 62, 58, "REV SIZE", vSize, rv.size,   false, revFocused && ui.selectedRevKnob == 1, th);
        drawKnob(rCols[2], revY + 34, 13, 62, 58, "REV FLT",  vFlt,  rv.cutoff, false, revFocused && ui.selectedRevKnob == 2, th);
        drawSelectorBox(rCols[3], revY + 34, 13, 62, 58, 48, 18, "FLT MODE",
                        FILTER_NAMES[static_cast<int>(rv.fltMode)], "L1/R1",
                        revFocused && ui.selectedRevKnob == 3, th);
    }

    // ------------------------------------------------------------------------
    // 3. ЯРУС 2: ОБЗОР ПОЛИМЕТРИИ (6 ДОРОЖЕК) И СЕТКА 16 ШАГОВ (y: 111..208)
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

        // 6 компактных линий полиметрии по 3 px высоты с шагом 4 px (y: 116..140)
        for (int ch = 0; ch < NUM_CHANNELS; ++ch) {
            int sy = 116 + ch * 4;
            const ChannelParams& cp = preset.channels[static_cast<size_t>(ch)];
            int playStep = seq.getCurrentStep(ch);

            for (int s = 0; s < MAX_STEPS; ++s) {
                int sx = stripStartX + s * cellStepW;
                if (s >= cp.length) {
                    fillRect(sx + 1, sy, cellStepW - 3, 3, th.bg);
                } else if (s == playStep && seq.isPlaying()) {
                    fillRect(sx + 1, sy, cellStepW - 3, 3, th.mintAccent);
                } else if (cp.steps[static_cast<size_t>(s)].active) {
                    fillRect(sx + 1, sy, cellStepW - 3, 3,
                             cp.muted ? th.textDim
                                      : (cp.steps[static_cast<size_t>(s)].accent ? th.textMain : th.borderLight));
                } else {
                    fillRect(sx + 1, sy, cellStepW - 3, 3, th.panelDark);
                }
            }
        }

        const ChannelParams& curCh = preset.channels[static_cast<size_t>(ui.activeChannel)];
        int playHead = seq.getCurrentStep(ui.activeChannel);

        for (int s = 0; s < MAX_STEPS; ++s) {
            int bx = stripStartX + s * cellStepW;
            int by = 146;
            int bw = cellStepW - 3;
            int bh = 56;

            const StepData& st = curCh.steps[static_cast<size_t>(s)];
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

            if (isPlayingNow && inRange) {
                fillRect(bx + 1, by + 1, bw - 2, 3, th.mintAccent);
            }

            uint32_t borderCol = (isCursor && seqFocused) ? th.textMain : th.grid;
            drawRect(bx, by, bw, bh, borderCol);

            uint32_t textCol = th.textDim;
            if (inRange && st.active) {
                textCol = st.accent ? th.bg : th.textMain;
            }

            char numBuf[4];
            std::snprintf(numBuf, sizeof(numBuf), "%02d", s + 1);
            drawText(bx + 4, by + 7, numBuf, 1, textCol);

            if (st.active && inRange) {
                const char* pShort = "100";
                if (st.prob == StepProb::PROB_75) pShort = "75%";
                else if (st.prob == StepProb::PROB_50) pShort = "50%";
                else if (st.prob == StepProb::PROB_MUTE) pShort = "MUT";
                drawText(bx + 4, by + 19, pShort, 1, textCol);
            }

            if (st.tapeReverse || (st.plock.hasReverse && st.plock.tapeReverse)) {
                fillRect(bx + 4, by + 31, 11, 10, th.panelDark);
                drawRect(bx + 4, by + 31, 11, 10, th.mintAccent);
                drawText(bx + 7, by + 32, "R", 1, th.mintAccent);
            }

            if (st.ratchet != RatchetMode::R_X1) {
                drawText(bx + 18, by + 32, RATCHET_NAMES[static_cast<int>(st.ratchet)], 1, textCol);
            }

            if (st.plock.hasPitch || st.plock.hasCutoff || st.plock.hasReverse) {
                fillRect(bx + bw - 13, by + bh - 13, 10, 10, th.panelDark);
                drawRect(bx + bw - 13, by + bh - 13, 10, 10, th.mintAccent);
                drawText(bx + bw - 10, by + bh - 12, "P", 1, th.mintAccent);
            }
        }
    }

    // ------------------------------------------------------------------------
    // 4. НИЖНЕЕ ОКНО (y: 213..452): ВКЛАДКА 1 (2x8) / ВКЛАДКА 2 (4x4 + 6 КНОПОК)
    // ------------------------------------------------------------------------
    void renderLowerZone(const DrumPreset& preset,
                         const DrumSequencer& seq,
                         const UiState& ui,
                         const ThemePalette& th) {
        constexpr int zoneX = 6;
        constexpr int zoneY = 213;
        constexpr int zoneW = 628;
        constexpr int zoneH = 239;

        bool tabsFocused    = (ui.focus == FocusZone::PAGE_TABS);
        bool gridFocused    = (ui.focus == FocusZone::SYNTH_KNOBS);
        bool actionsFocused = (ui.focus == FocusZone::PATTERN_ACTIONS);
        const ChannelParams& cp = preset.channels[static_cast<size_t>(ui.activeChannel)];

        fillRect(zoneX, zoneY, zoneW, zoneH, th.panel);
        drawRect(zoneX, zoneY, zoneW, zoneH,
                 (tabsFocused || gridFocused || actionsFocused) ? th.borderLight : th.grid);

        constexpr int tabY = 218;
        constexpr int tabH = 20;
        constexpr int tabW = 240;

        const char* tabLabels[2] = {
            "1. ALL 16 CONTROLS",
            "2. PATTERN SLOTS (16)"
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

        char infoBuf[32];
        if (ui.clipboardSlot >= 0) {
            std::snprintf(infoBuf, sizeof(infoBuf), "CLIP:M%02d", ui.clipboardSlot + 1);
            drawText(524, 224, infoBuf, 1, th.mintAccent);
        } else {
            std::snprintf(infoBuf, sizeof(infoBuf), "SCALE:%s", SCALES[cp.scaleIndex % NUM_SCALES].name);
            drawText(518, 224, infoBuf, 1, th.textDim);
        }

        fillRect(zoneX + 1, 242, zoneW - 2, 1, th.grid);

        if (ui.activePage == 0) {
            // === ВКЛАДКА 1: 2 СИММЕТРИЧНЫХ РЯДА ПО 8 ЭЛЕМЕНТОВ ===
            constexpr int colStart = 54;
            constexpr int colStep  = 76;
            constexpr int rowCY[2] = { 299, 396 };
            constexpr int knobR    = 13;
            constexpr int boxW     = 72;
            constexpr int boxH     = 78;
            constexpr int selW     = 50;
            constexpr int selH     = 18;

            char vPitch[12], vShape[12], vDecay[12], vDrive[12], vCut[12], vRes[12];
            std::snprintf(vPitch, sizeof(vPitch), "%.0f", cp.pitch);
            std::snprintf(vShape, sizeof(vShape), "%+d%%", static_cast<int>(std::round(cp.shape * 100.0f)));
            std::snprintf(vDecay, sizeof(vDecay), "%d%%", static_cast<int>(std::round(cp.decay * 100.0f)));
            std::snprintf(vDrive, sizeof(vDrive), "%d%%", static_cast<int>(std::round(cp.drive * 100.0f)));
            std::snprintf(vCut,   sizeof(vCut),   "%d%%", static_cast<int>(std::round(cp.cutoff * 100.0f)));
            std::snprintf(vRes,   sizeof(vRes),   "%s%d",
                          FILTER_NAMES[static_cast<int>(cp.fltMode)],
                          static_cast<int>(std::round(cp.resonance * 100.0f)));

            float nPitch = (cp.pitch - 12.0f) / (96.0f - 12.0f);
            float nShape = (cp.shape + 1.0f) * 0.5f;

            drawSelectorBox(colStart + 0 * colStep, rowCY[0], knobR, boxW, boxH, selW, selH, "SRC",   SOURCE_NAMES[static_cast<int>(cp.source)], "L1/R1", gridFocused && ui.selectedKnob == 0, th);
            drawKnob(       colStart + 1 * colStep, rowCY[0], knobR, boxW, boxH,             "PITCH", vPitch, nPitch, false, gridFocused && ui.selectedKnob == 1, th);
            drawKnob(       colStart + 2 * colStep, rowCY[0], knobR, boxW, boxH,             "SHAPE", vShape, nShape, true,  gridFocused && ui.selectedKnob == 2, th);
            drawKnob(       colStart + 3 * colStep, rowCY[0], knobR, boxW, boxH,             "DECAY", vDecay, cp.decay, false, gridFocused && ui.selectedKnob == 3, th);
            drawSelectorBox(colStart + 4 * colStep, rowCY[0], knobR, boxW, boxH, selW, selH, "DIST",  DIST_NAMES[static_cast<int>(cp.distMode)], "L1/R1", gridFocused && ui.selectedKnob == 4, th);
            drawKnob(       colStart + 5 * colStep, rowCY[0], knobR, boxW, boxH,             "DRIVE", vDrive, cp.drive, false, gridFocused && ui.selectedKnob == 5, th);
            drawKnob(       colStart + 6 * colStep, rowCY[0], knobR, boxW, boxH,             "CUTOF", vCut,   cp.cutoff, false, gridFocused && ui.selectedKnob == 6, th);
            drawKnob(       colStart + 7 * colStep, rowCY[0], knobR, boxW, boxH,             "RES",   vRes,   cp.resonance, false, gridFocused && ui.selectedKnob == 7, th);

            char vLen[12], vRevSt[12], vPerl[12], vRevSnd[12], vPan[12], vVol[12];
            std::snprintf(vLen,    sizeof(vLen),    "%d",   cp.length);
            std::snprintf(vRevSt,  sizeof(vRevSt),  "%d%%", static_cast<int>(std::round(cp.revStepProb * 100.0f)));
            std::snprintf(vPerl,   sizeof(vPerl),   "%d%%", static_cast<int>(std::round(cp.perlinAmt * 100.0f)));
            std::snprintf(vRevSnd, sizeof(vRevSnd), "%d%%", static_cast<int>(std::round(cp.revSend * 100.0f)));
            std::snprintf(vPan,    sizeof(vPan),    "%+d",  static_cast<int>(std::round(cp.pan * 100.0f)));
            std::snprintf(vVol,    sizeof(vVol),    "%d%%", static_cast<int>(std::round(cp.volume * 100.0f)));

            float nLen = static_cast<float>(cp.length - 1) / static_cast<float>(MAX_STEPS - 1);
            float nPan = (cp.pan + 1.0f) * 0.5f;

            drawKnob(       colStart + 0 * colStep, rowCY[1], knobR, boxW, boxH,             "LEN",   vLen, nLen, false, gridFocused && ui.selectedKnob == 8, th);
            drawSelectorBox(colStart + 1 * colStep, rowCY[1], knobR, boxW, boxH, selW, selH, "ALGO",  ALGO_NAMES[static_cast<int>(cp.algo)], "L1/R1", gridFocused && ui.selectedKnob == 9, th);
            drawSelectorBox(colStart + 2 * colStep, rowCY[1], knobR, boxW, boxH, selW, selH, "RATCH", RATCHET_NAMES[static_cast<int>(cp.ratchet)], "L1/R1", gridFocused && ui.selectedKnob == 10, th);
            drawKnob(       colStart + 3 * colStep, rowCY[1], knobR, boxW, boxH,             "REV.S", vRevSt, cp.revStepProb, false, gridFocused && ui.selectedKnob == 11, th);
            drawKnob(       colStart + 4 * colStep, rowCY[1], knobR, boxW, boxH,             "PERLN", vPerl,  cp.perlinAmt, false, gridFocused && ui.selectedKnob == 12, th);
            drawKnob(       colStart + 5 * colStep, rowCY[1], knobR, boxW, boxH,             "R.SND", vRevSnd, cp.revSend, false, gridFocused && ui.selectedKnob == 13, th);
            drawKnob(       colStart + 6 * colStep, rowCY[1], knobR, boxW, boxH,             "PAN",   vPan,   nPan, true, gridFocused && ui.selectedKnob == 14, th);
            drawKnob(       colStart + 7 * colStep, rowCY[1], knobR, boxW, boxH,             "VOL",   vVol,   cp.volume, false, gridFocused && ui.selectedKnob == 15, th);
        } else {
            // === ВКЛАДКА 2: СЕТКА 4x4 ЯЧЕЕК ПАМЯТИ ПАТТЕРНОВ M01..M16 ===
            constexpr int startX = 20;
            constexpr int startY = 254;
            constexpr int cellW  = 144;
            constexpr int cellH  = 34;
            constexpr int gap    = 8;

            for (int i = 0; i < NUM_PATTERN_SLOTS; ++i) {
                int col = i % 4;
                int row = i / 4;
                int sx = startX + col * (cellW + gap);
                int sy = startY + row * (cellH + gap);

                const PatternSlot& slot = preset.slots[static_cast<size_t>(i)];
                bool isPlaying  = (ui.playingSlot == i);
                bool isSelected = (gridFocused && ui.selectedSlot == i);

                fillRect(sx, sy, cellW, cellH, slot.used ? 0xFF22252C : th.panelDark);

                if (isSelected && isPlaying) {
                    drawRect(sx, sy, cellW, cellH, th.textMain);
                    drawRect(sx + 1, sy + 1, cellW - 2, cellH - 2, th.accentOrange);
                } else if (isSelected) {
                    drawRect(sx, sy, cellW, cellH, th.textMain);
                } else if (isPlaying) {
                    drawRect(sx, sy, cellW, cellH, th.accentOrange);
                } else {
                    drawRect(sx, sy, cellW, cellH, th.grid);
                }

                char idBuf[8];
                std::snprintf(idBuf, sizeof(idBuf), "M%02d", i + 1);
                drawText(sx + 8, sy + 7, idBuf, 1, isPlaying ? th.accentOrange : (slot.used ? th.textMain : th.textDim));
                drawText(sx + 34, sy + 7, slot.tag, 1, slot.used ? th.textMain : th.textDim);

                char repBuf[8];
                if (slot.used) {
                    std::snprintf(repBuf, sizeof(repBuf), "x%d", slot.repeats);
                } else {
                    std::snprintf(repBuf, sizeof(repBuf), "--");
                }
                drawText(sx + cellW - 26, sy + 7, repBuf, 1, isPlaying ? th.accentOrange : th.textDim);

                int barY = sy + 23;
                int barW = cellW - 16;
                fillRect(sx + 8, barY, barW, 4, th.panelDark);
                if (slot.used) {
                    float ratio = 0.35f;
                    if (isPlaying) {
                        float stepFrac = static_cast<float>(seq.getCurrentStep(0) + 1) / static_cast<float>(MAX_STEPS);
                        if (preset.loopPlay) {
                            ratio = stepFrac;
                        } else {
                            ratio = (static_cast<float>(ui.barInSlot - 1) + stepFrac) /
                                    static_cast<float>(std::max(1, slot.repeats));
                        }
                    }
                    int fillW = std::max(4, static_cast<int>(clampf(ratio, 0.0f, 1.0f) * static_cast<float>(barW)));
                    fillRect(sx + 8, barY, fillW, 4, isPlaying ? th.accentOrange : th.borderLight);
                }
            }

            const PatternSlot& curSlot = preset.slots[static_cast<size_t>(ui.activeSlot)];
            char pasteLabel[16];
            if (ui.clipboardSlot >= 0) {
                std::snprintf(pasteLabel, sizeof(pasteLabel), "PASTE M%02d", ui.clipboardSlot + 1);
            } else {
                std::snprintf(pasteLabel, sizeof(pasteLabel), "PASTE");
            }
            char repsLabel[16];
            std::snprintf(repsLabel, sizeof(repsLabel), "REPS:x%d", curSlot.repeats);
            const char* loopLabel = preset.loopPlay ? "LOOP:ON" : "LOOP:OFF";
            const char* clrLabel  = (ui.clearConfirmSlot == ui.activeSlot) ? "CONF CLR" : "CLEAR";

            const char* btnLabels[6] = {
                "COPY",
                pasteLabel,
                "NEW",
                clrLabel,
                repsLabel,
                loopLabel
            };

            constexpr int btnW = 95;
            constexpr int btnGap = 6;
            for (int b = 0; b < 6; ++b) {
                int bx = startX + b * (btnW + btnGap);
                int by = 422;
                bool bSel = (actionsFocused && ui.selectedAction == b);
                bool isWarn = (b == 3 && ui.clearConfirmSlot == ui.activeSlot);
                bool isLoopOn = (b == 5 && preset.loopPlay);

                fillRect(bx, by, btnW, 22, th.panelDark);
                uint32_t bBorder = th.grid;
                if (bSel) bBorder = th.textMain;
                else if (isWarn || isLoopOn) bBorder = th.mintAccent;
                drawRect(bx, by, btnW, 22, bBorder);

                uint32_t bText = th.textDim;
                if (isWarn || isLoopOn) bText = th.mintAccent;
                else if (bSel) bText = th.textMain;
                else if (b == 4) bText = th.accentOrange;

                drawTextCentered(bx + btnW / 2, by + 7, btnLabels[b], 1, bText);
            }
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
            if (ui.clearConfirmTimer > 0 && --ui.clearConfirmTimer == 0) {
                ui.clearConfirmSlot = -1;
            }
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
            drawTextCentered(SCREEN_WIDTH / 2, 464, "[Y] PAGE 1/2   [UP/DN] MOVE   [L/R] CHANGE   [A] APPLY   [B/MENU] CLOSE", 1, th.textDim);
            return;
        }

        if (ui.activePage == 1 && (ui.focus == FocusZone::SYNTH_KNOBS || ui.focus == FocusZone::PATTERN_ACTIONS)) {
            drawTextCentered(SCREEN_WIDTH / 2, 464, "[D-PAD] SLOT / BTN   [A] PLAY / EXEC   [L1/R1] REPS x1..16   [Y] 16 CONTROLS", 1, th.textDim);
            return;
        }

        switch (ui.focus) {
            case FocusZone::REVERB_KNOBS:
                drawTextCentered(SCREEN_WIDTH / 2, 464, "[L1/R1] EDIT REVERB (MANUAL)   [L2/R2] CH 1..6   [DN] SEQUENCER   [MENU] OPTIONS", 1, th.textDim);
                break;
            case FocusZone::SEQUENCER:
                drawTextCentered(SCREEN_WIDTH / 2, 464, "[A] STEP   [B] ACCENT   [B+L1/R1] P-LOCK   [L1/R1] PROB   [L2/R2] CH   [MENU] OPTIONS", 1, th.textDim);
                break;
            case FocusZone::PAGE_TABS:
                drawTextCentered(SCREEN_WIDTH / 2, 464, "[L/R or A] SWITCH TAB   [L2/R2] CH 1..6   [DN] GRID   [MENU] OPTIONS", 1, th.textDim);
                break;
            case FocusZone::SYNTH_KNOBS:
            case FocusZone::PATTERN_ACTIONS:
                drawTextCentered(SCREEN_WIDTH / 2, 464, "[L1/R1 or A+L/R] EDIT   [B+L1/R1] FINE/FLT   [A] TRIG   [X] MUTE   [MENU] OPTIONS", 1, th.textDim);
                break;
        }
    }

    // ------------------------------------------------------------------------
    // 6. ДВУХСТРАНИЧНОЕ СИСТЕМНОЕ МЕНЮ (1. SYSTEM / 2. RANDOMIZER)
    // ------------------------------------------------------------------------
    void renderMenuModal(const DrumPreset& preset, const UiState& ui, const ThemePalette& th) {
        constexpr int mw = 446;
        constexpr int mh = 326;
        constexpr int mx = (SCREEN_WIDTH - mw) / 2;
        constexpr int my = (SCREEN_HEIGHT - mh) / 2 - 8;

        fillRect(mx, my, mw, mh, th.panel);
        drawRect(mx, my, mw, mh, th.borderLight);
        drawRect(mx + 2, my + 2, mw - 4, mh - 4, th.grid);

        // Вкладки страниц меню наверху модального окна
        for (int p = 0; p < 2; ++p) {
            int tx = mx + 14 + p * 212;
            int ty = my + 8;
            bool isCur = (ui.menuPage == p);
            fillRect(tx, ty, 206, 18, isCur ? th.panelDark : th.panel);
            drawRect(tx, ty, 206, 18, isCur ? th.accentOrange : th.grid);
            drawTextCentered(tx + 103, ty + 5,
                             (p == 0) ? "1. SYSTEM & PRESETS" : "2. RANDOMIZER (GLOBAL)",
                             1, isCur ? th.accentOrange : th.textDim);
        }

        if (ui.menuPage == 0) {
            char lineTheme[64];
            std::snprintf(lineTheme, sizeof(lineTheme), "THEME             : < %s >", th.name);

            char lineSlot[64];
            bool hasFile = ui.slotHasFile[static_cast<size_t>(ui.menuSlotCursor)];
            if (hasFile) {
                std::snprintf(lineSlot, sizeof(lineSlot), "PRESET SLOT       : < P%02d* [USER SAVED] >", ui.menuSlotCursor + 1);
            } else if (ui.menuSlotCursor < NUM_FACTORY_PRESETS) {
                std::snprintf(lineSlot, sizeof(lineSlot), "PRESET SLOT       : < P%02d  [%s] >",
                              ui.menuSlotCursor + 1, FACTORY_PRESET_NAMES[ui.menuSlotCursor]);
            } else {
                std::snprintf(lineSlot, sizeof(lineSlot), "PRESET SLOT       : < P%02d  [EMPTY] >", ui.menuSlotCursor + 1);
            }

            char lineWav[64];
            if (ui.isRecording) {
                std::snprintf(lineWav, sizeof(lineWav), "WAV RECORDING     : [ STOP REC (%s) ]", ui.currentWavName);
            } else {
                std::snprintf(lineWav, sizeof(lineWav), "WAV RECORDING     : [ START REC 44.1kHz ]");
            }

            const char* items[UiState::SYSTEM_MENU_COUNT] = {
                lineTheme,
                lineSlot,
                "LOAD PRESET FROM SLOT",
                hasFile ? "SAVE PRESET (OVERWRITE P-SLOT*)" : "SAVE PRESET TO SLOT",
                lineWav,
                "RND: CHANNEL SOUND ONLY",
                "RND: CHANNEL FULL (SOUND + RHYTHM)",
                "RND: GLOBAL STYLED (ALL 6CH, NO REV)",
                "RESET TO DEFAULT PRESET",
                "EXIT TO KNULLI"
            };

            for (int i = 0; i < UiState::SYSTEM_MENU_COUNT; ++i) {
                int iy = my + 36 + i * 26;
                bool sel = (ui.menuCursor == i);
                if (i == 4 || i == 5 || i == 8) {
                    fillRect(mx + 16, iy - 3, mw - 32, 1, th.grid);
                }
                if (sel) {
                    fillRect(mx + 14, iy - 1, mw - 28, 20, th.panelDark);
                    drawRect(mx + 14, iy - 1, mw - 28, 20, th.mintAccent);
                }
                uint32_t col = sel ? th.mintAccent : th.textMain;
                if (!sel && i == 4 && ui.isRecording) col = th.recActive;
                drawText(mx + 22, iy + 5, items[i], 1, col);
            }
        } else {
            const RandomizerConfig& rc = preset.randomizer;
            char lines[UiState::RANDOM_MENU_COUNT][64];
            std::snprintf(lines[0],  sizeof(lines[0]),  "STYLE             : < %s >", RANDOM_STYLE_NAMES[static_cast<int>(rc.style)]);
            std::snprintf(lines[1],  sizeof(lines[1]),  "CHANNEL SYNC      : < %s >", SYNC_MODE_NAMES[static_cast<int>(rc.sync)]);
            std::snprintf(lines[2],  sizeof(lines[2]),  "ALGORITHM FIX     : < %s >", ALGO_LOCK_NAMES[static_cast<int>(rc.algoLock)]);
            std::snprintf(lines[3],  sizeof(lines[3]),  "STEP GRID         : < %s >", STEP_GRID_NAMES[static_cast<int>(rc.stepGrid)]);
            std::snprintf(lines[4],  sizeof(lines[4]),  "GRID SHIFT OFFSET : < +%d STEP >", rc.stepOffset);
            std::snprintf(lines[5],  sizeof(lines[5]),  "LOCK BPM & SWING  : [ %s ]", rc.lockBpmSwing ? "LOCKED" : "FREE");
            std::snprintf(lines[6],  sizeof(lines[6]),  "LOCK PITCH/SCALE  : [ %s ]", rc.lockPitchScale ? "LOCKED" : "FREE");
            std::snprintf(lines[7],  sizeof(lines[7]),  "LOCK SRC ENGINE   : [ %s ]", rc.lockSource ? "LOCKED" : "FREE");
            std::snprintf(lines[8],  sizeof(lines[8]),  "LOCK SYNTH & DIST : [ %s ]", rc.lockSynthDist ? "LOCKED" : "FREE");
            std::snprintf(lines[9],  sizeof(lines[9]),  "LOCK CH SPACE     : [ %s ] (REV MANUAL)", rc.lockSpace ? "LOCKED" : "FREE");
            std::snprintf(lines[10], sizeof(lines[10]), "LOCK LENGTH & STP : [ %s / %s ]",
                          rc.lockLength ? "LEN" : "FREE", rc.lockRhythm ? "STP" : "FREE");
            std::snprintf(lines[11], sizeof(lines[11]), ">>> GENERATE 6CH GLOBAL NOW <<<");

            for (int i = 0; i < UiState::RANDOM_MENU_COUNT; ++i) {
                int iy = my + 34 + i * 23;
        bool sel = (ui.menuCursor == i);
        if (i == 5 || i == 11) {
            fillRect(mx + 16, iy - 2, mw - 32, 1, th.grid);
        }
        if (sel) {
            fillRect(mx + 14, iy - 1, mw - 28, 19, th.panelDark);
            drawRect(mx + 14, iy - 1, mw - 28, 19, (i == 11) ? th.accentOrange : th.mintAccent);
        }
        uint32_t col = th.textMain;
        if (sel) col = (i == 11) ? th.accentOrange : th.mintAccent;
        else if (i == 11) col = th.accentOrange;
        drawText(mx + 22, iy + 5, lines[i], 1, col);
    }
}
}
};
} // namespace nb