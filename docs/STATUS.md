# Status, measurements and obstacles

Everything below was measured on an emulator on a Mac (Docker in a Linux VM, `qemu-mipsel -cpu 74Kf`, headless with the
SDL dummy video driver), unless it says otherwise. **Emulator timing says nothing about a handheld**: it is only useful
as a ratio between two runs on the same machine. Nothing was run on a real device.

## What ran

| Item | Result |
|--|--|
| Translation units compiled | 107 game TUs (gta2_re, with 10 gta2-browser patches and ours) + 10 shim + 5 own, GCC 12.2 mipsel, C++14 |
| Executable | static ELF32 MIPS32r2 LSB; 3.5 MB unstripped (`gta2.mipsel.debug`, a separate release file), 3,004,676 bytes stripped at `-Os` (v0.1.1-experimental; v0.1.0 was 2,983,668 bytes) (see `build/out/BUILD-INFO.txt`) |
| Front end | menu renders and navigates (scripted input) |
| Districts | Downtown (`wil`), Residential (`ste`) and Industrial (`bil`) boot (a frame of each looked at: the intro texts name the district); Downtown driven for 680 frames (walk, punch, weapons, enter a car, accelerate, steer, handbrake, brake) |
| Unaligned accesses | the game casts byte pointers to `u32*` when saving the player file; MIPS faults on that. `src/unaligned.cpp` emulates the load/store and counts the sites (144 fixups at 2 sites, once, when the save files are first created; none during play) |
| 854x480 panel | `GTA2PORT_SCREEN=854x480`: the 640x480 picture is centred with black bars (menu and game looked at) |
| Where it was built | on macOS under Docker (colima) only. The scripted build was run twice from a fresh clone; on a case-sensitive file system only the include-alias step and 2 translation units were checked |
| Case-insensitive files | identical frame from a tree whose file names were randomly lower/upper/mixed case on a case-sensitive file system (`tests/case_test.sh`) |
| Rasteriser tests | `tests/rast_test.cpp`, host (clang, ASAN+UBSAN) and mipsel under qemu: packed RGB565 blend/add equal a per-channel reference on 3 million random pairs; 1:1 blit exact; 5.57 million pixels of jittered meshes covered exactly once (0 gaps, 0 double hits, also with corners on pixel centres); flat/white/alpha/additive pixels equal the double-precision reference (0 differing pixels in 4000 random triangles, on mipsel and on the arm64 Mac host with clang; the test now demands exactly 0), Gouraud within 2 levels (mipsel: 35 of 30.7 million pixels differ at all; arm64 host: 36); affine mapping picks the wrong texel on 0.03% of pixels (never by more than one texel); perspective mapping: 1.1% wrong texels (never more than one) with mild perspective, 6.2% with strong perspective (rhw 0.4-1.6 across a triangle) where the worst error is 9 texels (that test does not assert the one-texel limit); 200,000 hostile triangles (NaN, infinity, 1e30, degenerate, odd texture sizes) touch no memory outside the target |
| Release archive tested as a user would | `scripts/test_release.sh`: the zip unpacked like onto an SD card, the package's own `run.sh` run from it under qemu (three substitutions, listed in the script), the data folder linked in; the menu, Play and the first Downtown scene came up in scripted frames; `run.sh` wrote only `gamedata/player/` and `log.txt` below the port folder; without the data the (stand-in) checker stopped the launch |
| Compared with the browser renderer | a frame of the same Downtown street (traffic light, "SLOW" road text, HUD) matches gta2-browser's own screenshot in colour and composition (looked at, not pixel-compared) |

## Image quality at 320x240

The internal 320x240 mode draws the same scene with nearest-neighbour sampling and no filtering: the HUD digits, thin lines
(skid marks) and pedestrians become blocky or broken (the cash digits are garbled in the frames looked at). Fine for a speed
test, not a finished look. At 640x480 nothing was found missing in the frames looked at (HUD, banners, traffic, pedestrians, skid marks,
lights); the car-name banner appeared before the player had entered a car in one frame, unexplained.

## Memory (counting allocations with a malloc wrapper, `GTA2PORT_STATS=1`; the engine's own allocation counters were not read; not measured on a device)

