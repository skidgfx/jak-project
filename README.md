# Jak I for PS4

A native PlayStation 4 port of **Jak and Daxter: The Precursor Legacy**, built on
[OpenGOAL](https://github.com/open-goal/jak-project). It's not an emulator: OpenGOAL decompiled
the original PS2 game's code and recompiles it for x86-64, and the PS4 runs it directly, with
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
| Jak 2, Jak 3 | Not supported on PS4 yet |
| PS5, PS Vita | Planned |

## What you need

- A PS4 that can install homebrew PKGs (for example with GoldHEN)
- A Windows PC, to build the game data once
- An ISO of your own Jak and Daxter disc
- A way to copy files to the PS4, such as an FTP server on the console

## Installing

### 1. Install the PKG

Download `IV0000-OGPT00003_00-OGJAK10000000000.pkg` (Jak I) from this repository's
[releases](https://github.com/skidgfx/jak-project/releases) and install it on your PS4 like any
other homebrew package.

If you start it before the game data is on the console, it shows a setup screen that explains
the next steps, with a QR code to this page.

### 2. Make the game data and send it to the PS4

Download `jak-i-ps4-windows-tools.zip` from the same release and unzip it into a new folder.

**The easy way:** run `opengoal-console-setup.exe`. It walks through three steps:

1. Make the game data from your disc image (`.iso`), or from the disc in a drive.
2. Connect to the PS4 over FTP. Turn on your homebrew enabler's FTP server (GoldHEN: Settings >
   Server > FTP) and enter the IP address it shows.
3. Send the data to the console.

**By hand:** open PowerShell in that folder and run the extractor on your ISO:

```powershell
.\extractor.exe -e -d -c "C:\path\to\JAK1.iso"
```

It decompiles your copy of the game and builds the game's content bundle (the `data` folder).
This takes a few minutes, and the log ends with "Successfully built all ... targets". Then copy the
`data` folder to `/data/opengoal/data` on the PS4. You can leave out `data/decompiler_out`, because
it isn't needed to play.

The game data must be made with the tools from the same release as the PKG, not with a regular
OpenGOAL PC release, because the PS4 build includes changes that are compiled into the data. When
you update, make the data again and replace `/data/opengoal/data/out`.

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
| `data/` | The game data you built from your disc |
| `user/` | Settings and save games |
| `shader-cache/` | Compiled shaders, so later launches stutter less. It's safe to delete. |
| `diag/` | `boot-trace.log`, `crash.log` and `sync.log`. Attach these to bug reports. |
| `gk-args.txt` | Optional launch arguments (default `-g jak1 -- -boot`) |

## Building from source

The PS4 build uses [ps4-kit](https://github.com/iHaiDeeZ/ps4-kit), which provides clang 21 and
libc++ on OpenOrbis, plus Mesa RADV for the PS4 GPU. OpenGL comes from Mesa's zink driver with a
small frontend, `ps4gl`, and the patches for it are in `scripts/console/ps4/mesa-patches`. See
[scripts/console/README.md](scripts/console/README.md) for the full setup.

The PS4-specific code lives here:

| Path | What it is |
|---|---|
| `game/system/ps4/` | SDL video driver (display, OpenGL, DualShock 4), setup screen for missing data |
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
