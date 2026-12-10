# GTA2 for TreeFrogUI handhelds (gta2_port_mobile)

**Unofficial. Experimental. NOT tested on a real handheld.** This project is not affiliated with or endorsed by Rockstar
Games or Take-Two Interactive. You must bring your own copy of the game: this repository and its release contain no game
data, and nobody may add any.

It runs the engine of *Grand Theft Auto 2* (PC, 1999; the 2004 freeware release, version 10.5) on MIPS32r2 little-endian
Linux handhelds with 640x480 or 854x480 screens (the TreeFrogUI devices) by taking a community decompilation of the game's
program, compiling it with GCC for MIPS, and replacing Windows, DirectX and the audio library with a small platform layer
and a software renderer for a screen without a GPU.

## What works, and what does not (honestly)

Verified on an **emulator** (qemu-user, `-cpu 74Kf`, on a Mac, headless, scripted input; frames captured and looked at):

- the front end (menu) and all three districts boot; the first area plays: walking, entering and driving cars, traffic,
  pedestrians, HUD, the car-name banner, lights, skid marks; 680 scripted frames run without a crash (police were not
  looked for);
- the rasteriser passes its tests on the host with ASAN/UBSAN and on mipsel (see `tests/` and `docs/STATUS.md`);
- file names are resolved without regard to case (checked on a case-sensitive file system).

**Not verified, or missing:**

- **Nothing has been run on a real handheld.** Whether anything shows on the screen of a given device is unknown. The
  SF3000 family presents frames through a firmware driver and this build has no such path (a static executable cannot
  `dlopen` it); the R36SX/R36HD write the framebuffer directly and it is unknown whether SDL's `fbcon` works there.
  Details in `docs/DEVICE.md`. Frame rate on a real CPU is unknown: emulator timing says nothing about a handheld.
- No sound (the audio library is replaced by a stub that never blocks); no intro movie; no network play; no widescreen.
- Built with GCC 12 (Debian); the firmware's own toolchain is GCC 6.3. Not tried with that.
- Missions beyond the first minutes of the first area, the Bonus stages and other languages were not played.

## Controls (emulated pad, same layout as the earlier controls test)

The 12 digital actions of the original game are mapped to the handheld pad. The host keyboard layer follows the
RetroArch defaults, which is also what a handheld firmware that maps its pad to keys is expected to send.

| Pad button | Key | Action |
|--|--|--|
| D-pad | arrow keys | walk (8 directions); in a car: accelerate, brake/reverse, steer |
| A | X | enter / exit a vehicle (OK in menus) |
| B | Z | attack |
| X | S | jump (on foot) / handbrake (in a car) |
| Y | A | special 1 |
| L / R | Q / W | previous / next weapon |
| L2 | E | special 2 (look around with the D-pad) |
| R2 | R | special 3 |
| Start | Return | pause ("PAUSED" panel, checked on the emulator) |
| Select | Right Shift | Esc: back in menus; in the game it opens the original's quit prompt ("Is that it?"; shown on the emulator). What A does on that prompt is not settled: in a direct district boot it ended the run, in the front-end flow the prompt closed and the start scene showed again. Use Select + Start to quit. |
| Select + Start held for half a second | | quit the port |

## How to install the release

Download `gta2_port_mobile-v0.1.0-experimental-mipsel.zip` from the Releases page, extract it to the SD card root (it
creates `roms/ports/gta2/`, the `GTA2.sh` launcher and the box art), copy the **`data`** folder of your own GTA2 into
`roms/ports/gta2/gamedata/`, and start **GTA2** under Games → Ports. The exact files the engine opens, with sizes, are in
`package/gamedata/FILE-LIST.txt`; the guide is `package/docs/setup/gta2.md`. Check the download against `SHA256SUMS`.

## How to build

Needs Docker, git and network access. The build downloads gta2_re at a pinned commit (it is **not** in this repository),
applies the patch series, builds a container with a Debian cross toolchain and a static SDL 1.2, and cross-compiles:

```sh
sh scripts/fetch_and_build.sh      # -> build/out/gta2.mipsel (2,983,668 bytes in the first release, static, stripped), build/out/BUILD-INFO.txt
sh scripts/build_release.sh        # -> dist/gta2_port_mobile-v0.1.0-experimental-mipsel.zip + dist/SHA256SUMS
sh scripts/check_no_game_data.sh   # fails if any game data, gta2_re source, personal path or secret is present
```

Toolchain of the first release: Debian 12 `gcc-mipsel-linux-gnu` 12.2.0-14 (`-mips32r2 -mhard-float -EL -Os`, the
rasteriser at `-O2`, `-std=gnu++14`), static glibc 2.36, SDL 1.2 at libsdl-org/SDL-1.2 commit 5e4a697.
To try it on a PC with your own data: `GTA2_DATA=/path/to/your/data sh scripts/qemu-run.sh` (headless, with
`GTA2PORT_*` variables for scripted input and screenshots; see the header of `src/sdl_front.cpp`) or
`GTA2_DATA=... sh scripts/play-live.sh` (a window on a Mac through `live/gta2live.c`).

## Layout

| Path | What |
|--|--|
| `src/` | our code: software rasteriser (`rast.cpp`), renderer interface (`gbh_sw.cpp`), SDL 1.2 front end with pad mapping, scripted input and screenshots (`sdl_front.cpp`), unaligned-access fixup, heap statistics |
| `src/shim/`, `src/compat/` | Win32, DirectInput, Miles, Bink and video-driver stand-ins, adapted from gta2-browser (MIT; notices kept) |
| `patches/` | our two patches against gta2_re (and `README.md` with the exact count of gta2_re lines they carry) |
| `scripts/` | fetch and build, release builder, the no-game-data check, emulator runner |
| `package/` | the user package skeleton for TreeFrogUI (everything except the executable) |
| `tests/`, `tools/`, `live/` | rasteriser tests, data experiments, helper scripts, the live viewer |
| `docs/` | `STATUS.md` (measurements, obstacles), `DEVICE.md` (video, input, exit on the device) |

## Licence

**There is no licence yet: all rights are reserved** on the original code of this repository. This is not open source
software and nothing here grants you the right to copy, modify or redistribute it. The code that other people wrote keeps
its own terms: files adapted from gta2-browser carry its MIT notice; SDL 1.2 is LGPL-2.1; gta2_re, which the executable is
built from, has **no licence at all** and is itself a reconstruction of Take-Two's copyrighted program; the game data is
under Take-Two's EULA (personal use, no copying, no distribution, no derivative works). Read `THIRD_PARTY.md`.
