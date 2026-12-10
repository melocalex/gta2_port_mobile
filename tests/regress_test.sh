#!/bin/sh
# Runs tests/regress_test.py inside the build container against one binary. Exits non-zero when a test fails.
#   GTA2_DATA=/path/to/your/data sh tests/regress_test.sh [binary] [test-name-part ...]
# binary default: build/out/gta2.mipsel; pass the v0.1.0 binary to see the fixed bugs fail there.
# GTA2_DATA is YOUR copy of the game's data folder (mounted read-only; nothing is written to it).
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
BIN=${1:-$HERE/build/out/gta2.mipsel}
[ $# -gt 0 ] && shift
[ -n "${GTA2_DATA:-}" ] && [ -d "$GTA2_DATA" ] || { echo "set GTA2_DATA to your copy of the game's data folder" >&2; exit 1; }
[ -f "$BIN" ] || { echo "$BIN not found (run scripts/fetch_and_build.sh)" >&2; exit 1; }
BIN=$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")
# /small: a 48 KiB tmpfs (the full-card test); /rodir: an empty read-only one (the unwritable player/ test)
exec docker run --rm --tmpfs /small:rw,size=48k,mode=1777 --tmpfs /rodir:ro,size=64k -v "$HERE/tests":/t:ro -v "$GTA2_DATA":/gamedata:ro -v "$(dirname "$BIN")":/p:ro \
  -e "BIN=/p/$(basename "$BIN")" gta2-port-build python3 /t/regress_test.py "$@"
