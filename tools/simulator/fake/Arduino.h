// Minimal Arduino API for the PC simulator: a simulated clock, so every run
// produces exactly the same frames.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>

inline uint32_t g_simMillis = 0;

inline void SimAdvance(uint32_t ms) { g_simMillis += ms; }
inline uint32_t millis() { return g_simMillis; }
inline void delay(uint32_t ms) { SimAdvance(ms); }
