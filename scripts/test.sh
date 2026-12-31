#!/bin/sh
# Tests the logic on this computer. No board needed. Takes a few seconds.
# Needs a C++ compiler (on a Mac: xcode-select --install) and the ArduinoJson
# library. Set ARDUINO_LIBS if your Arduino libraries folder is somewhere else.
set -e
cd "$(dirname "$0")/.."
LIBS=${ARDUINO_LIBS:-$HOME/Documents/Arduino/libraries}
if [ ! -d "$LIBS/ArduinoJson/src" ]; then
  echo "ArduinoJson not found in $LIBS"
  exit 1
fi
mkdir -p build
c++ -std=c++17 -Wall -Wextra -I "$LIBS/ArduinoJson/src" tests/test_logic.cpp -o build/test_logic
./build/test_logic
