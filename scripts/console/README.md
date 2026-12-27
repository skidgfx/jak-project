# PlayStation homebrew builds (work in progress)

The game runtime (`gk`) is built for a console and loads game data compiled from the player's disc.
The PS4 can make that data itself (below); otherwise extract and compile the game on a PC
as usual (`task extract`, then build the game in the REPL).

Status: Jak 1 plays on the PS4 (see the top-level README.md). OpenGL comes from Mesa's zink
(GL over Vulkan) on ps4-kit's RADV, through a small frontend (`ps4gl`, see below); the game's
renderer draws through SDL's PS4 video driver (`game/system/ps4/SDL_ps4video.c`); input and audio
come from scePad (an SDL virtual gamepad) and sceAudioOut.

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

Game data and settings live under `/data/opengoal` on the console (`OG_CONSOLE_DATA_ROOT`):

- `/data/opengoal/<game>/data/` - each game's data (`jak1`, `jak2`, `jak3`), the same `data` folder a
  PC install has (below)
- `/data/opengoal/user/` - settings and saves
- `/data/opengoal/gk-args.txt` - optional arguments, as on a PC (`-g jak1 -- -boot`); with it,
  that game starts without the launcher
- `/data/opengoal/start-next.txt` - written by the launcher after a build: the game that the app
  starts next, once
- `/data/opengoal/diag/` - ps4-kit's `boot-trace.log` and `crash.log`

### Launcher

`gk` opens on a title screen for the three games (`game/system/ps4/ps4_launcher.cpp`). A game counts
as installed when its folder has `KERNEL.CGO` and `GAME.CGO`; for the others it shows how to install
them. The first release kept Jak 1 in `/data/opengoal/data`: `ps4_game_data.cpp` moves that folder to
`/data/opengoal/jak1/data` with a single rename when the launcher starts.

To work on it without a console, build the preview on Linux, which also takes scripted controller
input (see `tools/console/launcher_preview/main.cpp`):

```sh
ninja -C build launcher_preview
build/tools/console/launcher_preview/launcher_preview /tmp/opengoal right,cross
```

The preview looks for the disc in `$OG_DISC_MOUNT` (a folder) and `$OG_DISC_DEVICE` (an `.iso`).

### Disc copy

Triangle in the launcher copies the PS2 disc in the PS4's drive to `/data/opengoal/<game>/disc`
(`game/system/ps4/ps4_disc_copy.cpp`), for the setup app to build from. It reads the files the system
mounts at `/mnt/disc`, or, when there are none, the ISO 9660 file system on `/dev/cd0`. If
`/mnt/disc` isn't visible, it asks GoldHEN to let the app out of its sandbox while the pop-up is
open. The copy is made in `disc.part` and renamed when complete. `diag/disc-copy.log` says what it
found.

### Building a game on the PS4

`gk` contains the decompiler and the GOAL compiler (`decompiler/extractor/extractor_steps.cpp`, the
same steps as `extractor.exe`), and the PKG has the sources and assets they need in
`build/<game>.tar.zst`, made by `scripts/console/make-build-data.sh` (needs the `zstd` command). The
launcher offers to build the games it finds an archive for. Make the archives from the commit that
`gk` was built from.

`game/system/ps4/ps4_game_builder.cpp` does the work on a thread of its own, in
`/data/opengoal/<game>/build`, and moves the result to `/data/opengoal/<game>/data` when it is
complete, so a build that fails or is stopped leaves an installed game as it was. It writes
`diag/build.log`. A failed assertion in the tools closes the app: `/data/opengoal/<game>/build-running`
is still there then, and the launcher says so the next time.

The PS4 leaves about 4.5 GB for this. With one level unpacked at a time, the tools need 1.3 GB of heap
for Jak 1 and 2.3 GB for Jak II, which is why `ps4_kit_configure_heap` allows more overflow heaps than
the game alone needs. When only the assets are wanted, the decompiler links each object file while it
is read instead of keeping them all linked (`ObjectFileDB::LinkedDataUser`), which would take over
5 GB for Jak II. The example custom level (`test-zone`) is left out (`*example-level*`), because it
loads the whole disc again while the compiler is in memory. `build.log` has the memory in use at each
step. The app restarts itself before it starts a game that it has just built, to give the game a clean
process.

The preview builds too, with the archives in `$OG_BUILD_DATA` (a folder).

### Game data on a PC

The console runtime loads game data compiled by the same source, so make it on a PC with this
branch's tools: the `console-pc-tools` workflow builds them for Windows (artifact
`opengoal-console-pc-tools-windows`, laid out like a release). In that folder:

The easy way is `opengoal-console-setup.exe` in that folder
(`tools/console/setup_tool`). Choose the game at the top, then it walks through three
steps:

1. **Make the game data** from a disc image (`.iso`, or drop it on the window) or from the game
   disc in a drive, or from the launcher's copy of the disc on the PS4 (both are copied to
   `data/iso_data/<game>` first). It runs `extractor.exe -g <game> -e -d -c`
   next to it and shows its progress.
2. **Connect to the PS4** over FTP: turn on your homebrew enabler's FTP server (GoldHEN:
   Settings > Server > FTP, port 2121) and enter the IP address it shows.
3. **Send it to the console**: uploads what the runtime reads (`out/<game>/iso`, `out/<game>/fr3`,
   `game/` assets and shaders, `custom_assets/<game>`) to `/data/opengoal/<game>/data`, skipping files
   already there with the same size, so a stopped transfer picks up where it left off. A checkbox
   sends the whole data folder instead. "Get logs from console" copies the runtime's logs and
   crash reports into a `console-logs` folder next to the app.

By hand, in that folder:

```
extractor.exe -g jak1 -e -d -c "path\to\jak1.iso"
```

Optionally check it on the PC with `gk.exe -boot`. Then copy the `data` folder to
`/data/opengoal/jak1/data` on the console, leaving out `data/decompiler_out` (not needed to play).
Never commit or share the extracted data: it comes from your copy of the game.

### OpenGL (ps4gl)

The PS4 has no OpenGL driver. `scripts/console/ps4/mesa-patches/` adds to ps4-kit's Mesa tree:
zink loading Vulkan from ps4-kit's statically linked RADV, kopper presenting on
`VK_EXT_headless_surface` (ps4-kit's VideoOut swapchain, 1920x1080), and `ps4gl`, a minimal GL
frontend (`ps4gl.h`: init, create/make-current contexts, swap buffers, get_proc_address).

```sh
source $PS4_KIT/toolchain/env.sh
scripts/console/ps4/build-mesa-zink.sh       # -> $PSB/build/mesa-zink
scripts/console/ps4/build-gl-test.sh         # tools/console/gl_test -> a PKG in $PSB/out
```

A CMake target links it with `include(scripts/console/ps4/ps4gl.cmake)` and `ps4gl_link(target)`.
`gl_test` draws a triangle with GL 4.1 core and logs to `/data/opengoal/gl-test/`.

## PS5

The platform layer is shared (`OG_PLATFORM_PS5`, `__PROSPERO__`); a PS5 build target is not set up
yet. `tools/console/exec_mem_test` builds for the PS5 with the
[PS5 payload SDK](https://github.com/ps5-payload-dev/sdk).

## Hardware check

`tools/console/exec_mem_test` checks whether the console lets the process run code it writes at
runtime, which the GOAL runtime needs. It writes its result to `/data/opengoal/exec_mem_test.txt`.
