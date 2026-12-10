#!/bin/sh
# Which game files does the engine really need? Builds trees of symlinks in tmpfs with one group of files left out and
# boots Downtown (district wil) or the front end, comparing the frame with the run on the full data. Run inside the
# container:  ./dk.sh 'sh tests/minimal_data_test.sh'
# Output: one line per experiment: "left out <group>: exit <code> frame <same|different|none>".
export SDL_VIDEODRIVER=dummy GTA2PORT_FAKECLOCK=30 GTA2PORT_FRAMES=60 GTA2PORT_SHOT=60
D=/w/data; T=/dev/shm/mintree
run() { # name tree [env...]
  name=$1; tree=$2; shift 2
  rm -rf /tmp/mt_out; mkdir -p /tmp/mt_out
  out=$(env "$@" GTA2PORT_OUT=/tmp/mt_out qemu-mipsel-static -cpu 74Kf -L /usr/mipsel-linux-gnu out/gta2 $tree 2>&1)
  code=$(echo "$out" | sed -n 's/.*exit code \([0-9-]*\).*/\1/p' | tail -1)
  fatal=$(echo "$out" | grep -E "Fatal Error|crash" | head -1)
  if [ -f /tmp/mt_out/frame_00060.bmp ]; then
    if [ -n "$REF" ] && cmp -s /tmp/mt_out/frame_00060.bmp "$REF"; then same=same; else same=different; fi
  else same=none; fi
  echo "$name: exit ${code:-?} frame $same ${fatal:+[$fatal]}"
  [ "$name" = "full data" ] && cp /tmp/mt_out/frame_00060.bmp /tmp/ref_$MODE.bmp
}
mktree() { # list of relative files (under data/) read from stdin
  rm -rf $T; mkdir -p $T/player
  while read f; do [ -z "$f" ] && continue; mkdir -p "$T/data/$(dirname "$f")"; ln -s "$D/$f" "$T/data/$f"; done
}
common="wil.sty wil.gmp wil.scr e.gxt fstyle.sty nyc.gci attract/attr1.rep attract/attr2.rep attract/attr3.rep"
groups="GTAudio:GTAudio/1.wav sounds:audio/fstyle.RAW,audio/fstyle.SDT,audio/wil.RAW,audio/wil.SDT keyboard:keyboard/ENG_KB.cfg seq:test1.seq sgxt:s.gxt missions:$(cd $D && ls wil/*.SCR | tr '\n' ',') frontend:$(cd $D && ls frontend/*.tga | tr '\n' ',') movie:Movie/intro.bik"
all_files() { echo $common | tr ' ' '\n'; for g in $groups; do echo "${g#*:}" | tr ',' '\n'; done; }

for MODE in district menu; do
  if [ $MODE = district ]; then ENVV="GTA2PORT_DISTRICT=wil"; else ENVV="GTA2PORT_X=1"; fi
  echo "== $MODE"
  REF=/tmp/ref_$MODE.bmp
  all_files | mktree; run "full data" /dev/shm/mintree $ENVV
  [ -f /tmp/ref_$MODE.bmp ] || { echo "no reference frame"; continue; }
  for g in $groups; do
    name=${g%%:*}; drop=",${g#*:},"
    all_files | grep -v -x -F "$(echo "${g#*:}" | tr ',' '\n')" | mktree
    run "left out $name" /dev/shm/mintree $ENVV
  done
  echo $common | tr ' ' '\n' | mktree; run "only the base files" /dev/shm/mintree $ENVV
done
