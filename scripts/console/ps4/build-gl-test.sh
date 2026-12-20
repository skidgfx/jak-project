#!/usr/bin/env bash
# Builds tools/console/gl_test (the PS4 OpenGL check) and packages it as a fake PKG.
#   source $PS4_KIT/toolchain/env.sh && scripts/console/ps4/build-gl-test.sh [version XX.YY]
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
: "${PS4_KIT:?set PS4_KIT}"
source "$PS4_KIT/toolchain/env.sh"
VERSION="${1:-01.00}"
export PS4_MESA_BUILD="$PSB/build/mesa-zink"
B="$PSB/build/opengoal-gl-test"
cmake -S "$ROOT/tools/console/gl_test" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$ROOT/scripts/console/ps4-toolchain.cmake" > "$PSB/logs/opengoal-gl-test.log"
ninja -C "$B" >> "$PSB/logs/opengoal-gl-test.log" 2>&1 || { grep -E "error|undefined|missing" "$PSB/logs/opengoal-gl-test.log" | head -30; exit 1; }
STAGE="$B/stage"
rm -rf "$STAGE" && mkdir -p "$STAGE/sce_sys"
cp "$B/gl_test_eboot/eboot.bin" "$STAGE/"
cp "$PS4_KIT/samples/kit-test/sce_sys/icon0.png" "$STAGE/sce_sys/"
mkdir -p "$PSB/out"
bash "$PS4_KIT/scripts/make-pkg.sh" "$STAGE" OGPT00002 "OpenGOAL GL Test" "$VERSION" OGGLTEST "$PSB/out" | tail -1
