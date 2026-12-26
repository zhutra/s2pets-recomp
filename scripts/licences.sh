#!/bin/bash
# For the package scripts: collects the licence of everything in the programs, and where its source code is.
#   scripts/licences.sh linux|windows <folder> [unpacked llvm-mingw, for windows]
set -eu
ROOT=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
SYSTEM=$1 OUT=$2 LLVM=${3:-}
E=$ROOT/lib/ModernGekko/vendor/dolphin X=$E/Externals
SOURCE=https://github.com/zhutra/s2pets-recomp
mkdir -p "$OUT/libraries"
cp -- "$ROOT/LICENSE" "$OUT/GPL-3.0.txt"
cp -- "$ROOT/lib/ModernGekko/LICENSE" "$OUT/ModernGekko.txt"
cp -- "$E/DolRecomp/LICENSE" "$OUT/DolRecomp.txt"
cp -- "$E/GXRuntime/LICENSE" "$OUT/GXRuntime.txt"
cp -- "$E/GXRuntime/THIRD_PARTY.md" "$OUT/GXRuntime-third-party.md"
cp -- "$E/COPYING" "$OUT/Dolphin.txt"
mkdir -p "$OUT/Dolphin-LICENSES"; cp -- "$E"/LICENSES/* "$OUT/Dolphin-LICENSES/"
cp -- "$E/Data/Sys/GC/font-licenses.txt" "$OUT/fonts.txt"
cp -- "$E/Data/Sys/Resources/OSD_Font_VeraMono_Copyright.txt" "$OUT/font-Bitstream-Vera.txt"
cp -- "$ROOT/licences/Karla.txt" "$OUT/font-Karla.txt"

both=(SDL:SDL/SDL/LICENSE.txt DearImGui:imgui/imgui/LICENSE.txt ImPlot:implot/implot/LICENSE glslang:glslang/glslang/LICENSE.txt
  Vulkan-Headers:Vulkan-Headers/LICENSE.md VulkanMemoryAllocator:VulkanMemoryAllocator/LICENSE.txt SFML:SFML/SFML/license.md
  ENet:enet/enet/LICENSE curl:curl/curl/COPYING MbedTLS:mbedtls/LICENSE hidapi:hidapi/hidapi-src/LICENSE.txt
  hidapi-bsd:hidapi/hidapi-src/LICENSE-bsd.txt libusb:libusb/libusb/COPYING fmt:fmt/fmt/LICENSE pugixml:pugixml/pugixml/LICENSE.md
  picojson:picojson/LICENSE tinygltf:tinygltf/tinygltf/LICENSE cpp-ipc:cpp-ipc/cpp-ipc/LICENSE
  cpp-optparse:cpp-optparse/cpp-optparse/LICENSE expr:expr/LICENSE watcher:watcher/watcher/license FatFs:FatFs/LICENSE.txt
  libspng:libspng/libspng/LICENSE xxHash:xxhash/xxHash/LICENSE LZ4:lz4/lz4/lib/LICENSE LZO:LZO/COPYING
  zlib-ng:zlib-ng/zlib-ng/LICENSE.md minizip-ng:minizip-ng/minizip-ng/LICENSE)
windows=(cubeb:cubeb/cubeb/LICENSE SPIRV-Cross:spirv_cross/SPIRV-Cross/LICENSE wil:wil/LICENSE bzip2:bzip2/bzip2/LICENSE
  liblzma:liblzma/COPYING Zstandard:zstd/zstd/LICENSE)
[ "$SYSTEM" = linux ] || both+=("${windows[@]}")
for l in "${both[@]}"; do cp -- "$X/${l#*:}" "$OUT/libraries/${l%%:*}.txt"; done
# These two have their licence at the start of their source files.
{ sed '/^#/,$d' "$X/Bochs_disasm/disasm.h"; cat "$X/libusb/libusb/COPYING"; } > "$OUT/libraries/Bochs-disassembler.txt"
{ sed '/\*\//q' "$X/FreeSurround/source/FreeSurroundDecoder.cpp"; cat "$E/LICENSES/GPL-2.0-or-later.txt"; } > "$OUT/libraries/FreeSurround.txt"

if [ "$SYSTEM" = windows ]; then
  { sed '/^#/,$d' "$X/OpenAL/include/alext.h"; cat "$X/libusb/libusb/COPYING"; } > "$OUT/libraries/OpenAL-headers.txt"
  cp -- "$LLVM/LICENSE.TXT" "$OUT/llvm-mingw.txt"
  for f in "$LLVM"/x86_64-w64-mingw32/share/mingw32/COPYING.{MinGW-w64,MinGW-w64-runtime,winpthreads}.txt; do
    cp -- "$f" "$OUT/$(basename "$f" | sed 's/^COPYING\.//')"
  done
fi

{
  echo "Source code"
  echo "==========="
  echo
  echo "The programs in this download are free software under the GNU General Public License, version 3."
  echo "Their complete source code, with the scripts that build them and every library in \"libraries\", is free to download:"
  echo "  $SOURCE"
  echo "Take the source of the same release as this download."
  echo
  if [ "$SYSTEM" = windows ]; then
    echo "The compiler in program/tools is llvm-mingw 20240619, unchanged (LLVM and MinGW-w64):"
    echo "  https://github.com/mstorsjo/llvm-mingw/tree/20240619"
    echo "The programs were built with GCC 13 and MinGW-w64 11 from Ubuntu 24.04:"
    echo "  https://launchpad.net/ubuntu/+source/gcc-mingw-w64/26.1"
    echo "  https://launchpad.net/ubuntu/+source/mingw-w64/11.0.1-3build1"
  else
    echo "The compiler and the libraries in tools/ come unchanged from Ubuntu 24.04. Their licences are in"
    echo "tools/licences. The exact source code of each is free to download from Ubuntu:"
    grep -o 'source: [^)]*' "$OUT/../tools/licences/packages.txt" | sort -u | while read -r _ name version; do
      echo "  https://launchpad.net/ubuntu/+source/$name/${version//+/%2B}"
    done
  fi
} > "$OUT/SOURCE-CODE.txt"
