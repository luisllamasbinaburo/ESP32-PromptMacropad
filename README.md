# ESP32 Prompt Macropad

A wireless pad of prompts for your AI assistant. Press one on an M5Stack **Core2**, an **M5Paper** or an **M5StickC Plus** and a small bridge on your PC types it where your cursor is, ready for you to review and send.

<p align="center">
  <img src="docs/images/demo.gif" alt="A Core2 with four prompt buttons next to a chat window, joined by a dashed WiFi arrow. The screen goes from No PC to Ready when the bridge starts; tapping Review diff makes the bridge type the prompt into the chat box while a progress bar fills on the button; the user sends it, then Explain code is typed" width="820">
</p>

<p align="center">
  <img alt="Platform: ESP32" src="https://img.shields.io/badge/platform-ESP32-E7352C">
  <img alt="Devices: M5Stack Core2, M5Paper, M5StickC Plus" src="https://img.shields.io/badge/devices-Core2%20%7C%20M5Paper%20%7C%20M5StickC%20Plus-FF6A13">
  <img alt="Framework: Arduino" src="https://img.shields.io/badge/framework-Arduino-00979D">
  <img alt="PC: .NET 8" src="https://img.shields.io/badge/PC-.NET%208-512BD4">
  <img alt="Protocol: MQTT" src="https://img.shields.io/badge/protocol-MQTT-660066">
  <img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-blue">
</p>

When you work with a coding assistant you type the same requests again and again: *review this diff*, *write tests*, *explain this code*... This project puts them on a button, with no cable to the computer. The ESP32 sends the prompt over WiFi and MQTT; a .NET bridge on the PC checks it and types it into the window that has the focus, as Unicode characters, so accents and any keyboard layout work. It only types: **Enter is never pressed**, so you can add context and decide when to send.

