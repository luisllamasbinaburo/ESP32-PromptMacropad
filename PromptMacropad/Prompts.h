/***************************************************
Copyright (c) 2026 Luis Llamas
(www.luisllamas.es)

Licensed under the MIT License. See LICENSE.
****************************************************/

#pragma once
#include <stddef.h>

struct Prompt {
    const char* label;  // shown on the button
    const char* text;   // typed on the computer by the PC bridge
};

// The text travels as UTF-8 and the bridge types it as Unicode, so accents and
// other languages work whatever the keyboard layout. No tabs or line breaks:
// Enter is never pressed, you send the prompt yourself. Up to 2048 bytes each.
// The screen fonts only have ASCII, so keep the labels in plain ASCII.
// Add or remove entries freely (up to 8); the screen lays out one button per prompt.
constexpr Prompt Prompts[] = {
    {"Review diff",
     "Review this diff. Look for bugs, regressions and edge cases. "
     "For each finding give the file, the line and the reason. Focus on real problems."},
    {"Write tests",
     "Write tests for the current changes. Follow the project conventions, "
     "cover the expected behaviour and the edge cases, and run the relevant tests."},
    {"Explain code",
     "Explain the selected code: what it does, how the data flows, "
     "what it depends on and which assumptions could break it."},
    {"Refactor",
     "Refactor the selected code to make it clearer and remove duplication, "
     "keeping the behaviour and the public API. Check the changes with the existing tests."}
};

constexpr size_t PromptCount = sizeof(Prompts) / sizeof(Prompts[0]);
