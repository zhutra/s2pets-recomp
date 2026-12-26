#!/bin/bash
# Play The Sims 2: Pets on Linux.
#   scripts/run_linux.sh                the statically recompiled game; F1 opens the settings menu
#                                       The first start asks for your disc image and builds it.
#   scripts/run_linux.sh --4:3          switch to the original 4:3 picture (also in the menu)
#   scripts/run_linux.sh --widescreen   switch back to 16:9, the default
# Any other option is passed on to moderngekko-run.
# Saves and settings: play/ in this clone (S2PETS_USER_DIR overrides). Window size/fullscreen: play/config.ini
set -eu
ROOT=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
RUN=$ROOT/lib/ModernGekko/build/moderngekko-run
MODULE=${S2PETS_MODULE:-$ROOT/build/play/gG4OE69_recomp.so}
GAME=${S2PETS_GAME_DIR:-$ROOT/extracted/G4OE69}
USER_DIR=${S2PETS_USER_DIR:-$ROOT/play}
wide= args=()
for a in "$@"; do
  case $a in
    --widescreen) wide=1 ;;
    --4:3) wide=0 ;;
    -h|--help) sed -n '2,8s/^# \{0,1\}//p' "$0"; exit 0 ;;
    *) args+=("$a") ;;
  esac
done
[ -e "$RUN" ] || { echo "Missing: $RUN" >&2; exit 1; }

mkdir -p "$USER_DIR/GameSettings"
[ -f "$USER_DIR/config.ini" ] || cat > "$USER_DIR/config.ini" <<'INI'
# ModernGekko frontend settings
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

# Display mode, resolution, aspect ratio, 60 FPS, intro movies, antialiasing and button images: the menu in the
# game (F1, or View+Menu on a controller) keeps them in settings.ini.
S=$USER_DIR/settings.ini
if [ -n "$wide" ]; then  # --4:3 or --widescreen: change the saved setting
  other=
  if [ -f "$S" ]; then other=$(grep -v '^aspect_16_9=' "$S" || true); fi
  printf '%s\n' ${other:+"$other"} "aspect_16_9=$wide" > "$S"
fi
export MODERNGEKKO_SETTINGS=$S
# Your own button pictures, if there are any. See docs/CONTROLLER_STYLE.md.
export MODERNGEKKO_BUTTON_ART=${S2PETS_BUTTON_ART:-$ROOT/gamepad/buttons}
unset MODERNGEKKO_FLAT_SCALE  # the menu decides
# Earlier versions of this script kept 16:9 in a marked block of the game's settings file. Remove
# only that block; everything else in the file is yours.
G=$USER_DIR/GameSettings/G4OE69.ini
BEGIN='# >>> 16:9 view, written by run_linux.sh' END='# <<< 16:9 view'
if [ -f "$G" ] && grep -qxF "$BEGIN" "$G"; then
  own=$(awk -v b="$BEGIN" -v e="$END" '$0==b{skip=1} !skip{print} $0==e{skip=0}' "$G")
  if [ -n "$own" ]; then printf '%s\n' "$own" > "$G"; else rm -f -- "$G"; fi
fi

# Speed comes only from "60 FPS" in the menu (on by default).
unset MODERNGEKKO_UNLIMITED
unset MODERNGEKKO_STATICRECOMP
# A few libraries come with this program in tools/lib, for systems that don't have them. Only the
# missing ones are used: the graphics driver needs the system's own versions of the others.
LIBS=$ROOT/build/play/lib
missing() { ldd "$RUN" "$ROOT/lib/ModernGekko/build/s2pets-setup" 2>/dev/null | awk '/not found/{print $1}' | sort -u; }
inside=0
if [ -e /run/.containerenv ] && command -v distrobox-host-exec >/dev/null; then inside=1; fi
if [ $inside = 0 ]; then
  rm -rf -- "$LIBS"; mkdir -p "$LIBS"
  for lib in $(missing); do [ ! -e "$ROOT/tools/lib/$lib" ] || ln -s "$ROOT/tools/lib/$lib" "$LIBS/$lib"; done
fi
export LD_LIBRARY_PATH=$LIBS${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
cd "$ROOT"
# Inside a toolbox/distrobox, start the game on the host.
launch=()
if [ $inside = 1 ]; then
  launch=(distrobox-host-exec env "LD_LIBRARY_PATH=$LD_LIBRARY_PATH")
  launch+=("MODERNGEKKO_SETTINGS=$S" "MODERNGEKKO_BUTTON_ART=$MODERNGEKKO_BUTTON_ART")
fi
# First start: a window that builds the game from the disc image, or says what is missing.
if [ ! -f "$MODULE" ] || [ ! -f "$GAME/sys/main.dol" ]; then
  setup=(env "S2PETS_ROOT=$ROOT" "S2PETS_USER_DIR=$USER_DIR" "S2PETS_GAME_DIR=$GAME" "S2PETS_MODULE=$MODULE"
    "$ROOT/lib/ModernGekko/build/s2pets-setup")
  if [ $inside = 1 ]; then setup=("${launch[@]}" "${setup[@]}"); fi
  rc=0; "${setup[@]}" || rc=$?
  if [ $rc = 2 ]; then exit 0; fi  # closed by the player
  [ $rc = 0 ] || exit 1
fi
exec ${launch[@]+"${launch[@]}"} "$RUN" --game "$GAME" --module "$MODULE" --graphics Vulkan \
  --user-dir "$USER_DIR" ${args[@]+"${args[@]}"}
