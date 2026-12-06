# Simulator

Runs the real screen and controller of `PromptMacropad` on a PC and records them, to generate the images of the README.

## Build and run

Needs CMake, a C++17 compiler (Visual Studio, GCC or Clang) and the **M5GFX** library installed for the Arduino IDE: the simulator reads its fonts from there. From the repository root:

```bash
bash tools/simulator/make_images.sh
```

If M5GFX is not in the default sketchbook (`Documents/Arduino/libraries` on Windows, `~/Arduino/libraries` elsewhere), pass its path:

```bash
bash tools/simulator/make_images.sh -DM5GFX_SRC=/path/to/M5GFX/src
```

or by hand:

```bash
cmake -S tools/simulator -B tools/simulator/build
cmake --build tools/simulator/build --config Release
tools/simulator/build/Release/macropad_sim docs/images      # tools/simulator/build/macropad_sim with GCC/Clang
magick docs/images/demo.gif -layers Optimize docs/images/demo.gif   # optional
```

It writes:

| File | Content |
|---|---|
| `demo.gif` | A Core2 next to a chat window: the bridge appears, two prompts are tapped and typed, one is sent |
| `stickc-plus.png` | The M5StickC Plus: no bridge, selecting *Write tests* with button B, typing *Explain code* |
| `m5paper.png` | The M5Paper e-paper screen, ready and while typing *Write tests* |

The PNG files are written uncompressed; `make_images.sh` recompresses them with ImageMagick if it is installed.

## How it works

- `PadView.cpp` and `MacroPad.h` are compiled as they are. `main.cpp` repeats the steps of `loop()` once per simulated millisecond. The network and the PC bridge are replaced by a fake link that takes each prompt, "types" it into the chat box of the drawing and reports the progress, like the real bridge.
- `fake/M5Unified.h` implements only what `PadView` uses: an RGB565 display of any size, rounded rectangles, circles, GFX fonts with the same metrics as LovyanGFX, one finger on the touch screen and buttons A and B.
- On e-paper the drawing is only visible after `display()`, in black and white, like the `epd_fastest` mode on the device. So the M5Paper image shows what the device would show, not the framebuffer.
- `fake/Arduino.h` gives a simulated `millis()`, so every run produces the same frames.
- The chat window is drawn by the simulator: it only shows where the text typed by `MacroPad` would appear.
- `GifWriter.h` is a tiny GIF encoder (from [ESP32_Faces](https://github.com/luisllamasbinaburo/ESP32_Faces)), with a transparent colour for the background around the drawings.
