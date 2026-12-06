# ESP32 Prompt Macropad

A touch screen full of prompts for your AI assistant. Tap one and the M5Stack **CoreS3** or **PaperS3** types it on your computer as a USB keyboard, ready for you to review and send.

<p align="center">
  <img src="docs/images/demo.gif" alt="A CoreS3 with four prompt buttons next to a chat window: tapping Review diff types the prompt into the chat box key by key, the user sends it, then Explain code is typed" width="820">
</p>

<p align="center">
  <img alt="Platform: ESP32-S3" src="https://img.shields.io/badge/platform-ESP32--S3-E7352C">
  <img alt="Device: M5Stack CoreS3" src="https://img.shields.io/badge/device-M5Stack%20CoreS3-555555">
  <img alt="Device: M5Stack PaperS3" src="https://img.shields.io/badge/device-M5Stack%20PaperS3-555555">
  <img alt="Framework: Arduino" src="https://img.shields.io/badge/framework-Arduino-00979D">
  <img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-blue">
</p>

When you work with a coding assistant you type the same requests again and again: *review this diff*, *write tests*, *explain this code*... This project puts them on a button. The ESP32-S3 shows up on the computer as a normal USB keyboard, so it works with any chat, IDE or terminal, on any operating system, with no app, driver, WiFi or API key. It only types: **Enter is never pressed**, so you can add context and decide when to send.

## Features

- **One big button per prompt**, laid out automatically: a 2x2 grid on the landscape CoreS3, a column of cards on the portrait PaperS3 that shows each prompt in full.
- **Works everywhere**: it is a USB HID keyboard, so the text goes wherever the cursor is.
- **Never sends anything**: no Enter, no line breaks. You review the text and send it yourself.
- **Safe typing**: a prompt is checked as a whole before the first key, a held finger never repeats it, taps during a prompt are ignored, and a USB disconnection cancels it instead of replaying it later.
- **Live feedback**: status in the header and a progress bar on the button being typed (on e-paper, only the changes of state, to avoid a refresh per character).
- **US or Spanish keyboard layout**, to match the one selected in your operating system.
- **Tested logic**: the controller has no hardware dependencies and comes with 13 native test scenarios, and a PC simulator draws the images of this README with the real screen code.

<p align="center">
  <img src="docs/images/papers3.png" alt="The PaperS3 e-paper screen: four cards with the label and the full text of each prompt; on the right the Write tests card is black while it is being typed" width="600">
</p>

## How it works

<p align="center">
  <img src="docs/images/how-it-works.svg" alt="Touch screen, then MacroPad, then USB keyboard, then your PC. Enter is never pressed." width="860">
</p>

1. **Touch** (`PadView`): the screen is split into one rectangle per prompt. Every loop, each finger on the screen marks the button below it as *down*, the same signal a physical button would give.
2. **Controller** (`MacroPad`): a debouncer per button turns those samples into one clean *tap*. A button must be released before it can fire again, so a finger resting on the screen at power-up or while USB reconnects does nothing. Only one prompt is typed at a time; if several buttons are tapped together, the first one wins.
3. **Validation**: before the first key, the whole prompt must be 1..2048 printable ASCII characters that the selected layout can type. If not, nothing is typed. USB keyboards send keys, not Unicode, so accents or emoji cannot be typed this way.
4. **Typing**: one character every 8 ms through the ESP32-S3 native USB (TinyUSB). If the USB endpoint is busy it waits; if the computer disconnects or sleeps, the prompt is cancelled and never resumed.

## Hardware

Any board with an **ESP32-S3** and native USB can be a keyboard. The classic ESP32 cannot.

| Device | Screen | Status |
|---|---|---|
| M5Stack CoreS3 | 320x240 LCD, touch | 🟡 compiles, not tested |
| M5Stack PaperS3 | 540x960 e-paper, touch | 🟡 compiles, not tested |
| M5StickC Plus, Core2, M5Paper | | ❌ classic ESP32, no native USB |

Nothing else is needed: just the USB-C cable (a **data** cable) to the computer.

## Controls

| Action | Result |
|---|---|
| Tap a button | Types its prompt where the cursor is |
| Keep the finger down | Types it once; lift and tap again to repeat |
| Tap while typing | Ignored |
| Unplug or sleep the computer | Cancels the prompt being typed |

The header shows the status: **Connect USB**, **Starting**, **Ready**, **Typing...**, **Bad prompt** (the text cannot be typed with the selected layout) or **USB error**.

## Getting started

### Arduino IDE

