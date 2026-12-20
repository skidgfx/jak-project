# PlayStation homebrew builds (work in progress)

Only the game runtime (`gk`) is built for a console. Extract and compile the game on a PC as usual
(`task extract`, then build the game in the REPL); the console loads that compiled data.

Status: the PS4 runtime compiles, links and packs into `eboot.bin`. It cannot draw yet: the PS4 has
no OpenGL, and OpenGL over its Vulkan driver (Mesa Zink) is the next step. The renderer, input and
audio are not hooked up.

## PS4

Built with [ps4-kit](https://github.com/iHaiDeeZ/ps4-kit) (clang 21 + libc++ 21 over the
OpenOrbis C runtime, Mesa RADV on the PS4 GPU). Set it up first, following its README:

- the PacBrew OpenOrbis toolchain (`OPENORBIS`, default `/opt/pacbrew/ps4/openorbis`)
- clang, lld and llvm 21 on `PATH` as `clang-21`, `clang++-21`, `ld.lld-21`, `llvm-ar-21`, ...
- `toolchain/build-libcxx.sh` (libc++ 21 into `PS4_SYSROOT`)
- `gpu/build-mesa.sh` (RADV; needed once the renderer is hooked up)

Then:

```sh
export PS4_KIT=~/ps4-kit OPENORBIS=/opt/pacbrew/ps4/openorbis PS4_SYSROOT=~/ps4kit-build/sysroot
cmake -B build-ps4 -G Ninja -DCMAKE_BUILD_TYPE=Release -DSTATICALLY_LINK=ON \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/scripts/console/ps4-toolchain.cmake
ninja -C build-ps4 gk gk_eboot        # -> build-ps4/game/gk_eboot/eboot.bin
```

Package a staged folder (eboot.bin + `sce_sys/icon0.png`) with ps4-kit's `scripts/make-pkg.sh`.

Game data and settings live under `/data/opengoal` on the console (`OG_CONSOLE_DATA_ROOT`).

## PS5

The platform layer is shared (`OG_PLATFORM_PS5`, `__PROSPERO__`); a PS5 build target is not set up
yet. `tools/console/exec_mem_test` builds for the PS5 with the
[PS5 payload SDK](https://github.com/ps5-payload-dev/sdk).

## Hardware check

`tools/console/exec_mem_test` checks whether the console lets the process run code it writes at
runtime, which the GOAL runtime needs. It writes its result to `/data/opengoal/exec_mem_test.txt`.