It follows the same design as [ESP32-ApproveButton](https://github.com/luisllamasbinaburo/ESP32-ApproveButton) (ESP32 + Mosquitto + .NET bridge), here with the data flowing from the button to the PC.

## Features

- **Wireless**: WiFi and MQTT to a bridge on the PC. Put the pad anywhere on your desk.
- **Works in any app**: the text goes wherever the cursor is, like a keyboard: chat, IDE, terminal...
- **Any language, any layout**: prompts are UTF-8 and typed as Unicode characters, so `revisión`, `ñ` or `€` work whatever keyboard layout the PC uses.
- **Never sends anything**: no Enter, no line breaks (the bridge refuses them). You review the text and send it yourself.
- **Safe typing**: one press types one prompt, once. A held button never repeats it, presses while busy are ignored, a lost connection never replays a prompt later, and typing stops if you move the focus to another window.
- **Live feedback**: status in the header (*No WiFi*, *No PC*, *Ready*, *Typing...*) and a progress bar on the button being typed (on the M5Paper, the card turns black instead).
- **Three devices**: a 2x2 touch grid with a preview of each prompt on the Core2; a column of cards with each prompt in full on the M5Paper e-paper, refreshed only when the status changes (never per character); a list driven with buttons A and B on the M5StickC Plus.
- **Tested logic**: 17 native scenarios for the controller, 41 checks for the bridge, an end-to-end test with a real Mosquitto broker, and a PC simulator that draws the images of this README with the real screen code.

<p align="center">
  <img src="docs/images/m5paper.png" alt="Two M5Paper e-paper screens with four cards showing the label and the full text of each prompt: Ready, and Typing... with the Write tests card in black" width="520">
  <img src="docs/images/stickc-plus.png" alt="Three M5StickC Plus screens with four prompt labels: No PC with a grey dot; Ready, with Write tests outlined while button B is pressed; and Typing..., with Explain code filled in orange and a progress bar at 45 percent" width="400">
</p>

## How it works

<p align="center">
  <img src="docs/images/how-it-works.svg" alt="Macropad, then MQTT broker over WiFi, then the PC bridge, then the focused window. The prompt goes right with its text, boot ID and seq; the state comes back every 250 ms. Enter is never pressed." width="860">
</p>

1. **Input** (`PadView`): on the Core2 and the M5Paper each finger marks the button under it as *down*; on the M5StickC Plus button B moves the selection and button A presses the selected prompt.
2. **Controller** (`MacroPad`): a debouncer per button turns those samples into one clean press. A button must be released before it can fire again, so a finger resting on the screen at power-up or when the bridge comes back does nothing. Only one prompt is in flight at a time.
3. **Send**: the prompt text (from `Prompts.h`) is published on `PromptMacropad/Device1/prompt` with a random boot ID and a sequence number. It is never resent on its own: if the bridge does not acknowledge it within 3 s, the screen says *No answer* and you press again.
4. **Bridge**: it ignores retained, foreign and repeated messages, refuses line breaks and control characters, and types the text with `SendInput` into the window that had the focus when it arrived. Every 250 ms it publishes its state with the answer for that prompt (`typing`, `typed`, `rejected` or `cancelled`) and the progress, which the pad shows.

The full protocol is in [docs/protocol.md](docs/protocol.md).

## Hardware

| Device | Input | Status |
|---|---|---|
| M5Stack Core2 | Tap a button on the touch screen | 🟡 not tested on hardware |
| M5Paper | Tap a card on the e-paper touch screen | 🟡 not tested on hardware |
| M5StickC Plus | Button B selects, button A sends | 🟡 not tested on hardware |

The firmware uses [M5Unified](https://github.com/m5stack/M5Unified), so other M5Stack devices with a screen should work too, but they are not compiled or tested. Nothing to wire.

On the PC you need **Windows** (the bridge types with `SendInput`), the **.NET 8 SDK** or later and an MQTT broker such as [Mosquitto](https://mosquitto.org/download/) on your LAN.

> The first version of this project was a USB keyboard for the ESP32-S3 (M5Stack CoreS3 and PaperS3), with no bridge. It is in the git history, at the commit tagged `usb-hid`.

## Controls

| Device | Action | Result |
|---|---|---|
| Core2, M5Paper | Tap a button | Sends its prompt to the bridge |
| M5StickC Plus | Button B (side) | Selects the next prompt |
| M5StickC Plus | Button A (front, under the screen) | Sends the selected prompt |
| All | Keep the button down | Sends it once; release and press again to repeat |
| All | Press while a prompt is being typed | Ignored |
| PC | Move the focus to another window while typing | Typing stops: *Cancelled* |

The header shows the status: **No WiFi**, **No broker**, **No PC** (no state from the bridge for 2.5 s), **Starting**, **Ready**, **Sending**, **Typing...**, **Bad prompt** (the text in `Prompts.h` cannot be sent), **Send failed**, **No answer**, **PC refused** (the bridge rejected it: busy, invalid text or no focused window; see its console) or **Cancelled**.

## Getting started

### 1. MQTT broker

Install [Mosquitto](https://mosquitto.org/download/). The repository includes a configuration and an ACL for two users: the bridge (`macropad-pc`) can only publish the state and read prompts, and the pad (`macropad`) the other way round. From the repository root, with the Mosquitto tools in the PATH:

```powershell
mosquitto_passwd -c broker/passwords macropad-pc
mosquitto_passwd broker/passwords macropad
mosquitto -c broker/mosquitto.conf -v
```

Use a different password for each user. `-c` creates the file: use it only for the first user. `broker/passwords` is ignored by git. The configuration uses relative paths, so run the broker from the repository root.

The ESP32 must reach the broker on TCP port 1883: on Windows, allow that port in the firewall for private networks. This is MQTT without TLS, meant for a trusted LAN. If you already have a broker, add the two users and the ACL of [`broker/acl`](broker/acl) to it.

### 2. Firmware (Arduino IDE)

1. Install the **esp32** boards by Espressif Systems, version **4.0.0** or later (*Tools → Board → Boards Manager*). If it is not listed, add `https://espressif.github.io/arduino-esp32/package_esp32_index.json` to *File → Preferences → Additional boards manager URLs*.
2. Install from the Library Manager: **M5Unified** **0.3.1** or later (it installs **M5GFX** too), **PubSubClient** **2.8** and **ArduinoJson** **6.19** or later (7.x works too).
3. Copy `PromptMacropad/secrets.example.h` to `PromptMacropad/secrets.h` and fill in your WiFi, the broker IP and the password of the `macropad` user.
4. Open [`PromptMacropad/PromptMacropad.ino`](PromptMacropad/PromptMacropad.ino), select the board in *Tools → Board → M5Stack*: **M5Core2**, **M5Paper** or **M5StickCPlus**, and upload.

The sketch stops with a clear `#error` if `secrets.h` is missing. Status changes appear on the serial console at 115200 baud; the prompt text is never printed.

Command line:

```bash
arduino-cli compile -b esp32:esp32:m5stack_core2 PromptMacropad
arduino-cli compile -b esp32:esp32:m5stack_paper PromptMacropad
arduino-cli compile -b esp32:esp32:m5stack_stickc_plus PromptMacropad
```

Add `--upload -p <port>` to flash.

### 3. PC bridge

With the .NET 8 SDK (or later), from the repository root:

```powershell
$env:MACROPAD_MQTT_USER = 'macropad-pc'
$env:MACROPAD_MQTT_PASSWORD = 'YOUR_PC_PASSWORD'
dotnet run --project pc/MacropadBridge -- --broker 192.168.1.100
```

It prints every prompt it types, ignores or rejects (the label, never the text). Stop it with Ctrl+C; the pad then shows **No PC**.

| Option | Default | Meaning |
|---|---|---|
| `--broker HOST` | `MACROPAD_BROKER` variable | MQTT broker (required) |
| `--mqtt-port N` | `1883` | Broker port |
| `--device ID` | `Device1` | Must match `MACROPAD_DEVICE` in the firmware and the topics of the ACL |
| `--batch N` | `8` | Characters sent together |
| `--pause MS` | `10` | Pause between batches; raise it if an app drops characters |
| `--dry-run` | off | Print the prompts in the console instead of typing them (also on macOS/Linux) |

### Using it

1. Start the broker and the bridge, power the pad and wait for **Ready**.
2. Click the text box of your assistant (and select the code, or paste the diff, if the prompt needs it).
3. Press a prompt, read it and press Enter yourself.

Do not hold Ctrl, Alt, Shift or Windows while it types: the bridge waits for you to release them (up to 3 s), because they would turn the characters into shortcuts.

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

The text can use any language (UTF-8), up to 2048 bytes, with no tabs or line breaks. Keep the labels in plain ASCII: the screen fonts have nothing else.

The rest is in [`PromptMacropad/Config.h`](PromptMacropad/Config.h):

| Constant | Default | Meaning |
|---|---|---|
| `MACROPAD_DEVICE` | `"Device1"` | Device ID in the topics; change it in the bridge and the ACL too |
| `DebounceMs` | `35` | How long a press must be stable to count |
| `ConnectDelayMs` | `700` | Wait after the bridge appears before accepting presses |
| `AckTimeoutMs` | `3000` | Give up on a prompt the bridge did not acknowledge |
| `HeartbeatTimeoutMs` | `2500` | Without a state message for this long, the bridge is offline |
| `Brightness` | `128` | LCD brightness, 0..255 (ignored on the M5Paper) |

## Tests

The controller (`MacroPad.h`) has no Arduino dependencies. The native tests run it against a fake link that plays the bridge: the real prompts, bounce, held button, button down at power-up and on reconnection, presses while busy, simultaneous presses, acknowledgement and progress, no answer, rejected and cancelled prompts, stale acknowledgements, disconnection while typing, failed publish, invalid UTF-8 or control characters, and `millis()` overflow.

```bash
cmake -S tests -B tests/build
cmake --build tests/build --config Release
ctest --test-dir tests/build -C Release --output-on-failure
```

The bridge checks cover message validation, typing with a fake keyboard (focus change, held modifiers, busy, no window, surrogate pairs) and the state message. The integration test starts its own Mosquitto on loopback and the bridge in `--dry-run` mode, so it never types on your PC:

```powershell
dotnet run --project tests/BridgeChecks
python tests/integration.py --mosquitto 'C:\Program Files\mosquitto\mosquitto.exe'
```

## Simulator

[`tools/simulator`](tools/simulator) compiles the real `MacroPad` and `PadView` on a PC against a fake M5Unified and a fake bridge, presses the virtual buttons and writes the images of this README. It needs CMake, a C++17 compiler and the M5GFX library installed (it reads the fonts from there). From the repository root:

```bash
bash tools/simulator/make_images.sh
```

It writes `docs/images/demo.gif`, `m5paper.png` and `stickc-plus.png`. See [its README](tools/simulator/README.md).

## Project structure

```
PromptMacropad/
├── PromptMacropad.ino   # setup/loop, WiFi and MQTT
├── Prompts.h            # the prompts
├── Config.h             # device ID, topics and timings
├── secrets.example.h    # copy to secrets.h: WiFi and broker
├── MacroPad.h           # presses -> prompts in flight (no hardware dependencies)
└── PadView.h/.cpp       # layout, drawing, touch and buttons (M5Unified)
pc/MacropadBridge/       # .NET bridge: checks and types the prompts
broker/                  # Mosquitto configuration and ACL
docs/                    # protocol and images
tests/                   # native tests, bridge checks and integration test
tools/simulator/         # PC simulator that draws docs/images
```

## License

MIT. See [LICENSE](LICENSE).

Made by [Luis Llamas](https://www.luisllamas.es).
