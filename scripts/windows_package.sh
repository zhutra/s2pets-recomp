#!/bin/bash
# For whoever puts a release together, not for players: collects the Windows version in one folder.
#   scripts/windows_package.sh <Windows build of lib/ModernGekko> <unpacked llvm-mingw, x86_64> <new folder>
# Build it with -DMODERNGEKKO_RELEASE=ON. Nothing from the game is included: "The Sims 2 Pets.exe" builds it from the player's disc image.
set -eu
ROOT=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
BUILD=$(readlink -f "$1") LLVM=$(readlink -f "$2") OUT=$3
E=$ROOT/lib/ModernGekko/vendor/dolphin
[ ! -e "$OUT" ] || { echo "Already there: $OUT" >&2; exit 1; }
P=$OUT/program
mkdir -p "$P"/{engine,buttons,licences,tools/bin}
cp -- "$BUILD/The Sims 2 Pets.exe" "$OUT/"
cp -- "$BUILD/moderngekko-run.exe" "$BUILD/moderngekko-port.exe" "$BUILD/dolrecomp.exe" "$P/"
cp -r -- "$BUILD/system" "$P/"
cp -- "$ROOT/scripts/linux/game.profdata" "$P/"
cp -- "$ROOT"/gamepad/buttons/button_xbx_{LT,RT,RB,LB}.png "$P/buttons/"

# The parts of the engine that are compiled into the game.
mkdir -p "$P"/engine/{GXRuntime/src,module-template,StaticRecomp}
cp -r -- "$E/GXRuntime/include" "$P/engine/GXRuntime/"
cp -r -- "$E/GXRuntime/src/core" "$P/engine/GXRuntime/src/"
cp -- "$E/module-template/module_export.c" "$P/engine/module-template/"
cp -- "$E/Source/Core/Core/PowerPC/StaticRecomp/StaticRecompABI.h" "$P/engine/StaticRecomp/"

# The compiler, only what building this one library needs.
T=$P/tools
cp -- "$LLVM/bin/clang-18.exe" "$T/bin/clang.exe"
cp -- "$LLVM"/bin/{ld.lld.exe,libLLVM-18.dll,libclang-cpp.dll,libc++.dll,libunwind.dll,libwinpthread-1.dll} "$T/bin/"
mkdir -p "$T"/{include/sdks,include/sec_api,x86_64-w64-mingw32/lib,lib/clang/18/lib/windows}
for h in corecrt corecrt_stdio_config corecrt_wstdlib crtdefs limits malloc math _mingw _mingw_mac _mingw_off_t \
  _mingw_secapi sdks/_mingw_ddk sec_api/stdio_s sec_api/stdlib_s sec_api/string_s stddef stdint stdio stdlib string vadefs; do
  cp -- "$LLVM/include/$h.h" "$T/include/$h.h"
done
cp -- "$LLVM/include/swprintf.inl" "$T/include/"
for l in dllcrt2.o crtbegin.o crtend.o lib{mingw32,moldname,mingwex,msvcrt,advapi32,shell32,user32,kernel32}.a; do
  cp -- "$LLVM/x86_64-w64-mingw32/lib/$l" "$T/x86_64-w64-mingw32/lib/"
done
cp -r -- "$LLVM/lib/clang/18/include" "$T/lib/clang/18/"
cp -- "$LLVM/lib/clang/18/lib/windows/libclang_rt.builtins-x86_64.a" "$T/lib/clang/18/lib/windows/"
"$ROOT/scripts/licences.sh" windows "$P/licences" "$LLVM"
du -sh "$OUT" "$P/tools"
