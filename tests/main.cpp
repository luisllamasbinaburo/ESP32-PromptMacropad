// Native tests of the MacroPad controller (no Arduino, no M5): a fake MQTT link plays the PC bridge.
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
#include "../PromptMacropad/MacroPad.h"

#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << __func__ << ":" << __LINE__ << " failed: " #condition "\n"; \
    std::exit(1); } } while (false)

struct Sent { uint32_t seq; std::string label, text; };

struct FakeLink {
    bool up = true, bridgeBusy = false, publishOk = true;
    std::vector<Sent> sent;
    // What the bridge answers about one seq
    uint32_t ackSeq = 0, ackTyped = 0, ackTotal = 0;
    Ack ackResult = Ack::None;

    bool online() const { return up; }
    bool busy() const { return bridgeBusy; }
    bool send(uint32_t seq, const Prompt& p) {
        if (!publishOk) return false;
        sent.push_back({seq, p.label, p.text});
        return true;
    }
    Ack ack(uint32_t seq, uint32_t& typed, uint32_t& total) const {
        if (seq != ackSeq) return Ack::None;
        typed = ackTyped;
        total = ackTotal;
        return ackResult;
    }
    void answer(Ack result, uint32_t typed = 0, uint32_t total = 0) {
        ackSeq = sent.back().seq;
        ackResult = result;
        ackTyped = typed;
        ackTotal = total;
    }
};

constexpr Prompt TestPrompts[] = {
    {"Diff", "Review this diff."}, {"Tests", "Write tests."},
    {"Explain", "Explain this code."}, {"Refactor", "Refactor this code."}
};

constexpr uint32_t Debounce = 35, ConnectDelay = 100, AckTimeout = 3000;

struct Rig {
    FakeLink link;
    MacroPad<FakeLink, 4> pad;
    bool down[4] = {};
    uint32_t now;
    explicit Rig(const Prompt (&prompts)[4] = TestPrompts, uint32_t start = 0)
        : pad(link, prompts, Debounce, ConnectDelay, AckTimeout), now(start) {}
    void tick(uint32_t count = 1) {
        for (uint32_t i = 0; i < count; ++i) pad.update(down, now++);
    }
    void boot() { tick(160); CHECK(pad.status() == PadStatus::Ready); }
    void press(size_t key) { down[key] = true; tick(Debounce + 1); }
    void release(size_t key) { down[key] = false; tick(Debounce + 1); }
    void tap(size_t key) { press(key); release(key); }
    // The bridge takes the prompt, types it and finishes
    void typeAll() {
        link.answer(Ack::Typing, 0, 10);
        tick();
        link.answer(Ack::Typed, 10, 10);
        tick();
    }
};

using Pad = MacroPad<FakeLink, 4>;

void realPrompts() {
    for (const Prompt& prompt : Prompts) CHECK(Pad::validText(prompt.text));
    Rig r(Prompts);
    r.boot();
    for (size_t key = 0; key < 4; ++key) {
        r.tap(key);
        CHECK(r.pad.status() == PadStatus::Sending);
        CHECK(r.link.sent.back().text == Prompts[key].text);
        CHECK(r.link.sent.back().label == Prompts[key].label);
        CHECK(r.link.sent.back().seq == key + 1);  // a new seq per press
        r.typeAll();
        CHECK(r.pad.status() == PadStatus::Ready);
    }
    CHECK(r.link.sent.size() == 4);
}

void progressIsReported() {
    Rig r;
    r.boot();
    r.tap(2);
    CHECK(r.pad.activePrompt() == 2);
    r.link.answer(Ack::Typing, 4, 18);
    r.tick();
    CHECK(r.pad.status() == PadStatus::Typing);
    CHECK(r.pad.typed() == 4 && r.pad.total() == 18);
    r.link.answer(Ack::Typed, 18, 18);
    r.tick();
    CHECK(r.pad.status() == PadStatus::Ready && r.pad.activePrompt() == -1);
}

