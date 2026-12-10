# GTA2 (experimental, unofficial)

An unofficial port of the engine of Grand Theft Auto 2 (PC, 1999) to TreeFrogUI's MIPS handhelds. It is built from a
community decompilation of the game's program, plus a platform layer and a software renderer written for this port.
It is not affiliated with or endorsed by Rockstar Games or Take-Two Interactive.

> **Experimental. Not tested on a real handheld.** It has only been run on an emulator on a PC (qemu-user, MIPS32r2,
> 74Kf CPU model): there the front end and all three districts start, and walking, entering and driving cars, traffic,
> pedestrians, skid marks and the HUD show. On a device the screen may stay black, the buttons may not arrive, or the
> program may not start. See "Supported devices". There is **no sound**, no intro movie and no network play.

This package does not include any part of the game. You copy the game's data folder in yourself.

## Getting the game data

You need the data of your own copy of GTA2: the PC game in the version 10.5 that Rockstar made free to download in 2004
(the "Rockstar Classics" release). Install it on a PC (or unpack your own installer), then copy its **`data`** folder.

1. On the SD card, open `roms/ports/gta2/gamedata/`. It comes with the port and holds `PUT-GAME-DATA-HERE.txt` and
   `FILE-LIST.txt`.
2. Copy the game's `data` folder into it, so the files end up like this:

```text
roms/ports/gta2/
├── gta2.mipsel
├── run.sh
├── log.txt                      # what the port printed on its last run (ends with "EXIT CODE: n")
└── gamedata/
    ├── PUT-GAME-DATA-HERE.txt
    ├── FILE-LIST.txt
    ├── player/                  # your saves, made by the game
    └── data/                    # <- your copy of the game's data folder
        ├── wil.sty  wil.gmp  wil.SCR  wil/*.SCR          # Downtown
        ├── ste.sty  ste.gmp  ste.SCR  ste/*.SCR          # Residential
        ├── bil.sty  bil.gmp  bil.scr  bil/*.scr          # Industrial
        ├── e.gxt  fstyle.sty  nyc.gci  test1.seq
        ├── frontend/*.tga  Keyboard/ENG_KB.cfg  attract/attr1.rep ...
        └── audio/  GTAudio/  Movie/  ...                 # optional, not used yet
```

Select **GTA2** under **Games → Ports**. The launcher checks 42 files (the 33 that every start opens, and the style, map and
script of each district); if one is missing, TreeFrogUI shows its help screen with a link to this page (and the QR code
`frogui/port-help/gta2.png`). The other 67 files of the minimum set (the mission scripts of the districts) are not checked
by the launcher: if one of them is missing the engine stops when that district is started, the screen goes back to the
launcher and the reason (for example "Fatal Error 152 ... Couldn't find a .seq file") is only in `log.txt`. File names
are matched without regard to upper and lower case (the card is FAT); the launcher's own check spells them exactly as the
release does (`Keyboard/ENG_KB.cfg`, `wil.SCR`, `ste.SCR`, `bil.scr`). A copy to the card that was cut off leaves empty files:
the game then stops at start-up with `empty data file: <path>` in `log.txt` (exit code 26); copy that file again.

### Minimum and optional files

Copying the whole `data` folder (331 files, 399,739,225 bytes, about 381 MiB) is simplest. The minimum is 109 files, 33,923,345 bytes (about 32 MiB):
the 33 common files (10,007,945 bytes) plus the style, map, script and mission scripts of each district: Downtown 26
files, 7,923,643 bytes; Residential 25 files, 7,907,574 bytes; Industrial 25 files, 8,084,183 bytes. The launcher's check
wants all three districts. `gamedata/FILE-LIST.txt` lists every file with its size.

How this was found: by running the engine and leaving file groups out one at a time (without the keyboard table, the demo
replays, the mission scripts or the front-end pictures the engine stops with an error), and then booting a tree made of
exactly these 109 files (menu, Play, and each district) on the emulator, with frames identical to the run on the full data.
The sound banks (`audio/`), the radio (`GTAudio/`, 22 files, 304 MB), the intro movie, other languages and the
multiplayer maps are not needed by this release.