1. Install the **esp32** boards by Espressif Systems, version **4.0.0** or later (*Tools → Board → Boards Manager*). If it is not listed, add `https://espressif.github.io/arduino-esp32/package_esp32_index.json` to *File → Preferences → Additional boards manager URLs*.
2. Install **M5Unified** **0.3.1** or later from the Library Manager. It installs **M5GFX** 0.3.1 too.
3. Open [`PromptMacropad/PromptMacropad.ino`](PromptMacropad/PromptMacropad.ino).
4. Select the board and, on both, **USB Mode → USB-OTG (TinyUSB)** and **USB CDC On Boot → Enabled**:

   | | CoreS3 | PaperS3 |
   |---|---|---|
   | *Tools → Board* | **M5CoreS3** | **ESP32S3 Dev Module** |
   | Flash Size | (default) 16MB | **16MB (128Mb)** |
   | Partition Scheme | (default) | **16M Flash (3MB APP/9.9MB FATFS)** |
   | PSRAM | (default) | **OPI PSRAM** |

5. Upload. After that, the USB port is shared by the keyboard and a serial console (115200 baud) with status messages. If the board stops showing a port, put it in download mode (see the board's documentation) and upload again.

The sketch stops with a clear `#error` if the board is not an ESP32-S3 or the USB mode is not TinyUSB.

### Command line

```bash
arduino-cli compile -b "esp32:esp32:m5stack_cores3:USBMode=default,CDCOnBoot=cdc" PromptMacropad
arduino-cli compile -b "esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,PSRAM=opi,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB" PromptMacropad
```

Add `--upload -p <port>` to flash.

### Using it

1. Plug it into the computer and wait for **Ready**.
2. Click the text box of your assistant (and select the code, or paste the diff, if the prompt needs it).
3. Tap a prompt, read it and press Enter yourself.

Keep the operating system layout equal to `SpanishKeyboard`, Caps Lock off, and do not hold modifier keys on your real keyboard while it types.

## Configuration

Prompts are in [`PromptMacropad/Prompts.h`](PromptMacropad/Prompts.h): a label for the button and the text to type. Add or remove entries and the screen lays itself out again (up to 8).

```cpp
constexpr Prompt Prompts[] = {
    {"Review diff",
     "Review this diff. Look for bugs, regressions and edge cases. "
     "For each finding give the file, the line and the reason. Focus on real problems."},
    // ...
};
```

The text must be printable ASCII: write `revision`, not `revisión`; no tabs or line breaks.

The rest is in [`PromptMacropad/Config.h`](PromptMacropad/Config.h):

| Constant | Default | Meaning |
|---|---|---|
| `DebounceMs` | `35` | How long a finger must stay on a button to count |
| `ConnectDelayMs` | `700` | Wait after USB connects or wakes before accepting taps |
| `CharacterDelayMs` | `8` | Time between keys; raise it if the computer drops characters |
| `SpanishKeyboard` | `false` | `false`: US English layout, `true`: Spanish (Spain). Must match the OS |
| `Brightness` | `128` | LCD brightness (CoreS3), 0..255 |

Other layouts (for example Latin American Spanish) need their own table in the ESP32 core. The Spanish table cannot type `^`, `` ` `` and `~`, which need dead keys: a prompt that contains them is rejected as a whole.

## Tests

The controller (`MacroPad.h`) has no Arduino dependencies. The native tests run it against a fake keyboard: the four real prompts, bounce, held finger, finger down at power-up, taps while typing, simultaneous taps, disconnection in the middle of a prompt, reconnection, busy USB endpoint, failed key report, invalid or unsupported characters, typing progress and `millis()` overflow.

```bash
cmake -S tests -B tests/build
cmake --build tests/build --config Release
ctest --test-dir tests/build -C Release --output-on-failure
```

## Simulator

[`tools/simulator`](tools/simulator) compiles the real `MacroPad` and `PadView` on a PC against a fake M5Unified, taps the virtual screen and writes the images of this README. It needs CMake, a C++17 compiler and the M5GFX library installed (it reads the fonts from there). From the repository root:

```bash
bash tools/simulator/make_images.sh
```

It writes `docs/images/demo.gif` and `papers3.png`. See [its README](tools/simulator/README.md).

## Project structure

```
PromptMacropad/
├── PromptMacropad.ino   # setup/loop, USB keyboard
├── Prompts.h            # the prompts
├── Config.h             # timings and keyboard layout
├── MacroPad.h           # taps -> typed prompt (no hardware dependencies)
└── PadView.h/.cpp       # touch layout and drawing (M5Unified)
tests/                   # native tests of MacroPad
tools/simulator/         # PC simulator that draws docs/images
```

## License

MIT. See [LICENSE](LICENSE).

Made by [Luis Llamas](https://www.luisllamas.es).
