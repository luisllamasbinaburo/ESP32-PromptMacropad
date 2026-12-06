#!/usr/bin/env bash
# Builds the simulator and regenerates docs/images. Needs CMake, a C++17 compiler,
# the M5GFX library (for the fonts) and, optionally, ImageMagick (`magick`).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SIM="$ROOT/tools/simulator"
OUT="$ROOT/docs/images"

cmake -S "$SIM" -B "$SIM/build" "$@" > /dev/null
cmake --build "$SIM/build" --config Release > /dev/null

EXE="$SIM/build/macropad_sim"
[ -f "$SIM/build/Release/macropad_sim.exe" ] && EXE="$SIM/build/Release/macropad_sim.exe"
mkdir -p "$OUT"
"$EXE" "$OUT"

# Store only the pixels that change between frames, and compress the PNGs
# (the simulator writes them uncompressed).
if command -v magick > /dev/null; then
  magick "$OUT/demo.gif" -layers Optimize "$OUT/demo.gif"
  for png in "$OUT"/*.png; do magick "$png" -define png:compression-level=9 "$png"; done
fi
ls -la "$OUT"
