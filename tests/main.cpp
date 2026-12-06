#include <cstdlib>
#include <iostream>
#include <string>
#include "../PromptMacropad/MacroPad.h"
#include "../PromptMacropad/Config.h"

#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << __func__ << ":" << __LINE__ << " failed: " #condition "\n"; \
    std::exit(1); } } while (false)

struct FakeKeyboard {
    bool online = true, writable = true, fail = false;
    uint8_t unsupported = 0;
    std::string typed;
    int releases = 0;
    bool connected() { return online; }
    bool ready() { return writable; }
    bool supports(uint8_t c) { return c != unsupported; }
    bool write(uint8_t c) {
        if (fail) return false;
        typed += static_cast<char>(c);
        return true;
    }
    void releaseAll() { ++releases; }
};

constexpr Prompt TestPrompts[] = {
    {"Diff", "Review this diff."}, {"Tests", "Write tests."},
    {"Explain", "Explain this code."}, {"Refactor", "Refactor this code."}
};

struct Rig {
    FakeKeyboard keyboard;
    MacroPad<FakeKeyboard, 4> pad;
    bool down[4] = {};
    uint32_t now = 0;
    explicit Rig(const Prompt (&prompts)[4] = TestPrompts)
        : pad(keyboard, prompts, 35, 100, 8) {}
    void tick(uint32_t count = 1) {
        for (uint32_t i = 0; i < count; ++i) pad.update(down, now++);
    }
    void boot() { tick(160); CHECK(pad.status() == PadStatus::Ready); }
    void press(size_t key) { down[key] = true; tick(36); }
    void release(size_t key) { down[key] = false; tick(36); }
};

void realPrompts() {
    for (const Prompt& prompt : Prompts)
        CHECK((MacroPad<FakeKeyboard, 4>::validText(prompt.text)));
    Rig r(Prompts);
    r.boot();
    for (size_t key = 0; key < 4; ++key) {
        r.keyboard.typed.clear();
        r.press(key);
        r.tick(2500);
        CHECK(r.keyboard.typed == Prompts[key].text);
        CHECK(r.keyboard.typed.find('\n') == std::string::npos);
        r.release(key);
    }
}

void heldButtonAndSecondPress() {
    Rig r; r.boot(); r.press(0); r.tick(1000);
    CHECK(r.keyboard.typed == TestPrompts[0].text);
    r.tick(1000); // Holding never repeats.
    CHECK(r.keyboard.typed == TestPrompts[0].text);
    r.release(0); r.press(0); r.tick(1000);
    CHECK(r.keyboard.typed == std::string(TestPrompts[0].text) + TestPrompts[0].text);
}

void bounceDoesNotDuplicate() {
    Rig r; r.boot();
    for (int i = 0; i < 10; ++i) { r.down[0] = !r.down[0]; r.tick(3); }
    CHECK(r.keyboard.typed.empty());
    r.press(0); r.tick(300);
    for (int i = 0; i < 10; ++i) { r.down[0] = !r.down[0]; r.tick(3); }
    r.tick(300);
    CHECK(r.keyboard.typed == TestPrompts[0].text);
}

void heldAtBoot() {
    Rig r; r.down[0] = true; r.boot(); r.tick(500);
    CHECK(r.keyboard.typed.empty());
    r.release(0); r.press(0); r.tick(300);
    CHECK(r.keyboard.typed == TestPrompts[0].text);
}

void busyPressIsDiscarded() {
    Rig r; r.boot(); r.press(0); r.press(1); r.tick(500);
    CHECK(r.keyboard.typed == TestPrompts[0].text);
    r.release(1); r.press(1); r.tick(300);
    CHECK(r.keyboard.typed == std::string(TestPrompts[0].text) + TestPrompts[1].text);
}

void simultaneousPressesChooseFirst() {
    Rig r; r.boot();
    r.down[0] = r.down[1] = r.down[2] = r.down[3] = true;
    r.tick(1000);
    CHECK(r.keyboard.typed == TestPrompts[0].text);
}

