#!/bin/sh
# build.sh OUT: OB-Xf for WELLE, from the commit in source.txt, its libraries from the same commit. Fills the empty folder OUT.
# Needs git, cmake 3.24, ninja, g++, python3 and, on Debian or Ubuntu, the packages libasound2-dev libfontconfig1-dev
# libfreetype-dev libx11-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev. SRC: a checkout that is there already.
# WORK: where to build.
set -eu
[ $# = 1 ] || { sed -n '2,5p' "$0"; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"; out=$(cd "$1" && pwd)
[ -z "$(ls -A "$out")" ] || { echo "$out is not empty"; exit 1; }
value() { sed -n "s/^$1 = //p" "$here/source.txt"; }
work=${WORK:-$(mktemp -d)}
src=${SRC:-$work/ob-xf}
if [ ! -d "$src" ]; then
    git clone --quiet --no-checkout "$(value SOURCE)" "$src"
    git -C "$src" -c advice.detachedHead=false checkout --quiet "$(value COMMIT)"
    git -C "$src" submodule --quiet update --init --recursive --depth 1
fi
# Goldmont is the Maschine+'s processor: SSE4.2, no AVX. Its CMake asks git for the commit in the folder it is started in.
(cd "$src" && cmake -S . -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS=-march=goldmont -DCMAKE_CXX_FLAGS=-march=goldmont)
cmake --build "$work/build" --target OB-Xf_CLAP -j "${JOBS:-$(nproc)}"
cp "$(find "$work/build" -name 'OB-Xf.clap' -type f | head -1)" "$out/OB-Xf.clap"
strip --strip-unneeded "$out/OB-Xf.clap"
# The sounds that sounds.txt names. Each says in itself who made it and that it is CC0.
patches="$src/assets/installer/Surge Synth Team/OB-Xf/Patches"
sed -n 's/^[^|]*| sounds\/\([^|]*[^| ]\) *|.*/\1/p' "$here/sounds.txt" | while IFS= read -r f; do
    grep -q 'license="CC0' "$patches/$f" || { echo "$f: not CC0"; exit 1; }
    mkdir -p "$out/sounds/$(dirname "$f")"
    cp "$patches/$f" "$out/sounds/$f"
done
cp "$here/plugin.txt" "$here/sounds.txt" "$here/source.txt" "$out/"
cp "$src/LICENSE" "$out/LICENSE.txt"
# The licences of the libraries inside it; not of what only other systems or JUCE's own programs use.
(cd "$src" && find libs -type f \( -iname 'LICENSE*' -o -iname 'COPYING*' \) | LC_ALL=C sort |
    grep -vE '/(examples|extras|test|oboe|AudioUnitSDK|AAX|asio|asiosdk)/' |
    while IFS= read -r f; do printf '==== %s\n\n' "$f"; cat "$f"; printf '\n\n'; done) > "$out/THIRD_PARTY_LICENSES.txt"
find "$out" -type d -exec chmod 755 {} +
find "$out" -type f -exec chmod 644 {} +
