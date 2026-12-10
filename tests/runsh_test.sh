#!/bin/sh
# Runs tests/runsh_test.py (the launcher package/run.sh: signals, unwritable log, exit code line) in the build container.
#   GTA2_DATA=/path/to/your/data sh tests/runsh_test.sh [binary [run.sh]]
# defaults: build/out/gta2.mipsel and package/run.sh; pass the v0.1.0 binary and its run.sh to see the fixed bugs fail.
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
BIN=${1:-$HERE/build/out/gta2.mipsel}
RUNSH=${2:-$HERE/package/run.sh}
[ -n "${GTA2_DATA:-}" ] && [ -d "$GTA2_DATA" ] || { echo "set GTA2_DATA to your copy of the game's data folder" >&2; exit 1; }
[ -f "$BIN" ] && [ -f "$RUNSH" ] || { echo "binary or run.sh not found" >&2; exit 1; }
BIN=$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")
RUNSH=$(cd "$(dirname "$RUNSH")" && pwd)/$(basename "$RUNSH")
exec docker run --rm -v "$HERE/tests":/t:ro -v "$GTA2_DATA":/gamedata:ro -v "$(dirname "$BIN")":/p:ro -v "$(dirname "$RUNSH")":/pkg:ro \
  -e "BIN=/p/$(basename "$BIN")" -e "RUNSH=/pkg/$(basename "$RUNSH")" gta2-port-build python3 /t/runsh_test.py
