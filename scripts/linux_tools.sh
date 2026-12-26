#!/bin/bash
# For whoever puts a release together, not for players: collects the compiler that builds the game on
# the player's computer into tools/. Run it on Ubuntu 24.04 with clang-18 and lld-18:
#   scripts/linux_tools.sh
# Everything comes unchanged from Ubuntu's packages; their licences go into tools/licences.
set -eu
ROOT=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
OUT=$ROOT/tools; NEW=$ROOT/tools.new; LLVM=/usr/lib/llvm-18; ARCH=x86_64-linux-gnu
rm -rf -- "$NEW"; mkdir -p "$NEW"/{bin,lib/clang/18,licences,sysroot}
used=$(mktemp)
take() { mkdir -p "$(dirname "$2")"; cp -L -- "$1" "$2"; readlink -f -- "$1" >> "$used"; echo "$1" >> "$used"; }

take $LLVM/bin/clang "$NEW/bin/clang"
take $LLVM/bin/lld "$NEW/bin/ld.lld"
cp -r $LLVM/lib/clang/18/include "$NEW/lib/clang/18/"; readlink -f $LLVM/lib/clang/18/include/stddef.h >> "$used"

# Libraries of the compiler, and those of the game that some systems don't have. Never glibc.
extra=(libbz2.so.1.0 libbluetooth.so.3 libXi.so.6 libXrandr.so.2 libwayland-cursor.so.0 libxkbcommon.so.0)
{ ldd $LLVM/bin/clang $LLVM/bin/lld | awk '$2=="=>"{print $1, $3}'
  for l in "${extra[@]}"; do echo "$l /lib/$ARCH/$l"; done; } | sort -u |
  while read -r name file; do
    case $name in libc.so.*|libm.so.*|ld-linux*|libresolv.so.*|libpthread*|libdl*) continue ;; esac
    take "$file" "$NEW/lib/$name"
  done

# Headers and start files for the one library that is built.
E=$ROOT/lib/ModernGekko/vendor/dolphin
empty=$(mktemp -d); touch "$empty/module_tables.inc"
printf '%s\0' "$E"/module-template/module_export.c "$E"/GXRuntime/src/core/cpu*.c |
  xargs -0 -n 8 -P "$(nproc)" clang-18 -M -DDOLRECOMP_CPU_HEADER='"core/cpu.h"' -DGXRUNTIME_GC_FAST_MEM=1 \
    -DMODULE_GAME_ID='"G4OE69"' -DGXRUNTIME_FP_INLINE_HOT -I"$E/GXRuntime/include" \
    -I"$E/Source/Core/Core/PowerPC/StaticRecomp" -I"$empty" 2>/dev/null | tr ' \\' '\n\n' |
  grep '^/usr/include/' | sort -u | while read -r h; do take "$h" "$NEW/sysroot$h"; done
rm -rf -- "$empty"
dpkg -L libc6-dev | grep '^/usr/include/.*\.h$' | while read -r h; do take "$h" "$NEW/sysroot$h"; done
for f in crti.o crtn.o libc.so libc_nonshared.a libm.so; do take /usr/lib/$ARCH/$f "$NEW/sysroot/usr/lib/$ARCH/$f"; done
for f in libc.so.6 libm.so.6 libmvec.so.1 ld-linux-x86-64.so.2 libgcc_s.so.1; do take /lib/$ARCH/$f "$NEW/sysroot/lib/$ARCH/$f"; done
mkdir -p "$NEW/sysroot/lib64"; take /lib64/ld-linux-x86-64.so.2 "$NEW/sysroot/lib64/ld-linux-x86-64.so.2"
for f in crtbegin.o crtbeginS.o crtendS.o libgcc.a libgcc_s.so; do take /usr/lib/gcc/$ARCH/13/$f "$NEW/sysroot/usr/lib/gcc/$ARCH/13/$f"; done

while read -r f; do dpkg -S "$f" "${f#/usr}" 2>/dev/null || true; done < <(sort -u "$used") | grep -v diversion | cut -d: -f1 | tr ',' '\n' | tr -d ' ' | sort -u |
  while read -r p; do
    cp -L "/usr/share/doc/$p/copyright" "$NEW/licences/$p.txt"
    dpkg-query -W -f='${Package} ${Version} (source: ${source:Package} ${source:Version})\n' "$p" | head -1
  done > "$NEW/licences/packages.txt"
cp -rL /usr/share/common-licenses "$NEW/licences/"  # the texts that the files above refer to
rm -f -- "$used"; rm -rf -- "$OUT"; mv -- "$NEW" "$OUT"
du -sh "$OUT"
