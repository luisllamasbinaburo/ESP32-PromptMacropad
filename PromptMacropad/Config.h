/***************************************************
Copyright (c) 2026 Luis Llamas
(www.luisllamas.es)

Licensed under the MIT License. See LICENSE.
****************************************************/

#pragma once
#include <stdint.h>

// ---------------------------------------------------------------- MQTT
// One macropad and one PC bridge share a device ID. Change it here, in the bridge
// (--device) and in broker/acl if you run more than one pair on the same broker.
#define MACROPAD_DEVICE "Device1"
#define PROMPT_TOPIC "PromptMacropad/" MACROPAD_DEVICE "/prompt"
#define STATE_TOPIC "PromptMacropad/" MACROPAD_DEVICE "/state"

namespace Config {
// A press must stay stable this long to count (filters bounces and grazes).
constexpr uint32_t DebounceMs = 35;
// After the bridge appears, wait this long before accepting a press.
constexpr uint32_t ConnectDelayMs = 700;
// The bridge must acknowledge a prompt within this time, or it is given up.
constexpr uint32_t AckTimeoutMs = 3000;
// The bridge publishes its state every 250 ms. Without one for this long, it is offline.
constexpr uint32_t HeartbeatTimeoutMs = 2500;
constexpr uint32_t MqttRetryMs = 3000;
// Screen brightness for LCD boards, 0..255. Ignored on e-paper (M5Paper).
constexpr uint8_t Brightness = 128;
}
