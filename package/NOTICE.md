# Notices

**Unofficial, experimental, untested on a real handheld. Not affiliated with or endorsed by Rockstar Games or
Take-Two Interactive.** "Grand Theft Auto" and "GTA" are trademarks of their owners; the name is used only to say which
game this engine runs.

## What this package contains

- `gta2.mipsel`: a statically linked MIPS32r2 little-endian executable. It is built from (see `licenses/` and the
  source repository's `THIRD_PARTY.md` for details):
  - **gta2_re** (CriminalRETeam), a matching decompilation of Take-Two's `gta2.exe` 10.5, commit 02de8be. The project has
    **no licence file**; its code is a reconstruction of copyrighted code. **This executable is therefore a derivative
    of unlicensed, Take-Two-derived source.** Redistributing it may infringe rights of the owners of that code.
  - ten compile/start-up patches from **gta2-browser** (M1sterMo), whose platform layers are MIT-licensed (copy in
    `licenses/gta2-browser-MIT.txt`; its licence says the patches follow gta2_re's terms), and two patches of ours;
  - platform code adapted from gta2-browser (MIT) and original code of this project (no licence granted, all rights
    reserved);
  - **SDL 1.2** (LGPL-2.1, `licenses/SDL-1.2-LGPL-2.1.txt`; Copyright (C) 1997-2012 Sam Lantinga), **glibc**
    (LGPL-2.1-or-later), **libstdc++** and **libgcc** (GPL-3.0-or-later with the GCC Runtime Library Exception), linked
    statically. Source of the libraries: SDL 1.2 at https://github.com/libsdl-org/SDL-1.2, commit
    5e4a697ce85f31fd59579ccac7b7c416d454760e, configured as in `docker/Dockerfile`; glibc 2.36 and GCC 12.2.0 as in
    Debian 12 (the cross packages `libc6-dev-mipsel-cross` 2.36-8cross2 and `gcc-12-mipsel-linux-gnu` 12.2.0-14cross5).
    **Unsettled:** the LGPL asks that you can relink the program with a modified SDL or glibc. This package ships only
    the finished executable. A rebuild with `scripts/fetch_and_build.sh` from https://github.com/melocalex/gta2_port_mobile
    needs gta2_re, which this project cannot hand out (no licence); whether that satisfies the LGPL for this release is
    open (see `THIRD_PARTY.md`, item 3, in the source repository).
- No game data, no pictures, sounds, music or movies of the game, nothing derived from them.
- `boxart.png`: generated plain text, original.

## What you must bring

The game data of your own copy of GTA2 (the 2004 freeware release). Its licence (the EULA text in the installer, Take-Two
Interactive Software, Inc.) allows personal use of one copy, and forbids copying, distributing, making derivative works
and (in capitals) reverse engineering. Never share the data, or frames, videos, sprites or sounds made from it.

## Source

https://github.com/melocalex/gta2_port_mobile (the repository holds the code of this port and the build scripts; it does
not hold gta2_re or any game data).
