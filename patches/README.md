# Patch series against gta2_re

Base: CriminalRETeam/gta2_re, commit `02de8beeb766644417f195d360eba33af0ee491f` ("Merge pull request #797"). Pinned in
`scripts/fetch_and_build.sh`. The gta2_re source itself is **not** in this repository.

## What is applied, in order

1. Ten patches from M1sterMo/gta2-browser (commit `ad4cb1aa19eee9d764fb9747f494674b8bc128b6`, `port/patches/`):
   0001 0002 0003 0004 0005 0006 0007 0008 0009 0012 (compile fixes for non-MSVC compilers, `Gta2Port_RunLoopSlice`,
   start-up fixes, zero-filled allocations). They are **fetched at build time and not copied here**, because their
   licence follows gta2_re's (there is none) and they carry a lot of gta2_re text (numbers below). Not applied: its
   widescreen, camera, interpolation, co-op and browser-UI patches (0010, 0011, 0013-0025).
2. Our patches, in this directory, generated with `git diff -U0` and applied with `git apply --unidiff-zero`:
   - `0100-gcc-takes-the-clang-branch-of-the-vc6-ofstream-hack.patch`: `error.hpp`, `error.cpp` (one condition each)
   - `0101-return-a-value-at-the-end-of-pedgroup-merge.patch`: `PedGroup.cpp` (adds one `return 0;` where the
     original falls off the end of a non-void function, which GCC 8 and later treat as unreachable)

Everything else the port needs lives in `src/` (our code, and files adapted from gta2-browser under the MIT licence).

## Honest accounting: how much gta2_re source do the patches carry?

A patch is a diff, so it necessarily quotes the lines it removes and, unless made with `-U0`, the lines around them.

| Series | Patches | Context lines (unchanged gta2_re lines) | Removed lines (gta2_re lines) | Added lines |
|---|---|---|---|---|
| Ours, as shipped (`-U0`) | 2 | **0** | **2** | 3 |
| Ours with default 3 lines of context | 2 | 18 | 2 | 3 |
| gta2-browser 0001-0009, 0012 (not shipped here; fetched) | 10 | 965 | 149 | 585 |

The hunk headers of our patches also repeat one gta2_re class/function name each (`ErrorLog::~ErrorLog()`,
`class ErrorLog`, `PedGroup::MergeWithOtherGroup_4C9B60`), and `index` lines carry blob hashes.

So the shipped series is **not free of gta2_re material**: 2 removed source lines and 3 identifiers. It is as small as
a patch can be. It can go lower by not patching gta2_re at all:

- 0100 can become a one-line force-include trick (define `__clang__` at the end of `src/compat/port_prefix.h`, after
  all system headers) or a build-time `sed` on the two conditions, so no gta2_re line is quoted in the repository; the
  `sed` pattern would still contain the condition text, which is what the 2 removed lines are.
- 0101 only adds a line and quotes nothing but the position; it could be done by compiling `PedGroup.cpp` through a
  wrapper file in `src/` that includes the original and defines a replacement for that function (which would have to
  copy the function body: worse).
- Moving the gta2-browser patches into our own files is not possible: they change the decompiled source itself
  (const-reference parameters, an entry point, start-up tables).
