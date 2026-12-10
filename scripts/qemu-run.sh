#!/bin/sh
# Run the mipsel build under qemu-user (MIPS 74Kf CPU model) in Docker, headless (SDL dummy video driver).
#   GTA2_DATA=/path/to/your/data sh scripts/qemu-run.sh [binary]       (binary default: build/out/gta2.mipsel; relative or absolute path)
# GTA2_DATA is YOUR copy of the game's data folder (it is mounted read-only; saves go to a temporary folder).
# GTA2PORT_* variables are passed through, see the header of src/sdl_front.cpp. Examples:
#   GTA2PORT_DISTRICT=wil GTA2PORT_FAKECLOCK=30 GTA2PORT_FRAMES=100 GTA2PORT_SHOT=100 GTA2PORT_OUT=/work/shots sh scripts/qemu-run.sh
# (/work is the repository directory, so GTA2PORT_OUT=/work/shots writes ./shots on the host.)
# The exit status is the game's.
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
BIN=${1:-build/out/gta2.mipsel}
case "$BIN" in /*) ;; *) BIN=$HERE/$BIN ;; esac
[ -n "${GTA2_DATA:-}" ] && [ -d "$GTA2_DATA" ] || { echo "set GTA2_DATA to your copy of the game's data folder" >&2; exit 1; }
[ -f "$BIN" ] || { echo "$BIN not found (run scripts/fetch_and_build.sh)" >&2; exit 1; }
BINDIR=$(cd "$(dirname "$BIN")" && pwd)
# every GTA2PORT_* variable is passed by name: docker takes the value from this environment, whatever characters it has
# (a "-e NAME=value" built by string splitting broke on spaces)
set -- --rm -v "$HERE":/work -v "$GTA2_DATA":/gamedata:ro -v "$BINDIR":/gta2bin:ro -w /work -e SDL_VIDEODRIVER=dummy
for v in $(env | grep '^GTA2PORT_' | cut -d= -f1); do set -- "$@" -e "$v"; done
exec docker run "$@" gta2-port-build sh -c \
  'mkdir -p /tmp/root/player && ln -sfn /gamedata /tmp/root/data && exec qemu-mipsel-static -cpu 74Kf -L /usr/mipsel-linux-gnu "$1" /tmp/root' \
  sh "/gta2bin/$(basename "$BIN")"
