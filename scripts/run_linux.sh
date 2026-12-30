#!/bin/bash
set -eu
usage() {
  cat <<'HELP'
Play TS2 Pets on Linux.
  scripts/run_linux.sh                the statically recompiled game; F1 opens the settings menu
                                      The first start asks for your disc image and builds it.
  scripts/run_linux.sh --4:3          switch to the original 4:3 picture (also in the menu)
  scripts/run_linux.sh --widescreen   switch back to 16:9, the default
  scripts/run_linux.sh --game=<disc>  use this disc image for the first start instead of asking
Any other option is passed on to moderngekko-run.
Saves and settings: play/ in this clone (S2PETS_USER_DIR overrides). Window size/fullscreen: play/config.ini
HELP
}
ROOT=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
RUN=$ROOT/lib/ModernGekko/build/moderngekko-run
DATA=${S2PETS_DATA:-}
if [ -n "${RECOMPLAUNCHER_DATA:-}" ]; then DATA=$RECOMPLAUNCHER_DATA
elif [ "${RECOMPLAUNCHER:-}" = 1 ]; then DATA=$ROOT/recompdata
fi
if [ -n "$DATA" ]; then
  mkdir -p "$DATA/play" "$DATA/cache/game"
  DATA=$(cd "$DATA" && pwd)
  [ -e "$DATA/play/Cache" ] || ln -sfn ../cache/game "$DATA/play/Cache"
  if [ "${RECOMPLAUNCHER:-}" = 1 ] || [ -n "${RECOMPLAUNCHER_DATA:-}" ]; then export XDG_CACHE_HOME=$DATA/cache; fi
  S2PETS_USER_DIR=$DATA/play
  S2PETS_GAME_DIR=$DATA/extracted/G4OE69
  S2PETS_MODULE=$DATA/build/play/gG4OE69_recomp.so
  S2PETS_WORK_DIR=$DATA/build/setup
fi
MODULE=${S2PETS_MODULE:-$ROOT/build/play/gG4OE69_recomp.so}
GAME=${S2PETS_GAME_DIR:-$ROOT/extracted/G4OE69}
USER_DIR=${S2PETS_USER_DIR:-$ROOT/play}
wide= disc= args=()
for a in "$@"; do
  case $a in
    --widescreen) wide=1 ;;
    --4:3) wide=0 ;;
    --game=*) disc=$(realpath -ms -- "${a#--game=}") ;;
    -h|--help) usage; exit 0 ;;
    *) args+=("$a") ;;
  esac
done
[ -e "$RUN" ] || { echo "Missing: $RUN" >&2; exit 1; }

mkdir -p "$USER_DIR/GameSettings"
[ -f "$USER_DIR/config.ini" ] || cat > "$USER_DIR/config.ini" <<'INI'
[Video]
resolution=1920x1080
backend=Vulkan
fullscreen=true
show_fps_in_title=true
[Input]
[Netplay]
nickname=Player
address=127.0.0.1
port=2626
buffer=auto
INI

S=$USER_DIR/settings.ini
if [ -n "$wide" ]; then
  other=
  if [ -f "$S" ]; then other=$(grep -v '^aspect_16_9=' "$S" || true); fi
  printf '%s\n' ${other:+"$other"} "aspect_16_9=$wide" > "$S"
fi
export MODERNGEKKO_SETTINGS=$S
export MODERNGEKKO_BUTTON_ART=${S2PETS_BUTTON_ART:-$ROOT/gamepad/buttons}
unset MODERNGEKKO_FLAT_SCALE
G=$USER_DIR/GameSettings/G4OE69.ini
BEGIN='# >>> 16:9 view, written by run_linux.sh' END='# <<< 16:9 view'
if [ -f "$G" ] && grep -qxF "$BEGIN" "$G"; then
  own=$(awk -v b="$BEGIN" -v e="$END" '$0==b{skip=1} !skip{print} $0==e{skip=0}' "$G")
  if [ -n "$own" ]; then printf '%s\n' "$own" > "$G"; else rm -f -- "$G"; fi
fi

unset MODERNGEKKO_UNLIMITED
unset MODERNGEKKO_STATICRECOMP
LIBS=$(dirname "$MODULE")/lib
missing() { LD_LIBRARY_PATH=$LIBS${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH} ldd "$RUN" "$ROOT/lib/ModernGekko/build/s2pets-setup" 2>/dev/null | awk '/not found/{print $1}' | sort -u; }
inside=0
if [ -e /run/.containerenv ] && command -v distrobox-host-exec >/dev/null; then inside=1; fi
if [ $inside = 0 ]; then
  rm -rf -- "$LIBS"; mkdir -p "$LIBS"
  add() {
    local d
    for d in "$ROOT/tools/lib" "$ROOT/tools/desktop-lib"; do
      if [ -e "$d/$1" ] && [ ! -e "$LIBS/$1" ]; then ln -s "$d/$1" "$LIBS/$1"; more=1; fi
    done
  }
  for lib in libX11-xcb.so.1 libXext.so.6 libdbus-1.so.3 libwayland-egl.so.1; do
    if LD_PRELOAD=$lib bash -c : 2>&1 | grep -q 'cannot be preloaded'; then add "$lib"; fi
  done
  more=1
  while [ -n "$more" ]; do more=; for lib in $(missing); do add "$lib"; done; done
fi
OWN=$LIBS${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
cd "$ROOT"
launch=(env "LD_LIBRARY_PATH=$OWN")
if [ $inside = 1 ]; then
  launch=(distrobox-host-exec env "LD_LIBRARY_PATH=$OWN")
  launch+=("MODERNGEKKO_SETTINGS=$S" "MODERNGEKKO_BUTTON_ART=$MODERNGEKKO_BUTTON_ART")
fi
if [ ! -f "$MODULE" ] || [ ! -f "$GAME/sys/main.dol" ]; then
  setup=("${launch[@]}" "S2PETS_SYSTEM_LIBRARY_PATH=${LD_LIBRARY_PATH:-}" "S2PETS_ROOT=$ROOT" "S2PETS_USER_DIR=$USER_DIR" "S2PETS_GAME_DIR=$GAME" "S2PETS_MODULE=$MODULE"
    ${S2PETS_WORK_DIR:+"S2PETS_WORK_DIR=$S2PETS_WORK_DIR"}
    "$ROOT/lib/ModernGekko/build/s2pets-setup" ${disc:+"--game=$disc"})
  rc=0; "${setup[@]}" || rc=$?
  if [ $rc = 2 ]; then exit 0; fi
  [ $rc = 0 ] || exit 1
fi
exec "${launch[@]}" "$RUN" --game "$GAME" --module "$MODULE" --graphics Vulkan \
  --user-dir "$USER_DIR" ${args[@]+"${args[@]}"}
