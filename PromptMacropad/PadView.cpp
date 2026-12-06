/***************************************************
Copyright (c) 2026 Luis Llamas
(www.luisllamas.es)

Licensed under the MIT License. See LICENSE.
****************************************************/

#include "PadView.h"
#include <M5Unified.h>
#include <string.h>

namespace {

struct Theme {
    uint16_t background, card, text, muted, onAccent, onAccentMuted, track, outline;
};

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// Dark theme with one accent per button on the LCD; plain black and white on
// e-paper, where greys would need the slow refresh modes.
constexpr Theme LcdTheme = {rgb(16, 20, 26), rgb(34, 40, 51), rgb(240, 244, 248),
                            rgb(150, 160, 175), rgb(255, 255, 255), rgb(225, 232, 240),
                            rgb(16, 20, 26), rgb(240, 244, 248)};
constexpr Theme EpdTheme = {rgb(255, 255, 255), rgb(255, 255, 255), rgb(0, 0, 0),
                            rgb(0, 0, 0), rgb(255, 255, 255), rgb(255, 255, 255),
                            rgb(255, 255, 255), rgb(0, 0, 0)};
constexpr uint16_t Accents[] = {rgb(59, 130, 246), rgb(22, 163, 74), rgb(217, 119, 6),
                                rgb(219, 39, 119)};

constexpr uint16_t StatusGrey = rgb(120, 128, 140), StatusAmber = rgb(245, 158, 11),
                   StatusGreen = rgb(34, 197, 94), StatusRed = rgb(239, 68, 68);

const char* statusText(PadStatus status, LinkState link) {
    switch (status) {
        case PadStatus::Offline:
            return link == LinkState::NoWifi ? "No WiFi" : link == LinkState::NoBroker ? "No broker" : "No PC";
        case PadStatus::Connecting: return "Starting";
        case PadStatus::Ready: return "Ready";
        case PadStatus::Sending: return "Sending";
        case PadStatus::Typing: return "Typing...";
        case PadStatus::InvalidPrompt: return "Bad prompt";
        case PadStatus::SendFailed: return "Send failed";
        case PadStatus::NoAnswer: return "No answer";
        case PadStatus::Rejected: return "PC refused";
        case PadStatus::Cancelled: return "Cancelled";
    }
    return "";
}

uint16_t statusColor(PadStatus status) {
    switch (status) {
        case PadStatus::Ready: return StatusGreen;
        case PadStatus::Connecting:
        case PadStatus::Sending:
        case PadStatus::Typing: return StatusAmber;
        case PadStatus::Offline: return StatusGrey;
        default: return StatusRed;
    }
}

}  // namespace

void PadView::begin(const Prompt* prompts, size_t count) {
    prompts_ = prompts;
    count_ = count < MaxButtons ? count : MaxButtons;
    touch_ = M5.Touch.isEnabled();
    epd_ = M5.Display.isEPD();
    if (epd_) {
        // Portrait: a column of cards shows each prompt in full.
        if (M5.Display.width() > M5.Display.height()) M5.Display.setRotation(M5.Display.getRotation() ^ 1);
        // Draw everything first and refresh once, in the fastest (1-bit) mode.
        M5.Display.setAutoDisplay(false);
        M5.Display.setEpdMode(epd_mode_t::epd_fastest);
    }
    selected_ = 0;
    layout();
    drawn_ = false;
}

void PadView::layout() {
    width_ = M5.Display.width();
    height_ = M5.Display.height();
    narrow_ = width_ < 200;
    large_ = (width_ < height_ ? width_ : height_) >= 480;
    header_ = large_ ? 72 : narrow_ ? 26 : 30;
    footer_ = touch_ ? 0 : 20;
    pad_ = large_ ? 16 : narrow_ ? 4 : 6;
    radius_ = large_ ? 14 : 8;

    // Two columns on a landscape screen, one column on a portrait one.
    const int cols = width_ > height_ ? 2 : 1;
    const int rows = int((count_ + cols - 1) / cols);
    const int cellW = (width_ - pad_ * (cols + 1)) / cols;
    const int cellH = (height_ - header_ - footer_ - pad_ * rows) / (rows > 0 ? rows : 1);
    for (size_t i = 0; i < count_; ++i) {
        const int col = int(i) % cols, row = int(i) / cols;
        buttons_[i] = {pad_ + col * (cellW + pad_), header_ + row * (cellH + pad_), cellW, cellH};
    }
}

