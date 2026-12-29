#!/bin/sh
# Copyright (C) 2026 jorgechavezxyz
# package.sh <label> <PSP64 release zip> <DaedalusX64_1_1_8.zip>
# Builds packages/PSP64-Compare-<label>.zip: both emulators exactly as released, and the program that compares them.
# Run it after package_psp64.sh, from the same source: the build tells where the program keeps its frame counter.
set -eu
LABEL=${1:?usage: package.sh <label> <PSP64 zip> <DaedalusX64_1_1_8.zip>}
NEW=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
OLD=$(cd "$(dirname "$3")" && pwd)/$(basename "$3")
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
PSPDEV=${PSPDEV:-"$HOME/pspdev"}; export PSPDEV PATH="$PSPDEV/bin:$PATH"
ZIP="$ROOT/packages/PSP64-Compare-$LABEL.zip"
[ ! -e "$ZIP" ] || { echo "Refusing to overwrite $ZIP" >&2; exit 2; }
echo "7e734cb48ba092b44a60c61218c5d6789a23db43f4909beb8cb1a783fe658224  $OLD" | shasum -a 256 -c - > /dev/null
OUT=$(mktemp -d)
D="$OUT/PSP64-Compare"
mkdir "$D"
cmake -S "$HERE" -B "$OUT/build" -DCMAKE_TOOLCHAIN_FILE="$PSPDEV/psp/share/pspdev.cmake" -DCMAKE_BUILD_TYPE=Release > /dev/null
cmake --build "$OUT/build" > /dev/null
cp "$OUT/build/EBOOT.PBP" "$D/"
unzip -q "$NEW" -d "$OUT/new"
unzip -q "$OLD" -d "$OUT/old"
mv "$OUT/new/PSP64" "$D/psp64"
mv "$OUT/old/DaedalusX64" "$D/daedalus-1.1.8"
for app in psp64 daedalus-1.1.8; do
    mkdir -p "$D/$app/SaveGames" "$D/$app/SaveStates"
    python3 "$HERE/prx.py" "$D/$app/EBOOT.PBP" "$D/$app/program.prx"
done
cmp "$D/psp64/program.prx" "$ROOT/build-psp64-release/Source/psp64.prx" || { echo "The PSP64 zip is not from build-psp64-release" >&2; exit 3; }
VI=$(psp-nm "$ROOT/build-psp64-release/Source/psp64" | awk '$3 ~ /^_?gVerticalInterrupts|gVerticalInterrupts/ { print $1; exit }')
[ -n "$VI" ] || { echo "No frame counter in the PSP64 build" >&2; exit 3; }
sed "s/@PSP64_VI@/$VI/" "$HERE/compare.txt.in" > "$D/compare.txt"
cp -R "$ROOT/Tools/autotest/scripts" "$D/scripts"
cp "$HERE/README.md" "$D/COMPARE-README.txt"
if find "$D" -iname '*.z64' -o -iname '*.n64' -o -iname '*.v64' | grep -q .; then echo "ROM in the package" >&2; exit 4; fi
mkdir -p "$ROOT/packages"
(cd "$OUT" && zip -qrX "$ZIP" PSP64-Compare)
shasum -a 256 "$ZIP"
