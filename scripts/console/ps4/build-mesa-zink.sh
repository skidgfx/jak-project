#!/usr/bin/env bash
# OpenGL for the PS4: Mesa's GL state tracker + zink (GL over Vulkan) + our ps4gl frontend, on
# ps4-kit's RADV. Builds the static libraries scripts/console/ps4/ps4gl.cmake links.
#
# Needs ps4-kit set up first (its README), including gpu/build-mesa.sh: that clones Mesa 26.0.8 with
# ps4-kit's PS4 patch series into $PSB/src/mesa and writes the cross file $PSB/mesa-ps4-cross.ini.
# This script adds mesa-patches/ here on a branch "opengoal-ps4gl" of that tree and builds into
# $PSB/build/mesa-zink (ps4-kit's own RADV build in $PSB/build/mesa is left alone).
#
#   source $PS4_KIT/toolchain/env.sh && scripts/console/ps4/build-mesa-zink.sh [setup]
#   then build with PS4_MESA_BUILD=$PSB/build/mesa-zink
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
: "${PS4_KIT:?set PS4_KIT}"
source "$PS4_KIT/toolchain/env.sh"
SRC="$PSB/src/mesa"
B="$PSB/build/mesa-zink"
CROSS="$PSB/mesa-ps4-cross.ini"
export PATH="$PSB/host-tools/bin:$PSB/mesa-venv/bin:$PATH"
[ -d "$SRC/.git" ] && [ -f "$CROSS" ] || { echo "run \$PS4_KIT/gpu/build-mesa.sh first" >&2; exit 1; }

# --- sources: ps4-kit's series + ours ---
if ! git -C "$SRC" rev-parse -q --verify opengoal-ps4gl >/dev/null; then
    git -C "$SRC" checkout -q -b opengoal-ps4gl ps4-kit
    git -C "$SRC" -c user.name=opengoal -c user.email=opengoal@localhost am -q "$HERE"/mesa-patches/*.patch
else
    git -C "$SRC" checkout -q opengoal-ps4gl
fi

# --- configure + build ---
# The RADV build id stays ps4-kit's: our patches don't touch RADV's shader code.
BUILD_ID="$(cat "$PS4_KIT"/gpu/mesa-patches/*.patch | grep -v '^From [0-9a-f]\{40\} ' | sha1sum | cut -c1-40)"
[ "${1:-}" = setup ] && rm -rf "$B"
if [ ! -f "$B/build.ninja" ]; then
    meson setup "$B" "$SRC" -Dbuildtype=release -Db_ndebug=true -Ddefault_library=static -Dvulkan-drivers=amd \
        -Dgallium-drivers=zink -Dplatforms= -Dllvm=disabled -Damd-use-llvm=false -Dopengl=true -Dgles1=disabled \
        -Dgles2=enabled -Dglx=disabled -Degl=disabled -Dgbm=disabled -Dzstd=disabled -Dexpat=disabled \
        -Dxmlconfig=disabled -Dvalgrind=disabled -Dlibunwind=disabled -Dlmsensors=disabled -Dbuild-tests=false \
        -Dshader-cache=enabled -Dvulkan-layers= -Dtools= -Dvideo-codecs= -Dspirv-tools=disabled -Dperfetto=false \
        -Dselinux=false -Dradv-build-id="$BUILD_ID" --cross-file="$CROSS" > "$PSB/logs/mesa-zink-setup.log" \
        || { tail -30 "$PSB/logs/mesa-zink-setup.log"; exit 1; }
fi
ninja -C "$B" -j"$JOBS" \
    src/gallium/frontends/ps4gl/libps4gl.a src/mesa/libmesa.a src/mesa/libmesa_sse41.a \
    src/gallium/drivers/zink/libzink.a src/gallium/auxiliary/libgallium.a src/compiler/glsl/libglsl.a \
    src/compiler/glsl/glcpp/libglcpp.a src/compiler/glsl/libglsl_util.a \
    src/mesa/glapi/glapi/libglapi_bridge.a src/mesa/glapi/shared-glapi/libglapi.a \
    src/amd/vulkan/libvulkan_radeon.a src/amd/common/libamd_common.a src/amd/compiler/libaco.a \
    src/amd/addrlib/libaddrlib.a src/vulkan/util/libvulkan_util.a src/compiler/spirv/libvtn.a src/compiler/nir/libnir.a \
    src/compiler/libcompiler.a src/util/libxmlconfig.a src/util/libmesa_util.a src/util/libmesa_util_simd.a \
    src/util/libmesa_util_clflush.a src/util/libmesa_util_clflushopt.a src/util/libparson.a \
    src/util/blake3/libblake3.a src/c11/impl/libmesa_util_c11.a
# ps4_kit_link_mesa links the sysroot's zlib (Mesa's shader cache)
[ -f "$PS4_SYSROOT/lib/libz.a" ] || cp "$OPENORBIS/usr/lib/libz.a" "$PS4_SYSROOT/lib/"
echo "mesa-zink: built in $B"
