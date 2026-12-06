// PC simulator for the PromptMacropad sketch.
//
// Compiles the real MacroPad controller and PadView screen against fake Arduino /
// M5Unified headers, taps the virtual touch screen and records:
//   demo.gif     a CoreS3 next to a chat window on the computer, where the prompts appear
//   papers3.png  the PaperS3 e-paper screen, ready and while typing
//
// The keyboard is fake: what MacroPad "types" goes to the chat box of the drawing.
//
// Usage: macropad_sim <output folder>

#include "Arduino.h"
#include "M5Unified.h"
#include "Config.h"
#include "MacroPad.h"
#include "PadView.h"

#include "GifWriter.h"
#include <map>
#include <memory>
#include <string>
#include <vector>

// ---------------------------------------------------------------- colours and image helpers

static constexpr uint32_t TRANSPARENT_KEY = 0x01000000;  // not a real RGB888 colour
static constexpr uint32_t FRAME_MS = 40;

static uint32_t Rgb888(uint16_t c) {
    uint32_t r = (c >> 11) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
    return (r << 16) | (g << 8) | b;
}
static constexpr uint16_t Rgb565(uint32_t c) {
    return uint16_t((((c >> 16) & 0xF8) << 8) | (((c >> 8) & 0xFC) << 3) | ((c & 0xFF) >> 3));
}

struct Image {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
    Image(int w_, int h_) : w(w_), h(h_), px(size_t(w_) * h_, TRANSPARENT_KEY) {}
    void set(int x, int y, uint32_t c) { if (x >= 0 && y >= 0 && x < w && y < h) px[size_t(y) * w + x] = c; }
    void blit(const Image& src, int x0, int y0) {
        for (int y = 0; y < src.h; y++)
            for (int x = 0; x < src.w; x++)
                if (src.px[size_t(y) * src.w + x] != TRANSPARENT_KEY) set(x0 + x, y0 + y, src.px[size_t(y) * src.w + x]);
    }
};

static bool InRoundRect(int x, int y, int x0, int y0, int w, int h, int r) {
    if (x < x0 || y < y0 || x >= x0 + w || y >= y0 + h) return false;
    int cx = x < x0 + r ? x0 + r : (x >= x0 + w - r ? x0 + w - r - 1 : x);
    int cy = y < y0 + r ? y0 + r : (y >= y0 + h - r ? y0 + h - r - 1 : y);
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
}

// Copies a SimGfx canvas (RGB565) into an image
static void BlitCanvas(Image& img, const SimGfx& canvas, int x0, int y0) {
    for (int y = 0; y < canvas.height(); y++)
        for (int x = 0; x < canvas.width(); x++) img.set(x0 + x, y0 + y, Rgb888(canvas.readPixel(x, y)));
}

// ---------------------------------------------------------------- PNG (stored deflate, no zlib needed)