void bounceIsIgnored() {
    Rig r;
    r.boot();
    for (int i = 0; i < 5; ++i) {
        r.down[0] = true; r.tick(5);
        r.down[0] = false; r.tick(5);
    }
    r.tick(100);
    CHECK(r.link.sent.empty());
}

void heldButtonSendsOnce() {
    Rig r;
    r.boot();
    r.press(1);
    r.typeAll();
    r.tick(5000);  // still held
    CHECK(r.link.sent.size() == 1);
    r.release(1);
    r.tap(1);
    CHECK(r.link.sent.size() == 2);
}

void heldAtBootNeedsRelease() {
    Rig r;
    r.down[0] = true;
    r.tick(500);
    CHECK(r.pad.status() == PadStatus::Ready);
    CHECK(r.link.sent.empty());
    r.release(0);
    r.tap(0);
    CHECK(r.link.sent.size() == 1);
}

void pressesWhileBusyAreDropped() {
    Rig r;
    r.boot();
    r.tap(0);
    r.tap(1);  // waiting for the ack
    CHECK(r.link.sent.size() == 1);
    r.link.answer(Ack::Typing, 1, 10);
    r.tap(2);  // being typed
    CHECK(r.link.sent.size() == 1);
    r.link.answer(Ack::Typed, 10, 10);
    r.tick();
    r.link.bridgeBusy = true;  // the bridge is typing something else
    r.tap(3);
    CHECK(r.link.sent.size() == 1);
    r.link.bridgeBusy = false;
    r.tick(Debounce + 1);  // a released button arms again once the pad is free
    r.tap(3);
    CHECK(r.link.sent.size() == 2 && r.link.sent.back().label == "Refactor");
}

void pressHeldThroughBusyNeedsRelease() {
    Rig r;
    r.boot();
    r.tap(0);
    r.press(1);  // pressed while waiting
    r.typeAll();
    r.tick(200);
    CHECK(r.link.sent.size() == 1);  // not sent when the pad becomes free
    r.release(1);
    r.tap(1);
    CHECK(r.link.sent.size() == 2);
}

void simultaneousLowestWins() {
    Rig r;
    r.boot();
    r.down[3] = r.down[1] = true;
    r.tick(Debounce + 1);
    CHECK(r.link.sent.size() == 1 && r.link.sent[0].label == "Tests");
}

void noAnswerTimesOut() {
    Rig r;
    r.boot();
    r.tap(0);
    r.tick(AckTimeout);
    CHECK(r.pad.status() == PadStatus::NoAnswer);
    r.tap(0);  // the pad is free again; nothing was resent on its own
    CHECK(r.link.sent.size() == 2);
}

void typingDoesNotTimeOut() {
    Rig r;
    r.boot();
    r.tap(0);
    r.link.answer(Ack::Typing, 1, 2000);
    r.tick(AckTimeout * 3);
    CHECK(r.pad.status() == PadStatus::Typing);
}

void rejectedAndCancelled() {
    Rig r;
    r.boot();
    r.tap(0);
    r.link.answer(Ack::Rejected);
    r.tick();
    CHECK(r.pad.status() == PadStatus::Rejected);
    r.tap(1);
    r.link.answer(Ack::Typing, 3, 12);
    r.tick();
    r.link.answer(Ack::Cancelled, 5, 12);
    r.tick();
    CHECK(r.pad.status() == PadStatus::Cancelled);
    r.tap(2);
    CHECK(r.pad.status() == PadStatus::Sending && r.link.sent.size() == 3);
}

void staleAckIsIgnored() {
    Rig r;
    r.boot();
    r.tap(0);
    r.typeAll();
    r.tap(1);
    // The bridge still reports "typed" for the previous seq: that is not an answer to this one.
    r.tick(10);
    CHECK(r.pad.status() == PadStatus::Sending);
}

