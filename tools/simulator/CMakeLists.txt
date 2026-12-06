cmake_minimum_required(VERSION 3.16)
project(macropad_sim CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(SKETCH_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../PromptMacropad)

# The fonts come from the M5GFX library installed for the Arduino IDE, so the
# simulator draws exactly the same glyphs as the device.
if(WIN32)
  set(DEFAULT_M5GFX "$ENV{USERPROFILE}/Documents/Arduino/libraries/M5GFX/src")
else()
  set(DEFAULT_M5GFX "$ENV{HOME}/Arduino/libraries/M5GFX/src")
endif()
set(M5GFX_SRC "${DEFAULT_M5GFX}" CACHE PATH "M5GFX/src folder (for the fonts)")
if(NOT EXISTS "${M5GFX_SRC}/lgfx/Fonts/GFXFF/FreeSans9pt7b.h")
  message(FATAL_ERROR "M5GFX fonts not found in ${M5GFX_SRC}. Pass -DM5GFX_SRC=<path to M5GFX/src>.")
endif()

add_executable(macropad_sim main.cpp ${SKETCH_DIR}/PadView.cpp)
target_include_directories(macropad_sim PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fake ${SKETCH_DIR} ${M5GFX_SRC})

if(MSVC)
  target_compile_options(macropad_sim PRIVATE /W3 /wd4244 /wd4305 /D_CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(macropad_sim PRIVATE -Wall -Wextra)
endif()