void PadView::readInput(bool* down, size_t count) {
    for (size_t i = 0; i < count; ++i) down[i] = false;
    if (touch_) {
        for (size_t t = 0; t < M5.Touch.getCount(); ++t) {
            const auto& touch = M5.Touch.getDetail(t);
            if (!touch.isPressed()) continue;
            const int index = hitTest(touch.x, touch.y);
            if (index >= 0 && size_t(index) < count) down[index] = true;
        }
        return;
    }
    if (count_ == 0) return;
    if (M5.BtnB.wasPressed()) selected_ = (selected_ + 1) % int(count_);
    if (M5.BtnA.isPressed() && size_t(selected_) < count) down[selected_] = true;
}

int PadView::hitTest(int x, int y) const {
    for (size_t i = 0; i < count_; ++i)
        if (buttons_[i].contains(x, y)) return int(i);
    return -1;
}

void PadView::update(PadStatus status, LinkState link, int active, uint32_t typed, uint32_t total) {
    // Only the prompt being sent or typed is highlighted; after an error it goes back to normal.
    if (status != PadStatus::Sending && status != PadStatus::Typing) active = -1;
    const int selected = touch_ ? -1 : selected_;

    const bool full = !drawn_;
    const bool headerChanged = full || status != status_ || link != link_;
    const bool buttonsChanged = full || active != active_ || selected != drawnSelected_;
    const bool progress = !epd_ && active >= 0;
    if (!headerChanged && !buttonsChanged && !progress) return;

    const Theme& theme = epd_ ? EpdTheme : LcdTheme;
    M5.Display.startWrite();
    if (full) {
        M5.Display.fillScreen(theme.background);
        drawFooter();
    }
    if (buttonsChanged) {
        for (size_t i = 0; i < count_; ++i) {
            const bool was = int(i) == active_ || int(i) == drawnSelected_;
            const bool now = int(i) == active || int(i) == selected;
            if (full || was || now) drawButton(i, int(i) == active);
        }
    }
    if (headerChanged) drawHeader(status, link);
    if (progress) drawProgress(size_t(active), typed, total);
    M5.Display.endWrite();
    if (epd_ && (headerChanged || buttonsChanged)) M5.Display.display();

    drawn_ = true;
    status_ = status;
    link_ = link;
    active_ = active;
    drawnSelected_ = selected;
}

void PadView::drawHeader(PadStatus status, LinkState link) {
    const Theme& theme = epd_ ? EpdTheme : LcdTheme;
    M5.Display.fillRect(0, 0, width_, header_, theme.background);

    // The title only fits on the wider screens
    if (!narrow_) {
        M5.Display.setFont(large_ ? &fonts::FreeSansBold18pt7b : &fonts::FreeSansBold9pt7b);
        M5.Display.setTextColor(theme.text);
        M5.Display.setTextDatum(textdatum_t::middle_left);
        M5.Display.drawString("Prompt Macropad", pad_, header_ / 2);
    }

    // Status: a dot and a word, on the right (centred on the narrow screen).
    // On e-paper the dot is filled when ready or busy, hollow otherwise.
    M5.Display.setFont(large_ ? &fonts::FreeSans12pt7b : &fonts::FreeSans9pt7b);
    const char* text = statusText(status, link);
    const int dot = large_ ? 9 : 5, gap = large_ ? 12 : 6;
    const int textW = M5.Display.textWidth(text);
    const int textX = narrow_ ? (width_ - textW + 2 * dot + gap) / 2 : width_ - pad_ - textW;
    const int dotX = textX - dot - gap;
    if (epd_) {
        if (status == PadStatus::Ready || status == PadStatus::Sending || status == PadStatus::Typing)
            M5.Display.fillCircle(dotX, header_ / 2, dot, theme.text);
        else
            M5.Display.drawCircle(dotX, header_ / 2, dot, theme.text);
    } else {
        M5.Display.fillCircle(dotX, header_ / 2, dot, statusColor(status));
    }
    M5.Display.setTextColor(epd_ ? theme.text : theme.muted);
    M5.Display.setTextDatum(textdatum_t::middle_left);
    M5.Display.drawString(text, textX, header_ / 2);
}

void PadView::drawFooter() {
    if (!footer_) return;
    const Theme& theme = epd_ ? EpdTheme : LcdTheme;
    M5.Display.fillRect(0, height_ - footer_, width_, footer_, theme.background);
    M5.Display.setFont(&fonts::FreeSans9pt7b);
    M5.Display.setTextColor(theme.muted);
    M5.Display.setTextDatum(textdatum_t::middle_center);
    M5.Display.drawString("B next  A send", width_ / 2, height_ - footer_ / 2 - 1);
}

