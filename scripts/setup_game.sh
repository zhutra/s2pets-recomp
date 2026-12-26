#!/bin/bash
# Builds the game from your own disc image. The first start runs this; it also works by hand:
#   scripts/setup_game.sh /path/to/your-disc.iso
# Without a disc image it carries on with the files copied earlier.
# Everything stays on this computer. The disc image is only read. It can be stopped at any time: the
# next run carries on where that is safe, and starts the rest again.
#
# Lines starting with "::" are for the window:  ::step 2/4 text   ::progress 0-100   ::error text
# Folders can be changed for tests: S2PETS_GAME_DIR, S2PETS_WORK_DIR, S2PETS_MODULE.
set -u
ROOT=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
GAME=${S2PETS_GAME_DIR:-$ROOT/extracted/G4OE69}
WORK=${S2PETS_WORK_DIR:-$ROOT/build/setup}
MODULE=${S2PETS_MODULE:-$ROOT/build/play/gG4OE69_recomp.so}
TOOLS=$ROOT/tools  # the compiler that comes with this program, see scripts/linux_tools.sh
DOL_SHA256=52f29ee05b2441da3fcae2e0044347c71a343950052ed49cf3628666c466de60  # USA disc, G4OE69
FILES_SHA256=662e296996f68415280bf9df7b8e96e26f5b13f0d102d446d2b664453c61da91  # all files of that disc
RECOMPILER=$ROOT/build/dolrecomp-fixed/dolrecomp
PORT=$ROOT/lib/ModernGekko/build/moderngekko-port
PATCHES=$ROOT/lib/ModernGekko/build/system/GameSettings/G4OE69.ini
ENGINE=$ROOT/lib/ModernGekko/vendor/dolphin

step() { echo "::step $1/4 $2"; echo "::progress 0"; }
fail() { [ -z "${watch:-}" ] || kill "$watch" 2>/dev/null; echo "::error $*"; exit 1; }
# The parts below run in the background as "setup_game.sh --build" and "--compile".
if [ "${1:-}" = --compile ]; then  # <source> <number> <total>; the settings come from --build
  shift
  o=$OBJECTS/$2.o
  if [ ! -f "$o" ]; then
    # shellcheck disable=SC2086
    "$TOOLS/bin/clang" $CFLAGS -c "$1" -o "$o.part" && mv -- "$o.part" "$o" || exit 255
  fi
  echo "[$(find "$OBJECTS" -name '*.o' | wc -l)/$3] $(basename "$1")"
  exit 0
