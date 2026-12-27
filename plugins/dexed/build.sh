#!/bin/sh
# build.sh OUT: Dexed for WELLE, from the commit in source.txt, its libraries from the same commit. Fills the empty folder OUT.
# Needs git, cmake 3.24, ninja, g++, python3 and, on Debian or Ubuntu, the packages libasound2-dev libfontconfig1-dev
# libfreetype-dev libx11-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev. SRC: a checkout that is there already
# (it is changed). WORK: where to build.
#
# Two changes to the source: its built-in cartridges, which nobody has licensed, give way to one of the first 32 sounds of this
# folder's own (voices.txt); quiet.patch stops it from printing a line for every message.
set -eu
[ $# = 1 ] || { sed -n '2,9p' "$0"; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"; out=$(cd "$1" && pwd)
[ -z "$(ls -A "$out")" ] || { echo "$out is not empty"; exit 1; }
value() { sed -n "s/^$1 = //p" "$here/source.txt"; }
work=${WORK:-$(mktemp -d)}
src=${SRC:-$work/dexed}
if [ ! -d "$src" ]; then
    git clone --quiet --no-checkout "$(value SOURCE)" "$src"
    git -C "$src" -c advice.detachedHead=false checkout --quiet "$(value COMMIT)"
    git -C "$src" submodule --quiet update --init --recursive --depth 1
fi
python3 "$here/make_sounds.py" "$out/sounds" "$src/assets/builtin_pgm.zip" > /dev/null
git -C "$src" apply "$here/quiet.patch"
# Goldmont is the Maschine+'s processor: SSE4.2, no AVX. It installs itself into the home folder when it is built.
mkdir -p "$work/home"
cmake -S "$src" -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS=-march=goldmont -DCMAKE_CXX_FLAGS=-march=goldmont -DDEXED_SKIP_VST3=ON
HOME="$work/home" cmake --build "$work/build" --target Dexed_CLAP -j "${JOBS:-$(nproc)}"
cp "$(find "$work/build" -name 'Dexed.clap' -type f | head -1)" "$out/Dexed.clap"
strip --strip-unneeded "$out/Dexed.clap"
mkdir "$out/changes"
cp "$here/build.sh" "$here/quiet.patch" "$here/make_sounds.py" "$here/voices.txt" "$out/changes/"
cp "$here/plugin.txt" "$here/sounds.txt" "$here/source.txt" "$out/"
cp "$src/LICENSE" "$out/LICENSE.txt"
# The licences of the libraries inside it; not of what only other systems or JUCE's own programs use.
(cd "$src" && find libs -type f \( -iname 'LICENSE*' -o -iname 'COPYING*' \) | LC_ALL=C sort |
    grep -vE '/(examples|extras|test|oboe|AudioUnitSDK|AAX|asio|asiosdk)/' |
    while IFS= read -r f; do printf '==== %s\n\n' "$f"; cat "$f"; printf '\n\n'; done) > "$out/THIRD_PARTY_LICENSES.txt"
find "$out" -type d -exec chmod 755 {} +
find "$out" -type f -exec chmod 644 {} +
