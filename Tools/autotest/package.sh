#!/bin/sh
# Copyright (C) 2026 jorgechavezxyz
# package.sh <label>: builds packages/PSP64-Test-<label>.zip, the automatic test of this source tree. Never overwrites.
set -eu
LABEL=${1:?usage: package.sh <label without spaces>}
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
PSPDEV=${PSPDEV:-"$HOME/pspdev"}; export PSPDEV PATH="$PSPDEV/bin:$PATH"
BUILD="$ROOT/build-psp64-autotest"; ZIP="$ROOT/packages/PSP64-Test-$LABEL.zip"
[ ! -e "$ZIP" ] || { echo "Refusing to overwrite $ZIP" >&2; exit 2; }
# Always these options, so every version carries the same measuring code
cmake -S "$ROOT" -B "$BUILD" -DCMAKE_TOOLCHAIN_FILE="$PSPDEV/psp/share/pspdev.cmake" -DCMAKE_BUILD_TYPE=Release \
    -DDAEDALUS_AUTOLOAD=OFF -DDAEDALUS_PSP_USE_ME=ON -DDAEDALUS_GFX_PROFILE=ON -DDAEDALUS_AUTOTEST=ON \
    "-DDAEDALUS_AUTOTEST_LABEL=$LABEL" "-DPSP64_TITLE=PSP64 Test $LABEL" > /dev/null
cmake --build "$BUILD" --target psp64 -j8
OUT=$(mktemp -d)
cmake --install "$BUILD" --prefix "$OUT" > /dev/null
mv "$OUT/PSP64" "$OUT/PSP64-Test"
cp "$ROOT/Tools/autotest/autotest.txt" "$OUT/PSP64-Test/"
cp -R "$ROOT/Tools/autotest/scripts" "$OUT/PSP64-Test/scripts"
cp "$ROOT/Tools/autotest/README.md" "$OUT/PSP64-Test/TEST-README.txt"
mkdir -p "$ROOT/packages"
(cd "$OUT" && zip -qrX "$ZIP" PSP64-Test)
rm -rf "$OUT"
shasum -a 256 "$ZIP"
