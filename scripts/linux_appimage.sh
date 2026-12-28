#!/bin/bash
set -eu
ROOT=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
[ $# = 2 ] || { echo "usage: linux_appimage.sh <folder made by linux_package.sh> <new .AppImage>" >&2; exit 1; }
FROM=$(readlink -f "$1") OUT=$(readlink -m "$2") ARCH=x86_64-linux-gnu
[ ! -e "$OUT" ] || { echo "Already there: $OUT" >&2; exit 1; }
RUNTIME=https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
RUNTIME_SHA256=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
RUNTIME_LICENSE=https://raw.githubusercontent.com/AppImage/type2-runtime/20251108/LICENSE
WORK=$(mktemp -d); trap 'rm -rf -- "$WORK"' EXIT
APP=$WORK/app LIB=$WORK/app/tools/desktop-lib
cp -r -- "$FROM" "$APP"
cp -- "$ROOT/scripts/run_linux.sh" "$APP/scripts/run_linux.sh"
if [ -d "$APP/build/buttons/disc" ]; then
  mkdir -p "$APP/gamepad"; mv -- "$APP/build/buttons/disc" "$APP/gamepad/buttons"; rmdir "$APP/build/buttons"
fi

cat > "$APP/AppRun" <<'START'
#!/bin/bash
HERE=$(dirname "$(readlink -f "$0")")
if [ -n "${RECOMPLAUNCHER_DATA:-}" ]; then DATA=$RECOMPLAUNCHER_DATA
elif [ "${RECOMPLAUNCHER:-}" = 1 ]; then DATA=$HERE/recompdata
else DATA=${XDG_DATA_HOME:-$HOME/.local/share}/ts2-pets-recompiled
fi
mkdir -p "$DATA/play" "$DATA/cache/game" || exit 1
DATA=$(cd "$DATA" && pwd)
[ -e "$DATA/play/Cache" ] || ln -sfn ../cache/game "$DATA/play/Cache"
if [ "${RECOMPLAUNCHER:-}" = 1 ] || [ -n "${RECOMPLAUNCHER_DATA:-}" ]; then export XDG_CACHE_HOME=$DATA/cache; fi
export S2PETS_USER_DIR=$DATA/play
export S2PETS_GAME_DIR=$DATA/extracted/G4OE69
export S2PETS_MODULE=$DATA/build/play/gG4OE69_recomp.so
export S2PETS_WORK_DIR=$DATA/build/setup
exec "$HERE/scripts/run_linux.sh" "$@"
START
chmod +x "$APP/AppRun"
cat > "$APP/ts2-pets-recompiled.desktop" <<'ENTRY'
[Desktop Entry]
Type=Application
Name=The Sims 2 Pets
Exec=AppRun
Icon=ts2-pets-recompiled
Categories=Game;
ENTRY
cp -- "$ROOT/icon/pets.png" "$APP/ts2-pets-recompiled.png"
cp -- "$ROOT/icon/pets.png" "$APP/.DirIcon"

mkdir -p "$LIB"
extra=(libX11-xcb.so.1 libXext.so.6 libdbus-1.so.3 libwayland-egl.so.1)
{ ldd "$APP"/lib/ModernGekko/build/{moderngekko-run,s2pets-setup} | awk '$2=="=>"{print $1, $3}'
  for l in "${extra[@]}"; do echo "$l /lib/$ARCH/$l"; ldd "/lib/$ARCH/$l" | awk '$2=="=>"{print $1, $3}'; done; } | sort -u > "$WORK/libs"
if grep 'not found\|not$' "$WORK/libs"; then exit 1; fi
while read -r name file; do
  case $name in libc.so.*|libm.so.*|ld-linux*|libresolv.so.*|libpthread*|libdl*|librt*) continue ;; esac
  [ ! -e "$APP/tools/lib/$name" ] || continue
  cp -L -- "$file" "$LIB/$name"
  for f in "$file" "$(readlink -f "$file")"; do dpkg -S "$f" "${f#/usr}" 2>/dev/null || true; done >> "$WORK/owners"
done < "$WORK/libs"
L=$APP/tools/licenses
grep -v diversion "$WORK/owners" | cut -d: -f1 | sort -u | while read -r p; do
  cp -L "/usr/share/doc/$p/copyright" "$L/$p.txt"
  dpkg-query -W -f='${Package} ${Version} (source: ${source:Package} ${source:Version})\n' "$p" | head -1
done > "$WORK/packages"
grep -o 'source: [^)]*' "$WORK/packages" | sort -u | while read -r _ name version; do
  echo "  https://launchpad.net/ubuntu/+source/$name/${version//+/%2B}"
done >> "$APP/licenses/SOURCE-CODE.txt"
sort -u "$WORK/packages" "$L/packages.txt" > "$WORK/all"; cp -- "$WORK/all" "$L/packages.txt"

curl -sSfL "$RUNTIME" -o "$WORK/runtime"
echo "$RUNTIME_SHA256  $WORK/runtime" | sha256sum -c --quiet
curl -sSfL "$RUNTIME_LICENSE" -o "$APP/licenses/AppImage-runtime.txt"
cat >> "$APP/licenses/SOURCE-CODE.txt" <<'TEXT'

The start of the .AppImage file is the official AppImage runtime 20251108, unchanged. Its license is in
AppImage-runtime.txt. Its source code, with the scripts that fetch and build its libraries:
  https://github.com/AppImage/type2-runtime/tree/20251108
TEXT

mksquashfs "$APP" "$WORK/files" -root-owned -noappend -no-xattrs -comp zstd -Xcompression-level 22 -b 1M -quiet -no-progress
cat "$WORK/runtime" "$WORK/files" > "$OUT.part"
chmod +x "$OUT.part"; mv -- "$OUT.part" "$OUT"
ls -l "$OUT"