static uint32_t Crc32(const uint8_t* data, size_t len, uint32_t crc = 0) {
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

static void WritePng(const std::string& path, const Image& img) {
    std::vector<uint8_t> raw;
    for (int y = 0; y < img.h; y++) {
        raw.push_back(0);  // filter: none
        for (int x = 0; x < img.w; x++) {
            uint32_t c = img.px[size_t(y) * img.w + x];
            bool clear = c == TRANSPARENT_KEY;
            raw.push_back(clear ? 0 : (c >> 16) & 255);
            raw.push_back(clear ? 0 : (c >> 8) & 255);
            raw.push_back(clear ? 0 : c & 255);
            raw.push_back(clear ? 0 : 255);
        }
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    for (size_t pos = 0; pos < raw.size(); pos += 65535) {
        size_t n = std::min<size_t>(65535, raw.size() - pos);
        z.push_back(pos + n == raw.size() ? 1 : 0);
        z.push_back(uint8_t(n & 255)); z.push_back(uint8_t(n >> 8));
        z.push_back(uint8_t(~n & 255)); z.push_back(uint8_t((~n >> 8) & 255));
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
    }
    uint32_t a = 1, b = 0;
    for (uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
    uint32_t adler = (b << 16) | a;
    for (int i = 3; i >= 0; i--) z.push_back((adler >> (i * 8)) & 255);

    FILE* f = fopen(path.c_str(), "wb");
    if (!f) { printf("Cannot write %s\n", path.c_str()); return; }
    auto be32 = [&](uint32_t v) { uint8_t t[4] = {uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)}; fwrite(t, 1, 4, f); };
    auto chunk = [&](const char* type, const std::vector<uint8_t>& data) {
        be32((uint32_t)data.size());
        std::vector<uint8_t> td(type, type + 4);
        td.insert(td.end(), data.begin(), data.end());
        fwrite(td.data(), 1, td.size(), f);
        be32(Crc32(td.data(), td.size()));
    };
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    const int w = img.w, h = img.h;
    std::vector<uint8_t> ihdr = {uint8_t(w >> 24), uint8_t(w >> 16), uint8_t(w >> 8), uint8_t(w),
                                 uint8_t(h >> 24), uint8_t(h >> 16), uint8_t(h >> 8), uint8_t(h), 8, 6, 0, 0, 0};
    chunk("IHDR", ihdr);
    chunk("IDAT", z);
    chunk("IEND", {});
    fclose(f);
    printf("Wrote %s\n", path.c_str());
}

// ---------------------------------------------------------------- GIF

static void WriteGif(const std::string& path, const std::vector<Image>& frames, int delayCs) {
    std::map<uint32_t, int> index = {{TRANSPARENT_KEY, 0}};
    std::vector<uint32_t> palette = {0};
    for (auto& f : frames)
        for (uint32_t c : f.px)
            if (index.emplace(c, (int)palette.size()).second) palette.push_back(c);
    if (palette.size() > 256) { printf("Too many colours for a GIF: %zu\n", palette.size()); return; }

    GifWriter gif;
    if (!gif.Open(path.c_str(), frames[0].w, frames[0].h, 1, palette)) { printf("Cannot write %s\n", path.c_str()); return; }
    gif.SetTransparent(0);
    std::vector<uint8_t> idx(frames[0].px.size());
    for (auto& f : frames) {
        for (size_t i = 0; i < f.px.size(); i++) idx[i] = (uint8_t)index[f.px[i]];
        gif.AddFrame(idx, delayCs);
    }
    gif.Close();
    printf("Wrote %s (%zu frames, %zu colours)\n", path.c_str(), frames.size(), palette.size());
}

// ---------------------------------------------------------------- the device

// What MacroPad types goes here instead of a USB port
struct FakeKeyboard {
    bool online = false;
    std::string typed;
    bool connected() { return online; }
    bool ready() { return true; }
    bool supports(uint8_t c) { return c >= 32 && c <= 126; }
    bool write(uint8_t c) { typed += char(c); return true; }
    void releaseAll() {}
};

struct Device {
    FakeKeyboard keyboard;
    MacroPad<FakeKeyboard, PromptCount> pad{keyboard, Prompts, Config::DebounceMs,
                                           Config::ConnectDelayMs, Config::CharacterDelayMs};
    PadView view;

    // Same steps as loop() in PromptMacropad.ino, 1 ms each
    void loopOnce() {
        M5.update();
        bool down[PromptCount];
        view.readTouch(down, PromptCount);
        pad.update(down, millis());
        view.update(pad.status(), pad.activePrompt(), pad.typedCount());
        SimAdvance(1);
    }
};

static std::unique_ptr<Device> StartDevice(int w, int h, bool epd) {
    g_simMillis = 0;
    M5.Display.setPanel(w, h, epd);
    M5.begin(M5.config());
    auto device = std::make_unique<Device>();
    device->view.begin(Prompts, PromptCount);
    device->view.update(device->pad.status(), -1, 0);
    return device;
}

// Puts the simulated finger on the centre of a button: the same grid PadView computes
static void FingerOn(int button, bool down) {
    const int w = M5.Display.width(), h = M5.Display.height();
    const bool large = std::min(w, h) >= 480;
    const int header = large ? 72 : 30, pad = large ? 16 : 6;
    const int cols = w > h ? 2 : 1, rows = int((PromptCount + cols - 1) / cols);
    const int cellW = (w - pad * (cols + 1)) / cols, cellH = (h - header - pad * rows) / rows;
    M5.Touch.finger.x = int16_t(pad + (button % cols) * (cellW + pad) + cellW / 2);
    M5.Touch.finger.y = int16_t(header + (button / cols) * (cellH + pad) + cellH / 2 + 6);
    M5.Touch.finger.pressed = down;
}

// Device body around the screen (a plain shape, no logos)
static Image DeviceBody(int screenW, int screenH, int side, int top, int bottom, int radius, uint32_t body) {
    Image img(screenW + 2 * side, screenH + top + bottom);
    for (int y = 0; y < img.h; y++)
        for (int x = 0; x < img.w; x++) {
            uint32_t c = TRANSPARENT_KEY;
            if (InRoundRect(x, y, 0, 0, img.w, img.h, radius)) c = 0x18181B;
            if (InRoundRect(x, y, 2, 2, img.w - 4, img.h - 4, radius - 2)) c = body;
            if (InRoundRect(x, y, side - 5, top - 5, screenW + 10, screenH + 10, 6)) c = 0x050506;
            img.set(x, y, c);
        }
    return img;
}

static void DrawScreen(Image& img, int x0, int y0, bool showFinger) {
    for (int y = 0; y < M5.Display.height(); y++)
        for (int x = 0; x < M5.Display.width(); x++) img.set(x0 + x, y0 + y, Rgb888(M5.Display.visiblePixel(x, y)));
    if (showFinger && M5.Touch.finger.pressed) {
        // A ring where the finger is
        const int fx = x0 + M5.Touch.finger.x, fy = y0 + M5.Touch.finger.y;
        for (int y = -16; y <= 16; y++)
            for (int x = -16; x <= 16; x++) {
                const int d2 = x * x + y * y;
                if (d2 <= 16 * 16 && d2 >= 13 * 13) img.set(fx + x, fy + y, 0xFFFFFF);
                else if (d2 < 13 * 13 && d2 >= 11 * 11) img.set(fx + x, fy + y, 0x0B0D10);
            }
    }
}

// ---------------------------------------------------------------- the computer

static constexpr int PC_W = 430, PC_H = 292;
static constexpr uint16_t PC_WINDOW = Rgb565(0xF6F7F9), PC_TITLE = Rgb565(0xE4E7EB), PC_TEXT = Rgb565(0x1F2328),
                          PC_MUTED = Rgb565(0x8A929C), PC_BORDER = Rgb565(0xC9CED6), PC_INPUT = Rgb565(0xFFFFFF),
                          PC_BUBBLE = Rgb565(0x2F6FEB), PC_BUBBLE_TEXT = Rgb565(0xFFFFFF), PC_DOT = Rgb565(0xB8BEC7);

static std::vector<std::string> Wrap(SimGfx& g, const std::string& text, int maxWidth) {
    std::vector<std::string> lines;
    std::string line, word;
    auto flush = [&]() {
        if (word.empty()) return;
        std::string candidate = line.empty() ? word : line + " " + word;
        if (!line.empty() && g.textWidth(candidate.c_str()) > maxWidth) { lines.push_back(line); line = word; }
        else line = candidate;
        word.clear();
    };
    for (char c : text) { if (c == ' ') flush(); else word += c; }
    flush();
    if (!line.empty() || lines.empty()) lines.push_back(line);
    if (!text.empty() && text.back() == ' ') lines.back() += ' ';
    return lines;
}

// A generic chat window: a sent message (if any) and the input box with the typed text
static void DrawComputer(SimGfx& g, const std::string& input, const std::string& sent, const char* caption, bool cursor) {
    g.fillScreen(0);
    g.fillRoundRect(0, 0, PC_W, PC_H, 10, PC_BORDER);
    g.fillRoundRect(1, 1, PC_W - 2, PC_H - 2, 9, PC_WINDOW);
    g.fillRoundRect(1, 1, PC_W - 2, 30, 9, PC_TITLE);
    g.fillRect(1, 20, PC_W - 2, 11, PC_TITLE);
    for (int i = 0; i < 3; i++) g.fillCircle(16 + i * 16, 16, 5, PC_DOT);
    g.setFont(&fonts::FreeSansBold9pt7b);
    g.setTextColor(PC_TEXT);
    g.setTextDatum(textdatum_t::middle_center);
    g.drawString("Chat", PC_W / 2, 16);

    g.setFont(&fonts::FreeSans9pt7b);
    const int lineH = g.fontHeight() + 2;
    g.setTextDatum(textdatum_t::top_left);

    // Sent message: a bubble on the right
    if (!sent.empty()) {
        auto lines = Wrap(g, sent, 300);
        int w = 0;
        for (auto& l : lines) w = std::max<int>(w, g.textWidth(l.c_str()));
        const int bw = w + 20, bh = int(lines.size()) * lineH + 12, bx = PC_W - 14 - bw, by = 42;
        g.fillRoundRect(bx, by, bw, bh, 10, PC_BUBBLE);
        g.setTextColor(PC_BUBBLE_TEXT);
        for (size_t i = 0; i < lines.size(); i++) g.drawString(lines[i].c_str(), bx + 10, by + 6 + int(i) * lineH);
    }

    // Input box at the bottom
    const int bx = 12, bw = PC_W - 24, bh = 5 * lineH + 14, by = PC_H - 34 - bh;
    g.fillRoundRect(bx, by, bw, bh, 8, PC_BORDER);
    g.fillRoundRect(bx + 1, by + 1, bw - 2, bh - 2, 7, PC_INPUT);
    const int tx = bx + 10, ty = by + 7, tw = bw - 20;
    if (input.empty()) {
        g.setTextColor(PC_MUTED);
        g.drawString("Message...", tx, ty);
        if (cursor) g.fillRect(tx - 2, ty, 2, lineH - 2, PC_TEXT);
    } else {
        auto lines = Wrap(g, input, tw);
        const size_t first = lines.size() > 5 ? lines.size() - 5 : 0;
        g.setTextColor(PC_TEXT);
        for (size_t i = first; i < lines.size(); i++) g.drawString(lines[i].c_str(), tx, ty + int(i - first) * lineH);
        const auto& last = lines.back();
        if (cursor) g.fillRect(tx + g.textWidth(last.c_str()) + 1, ty + int(lines.size() - 1 - first) * lineH, 2, lineH - 2, PC_TEXT);
    }

    g.setTextColor(PC_MUTED);
    g.setTextDatum(textdatum_t::middle_center);
    g.drawString(caption, PC_W / 2, PC_H - 17);
}

// ---------------------------------------------------------------- the CoreS3 demo

static constexpr int S3_W = 320, S3_H = 240, S3_SIDE = 16, S3_TOP = 16, S3_BOTTOM = 36;
static constexpr int GAP = 70;

struct Demo {
    std::unique_ptr<Device> device;
    Image body = DeviceBody(S3_W, S3_H, S3_SIDE, S3_TOP, S3_BOTTOM, 18, 0x2E2F35);
    SimGfx pc;
    std::vector<Image> frames;
    std::string sent;
    size_t typedBase = 0;  // characters of keyboard.typed already sent
    const char* caption = "";

    Demo() { pc.resize(PC_W, PC_H); }

    Image compose() {
        Image img(body.w + GAP + PC_W, std::max(body.h, PC_H));
        const int by = (img.h - body.h) / 2;
        img.blit(body, 0, by);
        DrawScreen(img, S3_SIDE, by + S3_TOP, true);

        // "USB" and an arrow from the device to the computer
        SimGfx label;
        label.resize(GAP, 40);
        label.fillScreen(0);
        label.setFont(&fonts::FreeSansBold9pt7b);
        label.setTextColor(Rgb565(0x8B949E));
        label.setTextDatum(textdatum_t::top_center);
        label.drawString("USB", GAP / 2, 0);
        label.fillRect(10, 27, GAP - 22, 3, Rgb565(0x8B949E));
        for (int i = 0; i < 8; i++) label.fillRect(GAP - 12 - i, 28 - i, 1, 2 * i + 1, Rgb565(0x8B949E));
        for (int y = 0; y < 40; y++)
            for (int x = 0; x < GAP; x++)
                if (label.readPixel(x, y)) img.set(body.w + x, img.h / 2 - 20 + y, Rgb888(label.readPixel(x, y)));

        const std::string input = device->keyboard.typed.substr(typedBase);
        DrawComputer(pc, input, sent, caption, (millis() / 500) % 2 == 0);
        for (int y = 0; y < PC_H; y++)
            for (int x = 0; x < PC_W; x++) {
                const bool inside = InRoundRect(x, y, 0, 0, PC_W, PC_H, 10);
                if (inside) img.set(body.w + GAP + x, (img.h - PC_H) / 2 + y, Rgb888(pc.readPixel(x, y)));
            }
        return img;
    }

    void run(uint32_t ms) {
        for (uint32_t i = 0; i < ms; i++) {
            device->loopOnce();
            if (millis() % FRAME_MS == 0) frames.push_back(compose());
        }
    }

    void tap(int button, uint32_t holdMs) {
        FingerOn(button, true);
        run(holdMs);
        M5.Touch.finger.pressed = false;
    }

    void runUntilIdle(uint32_t limitMs) {
        for (uint32_t t = 0; t < limitMs && device->pad.status() == PadStatus::Typing; t += 10) run(10);
    }

    void pressEnter() {
        sent = device->keyboard.typed.substr(typedBase);
        typedBase = device->keyboard.typed.size();
    }
};

static void RecordDemo(const std::string& out) {
    Demo demo;
    demo.device = StartDevice(S3_W, S3_H, false);

    demo.caption = "Plug the macropad in";
    demo.run(1000);
    demo.device->keyboard.online = true;
    demo.caption = "It shows up as a USB keyboard";
    demo.run(1400);

    demo.caption = "Click the chat box, then tap a prompt";
    demo.run(900);
    demo.tap(0, 280);
    demo.caption = "The prompt is typed, key by key";
    demo.runUntilIdle(4000);
    demo.caption = "Nothing is sent: you review it";
    demo.run(1500);
    demo.caption = "...and press Enter yourself";
    demo.pressEnter();
    demo.run(1600);

    demo.caption = "Next one";
    demo.run(400);
    demo.tap(2, 280);
    demo.caption = "The prompt is typed, key by key";
    demo.runUntilIdle(4000);
    demo.caption = "Nothing is sent: you review it";
    demo.run(2000);

    WriteGif(out + "demo.gif", demo.frames, FRAME_MS / 10);
}

static void RecordScreens(const std::string& out) {
    // PaperS3: ready, and typing "Write tests" (the e-paper shows the last refresh)
    {
        constexpr int W = 540, H = 960, SIDE = 22, TOP = 22, BOTTOM = 48, SPACE = 40;
        auto device = StartDevice(W, H, true);
        device->keyboard.online = true;
        for (int i = 0; i < 1000; i++) device->loopOnce();
        Image ready = DeviceBody(W, H, SIDE, TOP, BOTTOM, 24, 0x3A3B41);
        DrawScreen(ready, SIDE, TOP, false);

        FingerOn(1, true);
        for (int i = 0; i < 300; i++) device->loopOnce();
        M5.Touch.finger.pressed = false;
        for (int i = 0; i < 200; i++) device->loopOnce();
        Image typing = DeviceBody(W, H, SIDE, TOP, BOTTOM, 24, 0x3A3B41);
        DrawScreen(typing, SIDE, TOP, false);

        Image both(ready.w * 2 + SPACE, ready.h);
        both.blit(ready, 0, 0);
        both.blit(typing, ready.w + SPACE, 0);
        WritePng(out + "papers3.png", both);
        printf("PaperS3: %d e-paper refreshes\n", M5.Display.refreshes);
    }
}

int main(int argc, char** argv) {
    std::string out = argc > 1 ? argv[1] : ".";
    if (out.back() != '/' && out.back() != '\\') out += '/';
    RecordDemo(out);
    RecordScreens(out);
    return 0;
}
