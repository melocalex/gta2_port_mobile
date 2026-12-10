# Third-party material: what is used, under which terms, what is unresolved

Checked on 2026-12-10 from local clones and the GitHub API (read only). This is a record of facts, not legal advice.
Nothing in this repository is licensed to anybody for any use yet (see README.md, "Licence"); the entries below are the
licences of OTHER people's work that this project builds on.

## Summary of how the executable is made

```
gta2_re @ 02de8be  (NOT in this repository; fetched by scripts/fetch_and_build.sh)
  + 10 patches from gta2-browser @ ad4cb1a  (NOT in this repository; fetched)
  + patches/0100, 0101  (ours, in this repository)
  + src/compat, src/shim   adapted from gta2-browser (MIT)
  + src/*.cpp              original code of this project
  + SDL 1.2 (static)       LGPL-2.1
  + glibc 2.36, libstdc++, libgcc (static, from the Debian toolchain)
  = gta2.mipsel (release asset only; never committed)
```

## Table

| Piece | Where it comes from | Stated terms | Status |
|---|---|---|---|
| gta2_re (CriminalRETeam): matching decompilation of `gta2.exe` 10.5 (at the pinned commit 272 C/C++ files, 166,691 lines; 138,880 of them in the 115 files of `Source/*.cpp`) | fetched at build time from github.com/CriminalRETeam/gta2_re, pinned commit 02de8beeb766644417f195d360eba33af0ee491f | **None.** No LICENSE file at the repository root; the GitHub API reports `license: null`; the README has no terms; searches of its issues and pull requests for "license", "licence" and "copyright" (whole words) returned 0 results; the open issue #840 ("Cross-platform port after the decomp freeze") describes the maintainers' plan for forks that turn the decompilation into native ports (SDL3, 32-bit, as this port does) and states no licence terms. | **Unresolved.** Without a grant, default copyright applies (no right to copy or redistribute). The code is a byte-matching reconstruction of Take-Two's copyrighted program, so it is in effect derived from it. The executable built from it is a derivative of that source. |
| gta2-browser (M1sterMo), WebAssembly port | github.com/M1sterMo/gta2-browser, pinned commit ad4cb1aa19eee9d764fb9747f494674b8bc128b6 | MIT, (c) 2026 M1sterMo. Its LICENSE adds a scope note: the MIT licence covers that project's own work (its browser platform layers in port/platform, port/render, port/audio, the web shell, scripts, docs); the files in port/patches "modify the gta2_re decompilation and remain subject to that project's terms". GitHub reports the licence as NOASSERTION because of that note. | **Partly clear.** The platform layers we adapted (`src/shim/*`, `src/compat/*`) are MIT; the notice is kept in each file and in `src/shim/LICENSE.gta2-browser` and `src/compat/LICENSE.gta2-browser`. The `src/compat/` headers are covered by the licence's first sentence ("this project's own work") but are not in its enumerated list of directories: a small unresolved point. Its 10 patches (0001-0009, 0012) are NOT MIT; they follow gta2_re's (missing) terms, so they are fetched at build time instead of being copied here. |
| Miles Sound System and Bink headers (`Source/3rdParty/mss.h`, `bink.h`, inside gta2_re) | part of the gta2_re checkout | RAD Game Tools proprietary header ("Copyright (C) 1991-99 RAD Game Tools, Inc."), no licence text | **Unresolved.** Only type declarations are compiled in; no Miles or Bink library or code is used (`src/shim/miles_null.cpp` and `bink_null.cpp` are our stand-ins that do nothing). |
| Detours, Manual-DLL-Loader, GTA2Hax (git submodules of gta2_re) | not fetched | n/a | Not used. The two stand-in headers for the GTA2Hax interfaces in `src/compat/3rdParty/GTA2Hax/` were written by the gta2-browser author "from the interface the game uses ... No GTA2Hax or DirectX SDK code" (their header comment). |
| SDL 1.2 | github.com/libsdl-org/SDL-1.2, commit 5e4a697ce85f31fd59579ccac7b7c416d454760e, built static by `docker/Dockerfile` | LGPL-2.1 | Compliance for a statically linked release is **not settled**: the user must be able to relink with a modified SDL. This repository plus `scripts/fetch_and_build.sh` rebuild the program from source with any SDL (set `SDL` in the Makefile), which is the intended way; whether that is enough for the release asset is a question for the publisher. Licence text: `package/licenses/SDL-1.2-LGPL-2.1.txt`. |
| glibc 2.36 (static), libstdc++ and libgcc (static) | Debian 12 cross toolchain, GCC 12.2.0-14 | glibc: LGPL-2.1-or-later; libstdc++/libgcc: GPL-3.0-or-later with the GCC Runtime Library Exception | Same relinking remark as SDL for glibc. The runtime exception allows the static runtime parts in a combined work. |
| GTA2 itself (game data, 2004 freeware release, v10.5) | the user's own copy; never included | The EULA shipped in the installer (Take-Two Interactive Software, Inc.), in short: personal use of one copy on one computer; the owner keeps all rights; no copying or distribution; no modification or derivative works; in capitals, no reverse engineering, decompiling or disassembling. The release is free to download but the licence text grants personal use only. | **Clear that the data may never be redistributed**, by anyone, in any form (also not as frames, videos, sprites, textures or sounds). The user's personal use of their own copy on their own handheld matches the grant. The decompilation is the other open point (see gta2_re above). |
| Screenshots (`docs/img/screens/*.png`) and the frames inside `docs/img/*.svg` | frames rendered by this port from the author's own copy of the game, in an emulator | Artwork and text of the game belong to Take-Two Interactive and Rockstar Games; no licence from them. Only the repository holds these pictures (never a release archive), and `scripts/check_no_game_data.sh` allows them only there. | **Unresolved.** Shown to illustrate what the port renders; the publisher decides whether to keep them. |
| Everything under `src/*.cpp`, `src/*.h`, `tests/`, `tools/`, `live/`, `scripts/`, `package/` (except where a file says otherwise) | written for this project | **No licence granted (all rights reserved).** | Clear. |

## Unresolved items (for the publisher to decide)

1. gta2_re has no licence. The release asset is built from it. Ask the maintainers, or do not publish the executable.
2. The Take-Two EULA forbids derivative works and reverse engineering; the decompilation project did the latter, and
   this project consumes its published result. Not settled by anything in this repository.
3. LGPL relinking for the static SDL / glibc in the release executable.
4. The 10 gta2-browser patches are fetched at build time because their terms follow gta2_re's. The patches in
   `patches/` still carry gta2_re source text: see `patches/README.md` for the exact line counts.
5. The compat headers' position in the gta2-browser licence scope (see table).