- Heap in a district: **18.7 MiB peak** (Downtown 18.68, Residential 18.70, Industrial 18.80), flat over 600 frames.
- Largest blocks (the heap report prints KiB): 5.82 MiB (5,959 KiB) the sound-effect bank read by the Miles stub (not needed
  while there is no sound), 3.94 MiB and 1.82 MiB game pools (the style file, 6.2 MiB on disk, ends up in several blocks),
  0.59 MiB the video surface.
- Static: program text about 3 MB, data+bss about 1 MB. Rough resident total: 18.7 + 3 + 1 + stack = about 23 MiB.
- Data opened per district (`GTA2PORT_DISTRICT=`, 600 frames, `GTA2PORT_STATS=1`): 32-33 distinct files, 44.4-44.6 MiB in
  total (62 files and 54.1 MiB through the front end, menu -> Play -> Downtown), of which a 30.5 MiB radio file is only probed (opened,
  not read). Read: the style (6.18 MiB), map (1.1-1.2 MiB), script, text, sound bank, front-end pictures.

## Rendering cost (Downtown drive scenario, 360 frames, 640x480; measured with the `-O1` development build, not the shipped `-Os` one, which ran at the same speed in a one-off comparison)

| Run | Wall time (qemu) | Notes |
|--|--|--|
| full | 6.11 s (17 ms/frame) | 111,238 triangles (309 per frame), 144 million pixels (400k per frame, 1.3x the screen), 4.46 million spans (about 12k per frame, 32 pixels each), 70% of the triangles lit with per-vertex colours |
| rasteriser skipped | 0.99 s (2.7 ms/frame) | game logic + presentation only |
| 320x240 internal | 3.51 s | 36 million pixels; only 1.7x faster than 640x480 because per-span and per-triangle costs stay |
| perspective-correct texturing | 8.89 s | 45% more than affine; differs from affine on 24-30% of the pixels of a frame by a mean of 16 levels (building walls), looks the same at a glance |

So in the emulator the rasteriser is about 84% of the frame and the game logic is cheap. The real CPU is not an emulated
one: its speed, memory bandwidth and cache behaviour are unknown.

## Top three obstacles to a playable frame rate on a 74Kc-class CPU, and how to attack them

1. **Lit, textured fills.** 70% of the triangles carry different colours at their corners (the engine lights each
   vertex), so they run the per-pixel Gouraud loop (about 3x the work of a flat fill). Attack: draw a polygon flat when
   its corner colours differ by less than a few levels (the flat path uses a cached shaded palette: 94% cache hits);
   split lighting into a 16x16 light map applied per tile; give the Gouraud loop a 5-bit table lookup instead of three
   multiplies; hand-write the opaque and flat loops in MIPS32r2 assembly (`lwl/lwr`-free, `ins/ext`).
2. **Fill rate and overdraw at 640x480.** 1.3x overdraw of 307,200 pixels per frame, 600 KB to present per frame.
   Attack: render at 320x240 (already there, `GTA2PORT_INTERNAL`) or 448x336 and scale in the display driver; skip the
   tiles the buildings hide; a fast path for the axis-aligned, unrotated 64x64 ground tiles (a row copy with a palette
   lookup); a dirty-rectangle/tile cache for the static ground.
3. **The unknowns of the device**: no present path for the SF3000 family yet (needs a dynamic build with the firmware's
   toolchain and a `dlopen` of the display driver), the pad source, GCC 6.3 compatibility of the code (never compiled with
   it), and real memory bandwidth. Attack: build with Debian 9's GCC 6.3 cross toolchain or the Codescape toolchain, add the
   two backends, measure on a device, then tune with `perf`-style counters; per-vertex lighting uses `float` and `sqrtf` in
   `LitColour`, which should become fixed-point if the FPU is slow.

## Changes in v0.1.1-experimental

Four independent reviews of v0.1.0 (input and game flow, a read of our own code, soak runs of the shipped binary, the
documentation and package) found the problems below. All testing was on the emulator. How each fix was tested:

- **Fails on the v0.1.0 binary, passes on this one** (`tests/regress_test.sh`, `tests/runsh_test.sh`): the menu replay, the
  quit-prompt latch, OPTIONS, L2, short and empty saves, a full card, an unwritable `player/`, the keyboard file, the picture
  header, an empty data file of each kind (11 files), a stage list with no `MAIN` block (blank, spaces, NUL bytes), the launcher
  (signals, unwritable log, the spelling of the files it checks), SIGHUP, the live-mode pipe, `DEV:spawncar`.
- **Passes on this binary only, because v0.1.0 has no hook to run it** (`GTA2PORT_KEYSCRIPT`): the quit combination through
  real key events, and a real Esc key being ignored.
- **A test that fails before its fix and passes after, but not against v0.1.0**: the save folder spelled `Player` (it failed
  on the build made before that fix); the light tables (`tests/rast_test.cpp`: the unit test fails when the cache
  invalidation is removed, a game run through two districts could not be reached).
- **Checked, not a regression test**: the half-pixel offset (frames compared, see the row), the crash handler path (a
  truncated `nyc.gci` gives one `[crash]` line, a backtrace and exit 139 on both binaries; the recursion guard itself needs
  a damaged heap and was not exercised), the log line for a bad `GTA2PORT_SCREEN`.
- **Not tested**: `timeGetTime` after 49.7 days of uptime (changed by reading the code), the video size taken from SDL (the
  dummy driver returns what is asked), the key release on lost focus (the dummy driver sends no focus event), `SDL_Quit` in
  the crash handler on a real `fbcon` console.

| Problem in v0.1.0 | Now |
|--|--|
| Select (back) then Play started the game, which opened the quit prompt and confirmed it: "PLAYER QUIT!". The menu keys were queued and replayed one per tick inside the level | the menus consume the key queue |
| A on "Is that it?" in the front-end flow also pressed "REPLAY PREVIOUS AREA" (the confirming Return stayed latched), so a pad user could not reach BACK TO MAIN MENU | the latch is cleared and a key that was held when a menu started counts only after it was released |
| OPTIONS on the main menu ended the program with Fatal Error 126 (the engine starts "GTA2 Manager.EXE" through ShellExecute, which failed) | the call is reported as done and ignored: OPTIONS does nothing |
| L2 was bound to Left Alt; while held, the engine swallowed Space, Tab and Return, so A, X and Y were lost and a handbrake could stay set | L2 is bound to Right Alt |
| An empty or cut-off `plyslot*.dat` or `hiscores.hsc` (battery died, card pulled) made every later start end with Fatal Error 15; a full card left a zero-length save | saves are written to `<name>.tmp` and renamed when complete (a failed write removes the temporary file); a save that is too short (under 126 bytes, `hiscores.hsc` under 3,264) is moved to `<name>.bad` at start-up with one log line |
| An unwritable `player/` gave only "Install Next freeloader episode please" and exit 16 | the log also says `cannot write <path>: <reason>` |
| An empty or cut-off `keyboard/ENG_KB.cfg` made the start-up loop for ever (SIGTERM did not stop it) and overwrite the stack; an empty `test1.seq` made a game start loop for ever (v0.1.0 ended with Fatal Error 15 on that file by chance) | a data file of length 0 (a copy to the card that was cut off; the real data folder has none) ends the program at once with `empty data file: <path>` in the log, exit code 26; a stage list (`*.seq`) that is blank or all NUL bytes is stopped the same way (`no stage list`); a file that is cut off in the middle is stopped by a guard on `fgetc` after 8 reads past the end, with a message that names the file, exit code 26 |
| One damaged byte in a front-end picture header made the loader read far outside its buffer (crash, exit 139) | the picture is rejected with a log line (width and height up to 1024, the data must fit the file) and left out |
| The light tables of a lit palette were cached by the palette's address; a palette freed and registered again (the next district) could be drawn with the colours of the old one | the cache entry is dropped when a palette is freed or replaced (unit test; a two-district run through the front end could not be reached, see below) |
| Every polygon was drawn half a pixel up and to the left (an offset inherited from the WebGL renderer): a full-screen picture never painted its last row and column | no offset. Compared on scene and menu frames: the menu pictures shift by exactly 1 pixel and now reach the last row; scenes shift by about half a pixel; no seam, gap or other artefact was found (looked at and pixel-compared on Downtown, Residential, Industrial, the menu and the credits picture). On the menu and credits pictures the move is exactly 1 pixel and the last row and column are now painted (credits: 0 of 480 last-column pixels non-black before, 477 now). Scene polygons and HUD sprites move by 0 or 1 pixel per axis with their shapes kept (the hearts: 3% of their pixels differ after the move); text drawn 1:1 is cleaner, because the old half-pixel offset resampled it |
| `timeGetTime` saturated after 49.7 days of uptime | it wraps modulo 2^32 like the Win32 tick count |
| The crash handler recursed (about 1,500 times) when the heap was damaged and printed no backtrace | a second crash inside the handler ends the program; one `backtrace()` call at start-up loads what it needs; the handler calls `SDL_Quit` before it exits (to give the console back; only the dummy video driver was exercised, not `fbcon`) |
| The video target was sized from the request, not from the surface SDL returned | it uses the real size (a log line says when they differ) |
| The launcher spelled `wil.scr` and `ste.scr` in lower case; the release has `wil.SCR` and `ste.SCR` (and `bil.scr`), so a case-sensitive card would have refused to start (a FAT card does not care) | `run.sh`, `config.json`, `FILE-LIST.txt` and the guides spell every checked file as the release does; `tests/runsh_test.py` compares them with a directory listing |
| `run.sh`: a read-only or full card ended the script before the game started; a SIGTERM to the script left the game running and wrote no `EXIT CODE:` line; it checked 12 of the 109 required files | the log falls back to `/dev/null`; the game runs in the background and gets the signal; it checks the 33 files every start needs plus the 9 district files |
| SIGHUP killed the process without leaving; a broken pipe in live mode killed it with SIGPIPE; a real Esc key quit the port; held keys stayed held when SDL's input focus was lost | SIGHUP quits cleanly, SIGPIPE is ignored, Esc is ignored (Select + Start quits), focus loss releases the keys |
| `DEV:spawncar` (a test aid) crashed on 11 models | refused with a log line |
| `GTA2PORT_SCREEN` / `GTA2PORT_INTERNAL` with a bad value were ignored silently | one log line says so; a window smaller than 640x480 is reported as cropping |
| The release had no help picture and no unstripped executable | `frogui/port-help/gta2.png` is in the archive; `gta2.mipsel.debug` (same Build ID) is a separate release file |

