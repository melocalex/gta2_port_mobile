#!/bin/sh
# Live windowed GTA2 on a Mac: the mipsel build runs under qemu-user in Docker and streams its frames to a small host
# viewer (live/gta2live.c, SDL 1.2 through sdl12-compat); the viewer sends the keys back. For developers: it checks the
# program on a PC, it says nothing about a handheld. Needs your own copy of the game data.
#
#   GTA2_DATA=/path/to/data sh scripts/play-live.sh            Downtown, window x2
#   GTA2_DATA=... sh scripts/play-live.sh -d ste -s 1          Residential, window x1
#   GTA2_DATA=... sh scripts/play-live.sh -i 320x240           render at 320x240 inside the guest
#   GTA2_DATA=... sh scripts/play-live.sh -m                   start at the front-end menu
#   GTA2_DATA=... sh scripts/play-live.sh -b 300               benchmark: no window, read 300 frames, print the frame rate
# Keys: arrows = D-pad, X = A (enter/exit), Z = B (attack), S = X (jump/handbrake), Q/W = weapons, E = L2, R = R2,
# Return = Start, Right Shift = Select, Esc = quit.
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
SCALE=2; DISTRICT=wil; INTERNAL=; BENCH=; MENU=0
while getopts "s:d:i:b:m" o; do
  case $o in
    s) SCALE=$OPTARG ;; d) DISTRICT=$OPTARG ;; i) INTERNAL=$OPTARG ;; b) BENCH=$OPTARG ;; m) MENU=1 ;;
    *) sed -n '2,14p' "$0"; exit 2 ;;
  esac
done
[ -n "${GTA2_DATA:-}" ] && [ -d "$GTA2_DATA" ] || { echo "set GTA2_DATA to your copy of the game's data folder" >&2; exit 1; }
[ -f "$HERE/build/out/gta2.mipsel" ] || { echo "build/out/gta2.mipsel is missing (sh scripts/fetch_and_build.sh)" >&2; exit 1; }
docker image inspect gta2-port-build >/dev/null 2>&1 || { echo "Docker image gta2-port-build not found (scripts/fetch_and_build.sh builds it)" >&2; exit 1; }

BREW_PREFIX=${BREW_PREFIX:-$(brew --prefix 2>/dev/null || echo /opt/homebrew)}
PATH="$BREW_PREFIX/bin:$PATH"
export DYLD_FALLBACK_LIBRARY_PATH="$BREW_PREFIX/lib${DYLD_FALLBACK_LIBRARY_PATH:+:$DYLD_FALLBACK_LIBRARY_PATH}"
command -v sdl-config >/dev/null 2>&1 || { echo "sdl12-compat is not installed (brew install sdl12-compat)" >&2; exit 1; }
SRC="$HERE/live/gta2live.c"; BIN="$HERE/build/gta2live-host"
mkdir -p "$HERE/build"
if [ ! -x "$BIN" ] || [ "$SRC" -nt "$BIN" ]; then
  cc -std=gnu99 -O2 -Wall -Wextra $(sdl-config --cflags) -o "$BIN" "$SRC" $(sdl-config --libs) -Wl,-rpath,"$BREW_PREFIX/lib"
fi

ENVS="-e SDL_VIDEODRIVER=dummy -e GTA2PORT_LIVE=1"
[ "$MENU" = 1 ] || ENVS="$ENVS -e GTA2PORT_DISTRICT=$DISTRICT"
[ -z "$INTERNAL" ] || ENVS="$ENVS -e GTA2PORT_INTERNAL=$INTERNAL"
CNAME=gta2-live-$$
trap 'docker rm -f "$CNAME" >/dev/null 2>&1 || true' EXIT INT TERM
# --init forwards signals; -i keeps stdin open for the key events; stdout carries the frames (logs go to stderr)
set -- docker run --rm -i --init --name "$CNAME" -v "$HERE":/work -v "$GTA2_DATA":/gamedata:ro -w /work $ENVS gta2-port-build \
  sh -c "mkdir -p /tmp/root/player && ln -sfn /gamedata /tmp/root/data && exec qemu-mipsel-static -cpu 74Kf -L /usr/mipsel-linux-gnu build/out/gta2.mipsel /tmp/root 2>/dev/null"
if [ -n "$BENCH" ]; then "$BIN" -b "$BENCH" -- "$@"; else "$BIN" -s "$SCALE" -- "$@"; fi
