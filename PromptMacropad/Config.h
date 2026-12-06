/***************************************************
Copyright (c) 2026 Luis Llamas
(www.luisllamas.es)

Licensed under the MIT License. See LICENSE.
****************************************************/

#pragma once
#include <stdint.h>

namespace Config {
// A touch must stay on the same button this long to count (filters grazes).
constexpr uint32_t DebounceMs = 35;
// After USB connects or wakes up, wait before accepting a tap.
constexpr uint32_t ConnectDelayMs = 700;
// Minimum time between two typed characters. Raise it if the PC drops characters.
constexpr uint32_t CharacterDelayMs = 8;
// Must match the keyboard layout selected in the operating system.
constexpr bool SpanishKeyboard = false;  // false: US English, true: Spanish (Spain)
// Screen brightness for LCD boards (CoreS3), 0..255. Ignored on e-paper.
constexpr uint8_t Brightness = 128;
}
