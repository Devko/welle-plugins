#!/bin/sh
# build.sh OUT: Surge XT for WELLE, from the commit in source.txt, its libraries from the same commit. Fills the empty folder OUT.
# Needs git, cmake 3.20, ninja, g++ and, on Debian or Ubuntu, the packages libasound2-dev libfontconfig1-dev libfreetype-dev
# libx11-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev. SRC: a checkout that is there already. WORK: where to build.
set -eu
[ $# = 1 ] || { sed -n '2,4p' "$0"; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"; out=$(cd "$1" && pwd)
[ -z "$(ls -A "$out")" ] || { echo "$out is not empty"; exit 1; }
value() { sed -n "s/^$1 = //p" "$here/source.txt"; }
work=${WORK:-$(mktemp -d)}
src=${SRC:-$work/surge}
if [ ! -d "$src" ]; then
    git clone --quiet --no-checkout "$(value SOURCE)" "$src"
    git -C "$src" -c advice.detachedHead=false checkout --quiet "$(value COMMIT)"
    git -C "$src" submodule --quiet update --init --recursive --depth 1
fi
# Goldmont is the Maschine+'s processor: SSE4.2, no AVX. Only the CLAP is built; LuaJIT goes into it.
cmake -S "$src" -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS=-march=goldmont -DCMAKE_CXX_FLAGS=-march=goldmont \
    -DSURGE_SKIP_STANDALONE=ON -DSURGE_SKIP_VST3=ON -DSURGE_BUILD_LV2=OFF -DSURGE_BUILD_CLAP=ON -DSURGE_BUILD_TESTRUNNER=OFF
cmake --build "$work/build" --target surge-xt_CLAP -j "${JOBS:-$(nproc)}"
cp "$(find "$work/build" -name 'Surge XT.clap' -type f | head -1)" "$out/SurgeXT.clap"
strip --strip-unneeded "$out/SurgeXT.clap"
mkdir "$out/surge-xt"
for d in patches_factory wavetables modulator_presets fx_presets; do cp -R "$src/resources/data/$d" "$out/surge-xt/"; done
cp "$here/plugin.txt" "$here/sounds.txt" "$here/source.txt" "$out/"
cp "$src/LICENSE" "$out/LICENSE.txt"
find "$out" -type d -exec chmod 755 {} +
find "$out" -type f -exec chmod 644 {} +
