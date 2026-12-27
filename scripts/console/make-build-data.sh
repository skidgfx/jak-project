#!/usr/bin/env bash
# Packs what the PS4 needs to build a game from the player's disc, besides the disc: the GOAL
# sources, the decompiler's config and the game's assets from this repository. The launcher unpacks
# it on the console (game/system/ps4/ps4_game_builder.cpp). No game data is in it.
#
#   scripts/console/make-build-data.sh <game> <out.tar.zst>
#
# It has to come from the same commit as the runtime it is shipped with. Only files that git knows
# are packed, so that nothing made from a disc can get in.
set -euo pipefail
GAME="$1"; OUT="$(realpath -m "$2")"
cd "$(dirname "$0")/../.."
# Jak II and Jak 3 use Jak 1's code for the parts that OpenGOAL adds
SHARED=(); [ "$GAME" = jak1 ] || SHARED=(goal_src/jak1/pc)
LIST="$(mktemp)"; TAR="$(mktemp)"
trap 'rm -f "$LIST" "$TAR"' EXIT
git ls-files \
    goal_src/goal-lib.gc goal_src/goos-lib.gs goal_src/common "goal_src/$GAME" "${SHARED[@]}" \
    "decompiler/config/$GAME" \
    "game/assets/$GAME" game/assets/fonts game/assets/sdl_controller_db.txt \
    game/graphics/opengl_renderer/shaders \
    "custom_assets/$GAME" > "$LIST"
mkdir -p "$(dirname "$OUT")"
tar --format=ustar --owner=0 --group=0 --mtime=@0 -cf "$TAR" -T "$LIST"
zstd -q -f -19 -T0 "$TAR" -o "$OUT"
echo "$OUT: $(wc -l < "$LIST") files, $(stat -c %s "$OUT") bytes"