void offlineForgetsAndNeverResends() {
    Rig r;
    r.boot();
    r.tap(0);
    r.link.answer(Ack::Typing, 2, 17);
    r.tick();
    r.link.up = false;
    r.tick();
    CHECK(r.pad.status() == PadStatus::Offline && r.pad.activePrompt() == -1);
    r.tap(1);  // offline: nothing to send to
    r.link.up = true;
    r.tick();
    CHECK(r.pad.status() == PadStatus::Connecting);
    r.tick(ConnectDelay);
    CHECK(r.pad.status() == PadStatus::Ready);
    CHECK(r.link.sent.size() == 1);
    r.tap(1);
    CHECK(r.link.sent.size() == 2 && r.link.sent.back().seq == 2);
}

void heldThroughReconnectNeedsRelease() {
    Rig r;
    r.boot();
    r.link.up = false;
    r.tick();
    r.press(2);
    r.link.up = true;
    r.tick(500);
    CHECK(r.link.sent.empty());
    r.release(2);
    r.tap(2);
    CHECK(r.link.sent.size() == 1);
}

void failedPublishIsNotRetried() {
    Rig r;
    r.boot();
    r.link.publishOk = false;
    r.tap(0);
    CHECK(r.pad.status() == PadStatus::SendFailed);
    r.link.publishOk = true;
    r.tick(5000);
    CHECK(r.link.sent.empty());
    r.tap(0);
    CHECK(r.link.sent.size() == 1);
}

void invalidTextIsNotSent() {
    CHECK(!Pad::validText(""));
    CHECK(!Pad::validText(nullptr));
    CHECK(!Pad::validText("line\nbreak"));
    CHECK(!Pad::validText("tab\there"));
    CHECK(!Pad::validText("del\x7f"));
    CHECK(!Pad::validText("bad \xC3"));          // truncated sequence
    CHECK(!Pad::validText("bad \xC3\x28"));      // wrong continuation
    CHECK(!Pad::validText("overlong \xC0\xAF"));
    CHECK(Pad::validText("Revisi\xC3\xB3n del c\xC3\xB3" "digo, \xE2\x82\xAC y \xF0\x9F\x98\x80"));
    std::string longest(MaxPromptBytes, 'a'), tooLong(MaxPromptBytes + 1, 'a');
    CHECK(Pad::validText(longest.c_str()));
    CHECK(!Pad::validText(tooLong.c_str()));

    static constexpr Prompt Bad[] = {{"A", "ok"}, {"B", "two\nlines"}, {"C", "ok"}, {"D", "ok"}};
    Rig r(Bad);
    r.boot();
    r.tap(1);
    CHECK(r.pad.status() == PadStatus::InvalidPrompt);
    CHECK(r.link.sent.empty());
    r.tap(0);
    CHECK(r.link.sent.size() == 1);
}

void millisOverflow() {
    Rig r(TestPrompts, 0xFFFFFFFFu - 120);
    r.boot();  // crosses zero
    r.tap(0);
    CHECK(r.link.sent.size() == 1);
    r.tick(AckTimeout - 100);  // tap() already spent the release time after the send
    CHECK(r.pad.status() == PadStatus::Sending);
    r.tick(100);
    CHECK(r.pad.status() == PadStatus::NoAnswer);
}

int main() {
    realPrompts();
    progressIsReported();
    bounceIsIgnored();
    heldButtonSendsOnce();
    heldAtBootNeedsRelease();
    pressesWhileBusyAreDropped();
    pressHeldThroughBusyNeedsRelease();
    simultaneousLowestWins();
    noAnswerTimesOut();
    typingDoesNotTimeOut();
    rejectedAndCancelled();
    staleAckIsIgnored();
    offlineForgetsAndNeverResends();
    heldThroughReconnectNeedsRelease();
    failedPublishIsNotRetried();
    invalidTextIsNotSent();
    millisOverflow();
    std::cout << "All 17 MacroPad scenarios passed\n";
    return 0;
}
