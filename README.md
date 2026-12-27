# Jak for PS4

A native PlayStation 4 port of **Jak and Daxter: The Precursor Legacy**, with a launcher for all
three Jak games (Jak II and Jak 3 are in progress), built on
[OpenGOAL](https://github.com/open-goal/jak-project). It's not an emulator: OpenGOAL decompiled
the original PS2 games' code and recompiles it for x86-64, and the PS4 runs it directly, with
OpenGL through Mesa on the PS4's GPU.

> [!WARNING]
> **No game content is included.** You need your own legally purchased PS2 copy of Jak and
> Daxter. You build the game data from it yourself (below), and that data must never be shared.
> All retail PAL, NTSC and NTSC-J PS2 discs work, including Greatest Hits. The PS3, PS4 and PS5
> re-releases do not.

> [!NOTE]
> This is an unofficial fork. It isn't made or supported by the OpenGOAL team, so please don't
> report PS4 problems to them. Use this repository's issues instead.

## Status

| | |
|---|---|
| Jak 1 | Playable, in testing: graphics, sound and controller work |
| Jak II, Jak 3 | Dev in progress: they can be installed from the launcher, but may not start yet |
| PS5, PS Vita | Planned |

## What you need

- A PS4 that can install homebrew PKGs (for example with GoldHEN)
- A Windows PC, to build the game data once
- Your own Jak and Daxter disc, or an ISO of it. The PS4's drive can read the disc if your PC has none.
- A way to copy files to the PS4, such as an FTP server on the console

## Installing

### 1. Install the PKG

Download `IV0000-OGPT00003_00-OGJAK10000000000.pkg` (Jak) from this repository's
[releases](https://github.com/skidgfx/jak-project/releases) and install it on your PS4 like any
other homebrew package.

It opens on a launcher with all three games and shows which ones are installed. **Install** on a
game that isn't there explains the next steps, with a QR code to this page.

### 2. Make the game data

#### On the PS4 itself (new)

No PC is needed. Choose the game in the launcher, press Cross and follow the steps: put your disc in
and copy it, then press Cross again to build the game. Leave the PS4 on and the launcher open until it
says that the game is built. For Jak 1, copying takes about 4 minutes and building about 6. The other
games are bigger and take longer.

Jak 1 needs about 4 GB of free space, and Jak II and Jak 3 about 11 GB. You can delete the copy of the
disc (`/data/opengoal/<game>/disc`) afterwards: it's 1.5 GB for Jak 1 and more than 4 GB for the others.

Building Jak 1 has been tested on a PS4. Building Jak II has only been tested on a PC with a PS4's
memory limits, and building Jak 3 hasn't been tested yet.

If it fails, the launcher says why, and `/data/opengoal/diag/build.log` has the details. You can
always use a PC instead.

#### On a Windows PC

Download `jak-ps4-windows-tools.zip` from the same release and unzip it into a new folder.

**The easy way:** run `opengoal-console-setup.exe` and choose the game. It walks through three
steps:

1. Make the game data from your disc image (`.iso`), the disc in a drive, or a copy made on the PS4
   (below).
2. Connect to the PS4 over FTP. Turn on your homebrew enabler's FTP server (GoldHEN: Settings >
   Server > FTP) and enter the IP address it shows.
3. Send the data to the console.

**No disc drive in your PC?** Put the disc in the PS4, choose the game in the launcher, press
Triangle and copy the disc. In `opengoal-console-setup.exe`, choose **Copied on the PS4** in step 1.
When the game is installed, you
can delete the copy (`/data/opengoal/<game>/disc`) to free the space.

**By hand:** open PowerShell in that folder and run the extractor on your ISO:

```powershell
.\extractor.exe -e -d -c "C:\path\to\JAK1.iso"
```

For Jak II or Jak 3, add `-g jak2` or `-g jak3`. It decompiles your copy of the game and builds the
game's content bundle (the `data` folder). This takes a few minutes, and the log ends with
"Successfully built all ... targets". Then copy the
`data` folder to `/data/opengoal/jak1/data` on the PS4 (`jak2` or `jak3` for the other games). You
can leave out `data/decompiler_out` and `data/iso_data`, because they aren't needed to play.

**Updating from v1.0:** Jak 1 used to be in `/data/opengoal/data`. The launcher moves it to its new
folder by itself the first time it starts. Your saves stay where they are.

The game data must be made with the tools from the same release as the PKG, not with a regular
OpenGOAL PC release, because the PS4 build includes changes that are compiled into the data. When
you update, make the data again and replace that game's `data/out` folder on the PS4. The
launcher can do that from the copy of the disc: press Triangle on the game.

## Controls

| PS4 | Game |
|---|---|
| Left stick | Move |
| Right stick | Camera |
| Cross | Jump |
| Square | Spin kick |
| Circle | Punch |
| Triangle | Look (first person) |
| L1 / R1 | Crouch |
| Touchpad | Pause and options menu (Start on the PS2) |
| Options | Select on the PS2: inventory and progress |

You can invert the camera in Options > Game Options > Camera Options.

## Files on the console

Everything lives under `/data/opengoal`:

| Path | What it is |
|---|---|
| `jak1/data/`, `jak2/data/`, `jak3/data/` | The game data you built from each disc |
| `jak1/disc/`, `jak2/disc/`, `jak3/disc/` | A copy of the disc, if you made one in the launcher. It's safe to delete. |
| `user/` | Settings and save games of all three games |
| `shader-cache/` | Compiled shaders, so later launches stutter less. It's safe to delete. |
| `diag/` | `boot-trace.log`, `crash.log`, `sync.log`, `disc-copy.log` and `build.log`. Attach these to bug reports. |
| `gk-args.txt` | Optional launch arguments, such as `-g jak1 -- -boot`. With this file, that game starts without the launcher. |

## Building from source

The PS4 build uses [ps4-kit](https://github.com/iHaiDeeZ/ps4-kit), which provides clang 21 and
libc++ on OpenOrbis, plus Mesa RADV for the PS4 GPU. OpenGL comes from Mesa's zink driver with a
small frontend, `ps4gl`, and the patches for it are in `scripts/console/ps4/mesa-patches`. See
[scripts/console/README.md](scripts/console/README.md) for the full setup.

The PS4-specific code lives here:

| Path | What it is |
|---|---|
| `game/system/ps4/` | SDL video driver (display, OpenGL, DualShock 4), the launcher |
| `game/sound/989snd/player.cpp` | Sound output through sceAudioOut |
| `goal_src/jak1/pc/progress-pc.gc` | Console menus, enabled when `(pc-get-os)` returns `'ps4` |
| `.github/workflows/console-pc-tools.yaml` | Builds the Windows tools used to make the game data |

## Credits

- [OpenGOAL](https://github.com/open-goal/jak-project) made all of the decompilation, compiler,
  runtime and tools work this port is built on. Their original README is in
  [docs/opengoal-pc-README.md](docs/opengoal-pc-README.md), and their community is at
  https://opengoal.dev.
- [ps4-kit](https://github.com/iHaiDeeZ/ps4-kit), [OpenOrbis](https://github.com/OpenOrbis),
  [Mesa](https://mesa3d.org), [SDL](https://libsdl.org), [Dear ImGui](https://github.com/ocornut/imgui)
  and [Nayuki's QR code generator](https://github.com/nayuki/QR-Code-generator).
- Jak and Daxter is a trademark of Sony Interactive Entertainment, developed by Naughty Dog. This
  project isn't affiliated with or endorsed by either.

Licensed under the ISC License, like OpenGOAL. See [LICENSE](LICENSE).
