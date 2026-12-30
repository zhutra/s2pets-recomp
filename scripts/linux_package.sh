#!/bin/bash
set -eu
ROOT=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
OUT=$1
[ ! -e "$OUT" ] || { echo "Already there: $OUT" >&2; exit 1; }
B=lib/ModernGekko/build E=lib/ModernGekko/vendor/dolphin
mkdir -p "$OUT/scripts/linux" "$OUT/$B" "$OUT/licenses" "$OUT/build/dolrecomp-fixed" "$OUT/gamepad/buttons" \
  "$OUT/$E"/{GXRuntime/src,module-template,Source/Core/Core/PowerPC/StaticRecomp}
cat > "$OUT/The Sims 2 Pets.sh" <<'START'
#!/bin/bash
exec "$(dirname "$(readlink -f "$0")")/scripts/run_linux.sh" "$@"
START
chmod +x "$OUT/The Sims 2 Pets.sh"
cd "$ROOT"
cp -- scripts/run_linux.sh scripts/setup_game.sh "$OUT/scripts/"
cp -- scripts/linux/game.profdata "$OUT/scripts/linux/"
cp -r -- tools "$OUT/"
cp -r -- $B/moderngekko-run $B/moderngekko-port $B/s2pets-setup $B/system "$OUT/$B/"
cp -- build/dolrecomp-fixed/dolrecomp "$OUT/build/dolrecomp-fixed/"
cp -- gamepad/buttons/button_xbx_{LT,RT,RB,LB}.png "$OUT/gamepad/buttons/"

cp -r -- $E/GXRuntime/include "$OUT/$E/GXRuntime/"
cp -r -- $E/GXRuntime/src/core "$OUT/$E/GXRuntime/src/"
cp -- $E/module-template/module_export.c $E/module-template/module.exports "$OUT/$E/module-template/"
cp -- $E/Source/Core/Core/PowerPC/StaticRecomp/StaticRecompABI.h "$OUT/$E/Source/Core/Core/PowerPC/StaticRecomp/"

GLIBC=$(find "$OUT" -type f -not -path '*/sysroot/*' -exec grep -aohE 'GLIBC_2\.[0-9]+' {} + | sort -uV | tail -1)
sed "s/\"glibc\": \"[0-9.]*\"/\"glibc\": \"${GLIBC#GLIBC_}\"/" recomplauncher.json > "$OUT/recomplauncher.json"

scripts/licenses.sh linux "$OUT/licenses"
du -sh "$OUT"