## Controls

The 12 digital actions of the original game are mapped to the handheld pad. The port reads the pad as keys: the
RetroArch desktop defaults for the D-pad, A, B, X, Y, L, R, Start and Select, plus E and R for L2 and R2 (RetroArch
leaves those two unbound).

| Button | Key it must arrive as | Action |
|--|--|--|
| D-pad up / down / left / right | arrow keys | on foot: up and down walk forward and backward, left and right turn; in a car: accelerate / brake and reverse / steer |
| A | X | enter / exit a vehicle (also OK in the menus) |
| B | Z | attack |
| X | S | jump (on foot) / handbrake (in a car) |
| Y | A | special 1 |
| L / R | Q / W | previous / next weapon |
| L2 | E | special 2 (hold with the D-pad to look around) |
| R2 | R | special 3 |
| Start | Return | pause (shows a "PAUSED" panel) |
| Select | Right Shift | Esc: back in the menus; in the game it opens the original's quit prompt: "Is that it? Press the ENTER key to quit play. Press the ESC key to resume play." A is the game's ENTER action, so A means "quit play" (the "PLAYER QUIT!" page shows; BACK TO MAIN MENU there leads to the menu) and Select means "resume play". Start and B do not close it |
| Select + Start, held for 15 frames (half a second at 30 frames a second) | | quit the port at once. A real Esc key is ignored |

The program only sees these as the keys in the second column if the firmware delivers the pad that way; this has not
been checked on a device. On the main menu OPTIONS does nothing (the original starts a separate program for it) and QUIT
shows the credits, which did not end by themselves in the emulator: leave with Select + Start.

## Saves, settings and logs

Saves and player profiles are written to `gamedata/player/`, each first to a `.tmp` file that is renamed when complete. A
save that is too short to be complete (a card pulled during a write, a cut-off copy) is moved aside as `<name>.bad` at the
next start and the game makes a new one; the log says so. Every launch writes `log.txt` in the port folder and ends it
with an `EXIT CODE:` line (the previous run is kept as `log.prev.txt`); if the card does not let the log be written, the
game starts anyway. Include both logs when reporting a problem. A line `cannot write <path>: <reason>` names a file that
could not be written (a read-only or full card).

## Supported devices

**None is confirmed.** What is known and what is not:

- The program is a static MIPS32r2 little-endian executable (no firmware libraries needed), drawing with SDL 1.2 into a
  640x480 RGB565 software surface (a 320x240 internal mode exists in the code and is switched on with
  `GTA2PORT_INTERNAL=320x240`). `run.sh` asks SDL for its `fbcon` driver and centres the picture when the panel is
  wider than 640x480 (`TF_PANEL_W`/`TF_PANEL_H` from `/tmp/tfdevice.env`).
- Ports on the SF3000 family do not show SDL's output directly: they hand finished frames to TreeFrogUI's display driver
  (`TF_DRIVER`, a library loaded with `dlopen`) and read the pad from shared memory. **This build has neither.** A static
  executable cannot reliably `dlopen` a firmware library, so supporting those devices needs a dynamically linked build
  made with the firmware's toolchain (GCC 6.3) plus a display and a pad backend. Expect a black screen there.
- The R36SX and R36HD present through a direct framebuffer write. Whether SDL's `fbcon` works there is unknown.
- The performance on a device is unknown. In the emulator the game logic is cheap and the software rasteriser is about
  84% of the time (see the source repository's `docs/STATUS.md`); emulator speed says nothing about a handheld.
- Memory: about 19 MiB of heap in a district, plus about 3 MiB of program and 1 MiB of static data (measured by counting
  allocations, not on a device).

## Known limitations

No sound; the intro movie is skipped; no network or multiplayer; no widescreen (the 640x480 picture is centred); texture
mapping is affine (small differences on building walls); the Bonus stages and the other languages were not tried; not
every part of the game was played, so crashes in missions are possible.
