/***************************************************
Copyright (c) 2026 Luis Llamas
(www.luisllamas.es)

Prompt Macropad: a touch screen of prompts that the M5Stack CoreS3 or PaperS3
types on your computer as a USB keyboard. Enter is never pressed.

Licensed under the MIT License. See LICENSE.
****************************************************/

#include <Arduino.h>
#include "soc/soc_caps.h"

#if !CONFIG_IDF_TARGET_ESP32S3
#error "Select an ESP32-S3 board (M5CoreS3, or ESP32S3 Dev Module for the PaperS3). A classic ESP32 has no native USB."
#elif !SOC_USB_OTG_SUPPORTED || !defined(ARDUINO_USB_MODE) || ARDUINO_USB_MODE != 0
#error "Select Tools > USB Mode > USB-OTG (TinyUSB). Hardware CDC and JTAG cannot act as a keyboard."
#else

#include <M5Unified.h>
#include "USB.h"
#include "USBHIDKeyboard.h"
#include "tusb.h"
#include "Config.h"
#include "MacroPad.h"
#include "PadView.h"

static_assert(PromptCount <= PadView::MaxButtons, "Too many prompts for the screen.");

USBHIDKeyboard Keyboard;
USBHID Hid;

// The USB keyboard, as MacroPad sees it.
class HidOutput {
public:
    // A busy endpoint is not a disconnection: MacroPad pauses instead of cancelling.
    bool connected() { return static_cast<bool>(USB) && !tud_suspended(); }
    bool ready() { return Hid.ready(); }
    bool supports(uint8_t character) {
        const uint8_t* layout = Config::SpanishKeyboard ? KeyboardLayout_es_ES : KeyboardLayout_en_US;
        return character >= 32 && character <= 126 && layout[character] != 0;
    }
    bool write(uint8_t character) { return Keyboard.write(character) == 1; }
    void releaseAll() { Keyboard.releaseAll(); }
};

HidOutput Output;
MacroPad<HidOutput, PromptCount> Pad(Output, Prompts, Config::DebounceMs,
                                     Config::ConnectDelayMs, Config::CharacterDelayMs);
PadView View;

// Status changes on the serial console. The prompt text itself is never printed.
void logStatus(PadStatus status) {
    static PadStatus previous = PadStatus::Disconnected;
    if (status == previous) return;
    previous = status;
    if (!Serial) return;
    switch (status) {
        case PadStatus::Typing: Serial.printf("Typing: %s\n", Prompts[Pad.activePrompt()].label); break;
        case PadStatus::Ready: Serial.println("Ready. Send the prompt from the computer."); break;
        case PadStatus::InvalidPrompt: Serial.println("Invalid prompt: use 1..2048 printable ASCII characters the layout can type."); break;
        case PadStatus::WriteError: Serial.println("Key report failed. Prompt cancelled."); break;
        default: Serial.println("Waiting for USB."); break;
    }
}

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);  // Also starts Serial at 115200 (USB CDC); it never waits for a monitor.
    if (!M5.Display.isEPD()) M5.Display.setBrightness(Config::Brightness);
    View.begin(Prompts, PromptCount);
    View.update(Pad.status(), -1, 0);

    USB.productName("Prompt Macropad");
    Keyboard.begin(Config::SpanishKeyboard ? KeyboardLayout_es_ES : KeyboardLayout_en_US);
    USB.begin();
}

void loop() {
    M5.update();
    bool down[PromptCount];
    View.readTouch(down, PromptCount);
    Pad.update(down, millis());
    View.update(Pad.status(), Pad.activePrompt(), Pad.typedCount());
    logStatus(Pad.status());
    delay(1);
}

#endif
