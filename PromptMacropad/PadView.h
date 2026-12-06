/***************************************************
Copyright (c) 2026 Luis Llamas
(www.luisllamas.es)

Licensed under the MIT License. See LICENSE.
****************************************************/

#pragma once
#include <stddef.h>
#include <stdint.h>
#include "MacroPad.h"

// Why the pad is offline, for the status bar
enum class LinkState { NoWifi, NoBroker, NoBridge, Online };

// The screen and the input: one button per prompt plus a status bar.
// The layout comes from the screen size: a 2x2 grid with a preview of each prompt
// on the landscape 320x240 Core2, a column of labels on the portrait 135x240
// M5StickC Plus, and a column of cards with the full prompt on the portrait
// 540x960 e-paper of the M5Paper.
//  - Touch screen (Core2, M5Paper): tap a button.
//  - No touch (M5StickC Plus): button B moves the selection, button A sends it.
// On e-paper the screen is refreshed only when the status or the active prompt
// changes (never per typed character), in black and white.
class PadView {
public:
    static constexpr size_t MaxButtons = 8;

    void begin(const Prompt* prompts, size_t count);

    // down[i] is true while button i is pressed (several fingers allowed).
    // Call once per loop, after M5.update().
    void readInput(bool* down, size_t count);

    // Redraws only what changed. On e-paper the typing progress is not shown.
    void update(PadStatus status, LinkState link, int active, uint32_t typed, uint32_t total);

    bool touch() const { return touch_; }
    int selected() const { return selected_; }

private:
    struct Rect {
        int x, y, w, h;
        bool contains(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    };

    void layout();
    void drawHeader(PadStatus status, LinkState link);
    void drawFooter();
    void drawButton(size_t index, bool active);
    void drawProgress(size_t index, uint32_t typed, uint32_t total);
    void drawWrapped(const char* text, int x, int y, int maxWidth, int maxLines, int lineHeight);
    int hitTest(int x, int y) const;

    const Prompt* prompts_ = nullptr;
    size_t count_ = 0;
    Rect buttons_[MaxButtons] = {};
    int width_ = 0, height_ = 0, header_ = 0, footer_ = 0, pad_ = 0, radius_ = 0;
    bool touch_ = false, narrow_ = false, large_ = false, epd_ = false;
    int selected_ = 0;

    bool drawn_ = false;
    PadStatus status_ = PadStatus::Offline;
    LinkState link_ = LinkState::NoWifi;
    int active_ = -1, drawnSelected_ = -1;
    int progressWidth_ = -1;
};