Added test aids: `GTA2PORT_KEYSCRIPT` (real SDL key events, see the header of `src/sdl_front.cpp`) and `GTA2PORT_LOGKEYS`.

Checks of the release candidate (all on the emulator, with the executable built from scratch by `scripts/fetch_and_build.sh`,
which is bit-identical to the incremental development build):

- four random-input soaks of 5,000 frames each (Downtown, Residential, Industrial, and the front end with random Select and
  Start presses): no crash, no hang, heap peak 18.7-18.9 MiB, exit code 0;
- the Downtown drive scenario (680 frames: walk, punch, weapons, enter a car, accelerate, steer, handbrake, brake): the 22 `DEV:state`
  lines are identical to v0.1.0's; the 25 captured frames of a build with every fix but the half-pixel offset are byte-identical
  to v0.1.0's, so that offset is the only change in the pictures;
- an empty file in place of each of the 109 required files, one at a time: 107 end at once with `empty data file` and exit
  code 26 (the 67 mission scripts included); the demo replays `attr2.rep` and `attr3.rep` are only opened after a long idle
  time on the menu: `attr1.rep` and `attr2.rep` were checked (idle runs of 2,200 and 12,000 frames), `attr3.rep` was not
  reached in 12,000 frames;
- the save and data corruption cases of the soak report (63 save-file cases: 9 files, each missing, empty, half, damaged head, scattered
  damage, random bytes, longer; 48 cases on 8 data files: control, missing, empty, half, one damaged byte in the header, the first byte damaged): every case ends with an exit code, except `nyc.gci` cut in half (exit 139, the known Fatal Error 2018 crash below);
