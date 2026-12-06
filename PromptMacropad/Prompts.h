/***************************************************
Copyright (c) 2026 Luis Llamas
(www.luisllamas.es)

Licensed under the MIT License. See LICENSE.
****************************************************/

#pragma once
#include <stddef.h>

struct Prompt {
    const char* label;  // shown big on the button
    const char* text;   // typed on the computer
};

// Printable ASCII only (32..126): no accents, tabs or line breaks. USB HID sends
// key presses, not Unicode, so anything else is rejected before typing starts.
// Up to 2048 characters each. Enter is never pressed: you send the prompt yourself.
// Add or remove entries freely; the screen lays out one button per prompt.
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
