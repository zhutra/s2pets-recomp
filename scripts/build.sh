#!/bin/bash
set -eu
ROOT=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
SYSTEM=${1:-}
case $SYSTEM in linux|windows|source) ;; *) echo "usage: build.sh linux|windows|source" >&2; exit 1 ;; esac
cd "$ROOT"
M=lib/ModernGekko E=lib/ModernGekko/vendor/dolphin

git submodule update --init --recursive
cp -r -- ModernGekko/. $M/
cp -r -- Dolphin/. $E/
cp -r -- GXRuntime/. $E/GXRuntime/
cp -r -- DolRecomp/. $E/DolRecomp/
[ "$SYSTEM" != source ] || exit 0

options=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DMODERNGEKKO_RELEASE=ON -DDOLRECOMP_ENABLE_LLVM=OFF
  -DMODERNGEKKO_ENABLE_DYNAMIC_MODULES=ON -DMODERNGEKKO_ENABLE_DOLPHIN_RUNTIME=ON -DMODERNGEKKO_ENABLE_DOLPHIN_TESTS=OFF
  -DMODERNGEKKO_ENABLE_DISC_TOOL=OFF -DMODERNGEKKO_GAMECUBE_CONTROLLERS=OFF -DENABLE_TESTS=OFF -DENABLE_QT=OFF
  -DENABLE_NOGUI=OFF -DENABLE_CLI_TOOL=OFF -DENABLE_LLVM=OFF -DENABLE_LTO=OFF -DENABLE_EGL=OFF -DENABLE_EVDEV=OFF
  -DENABLE_HWDB=OFF -DENABLE_VTUNE=OFF -DENABLE_ANALYTICS=OFF -DENABLE_AUTOUPDATE=OFF -DUSE_MGBA=OFF -DUSE_UPNP=OFF
  -DUSE_DISCORD_PRESENCE=OFF -DUSE_RETRO_ACHIEVEMENTS=OFF)
if [ "$SYSTEM" = linux ]; then
  cmake -S $E/DolRecomp -B build/dolrecomp-fixed -G Ninja -DCMAKE_BUILD_TYPE=Release -DDOLRECOMP_ENABLE_LLVM=OFF
  cmake --build build/dolrecomp-fixed --target dolrecomp
  cmake -S $M -B $M/build "${options[@]}" -DENABLE_CUBEB=OFF -DBUILD_TESTING=OFF
  cmake --build $M/build --target moderngekko-run moderngekko-port s2pets-setup
else
  export PKG_CONFIG_LIBDIR=/usr/x86_64-w64-mingw32/lib/pkgconfig
  export SOURCE_DATE_EPOCH=1798588800
  cmake -S $M -B build/win-runtime "${options[@]}" -DENABLE_CUBEB=ON -DUSE_SYSTEM_LIBS=OFF \
    -DCMAKE_TOOLCHAIN_FILE="$ROOT/scripts/windows.cmake"
  cmake --build build/win-runtime --target moderngekko-run s2pets-setup
fi
