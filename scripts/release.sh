#!/bin/sh
# Builds the files that a board downloads as an update, in build/release/:
#   GlucoseScreen.bin   the program, Dexcom version
#   update.json         its version, size and fingerprint
#   THIRD-PARTY-NOTICES.txt   the licences of the libraries and fonts inside the program
# .github/workflows/release.yml runs this and publishes them. It can be run by hand to
# look at the result. Needs arduino-cli, like build.sh.
cd "$(dirname "$0")/.." || exit 1
version=$(sed -n 's/^#define VERSION *\([0-9][0-9]*\) *$/\1/p' GlucoseScreen/version.h)
if [ -z "$version" ]; then echo "No version number in version.h"; exit 1; fi
if ! grep -q '^#define SOURCE DEXCOM$' GlucoseScreen/settings.h; then
  echo "SOURCE in settings.h must be DEXCOM"; exit 1
fi
if [ ! -s THIRD-PARTY-NOTICES.txt ]; then
  echo "THIRD-PARTY-NOTICES.txt is missing. The program may only be published with it."; exit 1
fi
rm -rf build/release && mkdir -p build/release || exit 1
# RELEASE_BUILD: use the choices that are saved on the board, see keptChoice(). In its own
# folder, because such a build is not for uploading by cable.
ARDUINO_ARGS="$ARDUINO_ARGS --build-property compiler.cpp.extra_flags=-DRELEASE_BUILD" \
  BUILD_NAME=release-build scripts/build.sh || exit 1
cp build/release-build/out/GlucoseScreen.ino.bin build/release/GlucoseScreen.bin || exit 1
cp THIRD-PARTY-NOTICES.txt build/release/ || exit 1
size=$(wc -c < build/release/GlucoseScreen.bin | tr -d ' ')
sum=$( (sha256sum build/release/GlucoseScreen.bin 2>/dev/null || shasum -a 256 build/release/GlucoseScreen.bin) | cut -d' ' -f1)
printf '{"version":%s,"size":%s,"sha256":"%s"}\n' "$version" "$size" "$sum" > build/release/update.json
cat build/release/update.json
