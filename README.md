<p align="center">
  <img src="docs/img/hero.svg" alt="A handheld console showing an original pixel-art top-down street scene, next to the title: GTA2 on a handheld" width="100%">
</p>

# GTA2 for TreeFrogUI handhelds

**Unofficial. Experimental. Not tested on a real handheld.** This project is not affiliated with or endorsed by Rockstar
Games or Take-Two Interactive. You must bring your own copy of the game: this repository and its releases contain no game
data files, and nobody may add any. The screenshots in this README are frames that the port rendered from the author's own
copy; the artwork in them belongs to its owners (see [Licence](#licence)).

This is the engine of *Grand Theft Auto 2* (PC, 1999; the 2004 freeware release, version 10.5), rebuilt to run on MIPS32r2
Linux handhelds with 640x480 or 854x480 screens (the [TreeFrogUI](https://github.com/tzubertowski/TreeFrogUI) devices).
It takes a community reconstruction of the game's source, compiles it with GCC for MIPS, and swaps Windows, DirectX and the
audio library for a small platform layer and a renderer that draws everything on the CPU, because these screens have no GPU.

[Install](#install) · [Controls](#controls) · [How it works](#how-it-works) · [What works](#what-works-and-what-does-not-honestly) · [What is new](#new-in-v011-experimental) · [Build](#how-to-build) · [Licence](#licence)

## Install

You need the `data` folder of your own copy of GTA2 for PC, version 10.5 (the free release Rockstar made in 2004).

1. Download `gta2_port_mobile-v0.1.1-experimental-mipsel.zip` and `SHA256SUMS` from the
   [Releases page](https://github.com/melocalex/gta2_port_mobile/releases), put them in one folder and check them with
   `shasum -a 256 -c SHA256SUMS`. (The line for the executable inside the zip reports a missing file until you extract the
   zip next to it; that is expected.)
2. Extract the zip to the root of the SD card. It creates `roms/ports/gta2/`, the `GTA2.sh` launcher, the box art and the
   help picture.
3. Copy the **`data`** folder of your game into `roms/ports/gta2/gamedata/`, so that the files end up in
   `roms/ports/gta2/gamedata/data/`. The whole folder is 381 MiB; the engine needs 109 files, 32 MiB, listed with sizes in
   `package/gamedata/FILE-LIST.txt`.
4. Start **GTA2** under Games > Ports.

If something goes wrong, `roms/ports/gta2/log.txt` says why (it ends with `EXIT CODE: n`): attach it to a bug report. The
full guide is `package/docs/setup/gta2.md`.

## Controls

![The handheld pad layout and what each button does](docs/img/controls.svg)

The 12 digital actions of the original game are mapped to the handheld pad. The host keyboard layer follows the RetroArch
desktop defaults for the D-pad, A, B, X, Y, L, R, Start and Select; L2 = E and R2 = R are this port's own choice (RetroArch
leaves L2 and R2 unbound). Whether a handheld firmware delivers its pad as these keys is **not known**: the firmware's pad
source is the `/tmp/joy_key` shared memory, which this build does not read (see `docs/DEVICE.md`), and the only key layer
found in the TreeFrogUI sources (picoarch) uses different keys.

| Pad button | Key | Action |
|--|--|--|
| D-pad | arrow keys | on foot: Up / Down walk forward / backward, Left / Right **turn** (checked); in a car: accelerate, brake and reverse, steer |
| A | X | enter / exit a vehicle (OK in menus) |
| B | Z | attack |
| X | S | jump (on foot) / handbrake (in a car) |
| Y | A | special 1 |
| L / R | Q / W | previous / next weapon |
| L2 | E | special 2 (look around with the D-pad). Inside the game it is bound to the key Right Alt, not to the original's Left Alt: the engine drops the Space, Tab and Return presses while it believes Left Alt is held, which made L2 swallow A, X and Y and leave the handbrake stuck |
| R2 | R | special 3 |
| Start | Return | pause ("PAUSED" panel, checked on the emulator) |
| Select | Right Shift | Esc: back in menus; in the game it opens the original's quit prompt (see below) |
| Select + Start held for 15 presented frames (half a second at 30 frames a second) | | quit the port. Only this combination quits: a real Esc key on a keyboard is ignored while the pad layer is on (`GTA2PORT_PADKEYS=1`, as `run.sh` sets it) |

The quit prompt reads "Is that it? Press the ENTER key to quit play. Press the ESC key to resume play." A is the game's
ENTER action, so A means "quit play": through the front end the "PLAYER QUIT!" results page shows and stays (from there BACK
TO MAIN MENU leads to the menu; checked); in a direct district boot, which has no menu, the run ends (checked). Select (Esc)
means "resume play" (checked). Start and B do not close it (the prompt stays on the screen).

On the main menu OPTIONS does nothing (the original starts an external program, "GTA2 Manager", that is not part of the game
data) and QUIT shows the credits; in the emulator the credits did not end by themselves in 3,000 frames (100 s of game time),
so leave with Select + Start. Not tested on a handheld.

## How it works

![How it works: the game, the platform shim, the software renderer, the SDL front end](docs/img/pipeline.svg)

The game is a Windows program. The community reconstruction (gta2_re) is its source code; we do not ship it, the build
fetches it at a pinned commit and applies two tiny patches (2 lines removed, 3 added). Everything else the game expects from
Windows is faked by a shim, and everything it draws goes through a renderer written for this port. A few things that were fun:

- **One multiplication blends three colour channels.** The renderer spreads the red, green and blue of an RGB565 pixel over
  a 32-bit word with guard bits between them, so a single multiply cannot spill from one channel into the next.
- **x86 does not mind misaligned casts. MIPS raises `SIGBUS`.** The game reads packed file formats through casts like
  `*reinterpret_cast<u32*>(bytePointer)`. A handler catches the signal, decodes the faulting instruction, performs it byte
  by byte and steps over it, even when it sits in a branch delay slot.
- **Windows paths on a FAT card.** The game asks for `data\Bil.sty`. Every path is resolved one component at a time,
  case-insensitively, against the real directory.
- **A test rig with no handheld.** Docker, qemu-user as a MIPS 74Kf, a fake clock that advances exactly 1/30 s per frame,
  and scripted input: the same input gives the same frame, so frames are compared by checksum.
- **Nine bugs found by a consistency round**, including a menu that replayed its key presses inside the level, a palette
  cache keyed by memory address, and a game that spun forever on an empty keyboard file. All are fixed in v0.1.1 and each has a
  test that fails on v0.1.0.

The whole tour, with numbers and code, is in [docs/UNDER-THE-HOOD.md](docs/UNDER-THE-HOOD.md).

## Screenshots

Frames rendered by this port with its own software renderer, in an emulator on a Mac (qemu-user as a MIPS 74Kf), at 640x480.
Nothing here was captured on a handheld.

| | |
|--|--|
| <img src="docs/img/screens/downtown-crossing.png" alt="Downtown: a car turning at a crossing with skid marks, a red traffic light and the road text SLOW" width="400"> | <img src="docs/img/screens/downtown-light.png" alt="Downtown: a red traffic light glowing over a crosswalk next to a tall building" width="400"> |
| <img src="docs/img/screens/menu.png" alt="The front end menu with Play, Options and Quit" width="400"> | <img src="docs/img/screens/intro-industrial.png" alt="The intro text of the Industrial District with the briefing character" width="400"> |
| <img src="docs/img/screens/intro-residential.png" alt="The intro text of the Residential District" width="400"> | <img src="docs/img/screens/downtown-drift.png" alt="Downtown: a car drifting along a road, leaving skid marks" width="400"> |

![Five close-ups of frames drawn by the port: a car, a road, a traffic light, the HUD and pedestrians](docs/img/closeups.svg)

## What works, and what does not (honestly)

Verified on an **emulator** (qemu-user, `-cpu 74Kf`, on a Mac, headless, scripted input; frames captured and looked at):

- the front end (menu) and all three districts boot; the first area plays: walking, entering and driving cars, traffic,
  pedestrians, HUD, the car-name banner, lights, skid marks; 680 scripted frames run without a crash (police were not
  looked for);
- the menu flow through pad keys: Play, Select (back), the original's quit prompt, the results page and BACK TO MAIN MENU,
  then Play again; OPTIONS is a silent no-op (the original starts an external program that this port does not have);
- the rasteriser passes its tests on the host with ASAN/UBSAN and on mipsel (see `tests/` and `docs/STATUS.md`);
- regression tests for the bugs found in v0.1.0 (`tests/regress_test.sh`, `tests/runsh_test.sh`) run on the emulator;
- file names are resolved without regard to case (checked on a case-sensitive file system).

**Not verified, or missing:**

- **Nothing has been run on a real handheld.** Whether anything shows on the screen of a given device is unknown. The
  SF3000 family presents frames through a firmware driver and this build has no such path (a static executable cannot
  `dlopen` it); the R36SX/R36HD write the framebuffer directly and it is unknown whether SDL's `fbcon` works there.
  Details in `docs/DEVICE.md`. Frame rate on a real CPU is unknown: emulator timing says nothing about a handheld.
- **No pad input path for the SF3000 family.** Those firmwares publish the buttons in the shared memory `/tmp/joy_key`; this
  build reads keys only (see Controls), so the buttons will most likely not arrive there.
- No sound (the audio library is replaced by a stub that never blocks); no intro movie; no network play; no widescreen.
- Built with GCC 12 (Debian); the firmware's own toolchain is GCC 6.3. Not tried with that.
- Missions beyond the first minutes of the first area, the Bonus stages and other languages were not played.

## New in v0.1.1-experimental

Details and the list of what is still open are in `docs/STATUS.md`.

- The menu keys no longer replay inside the level, so Select then Play does not end in "PLAYER QUIT!".
- The quit prompt's A no longer also presses "REPLAY PREVIOUS AREA".
- OPTIONS no longer ends the program (it was exit code 126).
- L2 no longer blocks A, X and Y.
- A cut-off or empty save or keyboard file no longer makes every start fail or hang, and an empty data file (an interrupted
  copy to the card) ends the start at once with a message that names it; saves are written atomically; damaged front-end
  pictures are skipped instead of crashing.
- A launcher that is stopped stops the game and writes its exit code.

Still **not tested on a real handheld**.

## How to build

Needs Docker, git and network access. The build downloads gta2_re at a pinned commit (it is **not** in this repository),
applies the patch series, builds a container with a Debian cross toolchain and a static SDL 1.2, and cross-compiles:

```sh
sh scripts/fetch_and_build.sh      # -> build/out/gta2.mipsel (3,004,676 bytes in v0.1.1-experimental, static, stripped), build/out/gta2 (not stripped), build/out/BUILD-INFO.txt
sh scripts/build_release.sh        # -> dist/gta2_port_mobile-v0.1.1-experimental-mipsel.zip, dist/gta2.mipsel.debug (the unstripped executable, a separate release file) + dist/SHA256SUMS
sh scripts/check_no_game_data.sh   # fails if any game data, gta2_re source, personal path or secret is present
```

A crash in `log.txt` prints `[crash] ... pc=<hex> ra=<hex>` and `backtrace: <addresses>`; `gta2.mipsel.debug` has the same
Build ID as the shipped `gta2.mipsel`, so `mipsel-linux-gnu-addr2line -f -C -e gta2.mipsel.debug <hex> ...` names the
functions. Tests with your own game data: `sh tests/regress_test.sh`, `sh tests/runsh_test.sh` (see `tests/README.md`).

Toolchain: Debian 12 `gcc-mipsel-linux-gnu` 12.2.0-14 (`-mips32r2 -mhard-float -EL -Os`, the rasteriser at `-O2`,
`-std=gnu++14`), static glibc 2.36, SDL 1.2 at libsdl-org/SDL-1.2 commit 5e4a697.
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
| `tests/`, `tools/`, `live/` | rasteriser and regression tests, data experiments, helper scripts, the live viewer |
| `docs/` | `UNDER-THE-HOOD.md` (a tour of the code), `STATUS.md` (measurements, obstacles), `DEVICE.md` (video, input, exit on the device), `img/` (diagrams, and the screenshots in `img/screens/`) |

## Credits

- [gta2_re](https://github.com/CriminalRETeam/gta2_re) by the CriminalRETeam: the community reconstruction of the game's
  source, which does the real work. It is not in this repository.
- [gta2-browser](https://github.com/M1sterMo/gta2-browser) by M1sterMo (MIT): showed the game's code runs without Windows;
  the shim files adapted from it keep its notice.
- [TreeFrogUI](https://github.com/tzubertowski/TreeFrogUI) by tzubertowski: the handheld firmware and launcher this port is
  made for.
- SDL 1.2, linked statically (LGPL-2.1).
- The screenshots and close-ups are frames rendered by this port from the author's own copy of the game. The game's artwork
  in them belongs to Take-Two Interactive and Rockstar Games. The handheld, the diagrams and the page layout are drawn for
  this README.

## Licence

**There is no licence yet: all rights are reserved** on the original code of this repository. This is not open source
software and nothing here grants you the right to copy, modify or redistribute it. The code that other people wrote keeps
its own terms: files adapted from gta2-browser carry its MIT notice; SDL 1.2 is LGPL-2.1; gta2_re, which the executable is
built from, has **no licence at all** and is itself a reconstruction of Take-Two's copyrighted program; the game data is
under Take-Two's EULA (personal use, no copying, no distribution, no derivative works). Read `THIRD_PARTY.md`.

The screenshots under `docs/img/screens/` and the frames inside the pictures in `docs/img/` show artwork from the game. They
are not covered by any licence of this repository and are not part of any release.