void PadView::drawButton(size_t index, bool active) {
    const Theme& theme = epd_ ? EpdTheme : LcdTheme;
    const Rect& r = buttons_[index];
    const uint16_t accent = Accents[index % (sizeof(Accents) / sizeof(Accents[0]))];
    const bool selected = !touch_ && int(index) == selected_;
    const int inner = large_ ? 18 : 8;

    M5.Display.fillRect(r.x, r.y, r.w, r.h, theme.background);
    if (epd_) {
        // Black card while sending or typing; white card with a thick border otherwise.
        M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, radius_, theme.text);
        if (!active) M5.Display.fillRoundRect(r.x + 3, r.y + 3, r.w - 6, r.h - 6, radius_ - 3, theme.card);
    } else {
        if (selected && !active) {
            // A white outline around the selected button
            M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, radius_, theme.outline);
            M5.Display.fillRoundRect(r.x + 2, r.y + 2, r.w - 4, r.h - 4, radius_ - 2, theme.card);
        } else {
            M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, radius_, active ? accent : theme.card);
        }
        if (!active) {
            const int o = selected ? 2 : 0;
            M5.Display.fillRoundRect(r.x + o, r.y + o, inner / 2 + 2, r.h - 2 * o, radius_ / 2, accent);
        }
    }

    const uint16_t textColor = active ? theme.onAccent : theme.text;
    const uint16_t mutedColor = active ? theme.onAccentMuted : theme.muted;
    const int left = r.x + inner + (epd_ ? 4 : 2);
    const int maxWidth = r.w - (left - r.x) - inner;

    M5.Display.setFont(large_ ? &fonts::FreeSansBold18pt7b : &fonts::FreeSansBold9pt7b);
    M5.Display.setTextColor(textColor);
    progressWidth_ = -1;
    if (narrow_) {
        // Label only, centred vertically
        M5.Display.setTextDatum(textdatum_t::middle_left);
        M5.Display.drawString(prompts_[index].label, left, r.y + r.h / 2 - (active ? 3 : 0));
        return;
    }
    M5.Display.setTextDatum(textdatum_t::top_left);
    const int labelY = r.y + inner;
    M5.Display.drawString(prompts_[index].label, left, labelY);

    // Preview of the prompt under the label, as many lines as fit.
    M5.Display.setFont(large_ ? &fonts::FreeSans12pt7b : &fonts::FreeSans9pt7b);
    M5.Display.setTextColor(mutedColor);
    const int lineHeight = M5.Display.fontHeight() + (large_ ? 6 : 1);
    const int textY = labelY + (large_ ? 48 : 24);
    const int bottom = r.y + r.h - inner - (epd_ ? 0 : (large_ ? 14 : 6));
    const int lines = (bottom - textY) / lineHeight;
    if (lines > 0) drawWrapped(prompts_[index].text, left, textY, maxWidth, lines, lineHeight);
}

void PadView::drawProgress(size_t index, uint32_t typed, uint32_t total) {
    const Rect& r = buttons_[index];
    const int inner = large_ ? 18 : 8;
    const int barW = r.w - 2 * inner, barH = large_ ? 8 : 4;
    const int fill = total ? int(int64_t(barW) * int64_t(typed < total ? typed : total) / int64_t(total)) : 0;
    if (fill == progressWidth_) return;
    const int y = r.y + r.h - inner / 2 - barH - 2;
    M5.Display.fillRect(r.x + inner, y, barW, barH, LcdTheme.track);
    M5.Display.fillRect(r.x + inner, y, fill, barH, LcdTheme.onAccent);
    progressWidth_ = fill;
}

// Greedy word wrap with the current font. The last line ends in "..." when the
// text does not fit.
void PadView::drawWrapped(const char* text, int x, int y, int maxWidth, int maxLines,
                          int lineHeight) {
    char line[160];
    const char* p = text;
    for (int n = 0; n < maxLines && *p; ++n) {
        while (*p == ' ') ++p;
        size_t len = 0, lastBreak = 0;
        const char* next = p;
        // Grow the line word by word while it fits.
        for (;;) {
            const char* end = next;
            while (*end && *end != ' ') ++end;
            const size_t candidate = size_t(end - p);
            if (candidate >= sizeof(line) - 4) break;
            memcpy(line, p, candidate);
            line[candidate] = 0;
            if (M5.Display.textWidth(line) > maxWidth && lastBreak > 0) break;
            len = lastBreak = candidate;
            next = end;
            if (!*end) break;
            next = end + 1;
        }
        if (len == 0) {  // A single word wider than the line: cut it.
            while (p[len] && p[len] != ' ' && len < sizeof(line) - 4) ++len;
        }
        memcpy(line, p, len);
        line[len] = 0;
        p += len;

        const bool last = n == maxLines - 1;
        while (*p == ' ') ++p;
        if (last && *p) {
            // Make room for the ellipsis.
            while (len > 0) {
                memcpy(line + len, "...", 4);
                if (M5.Display.textWidth(line) <= maxWidth) break;
                --len;
                while (len > 0 && line[len - 1] == ' ') --len;
            }
        }
        M5.Display.drawString(line, x, y + n * lineHeight);
    }
}