- `scripts/test_release.sh` on the archive, `scripts/validate_package.sh` (the collection's own validator, 38 ports),
  `tests/exact_list_test.sh`, `tests/runsh_test.sh`, `tests/regress_test.sh` and both rasteriser tests (host with ASAN,
  UBSAN and float-cast-overflow; mipsel under qemu).

## Known problems

- Audio is a null backend. The hooks for a real mixer exist (`gta2_js_sample_*`, `gta2_js_stream_*` in
  `src/shim/miles_null.cpp`, weak symbols), the mixer does not.
- GCC 12 at `-O2/-Os` treats falling off the end of a non-void function as unreachable; only one such function was found
  (patched, 0101). Others could exist in paths that were not run.
- `Fatal Error` dialogs of the engine are printed to the log and the program continues or exits, there is no on-screen
  message.
- The quit combination needs 15 presented frames: Select + Start released earlier leaves whatever Select did (the quit
  prompt open, the game paused). One input event is handed to the game per game tick (the queue holds 256), so a very
  fast series of presses is delivered one by one. A held direction is lost across pause and unpause (the engine flushes
  its key state): release and press it again. None of this was changed.
- Not played or not reachable: a run that goes through the front end into a **second district in one process** (the area
  choice did not change from "1" in the emulator even with all stages marked unlocked in the save files), so the light-table
  fix is covered by the unit test and by reasoning, not by a game run. The credits that QUIT shows did not end in 3,000
  frames. Missions beyond the first minutes, the Bonus stages and other languages were not played.
- Exit codes. The `EXIT CODE:` line of `run.sh` is the process status. 0: normal end (Select + Start, the original's quit,
  SIGTERM, SIGINT or SIGHUP); 1: SDL could not start or give a video mode; 2: the game root is unusable; 26: a data file
  is empty or ends too early (see above); 139: crash (the handler prints `[crash]`, registers and a backtrace); 128 + n: killed by
  signal n. The engine's own `Fatal Error N` ends the program with `exit(N)`, and the status keeps only the low 8 bits:
  15 and 16 and 17 and 20 (file read failure; file not found, also printed for an unwritable `player/`; file close error,
  also a full card; file write failure) show as they are, but 7141 shows as 229, 2014 as 222, 1024 as 0 (which looks like
  success) and 139, if the engine ever raised it, would look like a crash. Not changed.
- A truncated `nyc.gci` (Fatal Error 2018) crashes inside the engine's fatal-error path and exits 139 instead of 222.
- Unaligned floating-point loads and stores (1,854 sites in the engine) are not fixed up by `src/unaligned.cpp`, which
  emulates the integer ones; qemu-user needs them aligned, whether a handheld's kernel traps them is not known.
- Two engine NULL dereferences were found only with the test aid `DEV:teleport` (`Ped::StateMachineTick`, pc 0x484580;
  `Ped::ResetForPlayerRespawn`, pc 0x481c98); whether the pad can reach them is unknown.
- Live mode (`scripts/play-live.sh`): one stray byte on stdin shifts the 2-byte event stream for good, and at most 128
  bytes are read per frame.
- The 320x240 internal mode garbles the HUD digits (see above); OPTIONS on the main menu does nothing.
- An empty `.seq` file is accepted by the engine itself: `Frontend::GetMainAndBonusStagesFromSeqFile` finds no stage block,
  counts one main stage with no data, and later code that looks for an unlocked stage loops for ever (found as a hang of
  v0.1.1 candidates; v0.1.0 happened to end with Fatal Error 15 on a file name derived from the empty list, and why the
  later builds did not reach that open is not understood, heap layout is the suspect). This is in gta2_re, not in our shim;
  it is not patched. Our shim stops it before the engine sees the file: a `data/*.seq` file that is empty, blank or all NUL
  bytes (the right size, no content, what a power loss can leave) ends the start with `no stage list` or `empty data file`,
  exit code 26. A `.seq` file that has a `MAIN` somewhere but is otherwise wrong gets the engine's own Fatal Errors (checked
  with half-length and damaged copies).
