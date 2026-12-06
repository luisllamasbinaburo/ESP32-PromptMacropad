/***************************************************
Copyright (c) 2026 Luis Llamas
(www.luisllamas.es)

Licensed under the MIT License. See LICENSE.
****************************************************/

#pragma once
#include <stddef.h>
#include <stdint.h>
#include "Prompts.h"

// Turns "button down" samples into prompts sent to the PC bridge, and follows
// what the bridge reports back. It has no Arduino or M5 dependencies, so the same
// controller runs in the native tests and in the simulator.
//
// The link (MQTT on the device, a fake one in tests) only needs:
//   bool online()                          WiFi, broker and a live bridge heartbeat
//   bool busy()                            the bridge is typing something
//   bool send(uint32_t seq, const Prompt&) publish one prompt, once
//   Ack  ack(uint32_t seq, uint32_t& typed, uint32_t& total)
//                                          what the bridge says about that seq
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
        // A button held at boot, on reconnection or while busy must be released first.
        if (!stable_ && enabled) armed_ = true;
        return false;
    }

private:
    bool raw_ = false, stable_ = false, armed_ = false;
    uint32_t changed_ = 0;
};

// Longest prompt text, in UTF-8 bytes
constexpr size_t MaxPromptBytes = 2048;

// What the bridge says about one prompt we sent
enum class Ack { None, Typing, Typed, Rejected, Cancelled };

enum class PadStatus {
    Offline,        // no WiFi, broker or bridge
    Connecting,     // the bridge just appeared: wait a moment before accepting presses
    Ready,
    Sending,        // published, waiting for the bridge to take it
    Typing,         // the bridge is typing it on the PC
    InvalidPrompt,  // the prompt text cannot be sent (empty, too long, control characters)
    SendFailed,     // the publish failed
    NoAnswer,       // the bridge never acknowledged it
    Rejected,       // the bridge refused it (busy, invalid, no window to type into)
    Cancelled       // the bridge stopped typing (the focus moved to another window)
};

template<class Link, size_t N>
class MacroPad {
public:
    static constexpr size_t MaxTextBytes = MaxPromptBytes;

    MacroPad(Link& link, const Prompt (&prompts)[N], uint32_t debounceMs,
             uint32_t connectDelayMs, uint32_t ackTimeoutMs)
        : link_(link), prompts_(prompts), debounceMs_(debounceMs),
          connectDelayMs_(connectDelayMs), ackTimeoutMs_(ackTimeoutMs) {}

    void update(const bool (&down)[N], uint32_t now) {
        const bool online = link_.online();
        if (!initialized_ || online != online_) {
            initialized_ = true;
            online_ = online;
            onlineAt_ = now;
            // Forget what was in flight: a reconnection never resends anything.
            pending_ = 0;
            active_ = -1;
            typed_ = total_ = 0;
            for (size_t i = 0; i < N; ++i) buttons_[i].reset(down[i], now);
            status_ = online ? PadStatus::Connecting : PadStatus::Offline;
        }

        if (pending_) followAck(now);

        const bool settled = online && uint32_t(now - onlineAt_) >= connectDelayMs_;
        const bool canStart = settled && !pending_ && !link_.busy();
        int selected = -1;
        // Update ALL buttons, even while busy: presses then are discarded.
        // When several buttons fire together, the lowest index wins.
        for (size_t i = 0; i < N; ++i) {
            if (buttons_[i].update(down[i], now, canStart, debounceMs_) && selected < 0)
                selected = static_cast<int>(i);
        }
        if (!settled) return;
        if (status_ == PadStatus::Connecting) status_ = PadStatus::Ready;
        if (selected < 0) return;

        active_ = selected;
        typed_ = total_ = 0;
        if (!validText(prompts_[selected].text)) {
            status_ = PadStatus::InvalidPrompt;
            return;
        }
        const uint32_t seq = ++seq_;
        if (!link_.send(seq, prompts_[selected])) {
            status_ = PadStatus::SendFailed;  // never retried: press again
            return;
        }
        pending_ = seq;
        sentAt_ = now;
        status_ = PadStatus::Sending;
    }

    PadStatus status() const { return status_; }
    // The prompt being sent or typed, or the last one pressed after an error (-1: none)
    int activePrompt() const { return active_; }
    // Typing progress reported by the bridge, in characters
    uint32_t typed() const { return typed_; }
    uint32_t total() const { return total_; }

    // 1..MaxTextBytes bytes of well-formed UTF-8 with no control characters.
    // The bridge checks it again; this only avoids sending what it would reject.
    static bool validText(const char* text) {
        if (!text || !*text) return false;
        size_t i = 0;
        while (text[i]) {
            const uint8_t c = static_cast<uint8_t>(text[i]);
            size_t extra;
            if (c < 0x20 || c == 0x7F) return false;
            else if (c < 0x80) extra = 0;
            else if (c >= 0xC2 && c <= 0xDF) extra = 1;
            else if (c >= 0xE0 && c <= 0xEF) extra = 2;
            else if (c >= 0xF0 && c <= 0xF4) extra = 3;
            else return false;
            for (size_t k = 1; k <= extra; ++k)
                if ((static_cast<uint8_t>(text[i + k]) & 0xC0) != 0x80) return false;
            i += extra + 1;
            if (i > MaxTextBytes) return false;
        }
        return true;
    }

private:
    void followAck(uint32_t now) {
        uint32_t typed = 0, total = 0;
        switch (link_.ack(pending_, typed, total)) {
            case Ack::Typing:
                status_ = PadStatus::Typing;
                typed_ = typed;
                total_ = total;
                break;
            case Ack::Typed:
                pending_ = 0;
                active_ = -1;
                typed_ = total_ = 0;
                status_ = PadStatus::Ready;
                break;
            case Ack::Rejected:
                pending_ = 0;
                status_ = PadStatus::Rejected;
                break;
            case Ack::Cancelled:
                pending_ = 0;
                status_ = PadStatus::Cancelled;
                break;
            case Ack::None:
                // Once typing, a dead bridge shows up as offline; only a lost publish times out.
                if (status_ == PadStatus::Sending && uint32_t(now - sentAt_) >= ackTimeoutMs_) {
                    pending_ = 0;
                    status_ = PadStatus::NoAnswer;
                }
                break;
        }
    }

    Link& link_;
    const Prompt (&prompts_)[N];
    DebouncedButton buttons_[N];
    const uint32_t debounceMs_, connectDelayMs_, ackTimeoutMs_;
    bool initialized_ = false, online_ = false;
    uint32_t onlineAt_ = 0, sentAt_ = 0;
    uint32_t seq_ = 0, pending_ = 0;  // pending_ = seq waiting for the bridge (0: none)
    uint32_t typed_ = 0, total_ = 0;
    int active_ = -1;
    PadStatus status_ = PadStatus::Offline;
};
