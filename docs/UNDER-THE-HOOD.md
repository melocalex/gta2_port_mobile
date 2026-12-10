# Under the hood

A tour of the parts of this port that were fun, surprising or hard. Everything here was measured or read in the
code; where something was only reasoned, it says so. Nothing here was run on a real handheld: all timings are from an
emulator and mean nothing for a device (see [STATUS.md](STATUS.md)).

![How it works](img/pipeline.svg)

## The short version

*Grand Theft Auto 2* (1999) is a Windows program that draws through DirectX. A group of people reconstructed its
source from the executable ([gta2_re](https://github.com/CriminalRETeam/gta2_re)); [gta2-browser](https://github.com/M1sterMo/gta2-browser)
showed that code can run without Windows. This project takes that code and compiles it for MIPS32r2 Linux handhelds
with 640x480 or 854x480 screens, a 74Kc-class CPU and no GPU. For that it needs a fake Windows underneath
(the *shim*), a renderer that draws triangles on the CPU, and a front end for SDL 1.2. The game code itself is untouched
except for two patches that carry **2 removed and 3 added lines** of the reconstruction.

None of the game's data and none of the reconstructed source is in this repository. The build fetches the source at a
pinned commit; you bring the data folder of your own copy.

## 1. A Windows game, on a machine that has never heard of Windows

The shim is small because the game talks to Windows through a short list of doors:

| The game asks for | What answers |
|--|--|
| Win32 (windows, timers, registry for its key bindings) | `win32_shim.cpp`: just enough, and the registry is a table in memory |
| DirectInput (keyboard, pad) | `dinput_sdl.cpp`: SDL key events, turned into the 12 actions of the game |
| Miles Sound System (audio) | `miles_null.cpp`: a stub that never blocks. There is **no sound** yet |
| Bink (intro movie) | `bink_null.cpp`: nothing to play |
| Network (multiplayer lobby) | `net_null.cpp`: no network |
| The Direct3D renderer DLL (`d3ddll.dll`) | `gbh_sw.cpp`, our renderer interface, feeding the rasteriser below |
| The Microsoft C runtime | `crt_compat.cpp`: for example `wchar_t` is 2 bytes in the game and 4 in Linux's C library, so the wide-string functions are rewritten over UTF-16 |

The rest of the engine (cars, pedestrians, police, missions, the map, the physics) is the reconstructed C++,
**107 translation units**, compiled as is.

## 2. A renderer for a machine without a GPU

The game hands the renderer finished triangles: screen positions already computed in a 640x480 reference space, a
palettised 8-bit texture, a light colour per corner. There is **no depth buffer**: the game draws in the order it wants,
back to front (painter's order). That makes a CPU renderer feasible. Per frame in the Downtown test drive that is about
**309 triangles**, **1.3 times the screen's pixels** (overdraw), and **70% of the triangles are lit with a different
colour at each corner** (Gouraud shading), which is the expensive kind.

The inner loops use integers only. Floats appear only to set up a triangle and a scanline.

### Blending three colour channels with one multiplication

The target is RGB565, 5 bits of red, 6 of green, 5 of blue in 16 bits. To blend two pixels you would normally split
them, multiply each channel, shift, and put them back together. Instead, the channels are first *spread out* over a
32-bit word with empty guard bits between them, so that one multiplication cannot spill from one channel into the next:

```cpp
// RGB565 "expanded": blue in bits 0..4, red in 11..15, green in 21..26, guard bits between.
static const uint32_t kMask = 0x07E0F81Fu;

static inline uint32_t expand(uint32_t c) { return (c | (c << 16)) & kMask; }
static inline uint16_t compact(uint32_t x) { return static_cast<uint16_t>(x | (x >> 16)); }

// (s * a + d * (32 - a)) / 32 per channel, a in 0..32; exact (no negative intermediates).
static inline uint16_t blend_alpha(uint32_t s, uint32_t d, uint32_t a32)
{
    return compact(((expand(s) * a32 + expand(d) * (32u - a32)) >> 5) & kMask);
}
```

Additive blending needs a saturating add: the carries out of the channels are found with masks and turned into
"all ones" for just the channel that overflowed. The tests compare both blends against a plain per-channel reference on
**3 million random pixel pairs**.

### Meshes without cracks

Where two triangles share an edge, a pixel must belong to exactly one of them: not both (double-blended) and not neither
(a hole). The rule here is the classic one: a pixel is covered when its *centre* (at +0.5) is inside the triangle,
**left and top edges inclusive, right and bottom exclusive**. The test throws jittered meshes at it and counts: **5.57
million pixels, each covered exactly once, no gaps, no double hits**. It also throws 200,000 hostile random triangles
at the renderer and checks that nothing outside the target is ever written.

### A cache for lit palettes

A flat-lit textured triangle needs the texture's palette multiplied by a light colour. Doing that per pixel is
wasteful; the renderer builds a shaded copy of the 256-entry palette once and keeps it in a small cache. In the test
drive **94% of lookups hit the cache**. (How a bug in that cache served the wrong district's colours is in the
[bug story below](#6-bugs-the-consistency-round-found).)

## 3. The cast that works on x86 and crashes on MIPS

The reconstructed game reads and writes packed file formats, the player's save file among them, through casts like
`*reinterpret_cast<u32*>(bytePointer)`. x86 does not mind a misaligned access. MIPS raises `SIGBUS` (under qemu-user
and on some kernels).

Rather than hunting every cast in some 160,000 lines, `src/unaligned.cpp` plays the kernel's role. It catches the signal,
decodes the faulting load or store, performs it one byte at a time, and steps over it, including the case where the
fault is in a **branch delay slot**, by evaluating the branch itself. It also counts every site, so it doubles as a
profiler. In a normal run there are **144 fixups at just 2 sites**, once, when the save files are first created.
(Floating-point loads and stores are not emulated: the handler reports them as a crash. The binary has about 1,850
such instructions; none has faulted in any run so far.)

## 4. Windows paths on a FAT card

The game asks for `data\Bil.sty`: a backslash, and the original's mixed capitalisation. The SD card is FAT or exFAT; the test
machines are case-sensitive Linux. So every path is resolved one component at a time, case-insensitively, against the
real directory listing (cached). A test builds a tree whose file names are randomly lower, upper and mixed case and
checks that the game draws the **identical frame**.

How much data does it really need? The data folder has **331 files, 381 MiB**. By leaving groups of files out one at a
time and seeing what made the engine stop, the minimum turned out to be **109 files, 32 MiB**: the common files plus
three districts. A tree with exactly those files was booted, with frames identical to the full folder.

## 5. Testing a handheld game without a handheld

The whole test rig runs on a Mac: Docker, a Linux VM, and `qemu-user` pretending to be a MIPS 74Kf. A few details make
it useful:

- **A fake clock.** `GTA2PORT_FAKECLOCK=30` makes time advance exactly 1/30 s per presented frame. Same input, same
  frames, every time. Frame checksums can be compared across runs, containers and builds.
- **Scripted input.** `GTA2PORT_SCRIPT="60:A:tap,100:A:tap"` presses pad buttons at chosen frames. A second hook,
  `GTA2PORT_KEYSCRIPT`, injects real SDL key events, so the path the firmware's keys would take (key event, pad mapping,
  game action) is exercised too. On the Downtown drive, **25 of 25 captured frames and all 22 state samples were identical
  between the scripted path and the real key path.**
- **Tests that must be able to fail.** Each regression test is run against the previous release as well as the new
  build. A test that passes on both proves nothing.

## 6. Bugs the consistency round found

Before v0.1.1, four reviewers went through the first release, each from a different side: documentation against
code, the input path, random soak runs, and a read of our own code. Their findings, every one reproduced and now covered
by a test that fails on v0.1.0:

1. **The menu's keys were replayed inside the game.** The shim keeps every key press in one queue; the game reads one
   event per tick and never emptied it at level start. So pressing Select (back) and then Play replayed the Escape from
   the menu inside the level, which opened "Is that it?", and the next Return confirmed it: the level ended 20 ticks
   after the last button press.
2. **A single key stayed "latched" after the quit prompt.** Choosing quit left a Return pending, which the menu read as
   a fresh press on its default entry, REPLAY PREVIOUS AREA. You could never reach BACK TO MAIN MENU from the game.
3. **OPTIONS ended the program.** The entry launches a separate Windows tool, `GTA2 Manager.EXE`. The stub said "not
   found" and the engine treated that as a fatal error: exit code 126. OPTIONS is now a quiet no-op.
4. **L2 stopped other buttons.** The original game binds its second special action to the left Alt key. The engine
   has an Alt+Tab guard that drops other key events while it believes Alt is down, releases included, so holding L2 while
   driving could leave the handbrake stuck on. L2 now maps to the right Alt key.
5. **The lit-palette cache was keyed by memory address.** When the game left a district it freed its palettes and
   loaded the next district's into the *same addresses*, so a lookup could return the old district's colours. A unit
   test now changes a palette in place and expects the new colours; it was verified to fail with the fix removed.
6. **Everything was drawn half a pixel off.** The renderer interface came from a WebGL port that subtracts 0.5 from every
   vertex, correct for WebGL and wrong for a rasteriser whose pixel centres are at +0.5. Full-screen pictures never
   painted their last column and row; after the fix the last column of the credits screen goes from 0 to 477 painted pixels out of 480.
7. **An empty keyboard file made the game spin forever.** Reading `ENG_KB.cfg` loops on `fgetc` without testing for the
   end of the file, so a zero-length file (a copy to the card that was interrupted) hangs, and `SIGTERM` does not stop
   it either, because the signal handler only sets a flag that is read when a frame is presented. The shim now counts
   consecutive end-of-file reads on one file, names it, and exits.
8. **A damaged save file bricked every later start.** The engine writes saves directly onto their final names, so
   a cut-off write (battery died) leaves a short file that the engine then treats as fatal, forever. Saves are now
   written to a temporary name and renamed, and a short file found at start-up is set aside as `.bad`.
9. **Exit codes wrap.** The engine's fatal errors go up to 9011, but a process exit status is one byte: 7141 becomes
   229, 2014 becomes 222, and 1024 becomes 0, a fatal error that looks like success. The log's `Fatal Error N` line is the
   reliable one.

## By the numbers

| | |
|--|--|
| Game translation units compiled | 107, plus 10 shim files and 5 of our own |
| Lines of the reconstruction touched by our patches | 2 removed, 3 added |
| Executable | static, MIPS32r2, about 3 MB stripped |
| Heap in a district (counted with a malloc wrapper) | 18.7 MiB peak, flat over 680 frames |
| Data the game needs | 109 files, 32 MiB (the folder has 331 files, 381 MiB) |
| Triangles per frame, Downtown drive | about 309, 70% Gouraud lit, 1.3x overdraw |
| Share of a frame spent in the rasteriser (emulator) | about 84% |

## What is still open

The honest list is in [STATUS.md](STATUS.md) and [DEVICE.md](DEVICE.md): nothing has run on a real device, the SF3000
family needs a display path this build does not have, the pad has to arrive another way than the one assumed, and there
is no sound yet. If you have a handheld and a copy of the game and want to help, a log from a first run is the most
useful thing you can send.