void offlineAndReconnect() {
    Rig r; r.keyboard.online = false; r.tick(200); r.press(0); r.tick(500);
    CHECK(r.keyboard.typed.empty());
    r.keyboard.online = true; r.tick(500);
    CHECK(r.keyboard.typed.empty()); // Held during reconnect is not replayed.
    r.release(0); r.press(0); r.tick(32);
    CHECK(!r.keyboard.typed.empty());
    CHECK(r.keyboard.typed.size() < std::string(TestPrompts[0].text).size());
    r.keyboard.online = false; r.tick();
    CHECK(r.pad.status() == PadStatus::Disconnected);
    const std::string partial = r.keyboard.typed;
    r.keyboard.online = true; r.tick(1000);
    CHECK(r.keyboard.typed == partial); // Partial macro was cancelled.
    r.release(0); r.press(0); r.tick(500);
    CHECK(r.keyboard.typed == partial + TestPrompts[0].text);
}

void busyUsbEndpointPauses() {
    Rig r; r.boot(); r.keyboard.writable = false; r.press(2); r.tick(200);
    CHECK(r.keyboard.typed.empty());
    CHECK(r.pad.status() == PadStatus::Typing);
    r.keyboard.writable = true; r.tick(500);
    CHECK(r.keyboard.typed == TestPrompts[2].text);
}

void invalidTextNeverSendsPrefix() {
    constexpr Prompt invalid[] = {
        {"Newline", "prefix\nsubmit"}, {"UTF8", "revisi\xc3\xb3n"},
        {"Tab", "prefix\t"}, {"Empty", ""}
    };
    Rig r(invalid); r.boot();
    for (size_t i = 0; i < 4; ++i) {
        r.press(i); r.tick(100);
        CHECK(r.pad.status() == PadStatus::InvalidPrompt);
        CHECK(r.keyboard.typed.empty());
        r.release(i);
    }
    std::string maxText(2048, 'a');
    CHECK((MacroPad<FakeKeyboard, 4>::validText(maxText.c_str())));
    maxText += 'a';
    CHECK((!MacroPad<FakeKeyboard, 4>::validText(maxText.c_str())));
    CHECK((!MacroPad<FakeKeyboard, 4>::validText(nullptr)));
}

void failedWriteCancels() {
    Rig r; r.boot(); r.press(3); r.keyboard.fail = true; r.tick(100);
    CHECK(r.keyboard.typed.empty());
    CHECK(r.pad.status() == PadStatus::WriteError);
    CHECK(r.keyboard.releases >= 2);
    r.keyboard.fail = false; r.tick(500);
    CHECK(r.keyboard.typed.empty());
    r.release(3); r.press(3); r.tick(500);
    CHECK(r.keyboard.typed == TestPrompts[3].text);
}

void unsupportedLayoutCharacterRejectsWholePrompt() {
    Rig r; r.keyboard.unsupported = '.'; r.boot(); r.press(0); r.tick(300);
    CHECK(r.keyboard.typed.empty());
    CHECK(r.pad.status() == PadStatus::InvalidPrompt);
}

void typedCountTracksProgress() {
    Rig r; r.boot(); CHECK(r.pad.typedCount() == 0);
    r.press(1); r.tick(40);
    CHECK(r.pad.activePrompt() == 1);
    CHECK(r.pad.typedCount() == r.keyboard.typed.size());
    CHECK(r.pad.typedCount() > 0);
    r.tick(1000);
    CHECK(r.pad.typedCount() == 0); // Idle again once the prompt is complete.
    CHECK(r.pad.activePrompt() == -1);
}

void millisWraparound() {
    Rig r; r.now = UINT32_MAX - 190; r.boot(); r.press(0); r.tick(300);
    CHECK(r.keyboard.typed == TestPrompts[0].text);
}

int main() {
    realPrompts(); heldButtonAndSecondPress(); bounceDoesNotDuplicate(); heldAtBoot();
    busyPressIsDiscarded(); simultaneousPressesChooseFirst(); offlineAndReconnect();
    busyUsbEndpointPauses(); invalidTextNeverSendsPrefix(); failedWriteCancels(); millisWraparound();
    unsupportedLayoutCharacterRejectsWholePrompt(); typedCountTracksProgress();
    std::cout << "PASS: 13 scenarios, including real prompts, bounce, hold, reconnect, USB busy, invalid text, unsupported layout keys, typing progress and clock wrap.\n";
}
