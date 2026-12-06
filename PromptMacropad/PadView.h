/***************************************************
Copyright (c) 2026 Luis Llamas
(www.luisllamas.es)

Licensed under the MIT License. See LICENSE.
****************************************************/

#pragma once
#include <stddef.h>
#include <stdint.h>
#include "MacroPad.h"

// The touch screen: one big button per prompt plus a status bar.
// The layout comes from the screen size, so the same code fills the landscape
// 320x240 LCD of the CoreS3 and the portrait 540x960 e-paper of the PaperS3.
class PadView {
public:
    static constexpr size_t MaxButtons = 8;

    void begin(const Prompt* prompts, size_t count);

    // down[i] is true while a finger is on button i (several fingers allowed).
    void readTouch(bool* down, size_t count) const;

    // Redraws only what changed. On e-paper the typing progress is not shown,
    // to avoid a refresh per character.
    void update(PadStatus status, int active, size_t typed);

private:
    struct Rect {
        int x, y, w, h;
        bool contains(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    };

    void layout();
    void drawHeader(PadStatus status);
    void drawButton(size_t index, bool active);
    void drawProgress(size_t index, size_t typed);
    void drawWrapped(const char* text, int x, int y, int maxWidth, int maxLines, int lineHeight);
    int hitTest(int x, int y) const;

    const Prompt* prompts_ = nullptr;
    size_t count_ = 0;
    Rect buttons_[MaxButtons] = {};
    int width_ = 0, height_ = 0, header_ = 0, pad_ = 0, radius_ = 0;
    bool epd_ = false, large_ = false;

    bool drawn_ = false;
    PadStatus status_ = PadStatus::Disconnected;
    int active_ = -1;
    int progressWidth_ = -1;
};
