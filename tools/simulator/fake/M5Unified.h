// Just enough of M5Unified / M5GFX to run PadView on a PC.
//
// - The display is an RGB565 framebuffer whose size and type (LCD or e-paper) the
//   simulator chooses. On e-paper, drawing goes to a buffer and only display()
//   makes it visible, in black and white, like epd_fastest on the device.
// - Text uses the real FreeSans fonts of M5GFX, read from the installed library
//   (see CMakeLists.txt), with the same metrics as LovyanGFX.
// - Touch reports the finger that the simulator's script puts on the screen, and
//   buttons A and B are pressed by the script too.
#pragma once

#include "Arduino.h"
#include <algorithm>
#include <cstdlib>
#include <vector>

#define PROGMEM

struct GFXglyph {
    uint32_t bitmapOffset;
    uint8_t width, height;
    uint8_t xAdvance;
    int8_t xOffset, yOffset;
};

struct GFXfont {
    uint8_t* bitmap;
    GFXglyph* glyph;
    uint16_t first, last;
    uint8_t yAdvance;
};

namespace fonts {
#include "lgfx/Fonts/GFXFF/FreeSans9pt7b.h"
#include "lgfx/Fonts/GFXFF/FreeSans12pt7b.h"
#include "lgfx/Fonts/GFXFF/FreeSansBold9pt7b.h"
#include "lgfx/Fonts/GFXFF/FreeSansBold18pt7b.h"
}

enum class textdatum_t : uint8_t {
    top_left = 0, top_center = 1, top_right = 2,
    middle_left = 4, middle_center = 5, middle_right = 6,
    bottom_left = 8, bottom_center = 9, bottom_right = 10,
};

enum class epd_mode_t : uint8_t { epd_quality = 1, epd_text = 2, epd_fast = 3, epd_fastest = 4 };

class SimGfx {
public:
    std::vector<uint16_t> px;

    int32_t width() const { return w_; }
    int32_t height() const { return h_; }
    void resize(int32_t w, int32_t h) { w_ = w; h_ = h; px.assign(size_t(w) * h, 0); }

    void drawPixel(int32_t x, int32_t y, uint16_t c) {
        if (x >= 0 && y >= 0 && x < w_ && y < h_) px[size_t(y) * w_ + x] = c;
    }
    uint16_t readPixel(int32_t x, int32_t y) const {
        return (x >= 0 && y >= 0 && x < w_ && y < h_) ? px[size_t(y) * w_ + x] : 0;
    }
    void fillScreen(uint16_t c) { std::fill(px.begin(), px.end(), c); }
    void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) {
        for (int32_t j = y; j < y + h; j++)
            for (int32_t i = x; i < x + w; i++) drawPixel(i, j, c);
    }
    void drawFastHLine(int32_t x, int32_t y, int32_t w, uint16_t c) { fillRect(x, y, w, 1, c); }

    // Midpoint circles, as Adafruit GFX / LovyanGFX
    void drawCircle(int32_t x0, int32_t y0, int32_t r, uint16_t c) {
        int32_t f = 1 - r, ddx = 1, ddy = -2 * r, x = 0, y = r;
        drawPixel(x0, y0 + r, c); drawPixel(x0, y0 - r, c);
        drawPixel(x0 + r, y0, c); drawPixel(x0 - r, y0, c);
        while (x < y) {
            if (f >= 0) { y--; ddy += 2; f += ddy; }
            x++; ddx += 2; f += ddx;
            drawPixel(x0 + x, y0 + y, c); drawPixel(x0 - x, y0 + y, c);
            drawPixel(x0 + x, y0 - y, c); drawPixel(x0 - x, y0 - y, c);
            drawPixel(x0 + y, y0 + x, c); drawPixel(x0 - y, y0 + x, c);
            drawPixel(x0 + y, y0 - x, c); drawPixel(x0 - y, y0 - x, c);
        }
    }
    void fillCircle(int32_t x0, int32_t y0, int32_t r, uint16_t c) {
        for (int32_t y = -r; y <= r; y++)
            for (int32_t x = -r; x <= r; x++)
                if (x * x + y * y <= r * r + r) drawPixel(x0 + x, y0 + y, c);
    }
    void fillRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c) {
        r = std::max<int32_t>(0, std::min(r, std::min(w, h) / 2));
        for (int32_t j = 0; j < h; j++)
            for (int32_t i = 0; i < w; i++) {
                const int32_t cx = i < r ? r : (i >= w - r ? w - r - 1 : i);
                const int32_t cy = j < r ? r : (j >= h - r ? h - r - 1 : j);
                if ((i - cx) * (i - cx) + (j - cy) * (j - cy) <= r * r) drawPixel(x + i, y + j, c);
            }
    }

    // GFX fonts. Same placement as LovyanGFX: the text box goes from the highest
    // ascender to the lowest descender of the font, and the datum aligns that box.
    void setFont(const GFXfont* font) {
        font_ = font;
        int above = 0, below = 0;
        for (uint16_t i = 0; i <= font->last - font->first; i++) {
            const GFXglyph& g = font->glyph[i];
            above = std::max(above, -int(g.yOffset));
            below = std::max(below, int(g.height) + int(g.yOffset));
        }
        baseline_ = above;
        fontHeight_ = above + below;
    }
    int32_t fontHeight() const { return fontHeight_; }
    void setTextColor(uint16_t c) { textColor_ = c; }
    void setTextDatum(textdatum_t d) { datum_ = d; }
    int32_t textWidth(const char* s) const {
        int32_t w = 0;
        for (; *s; s++) w += glyph(*s).xAdvance;
        return w;
    }
    void drawString(const char* s, int32_t x, int32_t y) {
        const int d = int(datum_);
        const int32_t w = textWidth(s);
        if ((d & 3) == 1) x -= w / 2; else if ((d & 3) == 2) x -= w;
        if ((d & 12) == 4) y -= fontHeight_ / 2; else if ((d & 12) == 8) y -= fontHeight_;
        for (; *s; s++) {
            const GFXglyph& g = glyph(*s);
            const uint8_t* bits = font_->bitmap + g.bitmapOffset;
            int bit = 0;
            for (int j = 0; j < g.height; j++)
                for (int i = 0; i < g.width; i++, bit++)
                    if (bits[bit >> 3] & (0x80 >> (bit & 7)))
                        drawPixel(x + g.xOffset + i, y + baseline_ + g.yOffset + j, textColor_);
            x += g.xAdvance;
        }
    }

    void startWrite() {}
    void endWrite() {}

