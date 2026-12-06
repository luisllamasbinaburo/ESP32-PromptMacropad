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
| `demo.gif` | A CoreS3 next to a chat window: USB connects, two prompts are tapped and typed, one is sent |
| `papers3.png` | The PaperS3 screen, ready and while typing *Write tests* |

The PNG files are written uncompressed; `make_images.sh` recompresses them with ImageMagick if it is installed.

## How it works

- `PadView.cpp` and `MacroPad.h` are compiled as they are. `main.cpp` repeats the steps of `loop()` once per simulated millisecond, with a fake keyboard that collects the typed text.
- `fake/M5Unified.h` implements only what `PadView` uses: an RGB565 display of any size, rounded rectangles, circles, GFX fonts with the same metrics as LovyanGFX, and one finger on the touch screen.
- On e-paper the drawing is only visible after `display()`, in black and white, like the `epd_fastest` mode on the device. So the PaperS3 image shows what the device would show, not the framebuffer.
- `fake/Arduino.h` gives a simulated `millis()`, so every run produces the same frames.
- The chat window is drawn by the simulator: it only shows where the text typed by `MacroPad` would appear.
- `GifWriter.h` is a tiny GIF encoder (from [ESP32_Faces](https://github.com/luisllamasbinaburo/ESP32_Faces)), with a transparent colour for the background around the drawings.
