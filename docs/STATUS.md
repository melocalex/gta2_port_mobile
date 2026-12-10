# Status, measurements and obstacles

Everything below was measured on an emulator on a Mac (Docker in a Linux VM, `qemu-mipsel -cpu 74Kf`, headless with the
SDL dummy video driver), unless it says otherwise. **Emulator timing says nothing about a handheld**: it is only useful
as a ratio between two runs on the same machine. Nothing was run on a real device.

## What ran

| Item | Result |
|--|--|
| Translation units compiled | 107 game TUs (gta2_re, with 10 gta2-browser patches and ours) + 10 shim + 5 own, GCC 12.2 mipsel, C++14 |
| Executable | static ELF32 MIPS32r2 LSB; 3.9 MB unstripped at `-O1` (development build), 2,983,668 bytes stripped at `-Os` (release) (see `build/out/BUILD-INFO.txt`) |
| Front end | menu renders and navigates (scripted input) |
| Districts | Downtown (`wil`), Residential (`ste`) and Industrial (`bil`) boot (a frame of each looked at: the intro texts name the district); Downtown driven for 680 frames (walk, punch, weapons, enter a car, accelerate, steer, handbrake, brake) |
| Unaligned accesses | the game casts byte pointers to `u32*` when saving the player file; MIPS faults on that. `src/unaligned.cpp` emulates the load/store and counts the sites (144 fixups at 2 sites, once, when the save files are first created; none during play) |
| 854x480 panel | `GTA2PORT_SCREEN=854x480`: the 640x480 picture is centred with black bars (menu and game looked at) |
| Where it was built | on macOS under Docker (colima) only. The scripted build was run twice from a fresh clone; on a case-sensitive file system only the include-alias step and 2 translation units were checked |
| Case-insensitive files | identical frame from a tree whose file names were randomly lower/upper/mixed case on a case-sensitive file system (`tests/case_test.sh`) |
| Rasteriser tests | `tests/rast_test.cpp`, host (clang, ASAN+UBSAN) and mipsel under qemu: packed RGB565 blend/add equal a per-channel reference on 3 million random pairs; 1:1 blit exact; 5.57 million pixels of jittered meshes covered exactly once (0 gaps, 0 double hits, also with corners on pixel centres); flat/white/alpha/additive pixels equal the double-precision reference (0 differing pixels in 4000 random triangles), Gouraud within 2 levels (35 of 30.7 million pixels differ at all); affine mapping picks the wrong texel on 0.03% of pixels (never by more than one texel); perspective mapping: 1.1% wrong texels (never more than one) with mild perspective, 6.2% with strong perspective (rhw 0.4-1.6 across a triangle) where the worst error is 9 texels (that test does not assert the one-texel limit); 200,000 hostile triangles (NaN, infinity, 1e30, degenerate, odd texture sizes) touch no memory outside the target |
| Release archive tested as a user would | `scripts/test_release.sh`: the zip unpacked like onto an SD card, the package's own `run.sh` run from it under qemu (three substitutions, listed in the script), the data folder linked in; the menu, Play and the first Downtown scene came up in scripted frames; `run.sh` wrote only `gamedata/player/` and `log.txt` below the port folder; without the data the (stand-in) checker stopped the launch |
| Compared with the browser renderer | a frame of the same Downtown street (traffic light, "SLOW" road text, HUD) matches gta2-browser's own screenshot in colour and composition (looked at, not pixel-compared) |

## Image quality at 320x240

The internal 320x240 mode draws the same scene with nearest-neighbour sampling and no filtering: the HUD digits, thin lines
(skid marks) and pedestrians become blocky or broken (the cash digits are garbled in the frames looked at). Fine for a speed
test, not a finished look. At 640x480 nothing was found missing in the frames looked at (HUD, banners, traffic, pedestrians, skid marks,
lights); the car-name banner appeared before the player had entered a car in one frame, unexplained.

## Memory (counting allocations with a malloc wrapper, `GTA2PORT_STATS=1`; the engine's own allocation counters were not read; not measured on a device)

- Heap in a district: **18.7 MiB peak** (Downtown 18.68, Residential 18.70, Industrial 18.80), flat over 600 frames.
- Largest blocks: 5.96 MiB the sound-effect bank read by the Miles stub (not needed while there is no sound), 4.0 MiB and
  1.9 MiB game pools (the style file, 6.2 MiB on disk, ends up in several blocks), 0.6 MiB the video surface.
- Static: program text about 3 MB, data+bss about 1 MB. Rough resident total: 18.7 + 3 + 1 + stack = about 23 MiB.
- Data opened per district: 41-42 distinct files, 44.4 MiB in total, of which a 30.5 MiB radio file is only probed (opened,
  not read). Read: the style (6.18 MiB), map (1.1-1.2 MiB), script, text, sound bank, front-end pictures.

## Rendering cost (Downtown drive scenario, 360 frames, 640x480; measured with the `-O1` development build, not the shipped `-Os` one, which ran at the same speed in a one-off comparison)

| Run | Wall time (qemu) | Notes |
|--|--|--|
| full | 6.11 s (17 ms/frame) | 111,238 triangles (309 per frame), 144 million pixels (400k per frame, 1.3x the screen), 4.46 million spans (about 12k per frame, 32 pixels each), 70% of the triangles lit with per-vertex colours |
| rasteriser skipped | 0.99 s (2.7 ms/frame) | game logic + presentation only |
| 320x240 internal | 3.51 s | 36 million pixels; only 2x faster than 640x480 because per-span and per-triangle costs stay |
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

## Known problems

- Audio is a null backend. The hooks for a real mixer exist (`gta2_js_sample_*`, `gta2_js_stream_*` in
  `src/shim/miles_null.cpp`, weak symbols), the mixer does not.
- GCC 12 at `-O2/-Os` treats falling off the end of a non-void function as unreachable; only one such function was found
  (patched, 0101). Others could exist in paths that were not run.
- `Fatal Error` dialogs of the engine are printed to the log and the program continues or exits, there is no on-screen
  message.