fi
if [ "${1:-}" = --build ]; then
  gen=$2; export OBJECTS=$3 LD_LIBRARY_PATH=$TOOLS/lib
  jobs=$(($(nproc) > 2 ? $(nproc) - 2 : 1))
  # About 1 GB of memory per job is safe.
  mem=$(awk '/MemAvailable/{print int($2/1048576)}' /proc/meminfo); [ "$mem" -ge 1 ] || mem=1
  [ "$jobs" -le "$mem" ] || jobs=$mem
  mkdir -p "$OBJECTS"; cd "$OBJECTS" || exit 1
  "$PORT" module-tables "$gen" module_tables.inc || exit 1
  # Short names without spaces, wherever this program is.
  ln -sfn "$ENGINE" engine; ln -sfn "$gen" code; ln -sfn "$TOOLS/sysroot" sysroot; ln -sfn "$ROOT/scripts/linux/game.profdata" profile
  common="--sysroot=sysroot -march=native -O2 -flto=thin"
  export CFLAGS="$common -std=gnu11 -fPIC -fvisibility=hidden -ffp-contract=off -fno-fast-math -DNDEBUG
    -fno-stack-protector -fcf-protection=none
    -DGXRUNTIME_FP_INLINE_HOT -DGXRUNTIME_NO_RESERVATION -DGXRUNTIME_NO_FPRF -DGXRUNTIME_GC_FAST_MEM=1
    -DDOLRECOMP_CPU_HEADER=\"core/cpu.h\" -DMODULE_GAME_ID=\"G4OE69\"
    -fprofile-instr-use=profile -Wno-profile-instr-unprofiled -Wno-profile-instr-out-of-date -Wno-backend-plugin
    -Icode -Iengine/GXRuntime/include -Iengine/Source/Core/Core/PowerPC/StaticRecomp -I."
  core=engine/GXRuntime/src/core
  sources=(engine/module-template/module_export.c $core/cpu.c $core/cpu_exception.c $core/cpu_interpreter.c
    $core/cpu_interpreter_table.c $core/cpu_interpreter_float.c $core/cpu_interpreter_integer.c code/chunks/*.c)
  n=0; for f in "${sources[@]}"; do printf '%s %d %d\n' "$f" $((++n)) ${#sources[@]}; done |
    nice -n 10 xargs -L 1 -P "$jobs" bash "$ROOT/scripts/setup_game.sh" --compile || exit 1
  for i in $(seq ${#sources[@]}); do echo "$i.o"; done > objects.txt
  # shellcheck disable=SC2086
  nice -n 10 "$TOOLS/bin/clang" $common -O3 -fPIC -shared -fuse-ld=lld -Wl,--thinlto-cache-dir=parts \
    -Wl,-soname,gG4OE69_recomp.so -Xlinker --version-script=engine/module-template/module.exports \
    -o gG4OE69_recomp.so @objects.txt -lm
  exit
fi

DISC=${1:-}
[ -n "$DISC" ] || [ -f "$GAME/sys/main.dol" ] || { echo "usage: setup_game.sh <disc image>" >&2; exit 1; }

step 1 "Checking the disc"
if [ -n "$DISC" ]; then
  [ -r "$DISC" ] || fail "This file can't be read: $DISC"
  id=$(head -c 6 "$DISC" | tr -d '\0')
  [ "$id" = G4OE69 ] || fail "This is not The Sims 2: Pets for GameCube (USA). The image has to be an .iso with the ID G4OE69."
fi
for f in "$RECOMPILER" "$PORT" "$TOOLS/bin/clang"; do [ -x "$f" ] || fail "A part of this program is missing: $f"; done
for f in "$PATCHES" "$ROOT/scripts/linux/game.profdata"; do [ -f "$f" ] || fail "A part of this program is missing: $f"; done
# Runs one tool in the background, in a process group of its own, and waits for it, so that closing the
# window can stop it with everything it has started.
TOOL_PID=$WORK/tool.pid
tool() {
  LD_LIBRARY_PATH=$TOOLS/lib setsid bash -c 'echo $$ > "$0"; exec "$@"' "$TOOL_PID" "$@" </dev/null 9>&- &
  wait $!
}
stopped() {
  trap - TERM INT HUP
  [ -z "${watch:-}" ] || kill "$watch" 2>/dev/null
  [ -z "${meter:-}" ] || kill "$meter" 2>/dev/null
  if [ -s "$TOOL_PID" ]; then kill -- "-$(cat "$TOOL_PID")" 2>/dev/null; fi
  rm -f -- "$TOOL_PID"
  exit 130
}
trap stopped TERM INT HUP
mkdir -p "$WORK" "$(dirname "$MODULE")" "$(dirname "$GAME")" || fail "Can't write to this folder: $ROOT"
# Only one at a time. If the computer went off or the window was killed, a tool may still be running.
exec 9> "$WORK/lock"
flock -w 6 9 || fail "The game is already being prepared in another window."
if [ -s "$TOOL_PID" ]; then
  old=$(cat "$TOOL_PID")
  if tr '\0' ' ' 2>/dev/null < "/proc/$old/cmdline" | grep -qF -- "$WORK"; then
    kill -- "-$old"; for i in $(seq 50); do kill -0 -- "-$old" 2>/dev/null || break; sleep .1; done
  fi
  rm -f -- "$TOOL_PID"
fi
# If the window is gone without having closed this script, stop too.
( while kill -0 $PPID 2>/dev/null; do sleep 2; done; kill -TERM $$ ) 9>&- >/dev/null 2>&1 & watch=$!
free=$(df -Pk "$WORK" | awk 'NR==2{print int($4/1048576)}')
[ -f "$GAME/sys/main.dol" ] || [ "$free" -ge 3 ] || fail "Not enough free disk space: 3 GB are needed, $free GB are free."

step 2 "Copying the game's files from your disc image"
if [ -f "$GAME/sys/main.dol" ] && [ "$(sha256sum < "$GAME/sys/main.dol" | cut -d' ' -f1)" = "$DOL_SHA256" ]; then
  echo "Already there: $GAME"
else
  [ -n "$DISC" ] || fail "The copied files of the game are damaged. Delete this folder: $GAME"
  [ ! -e "$GAME" ] || fail "There is already something else in $GAME. Move it away first."
  part=$GAME.part; rm -rf -- "$part"
  while sleep 1; do
    mb=$(du -sm "$part" 2>/dev/null | cut -f1); echo "::progress $((${mb:-0} * 100 / 1010))"
  done 9>&- & meter=$!
  tool "$RECOMPILER" extract "$DISC" "$part"; rc=$?
  kill $meter 2>/dev/null
  all=$(cd "$part" 2>/dev/null && find . -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum | sha256sum | cut -d' ' -f1)
  if [ $rc != 0 ] || [ "$all" != "$FILES_SHA256" ]; then
    rm -rf -- "$part"
    fail "This disc image is damaged. Copy it from your disc again: $(basename "$DISC")"
  fi
  mv -- "$part" "$GAME" || fail "Can't write to $GAME"
fi

step 3 "Translating the game into C code"
gen=$WORK/code
made_by=$(sha256sum "$RECOMPILER" "$PORT" "$PATCHES" | cut -d' ' -f1 | tr '\n' ' ')  # finished earlier, by the same tools?
if [ "$(cat "$gen/finished" 2>/dev/null)" != "$made_by" ]; then
  rm -rf -- "$gen" "$WORK/objects"; mkdir -p "$gen"
tool "$PORT" patch-dol "$GAME" "$WORK/patched-main.dol" "$PATCHES" || fail "Preparing the game's program failed."
tool "$RECOMPILER" -j"$(($(nproc) > 2 ? $(nproc) - 2 : 1))" --backend=c --cpu gekko --gamecube \
  "$WORK/patched-main.dol" "$gen" > "$WORK/translate.log" 2>&1 || { tail -5 "$WORK/translate.log"; fail "Translating the game failed."; }
[ -f "$gen/generated/generated.h" ] && cp -- "$WORK/patched-main.dol" "$gen/generated/main.dol" || fail "Translating the game failed."
echo "$made_by" > "$gen/finished"
fi

step 4 "Building the game for this computer. This is the long part."
show() {
  while IFS= read -r line; do
    case $line in
      \[[0-9]*/[0-9]*\]*) n=${line#[}; n=${n%%]*}; echo "::progress $((${n%/*} * 70 / ${n#*/}))" ;;
    esac
    printf '%s\n' "${line:0:300}"
  done
}
# The last command alone takes about 30% of the time; it leaves one file per finished part.
while sleep 2; do
  parts=$(find "$WORK/objects/parts" -name 'llvmcache-*' 2>/dev/null | wc -l)
  [ "$parts" = 0 ] || echo "::progress $((70 + parts * 29 / $(find "$WORK/objects" -maxdepth 1 -name '*.o' | wc -l)))"
done 9>&- 2>/dev/null & meter=$!
tool bash "$ROOT/scripts/setup_game.sh" --build "$gen/generated" "$WORK/objects" > >(show) 2>&1; rc=$?
kill "$meter" 2>/dev/null
[ $rc = 0 ] || fail "Building the game failed. The details are in the log."
[ -f "$WORK/objects/gG4OE69_recomp.so" ] || fail "Building the game failed. The details are in the log."
cp -- "$WORK/objects/gG4OE69_recomp.so" "$MODULE.new" && mv -- "$MODULE.new" "$MODULE" || fail "Can't write to $MODULE"
rm -rf -- "$gen" "$WORK/objects" "$WORK/patched-main.dol" "$TOOL_PID" "$WORK/translate.log"
kill "$watch" 2>/dev/null
echo "::progress 100"
echo "::done"
