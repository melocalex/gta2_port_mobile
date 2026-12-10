#!/usr/bin/env python3
"""Symlinks for #include names that differ only in case from the file on disk.

gta2_re was written on case-insensitive filesystems (Windows, macOS), so on Linux `#include "Fix16.hpp"` misses
`fix16.hpp`. For every include that has no exact match but a case-insensitive one, an alias is created.
Adapted from build_port.py of gta2-browser (MIT, (c) 2026 M1sterMo, see src/shim/LICENSE.gta2-browser).

usage: case_aliases.py <gta2_re checkout> <alias output dir>
"""
import re
import shutil
import sys
from pathlib import Path

INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)
SUFFIXES = {'.c', '.cpp', '.h', '.hpp'}


def main():
    core = Path(sys.argv[1]).resolve()
    out = Path(sys.argv[2]).resolve()
    repo = Path(__file__).resolve().parents[1]
    include_dirs = (repo / 'src/compat', repo / 'src', repo / 'src/shim', core / 'Source', core)

    def sources(root):
        for p in root.rglob('*'):
            if '.git' not in p.parts and p.suffix.lower() in SUFFIXES and p.is_file():
                yield p

    shutil.rmtree(out, ignore_errors=True)
    by_lower = {}
    for root in include_dirs:
        for p in sources(root):
            by_lower.setdefault(p.relative_to(root).as_posix().lower(), p)
    created = 0
    for root in include_dirs:
        for src in sources(root):
            for name in INCLUDE_RE.findall(src.read_text(errors='replace')):
                name = name.replace('\\', '/')
                target = by_lower.get(name.lower())
                if target is None or any((d / name).exists() for d in (src.parent, *include_dirs)):
                    continue
                alias = out / name
                alias.parent.mkdir(parents=True, exist_ok=True)
                if not alias.is_symlink():
                    alias.symlink_to(target)
                    created += 1
    print(f'case_aliases: {created} aliases in {out}')


if __name__ == '__main__':
    main()
