/***************************************************
Copyright (c) 2026 Luis Llamas
(www.luisllamas.es)

Licensed under the MIT License. See LICENSE.
****************************************************/

#pragma once
#include <stddef.h>
#include <stdint.h>
#include "Prompts.h"

// Turns "button down" samples into typed prompts. It has no Arduino or M5
// dependencies, so the same controller runs in the native tests and the simulator.
// The output only needs connected(), ready(), supports(c), write(c) and releaseAll().
class DebouncedButton {
public:
    void reset(bool down, uint32_t now) {
        raw_ = stable_ = down;
        changed_ = now;
        armed_ = false;
    }

    bool update(bool down, uint32_t now, bool enabled, uint32_t debounceMs) {
        if (!enabled) armed_ = false;
        if (down != raw_) {
            raw_ = down;
            changed_ = now;
        }
        if (uint32_t(now - changed_) < debounceMs) return false;
        if (raw_ != stable_) {
            stable_ = raw_;
            if (stable_) {
                const bool fire = enabled && armed_;
                armed_ = false;
                return fire;
            }
        }
        // A button held at boot/reconnect or while busy must be released first.
        if (!stable_ && enabled) armed_ = true;
        return false;
    }

private:
    bool raw_ = false, stable_ = false, armed_ = false;
    uint32_t changed_ = 0;
};

enum class PadStatus { Disconnected, Connecting, Ready, Typing, InvalidPrompt, WriteError };

template<class Output, size_t N>
class MacroPad {
public:
    MacroPad(Output& output, const Prompt (&prompts)[N], uint32_t debounceMs,
             uint32_t connectDelayMs, uint32_t characterDelayMs)
        : output_(output), prompts_(prompts), debounceMs_(debounceMs),
          connectDelayMs_(connectDelayMs), characterDelayMs_(characterDelayMs) {}

    void update(const bool (&down)[N], uint32_t now) {
        const bool connected = output_.connected();
        if (!initialized_ || connected != connected_) {
            initialized_ = true;
            connected_ = connected;
            connectedAt_ = now;
            text_ = nullptr; // Drop the remainder. Never replay after reconnect.
            active_ = -1;
            for (size_t i = 0; i < N; ++i) buttons_[i].reset(down[i], now);
            status_ = connected ? PadStatus::Connecting : PadStatus::Disconnected;
            if (connected) output_.releaseAll();
        }

        const bool settled = connected && uint32_t(now - connectedAt_) >= connectDelayMs_;
        const bool canStart = settled && !text_;
        int selected = -1;
        // Update ALL buttons even while typing. Busy-time presses are discarded.
        // When several edges coincide, the lowest button index wins.
        for (size_t i = 0; i < N; ++i) {
            if (buttons_[i].update(down[i], now, canStart, debounceMs_) && selected < 0)
                selected = static_cast<int>(i);
        }
        if (!settled) return;
        if (status_ == PadStatus::Connecting) status_ = PadStatus::Ready;

        if (selected >= 0) {
            if (!validText(prompts_[selected].text) || !supportedText(prompts_[selected].text)) {
                status_ = PadStatus::InvalidPrompt;
                return; // Validate the entire string before sending any bytes.
            }
            text_ = prompts_[selected].text;
            active_ = selected;
            lastCharacter_ = now;
            status_ = PadStatus::Typing;
        }

        if (!text_ || uint32_t(now - lastCharacter_) < characterDelayMs_ || !output_.ready())
            return;

        if (!output_.write(static_cast<uint8_t>(*text_))) {
            text_ = nullptr;
            active_ = -1;
            output_.releaseAll();
            status_ = PadStatus::WriteError;
            return;
        }
        ++text_;
        lastCharacter_ = now;
        if (!*text_) {
            text_ = nullptr;
            active_ = -1;
            output_.releaseAll();
            status_ = PadStatus::Ready;
        }
    }

    PadStatus status() const { return status_; }
    int activePrompt() const { return active_; }
    // Characters of the active prompt already typed (0 when idle).
    size_t typedCount() const { return text_ ? size_t(text_ - prompts_[active_].text) : 0; }

    static bool validText(const char* text) {
        if (!text || !*text) return false;
        for (size_t i = 0; i <= 2048; ++i) {
            const uint8_t c = static_cast<uint8_t>(text[i]);
            if (!c) return true;
            if (i == 2048 || c < 32 || c > 126) return false;
        }
        return false;
    }

private:
    bool supportedText(const char* text) {
        for (; *text; ++text)
            if (!output_.supports(static_cast<uint8_t>(*text))) return false;
        return true;
    }

    Output& output_;
    const Prompt (&prompts_)[N];
    DebouncedButton buttons_[N];
    const uint32_t debounceMs_, connectDelayMs_, characterDelayMs_;
    bool initialized_ = false, connected_ = false;
    uint32_t connectedAt_ = 0, lastCharacter_ = 0;
    const char* text_ = nullptr;
    int active_ = -1;
    PadStatus status_ = PadStatus::Disconnected;
};
