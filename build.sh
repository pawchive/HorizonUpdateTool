#!/bin/sh
# Build Horizon Update Tool for Switch 2 (needs devkitPro + ounce-devkit).
set -eu
cd "$(dirname "$0")"
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
test -f "$DEVKITPRO/libounce/cmake/Switch2.cmake" || {
    echo "ounce-devkit not found under $DEVKITPRO (see https://github.com/ouncebrew/ounce-devkit)" >&2
    exit 1
}
export PATH="$DEVKITPRO/tools/bin:$DEVKITPRO/devkitA64/bin:$PATH"
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/libounce/cmake/Switch2.cmake" -DCMAKE_BUILD_TYPE="${BUILD_TYPE:-Release}"
cmake --build build -j"$(sysctl -n hw.ncpu 2>/dev/null || nproc)"
mkdir -p dist/switch/HorizonUpdateTool
cp build/HorizonUpdateTool.nro dist/switch/HorizonUpdateTool/
echo "Built: dist/switch/HorizonUpdateTool/HorizonUpdateTool.nro"
