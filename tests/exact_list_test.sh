#!/bin/sh
# Boots the program on a data tree made of EXACTLY the files listed as required in package/gamedata/FILE-LIST.txt
# (symlinks into your data folder, in tmpfs) and on your full data folder, runs the same scripted menu -> Play input, and
# compares the frames. Also boots every district directly (200 frames) on the exact tree.
#   GTA2_DATA=/path/to/your/data sh tests/exact_list_test.sh [binary]      (needs the gta2-port-build image)
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
BIN=${1:-build/out/gta2.mipsel}
[ -n "${GTA2_DATA:-}" ] && [ -d "$GTA2_DATA" ] || { echo "set GTA2_DATA" >&2; exit 1; }
docker run --rm -v "$HERE":/work -v "$GTA2_DATA":/gamedata-src:ro -w /work gta2-port-build sh -c '
  set -eu
  fail=0
  R=/dev/shm/exact; rm -rf $R; mkdir -p $R/player
  n=0
  sed -n "/^== REQUIRED/,/^== OPTIONAL/p" package/gamedata/FILE-LIST.txt | grep "gamedata/data/" | sed "s/^ *[0-9]*  gamedata\/data\///" | while IFS= read -r f; do
    mkdir -p "$R/data/$(dirname "$f")"; ln -s "/gamedata-src/$f" "$R/data/$f"
  done
  echo "exact tree: $(find $R/data -type l | wc -l) files, $(find $R/data -type l -exec stat -L -c %s {} + | awk "{s+=\$1} END{print s}") bytes"
  export SDL_VIDEODRIVER=dummy GTA2PORT_FAKECLOCK=30 GTA2PORT_FRAMES=420 GTA2PORT_SHOT=50,300,420 GTA2PORT_SCRIPT="60:A:tap,100:A:tap,140:A:tap"
  mkdir -p /tmp/full/player; ln -sfn /gamedata-src /tmp/full/data
  GTA2PORT_OUT=/tmp/o_exact qemu-mipsel-static -cpu 74Kf -L /usr/mipsel-linux-gnu '"$BIN"' $R 2>&1 | grep -E "^\[done|crash|Fatal" || true
  GTA2PORT_OUT=/tmp/o_full qemu-mipsel-static -cpu 74Kf -L /usr/mipsel-linux-gnu '"$BIN"' /tmp/full 2>&1 | grep -E "^\[done|crash|Fatal" || true
  for fr in 00050 00300 00420; do
    if [ -f /tmp/o_exact/frame_$fr.bmp ] && cmp -s /tmp/o_exact/frame_$fr.bmp /tmp/o_full/frame_$fr.bmp; then echo "frame $fr: identical on exact list and full data"; else echo "frame $fr: DIFFERENT or missing"; fail=1; fi
  done
  unset GTA2PORT_SCRIPT GTA2PORT_SHOT; export GTA2PORT_FRAMES=200
  for d in wil ste bil; do
    printf "district %s on the exact tree: " $d
    out=$(GTA2PORT_DISTRICT=$d qemu-mipsel-static -cpu 74Kf -L /usr/mipsel-linux-gnu '"$BIN"' $R 2>&1 | grep -E "^\[done|crash|Fatal" || true)
    echo "$out" | tr "\n" " "; echo
    case "$out" in *"[done] 200 frames"*) ;; *) echo "district $d: FAILED"; fail=1 ;; esac
    case "$out" in *crash*|*Fatal*) echo "district $d: FAILED (crash or Fatal Error)"; fail=1 ;; esac
  done
  [ $fail = 0 ] && echo "exact_list_test: all checks passed" || echo "exact_list_test: FAILED"
  exit $fail
'
