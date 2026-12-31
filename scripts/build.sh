#!/bin/sh
# Compiles the program for the board, without uploading it.
#   scripts/build.sh          the version chosen in settings.h
#   scripts/build.sh all      DEXCOM, DEMO and NIGHTSCOUT, at the same time
# Needs arduino-cli. ARDUINO_ARGS adds extra options to it, and BUILD_NAME chooses another
# folder in build/ than "chosen".
cd "$(dirname "$0")/.."
FQBN=$(sed -n 's/^default_fqbn: *//p' GlucoseScreen/sketch.yaml)

build() {  # name, sketch folder
  mkdir -p "build/$1"
  if arduino-cli compile $ARDUINO_ARGS -b "$FQBN" --build-path "$PWD/build/$1/out" "$2" > "build/$1/log.txt" 2>&1
  then echo "$1: OK. $(grep 'Sketch uses' "build/$1/log.txt")"
  else echo "$1: FAILED, see build/$1/log.txt"; grep 'error:' "build/$1/log.txt"; return 1
  fi
}

if [ "$1" != all ]; then build "${BUILD_NAME:-chosen}" GlucoseScreen; exit; fi

# Each version gets its own copy, so settings.h itself is not touched.
jobs=
for source in DEXCOM DEMO NIGHTSCOUT; do
  copy="build/$source/GlucoseScreen"
  rm -rf "$copy" && mkdir -p "build/$source" && cp -R GlucoseScreen "$copy" || exit 1
  sed "s/^#define SOURCE .*/#define SOURCE $source/" GlucoseScreen/settings.h > "$copy/settings.h"
  build "$source" "$copy" &
  jobs="$jobs $!"
done
result=0
for job in $jobs; do wait "$job" || result=1; done
exit $result
