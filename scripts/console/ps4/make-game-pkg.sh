#!/usr/bin/env bash
# Packs the PS4 build of gk into "The Precursor Legacy" PKG.
#
#   scripts/console/ps4/make-game-pkg.sh <build-dir> <icon0.png, 512x512> <version XX.YY> <out-dir>
#
# The icon isn't kept in the repository: pass your own. The PKG contains only the runtime
# (eboot.bin and ps4-kit's system modules), never game data: players build that from their disc.
set -euo pipefail
: "${PS4_KIT:?set PS4_KIT}"
BUILD="$(readlink -f "$1")"; ICON="$(readlink -f "$2")"; VERSION="$3"; OUT="$(readlink -f "$4")"
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
mkdir -p "$STAGE/sce_sys"
cp "$BUILD/game/gk_eboot/eboot.bin" "$STAGE/"
cp "$ICON" "$STAGE/sce_sys/icon0.png"
cp "$OPENORBIS"/sce_module/*.prx "$STAGE/sce_module/" 2>/dev/null || true
bash "$PS4_KIT/scripts/make-pkg.sh" "$STAGE" OGPT00003 "The Precursor Legacy" "$VERSION" OGJAK1 "$OUT"