protected:
    int32_t w_ = 0, h_ = 0;

private:
    const GFXglyph& glyph(char c) const {
        uint8_t u = uint8_t(c);
        if (u < font_->first || u > font_->last) u = ' ';
        return font_->glyph[u - font_->first];
    }
    const GFXfont* font_ = nullptr;
    int32_t baseline_ = 0, fontHeight_ = 0;
    uint16_t textColor_ = 0xFFFF;
    textdatum_t datum_ = textdatum_t::top_left;
};

class SimDisplay : public SimGfx {
public:
    // Chosen by the simulator before M5.begin()
    void setPanel(int32_t w, int32_t h, bool epd) { panelW_ = w; panelH_ = h; epd_ = epd; }

    bool isEPD() const { return epd_; }
    void setBrightness(uint8_t) {}
    void setEpdMode(epd_mode_t) {}
    void setAutoDisplay(bool on) { auto_ = on; }
    uint8_t getRotation() const { return 0; }
    void setRotation(uint8_t) {}
    void display() { if (epd_) { shown_ = px; ++refreshes; } }
    int refreshes = 0;

    // What the eye sees: the framebuffer on an LCD, the last refresh (black and white) on e-paper.
    uint16_t visiblePixel(int32_t x, int32_t y) const {
        if (!epd_) return readPixel(x, y);
        if (shown_.empty()) return 0xFFFF;
        const uint16_t c = shown_[size_t(y) * w_ + x];
        const int luma = ((c >> 11) * 255 / 31) * 3 + (((c >> 5) & 63) * 255 / 63) * 6 + ((c & 31) * 255 / 31);
        return luma >= 128 * 10 ? 0xFFFF : 0x0000;
    }

    void begin() { resize(panelW_, panelH_); shown_.clear(); refreshes = 0; }

private:
    int32_t panelW_ = 320, panelH_ = 240;
    bool epd_ = false, auto_ = true;
    std::vector<uint16_t> shown_;
};

struct SimTouchDetail {
    int16_t x = 0, y = 0;
    bool pressed = false;
    bool isPressed() const { return pressed; }
};

struct SimTouch {
    bool enabled = true;    // false: a device without touch (M5StickC Plus)
    SimTouchDetail finger;  // the script moves one finger
    bool isEnabled() const { return enabled; }
    uint8_t getCount() const { return finger.pressed ? 1 : 0; }
    const SimTouchDetail& getDetail(size_t = 0) const { return finger; }
};

// A physical button: the script sets `pressed`; update() computes the edge, like M5Unified.
struct SimButton {
    bool pressed = false;
    bool isPressed() const { return pressed; }
    bool wasPressed() const { return was_; }
    void update() { was_ = pressed && !prev_; prev_ = pressed; }

private:
    bool prev_ = false, was_ = false;
};

struct SimConfig {};

struct SimM5 {
    SimDisplay Display;
    SimTouch Touch;
    SimButton BtnA, BtnB;
    SimConfig config() { return {}; }
    void begin(SimConfig = {}) { Display.begin(); BtnA = {}; BtnB = {}; }
    void update() { BtnA.update(); BtnB.update(); }
};

inline SimM5 M5;
